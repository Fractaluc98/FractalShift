#pragma once
// FractalShift - STEP mode.
// Every detected snippet (onset) is pitched one step further than the one before:
// snippet 0 = original, snippet k = k x Pitch (Scale Lock and Range apply).
// The counter starts again after the loop length (bars, synced to the host),
// after N snippets, on transport start / loop jumps, on the RESET pad or a MIDI note.
//
// Pitch shifting: Signalsmith Stretch (MIT), a phase-vocoder shifter that keeps
// timing and handles chords and drums well. Each snippet gets a freshly reset
// shifter that starts exactly at the onset, so attacks stay crisp and the old
// snippet's tail never jumps in pitch. The plugin reports the shifter latency
// to the host, which compensates it (Cubase, Ableton).

#include "Params.h"
#include "OnsetDetector.h"
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <atomic>
#include <vector>

namespace fs
{
class StepEngine
{
public:
    static constexpr int numShifters = 3;
    static constexpr int maxChunk = 1024;   // internal processing chunk
    static constexpr int ringSize = 1 << 15;
    static constexpr int maxPre = 8192;     // longest pre-roll before a detected snippet

    void prepare (double sr, int nch)
    {
        sampleRate = sr;
        channels = juce::jlimit (1, 2, nch);
        // ~80 ms analysis window: good quality for drums, bass and synths at moderate latency
        const int block = (int) (sr * 0.08), interval = (int) (sr * 0.02);
        for (auto& s : shifters)
        {
            s.st.configure (channels, block, interval, false);
            s.st.reset();
            for (auto& b : s.out) b.assign ((size_t) maxChunk, 0.0f);
        }
        latency = shifters[0].st.inputLatency() + shifters[0].st.outputLatency();
        for (auto& r : ring) r.assign ((size_t) ringSize, 0.0f);
        for (auto& d : scratch) d.assign ((size_t) maxPre, 0.0f);
        detector.prepare (sr);
        mixS.reset (sr, 0.02); outS.reset (sr, 0.02);
        resetAll();
    }

    int getLatency() const { return latency; }

    void resetAll()
    {
        clock = 0;
        for (auto& s : shifters) { s.live = false; s.st.reset(); }
        shifters[0].live = true;
        shifters[0].startOut = INT64_MIN / 2;
        shifters[0].endOut = INT64_MAX / 2;
        shifters[0].st.setTransposeSemitones (0.0f);
        current = 0;
        step = -1;
        detector.reset();
        lastDetIdx = INT64_MIN;
        freePpq = 0;
        wasPlaying = false;
        lastLoopIdx = INT64_MIN;
        expectedPpq = 0.0;
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        uiStep.store (-1);
    }

    // ---- controls
    void setSettings (const Settings& s) { settings = s; }
    void setSensitivity (float s)        { sens = juce::jlimit (0.0f, 1.0f, s); detector.setSensitivity (sens); }
    void setLoopBars (int bars)          { loopBars = bars; }
    void setResetCount (int n)           { resetCount = n; }
    void setDetect (int d)               { detect = juce::jlimit (0, 4, d); }
    void setMix (float m)                { mixS.setTargetValue (m); }
    void setOutputDb (float db)          { outS.setTargetValue (juce::Decibels::decibelsToGain (db)); }
    void requestReset()                  { resetRequested.store (true); }

    // ---- UI
    std::atomic<int> uiStep { -1 };
    std::atomic<int> uiOnsets { 0 };
    std::atomic<float> uiPeakL { 0 }, uiPeakR { 0 };

    struct Timing { bool hostValid = false, playing = false; double ppq = 0, bpm = 120; };

