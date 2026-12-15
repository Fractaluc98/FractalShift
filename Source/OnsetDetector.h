#pragma once
// FractalShift - snippet (onset) detector for STEP mode.
//
// Spectral flux with vibrato suppression ("SuperFlux" idea): every hop the log
// magnitude spectrum is compared with the max-filtered spectrum two frames ago,
// only increases count. So it reacts to hits AND to new notes or chords even when
// the level does not drop, but not to vibrato, noise or a steady sound.
// An adaptive threshold (recent average + sensitivity margin) picks the peaks,
// a level gate ignores silence. After a detection the real attack position is
// searched in the last few milliseconds, so the shifter can start exactly on it.

#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>

namespace fs
{
class OnsetDetector
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        order = sr <= 50000.0 ? 11 : (sr <= 100000.0 ? 12 : 13);   // ~43 ms window at every rate
        N = 1 << order;
        hop = N / 8;
        fft = std::make_unique<juce::dsp::FFT> (order);
        window.assign ((size_t) N, 0.0f);
        for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
        work.assign ((size_t) N * 2, 0.0f);
        in.assign ((size_t) N, 0.0f);
        // quarter-tone bands from 40 Hz to 12 kHz: vibrato stays inside +-1 band,
        // a semitone step moves two bands
        bandLo.clear(); bandHi.clear();
        const double top = juce::jmin (12000.0, sr * 0.45);
        for (double f = 40.0; f < top; f *= std::pow (2.0, 1.0 / 24.0))
        {
            const double f2 = f * std::pow (2.0, 1.0 / 24.0);
            int a = (int) std::ceil (f * N / sr), b = (int) std::floor (f2 * N / sr);
            if (b < a) a = b = (int) std::lround (std::sqrt (f * f2) * N / sr);
            bandLo.push_back (juce::jlimit (1, N / 2, a));
            bandHi.push_back (juce::jlimit (1, N / 2, b));
        }
        numBands = (int) bandLo.size();
        for (auto& f : frames) f.assign ((size_t) numBands, 0.0f);
        hist.assign (histLen, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (in.begin(), in.end(), 0.0f);
        for (auto& f : frames) std::fill (f.begin(), f.end(), 0.0f);
        std::fill (hist.begin(), hist.end(), 0.0f);
        pos = 0; sinceHop = 0; frameCount = 0; histPos = 0;
        above = false; sinceOnset = 1 << 30;
    }

    void setSensitivity (float s) { sens = juce::jlimit (0.0f, 1.0f, s); }
    int getHop() const { return hop; }
    void setTuning (float logCompress, float margin) { compress = logCompress; marginScale = margin; }   // tests only

    // Push one mono sample. Returns true on a new snippet; then attackOffset() tells how
    // many samples before the current one the attack really starts.
    bool push (float x)
    {
        in[(size_t) pos] = x;
        pos = (pos + 1) % N;
        ++sinceOnset;
        if (++sinceHop < hop) return false;
        sinceHop = 0;
        return analyse();
    }