    void process (juce::AudioBuffer<float>& buffer, const Timing& t)
    {
        const int n = buffer.getNumSamples();
        const int nch = juce::jmin (channels, buffer.getNumChannels());
        float peak[2] {};

        // transport: start or jump -> counter starts again
        const bool playing = t.hostValid && t.playing;
        const double bps = (t.bpm > 1 ? t.bpm : 120.0) / 60.0 / sampleRate;
        if (playing && (! wasPlaying || std::abs (t.ppq - expectedPpq) > 0.02)) { step = -1; lastLoopIdx = INT64_MIN; }
        wasPlaying = playing;
        if (resetRequested.exchange (false)) step = -1;
        if (playing && ! wasPlayingDet) lastDetIdx = INT64_MIN;   // fixed grid: first snippet right on the start
        wasPlayingDet = playing;

        for (int pos = 0; pos < n; pos += maxChunk)
        {
            const int len = juce::jmin (maxChunk, n - pos);
            float* io[2] = { buffer.getWritePointer (0) + pos, buffer.getWritePointer (nch > 1 ? 1 : 0) + pos };
            const double ppq0 = playing ? t.ppq + pos * bps : freePpq;
            processChunk (io, nch, len, playing, ppq0, bps, peak);
            freePpq = playing ? ppq0 + len * bps : freePpq + len * bps;
        }
        expectedPpq = t.ppq + n * bps;
        uiPeakL.store (peak[0]);
        uiPeakR.store (nch > 1 ? peak[1] : peak[0]);
        uiStep.store (step);
    }

private:
    struct Shifter
    {
        signalsmith::stretch::SignalsmithStretch<float> st { 12345 };
        bool live = false;
        juce::int64 startOut = 0, endOut = 0;   // audible from startOut, fades out from endOut
        std::vector<float> out[2];
    };

    void processChunk (float** io, int nch, int len, bool playing, double ppq0, double bps, float* peak)
    {
        // 1) write input to the history ring, find events (loop boundaries, snippets)
        const double loopBeats = loopBars > 0 ? 4.0 * loopBars : 0.0;
        const double detBeats = detectBeats (detect);

        int seg = 0;   // processed up to here
        for (int i = 0; i < len; ++i)
        {
            const juce::int64 abs = clock + i;
            float mono = 0;
            for (int c = 0; c < nch; ++c)
            {
                ring[c][(size_t) (abs & (ringSize - 1))] = io[c][i];
                mono += io[c][i];
            }
            mono /= (float) nch;
            const double ppq = ppq0 + i * bps;

            if (playing && loopBeats > 0)
            {
                const auto li = (juce::int64) std::floor ((ppq + 1.0e-7) / loopBeats);
                if (li != lastLoopIdx) { if (lastLoopIdx != INT64_MIN) step = -1; lastLoopIdx = li; }
            }

            const bool autoOnset = detector.push (mono);
            bool onset = false;
            if (detect > 0)
            {
                const auto di = (juce::int64) std::floor ((ppq + 1.0e-7) / detBeats);
                if (di != lastDetIdx) { lastDetIdx = di; onset = true; }
            }
            else
            {
                onset = autoOnset;
            }

            if (onset)
            {
                renderSegment (io, nch, seg, i);   // everything before the onset with the old setup
                seg = i;
                startSnippet (abs, nch, detect > 0 ? 0 : juce::jmin (maxPre, detector.attackOffset()));
            }
        }
        renderSegment (io, nch, seg, len);

        // 2) mix shifters (crossfades), dry is delayed by the same latency
        for (int i = 0; i < len; ++i)
        {
            const juce::int64 o = clock + i;
            const float m = mixS.getNextValue(), og = outS.getNextValue();
            const juce::int64 dryIdx = o - latency;
            for (int c = 0; c < nch; ++c)
            {
                float wet = 0;
                for (auto& s : shifters)
                    if (s.live) wet += s.out[c][(size_t) i] * gainAt (s, o);
                const float dry = dryIdx >= 0 ? dryRing (c, dryIdx) : 0.0f;
                float v = (dry * (1.0f - m) + wet * m) * og;
                if (! std::isfinite (v)) v = 0;
                io[c][i] = v;
                peak[c] = juce::jmax (peak[c], std::abs (v));
            }
        }
        for (auto& s : shifters)
            if (s.live && clock + len > s.endOut + fadeOut()) s.live = false;
        clock += len;
    }

    float dryRing (int c, juce::int64 idx) const { return ring[c][(size_t) (idx & (ringSize - 1))]; }
    juce::int64 fadeIn() const  { return (juce::int64) (0.0015 * sampleRate); }
    juce::int64 fadeOut() const { return (juce::int64) (0.004 * sampleRate); }

    float gainAt (const Shifter& s, juce::int64 o) const
    {
        auto f = [] (float x) { x = juce::jlimit (0.0f, 1.0f, x); return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * x); };
        float g = 1.0f;
        if (o < s.startOut) return 0.0f;
        if (o < s.startOut + fadeIn()) g *= f ((float) (o - s.startOut) / (float) fadeIn());
        if (o >= s.endOut) g *= f (1.0f - (float) (o - s.endOut) / (float) fadeOut());
        return g;
    }

    // runs every live shifter over io[from..to) (chunk-relative), writing into its out buffer
    void renderSegment (float** io, int nch, int from, int to)
    {
        if (to <= from) return;
        const int n = to - from;
        for (auto& s : shifters)
        {
            if (! s.live) continue;
            const float* in[2] = { io[0] + from, io[nch > 1 ? 1 : 0] + from };
            float* out[2] = { s.out[0].data() + from, s.out[nch > 1 ? 1 : 0].data() + from };
            s.st.process (in, n, out, n);
        }
    }

    void startSnippet (juce::int64 absOnset, int nch, int back)
    {
        // counter
        ++step;
        if (resetCount > 0 && step >= resetCount) step = 0;
        uiOnsets.fetch_add (1);

        // choose a free shifter (or the oldest one)
        int idx = -1;
        for (int k = 1; k <= numShifters; ++k)
        {
            const int cand = (current + k) % numShifters;
            if (! shifters[(size_t) cand].live) { idx = cand; break; }
        }
        if (idx < 0) idx = (current + 1) % numShifters;
        auto& s = shifters[(size_t) idx];

        const juce::int64 start = absOnset - back;             // a few ms before detection = real attack
        s.st.reset();
        s.st.setTransposeSemitones (step <= 0 ? 0.0f : semisForChunk (settings, step));
        // pre-roll the attack from the history ring so the shifter starts exactly at the transient
        {
            const int pre = (int) (absOnset - start);
            for (int c = 0; c < 2; ++c) std::fill (scratch[c].begin(), scratch[c].begin() + pre, 0.0f);
            for (int c = 0; c < nch; ++c)
                for (int i = 0; i < pre; ++i) scratch[c][(size_t) i] = dryRing (c, start + i);
            for (int done = 0; done < pre; done += maxChunk)   // output is pre-onset silence, discarded
            {
                const int n = juce::jmin (maxChunk, pre - done);
                const float* in[2] = { scratch[0].data() + done, scratch[nch > 1 ? 1 : 0].data() + done };
                float* out[2] = { s.out[0].data(), s.out[nch > 1 ? 1 : 0].data() };
                s.st.process (in, n, out, n);
            }
        }
        const juce::int64 audible = start + latency;
        s.live = true;
        s.startOut = audible;
        s.endOut = INT64_MAX / 2;
        auto& old = shifters[(size_t) current];
        if (&old != &s) old.endOut = audible;
        current = idx;
    }

    double sampleRate = 48000;
    int channels = 2, latency = 0;
    Shifter shifters[numShifters];
    int current = 0;
    std::vector<float> ring[2], scratch[2];
    juce::int64 clock = 0;

    Settings settings;
    float sens = 0.6f;
    int loopBars = 16, resetCount = 0;
    int step = -1;
    std::atomic<bool> resetRequested { false };

    bool wasPlaying = false;
    juce::int64 lastLoopIdx = INT64_MIN;
    double expectedPpq = 0;
    juce::SmoothedValue<float> mixS, outS;

    // snippet detection
    OnsetDetector detector;
    int detect = 0;
    juce::int64 lastDetIdx = INT64_MIN;
    bool wasPlayingDet = false;
    double freePpq = 0;
};
} // namespace fs