    int attackOffset() const { return attack; }
    float lastFlux() const { return fluxNow; }   // for tests and the UI

private:
    bool analyse()
    {
        // windowed frame, oldest .. newest
        double energy = 0;
        for (int i = 0; i < N; ++i)
        {
            const float v = in[(size_t) ((pos + i) % N)];
            energy += (double) v * v;
            work[(size_t) i] = v * window[(size_t) i];
        }
        std::fill (work.begin() + N, work.end(), 0.0f);
        fft->performFrequencyOnlyForwardTransform (work.data(), true);

        auto& cur = frames[(size_t) (frameCount % (lag + 1))];
        const auto& old = frames[(size_t) ((frameCount + 1) % (lag + 1))];   // `lag` frames ago
        const float norm = 4.0f / (float) N;
        for (int b = 0; b < numBands; ++b)
        {
            float e = 0;
            for (int k = bandLo[(size_t) b]; k <= bandHi[(size_t) b]; ++k) e += work[(size_t) k] * work[(size_t) k];
            cur[(size_t) b] = std::log10 (1.0f + compress * std::sqrt (e) * norm);
        }

        float flux = 0;
        if (frameCount >= lag)
            for (int b = 0; b < numBands; ++b)
            {
                float ref = old[(size_t) b];
                if (b > 0)            ref = juce::jmax (ref, old[(size_t) (b - 1)]);
                if (b < numBands - 1) ref = juce::jmax (ref, old[(size_t) (b + 1)]);
                const float diff = cur[(size_t) b] - ref;
                if (diff > 0) flux += diff;
            }
        flux /= (float) numBands;
        fluxNow = flux;
        ++frameCount;

        // adaptive threshold: average of the recent past + margin set by Sensitivity
        float mean = 0;
        for (auto h : hist) mean += h;
        mean /= (float) histLen;
        hist[(size_t) histPos] = flux;
        histPos = (histPos + 1) % histLen;

        const float margin = marginScale * (0.3f + std::pow (1.0f - sens, 2.0f));
        const float rms = (float) std::sqrt (energy / N);
        const float gate = juce::Decibels::decibelsToGain (juce::jmap (sens, -46.0f, -64.0f));
        // a sound that ends (level falling) splashes the spectrum too: never a new snippet
        const float eNew = recentEnergy (0), eOld = recentEnergy (1);
        const float gateEnergy = gate * gate * (float) juce::jmax (32, (int) (0.01 * sr));
        const bool notFading = eNew > eOld * 0.5f && eNew > gateEnergy;
        const bool over = flux > mean * 1.5f + margin && rms > gate && notFading;
        const bool fire = over && ! above && sinceOnset >= minGapSamples();
        above = over;
        if (! fire) return false;

        sinceOnset = 0;
        attack = findAttack();
        return true;
    }

    // energy of the newest 10 ms (part 0) or the 10 ms before (part 1)
    float recentEnergy (int part) const
    {
        const int L = juce::jmax (32, (int) (0.01 * sr));
        float e = 1.0e-12f;
        for (int i = 0; i < L; ++i)
        {
            const int idx = (pos - 1 - i - part * L + 4 * N) % N;
            const float v = in[(size_t) idx];
            e += v * v;
        }
        return e;
    }

    int minGapSamples() const { return (int) (0.06 * sr); }

    // attack = biggest jump of short-time energy inside the analysis window
    int findAttack() const
    {
        const int blk = juce::jmax (16, (int) (0.001 * sr));
        const int nb = N / blk;
        int best = 0; float bestRatio = 0, prev = -1;
        for (int b = 0; b < nb; ++b)
        {
            float e = 1.0e-9f;
            const int start = b * blk;                               // index into the frame (oldest = 0)
            for (int i = 0; i < blk; ++i) { const float v = in[(size_t) ((pos + start + i) % N)]; e += v * v; }
            if (prev >= 0 && e / prev > bestRatio) { bestRatio = e / prev; best = start; }
            prev = e;
        }
        if (bestRatio < 2.0f) return (int) (0.004 * sr);              // no clear transient (note change): small backoff
        return juce::jlimit (0, N, N - best + blk);                  // samples before "now", one block of safety
    }

    double sr = 48000;
    int order = 11, N = 2048, hop = 256;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, work, in;
    static constexpr int lag = 4;                 // compare with the frame ~20 ms ago
    std::vector<float> frames[lag + 1];
    std::vector<int> bandLo, bandHi;
    int numBands = 1;
    static constexpr int histLen = 40;
    std::vector<float> hist;
    int pos = 0, sinceHop = 0, histPos = 0;
    long long frameCount = 0;
    bool above = false;
    int sinceOnset = 0, attack = 0;
    float sens = 0.6f, fluxNow = 0;
    float compress = 100.0f;       // log compression: quiet splatter (cuts, noise) counts little
    float marginScale = 0.08f;
};
} // namespace fs
