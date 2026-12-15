#pragma once
// FractalShift - cascade engine.
//
// Timeline of one cycle (always starts on a grid boundary):
//   chunk 0  = the live input (unshifted) while it is being recorded into a slice
//   chunk k  = the recorded slice replayed, pitched by the plan (k x step)
// Tape mode resamples (pitch up = shorter, pitch down = longer).
// Clean mode keeps every chunk one grid long (granular, two Hann grains).
//
// Anti-aliasing: while recording, the slice is also written as a mip chain of
// half-band filtered, decimated copies. A chunk that plays faster than 1x
// reads the level where the local rate is <= 1, so nothing folds back.
//
// Click safety: every chunk has a raised-cosine fade-in (0.5 ms) and the user
// fade-out; aborted cycles keep playing as a short "tail" that crossfades with
// whatever follows; the next capture always goes to the other of two slots.

#include "Params.h"
#include <atomic>
#include <vector>

namespace fs
{
class ShiftEngine
{
public:
    struct Timing
    {
        bool hostValid = false;   // host supplies ppq/bpm
        bool playing = false;
        double ppq = 0.0;
        double bpm = 120.0;
    };

    static constexpr int numLevels = 9;   // rates up to 256x stay alias-free
    static constexpr int firTaps = 31;
    static constexpr int firDelay = (firTaps - 1) / 2;
    static constexpr double maxSliceSeconds = 10.0;

    void prepare (double sr, int numChannels)
    {
        sampleRate = sr;
        channels = juce::jlimit (1, 2, numChannels);
        maxSlice = (int) std::ceil (maxSliceSeconds * sr);

        for (auto& slot : slots)
            for (int c = 0; c < 2; ++c)
                for (int l = 0; l < numLevels; ++l)
                {
                    slot.data[c][l].assign ((size_t) (maxSlice / (1 << l) + 8), 0.0f);
                    slot.count[l] = 0;
                }

        designFir();
        for (auto& ch : dec) for (auto& lv : ch) lv = {};

        mixS.reset (sr, 0.02);   mixS.setCurrentAndTargetValue (mix);
        outS.reset (sr, 0.02);   outS.setCurrentAndTargetValue (outGain);
        fadeInSamples = 0.0005 * sr;
        abortSamples = 0.002 * sr;

        cycle = {}; tail = {};
        liveEnv = 1.0f; liveStep = 1.0f;
        clockPpq = 0.0; lastGridIdx = INT64_MIN; wasPlaying = false; clockGrid = -1;
        restartPending = false;
        resync = false;
        uiChunk.store (-1);
    }

    // ---- parameters (call before process, audio thread)
    void setSettings (const Settings& s)
    {
        if (! s.structureEquals (settings)) restartPending = true;
        settings = s;
    }
    void setMix (float m)            { mix = m; mixS.setTargetValue (m); }
    void setOutputDb (float db)      { outGain = juce::Decibels::decibelsToGain (db); outS.setTargetValue (outGain); }
    void setTrigger (int mode, float chanceAmount, bool holdButton) { triggerMode = mode; chance = chanceAmount; holdParam = holdButton; }
    void noteOn()                    { ++notesHeld; }
    void noteOff()                   { if (notesHeld.load() > 0) --notesHeld; }
    void allNotesOff()               { notesHeld = 0; }
    void setRandomSeed (juce::int64 s) { rng.setSeed (s); }

    bool holdActive() const { return holdParam || notesHeld > 0; }

    // ---- UI feedback (read from message thread)
    std::atomic<int>   uiChunk { -1 };       // -1 = idle (live)
    std::atomic<float> uiCycleTime { 0.0f }; // samples since cycle start
    std::atomic<float> uiSlice { 0.0f };     // slice length of running cycle
    std::atomic<float> uiBpm { 120.0f };
    std::atomic<float> uiPeakL { 0.0f }, uiPeakR { 0.0f };
    std::atomic<int>   uiCycleCount { 0 };
    std::atomic<double> uiPpq { 0.0 };       // song position of the engine clock (beats)

    double getSampleRate() const { return sampleRate; }

    void process (juce::AudioBuffer<float>& buffer, const Timing& timing)
    {
        const int n = buffer.getNumSamples();
        const int nch = juce::jmin (channels, buffer.getNumChannels());
        if (n <= 0 || nch <= 0) return;

        // ---------- clock
        const double bpm = (timing.hostValid && timing.bpm > 1.0) ? timing.bpm : 120.0;
        uiBpm.store ((float) bpm);
        const double bps = bpm / 60.0 / sampleRate;   // beats per sample
        const bool hostClock = timing.hostValid && timing.playing;
        if (hostClock)
        {
            if (! wasPlaying || std::abs (timing.ppq - clockPpq) > 0.02)
                jumpTo (timing.ppq, bps);
            clockPpq = timing.ppq;
        }
        wasPlaying = hostClock;

        const double g = clockBeats();
        uiPpq.store (clockPpq);
        if (clockGrid != clockKey())
        {
            clockGrid = clockKey();
            lastGridIdx = (juce::int64) std::floor ((clockPpq + 1.0e-7) / g);
        }

        float* data[2] = { buffer.getWritePointer (0), buffer.getWritePointer (nch > 1 ? 1 : 0) };
        float peak[2] = { 0, 0 };

        for (int i = 0; i < n; ++i)
        {
            const auto gi = (juce::int64) std::floor ((clockPpq + 1.0e-7) / g);
            if (gi != lastGridIdx)
            {
                lastGridIdx = gi;
                onBoundary (bpm, (double) gi * g);
            }
            clockPpq += bps;

            const float m = mixS.getNextValue();
            const float og = outS.getNextValue();

            float in[2]  = { data[0][i], nch > 1 ? data[1][i] : data[0][i] };
            float wet[2] = { 0, 0 };

            feedDecimators (in, nch);

            if (cycle.active) renderCycle (cycle, in, wet, nch, true);
            if (tail.active)  renderCycle (tail, in, wet, nch, false);

            if (! cycle.active)
            {
                for (int c = 0; c < nch; ++c) wet[c] += in[c] * fade (liveEnv);
                liveEnv = juce::jmin (1.0f, liveEnv + liveStep);
            }

            for (int c = 0; c < nch; ++c)
            {
                float o = (in[c] * (1.0f - m) + wet[c] * m) * og;
                if (! std::isfinite (o)) o = 0.0f;
                data[c][i] = o;
                peak[c] = juce::jmax (peak[c], std::abs (o));
            }
        }

        if (nch == 1) peak[1] = peak[0];
        uiPeakL.store (peak[0]);
        uiPeakR.store (peak[1]);
        uiChunk.store (cycle.active ? cycle.k : -1);
        uiCycleTime.store ((float) cycle.t);
        uiSlice.store ((float) cycle.slice);
    }

private:
    // ------------------------------------------------------------ types
    struct Slot
    {
        std::vector<float> data[2][numLevels];
        int count[numLevels] {};
    };

    struct Svf
    {
        float ic1 = 0, ic2 = 0;
        void reset() { ic1 = ic2 = 0; }
    };

    struct Cycle
    {
        bool active = false;
        Plan plan;
        int slot = 0;
        double slice = 0;        // samples
        double t = 0;            // samples since cycle start
        int k = 0;
        int recordPos = 0;
        float entry = 1.0f;      // crossfade-in gain when started from a non-live state
        float tailGain = 1.0f;   // only used for the tail copy
        double fadeOutSamples = 1;
        int mode = 0;
        // per-chunk filter
        float lpG = 0, lpK = 0, hpG = 0, hpK = 0;
        bool lpOn = false, hpOn = false;
        Svf lp[2], hp[2];
        int filterChunk = -1;
    };

    struct Decimator
    {
        float hist[firTaps * 2] {};
        int pos = 0;
        int phase = 0;
    };

    // ------------------------------------------------------------ helpers
    static float fade (float x) { x = juce::jlimit (0.0f, 1.0f, x); return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * x); }

    void designFir()
    {
        double sum = 0;
        const double fc = 0.23;
        for (int i = 0; i < firTaps; ++i)
        {
            const double m = i - firDelay;
            const double sinc = m == 0 ? 2.0 * fc : std::sin (2.0 * juce::MathConstants<double>::pi * fc * m) / (juce::MathConstants<double>::pi * m);
            const double w = 0.42 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (firTaps - 1))
                                  + 0.08 * std::cos (4.0 * juce::MathConstants<double>::pi * i / (firTaps - 1));
            fir[i] = (float) (sinc * w);
            sum += fir[i];
        }
        for (auto& f : fir) f = (float) (f / sum);
    }

    void jumpTo (double ppq, double bps)
    {
        if (cycle.active) abortCycle();
        clockPpq = ppq;
        const double g = clockBeats();
        lastGridIdx = (juce::int64) std::floor ((ppq + 1.0e-7) / g);
        const double into = ppq - (double) lastGridIdx * g;
        if (into < bps * 2.0) --lastGridIdx;   // we are on a boundary: let it fire
        clockGrid = clockKey();
        resync = true;                         // first cascade after a jump starts on a beat
    }

    void abortCycle()
    {
        tail = cycle;
        tail.tailGain = 1.0f;
        cycle.active = false;
        liveEnv = 0.0f;
        liveStep = (float) (1.0 / abortSamples);
    }

    // Roll mode ticks on the "From" note value, everything else on the grid
    double clockBeats() const { return settings.mode == 3 ? rollFromBeats (settings.rollFrom) : gridBeats (settings.grid); }
    int clockKey() const      { return settings.mode == 3 ? 100 + settings.rollFrom : settings.grid; }

    bool atRollPosition (double beat) const
    {
        const double rollBeats = rollLenBeats (settings.rollLen);
        if (settings.loopBars > 0)
        {
            const double loopBeats = 4.0 * settings.loopBars;
            const double target = loopBeats - juce::jmin (rollBeats, loopBeats);   // roll ends exactly on the loop end
            double pos = std::fmod (beat, loopBeats); if (pos < 0) pos += loopBeats;
            return std::abs (pos - target) < 1.0e-4 || std::abs (pos - target - loopBeats) < 1.0e-4;
        }
        double pos = std::fmod (beat, rollBeats); if (pos < 0) pos += rollBeats;
        return pos < 1.0e-4 || rollBeats - pos < 1.0e-4;
    }

    bool shouldStart (double beat)
    {
        if (settings.mode == 3)
        {
            switch (triggerMode)
            {
                case 1:  return holdActive();
                case 2:  return atRollPosition (beat) && rng.nextFloat() < chance;
                default: return atRollPosition (beat);
            }
        }
        switch (triggerMode)
        {
            case 1:  return holdActive();
            case 2:  return rng.nextFloat() < chance;
            default: return true;
        }
    }

    void onBoundary (double bpm, double beat)
    {
        if (cycle.active)
        {
            const double remaining = cycle.plan.total - cycle.t;
            const bool stop = triggerMode == 1 && ! holdActive();
            if (! restartPending && ! stop && remaining > 0.010 * sampleRate)
                return;                       // long cascade keeps running across boundaries
            if (remaining <= 1.0)
            {
                // the cascade ends right here and its last chunk has already faded out:
                // the live input comes back with the short 0.5 ms fade instead of the
                // 2 ms abort crossfade, so the next hit (e.g. the drop kick after a roll)
                // keeps its attack
                cycle.active = false;
                liveEnv = 0.0f;
                liveStep = (float) (1.0 / fadeInSamples);
            }
            else
                abortCycle();
        }
        if (restartPending) { restartPending = false; resync = true; }
        // After a preset/setting change or a transport jump the next cascade waits for a
        // beat (or a whole grid if the grid is longer than a beat). Otherwise a short
        // cascade can lock onto the quiet tail between two hits and swallow the hits.
        if (resync)
        {
            if (settings.mode != 3 && ! onBeatGrid (beat)) return;
            resync = false;
        }
        if (shouldStart (beat)) startCycle (bpm);
    }

    bool onBeatGrid (double beat) const
    {
        const double align = juce::jmax (1.0, clockBeats());
        double pos = std::fmod (beat, align); if (pos < 0) pos += align;
        return pos < 1.0e-4 || align - pos < 1.0e-4;
    }

    void startCycle (double bpm)
    {
        // kept fractional so long cascades do not drift against the host grid
        const double beatSamples = 60.0 / bpm * sampleRate;
        Plan& p = scratchPlan;
        double slice;
        if (settings.mode == 3)
        {
            computeRollPlan (settings, beatSamples, sampleRate, p);
            slice = juce::jlimit (16.0, (double) maxSlice, p.count > 0 ? p.c[0].length : 16.0);
        }
        else
        {
            slice = juce::jlimit (16.0, (double) maxSlice, gridBeats (settings.grid) * beatSamples);
            computePlan (settings, slice, 16.0 * beatSamples /* 4 bars */, sampleRate, p);
        }
        if (p.count < 2) return;   // one chunk = plain pass-through, nothing to do

        const float entry = liveEnv;   // linear ramp position, gain = fade(entry)
        const int newSlot = 1 - lastSlot;
        lastSlot = newSlot;

        cycle.active = true;
        cycle.plan = p;
        cycle.slot = newSlot;
        cycle.slice = slice;
        cycle.t = 0;
        cycle.k = 0;
        cycle.recordPos = 0;
        cycle.entry = entry;
        cycle.mode = settings.mode;
        cycle.fadeOutSamples = juce::jmax (1.0, settings.fadeOutMs * 0.001 * sampleRate);
        cycle.filterChunk = -1;
        for (int l = 0; l < numLevels; ++l) slots[(size_t) newSlot].count[l] = 0;
        for (auto& ch : dec) for (auto& lv : ch) lv.phase = 0;
        uiCycleCount.fetch_add (1);
    }

    // Half-band decimation chain, fed continuously so its history is the real past signal.
    void feedDecimators (const float* in, int nch)
    {
        const bool rec = cycle.active && cycle.k == 0 && cycle.recordPos < (int) cycle.slice;
        auto& slot = slots[(size_t) cycle.slot];

        for (int c = 0; c < nch; ++c)
        {
            if (rec) slot.data[c][0][(size_t) cycle.recordPos] = in[c];

            float x = in[c];
            for (int l = 1; l < numLevels; ++l)
            {
                auto& d = dec[c][l];
                d.hist[d.pos] = x;
                d.hist[d.pos + firTaps] = x;
                d.pos = (d.pos + 1) % firTaps;
                const bool out = d.phase == 0;
                d.phase ^= 1;
                if (! out) break;   // deeper levels only advance when this one outputs

                const float* h = d.hist + d.pos;   // oldest .. newest
                float y = 0;
                for (int t = 0; t < firTaps; ++t) y += h[t] * fir[firTaps - 1 - t];
                if (rec && slot.count[l] < (int) slot.data[c][l].size())
                    slot.data[c][l][(size_t) slot.count[l]] = y;
                if (rec && c == nch - 1) ++slot.count[l];
                x = y;
            }
        }
        if (rec)
        {
            ++cycle.recordPos;
            slot.count[0] = cycle.recordPos;
        }
    }

    float readLevel (const Slot& s, int c, int level, double t0) const
    {
        double idx = t0;
        for (int l = 0; l < level; ++l) idx = (idx + firDelay) * 0.5;
        const int cnt = s.count[level];
        if (cnt <= 0) return 0.0f;
        const auto& d = s.data[c][level];
        const int i = (int) std::floor (idx);
        const float f = (float) (idx - i);
        auto at = [&] (int j) { return d[(size_t) juce::jlimit (0, cnt - 1, j)]; };
        const float pm = at (i - 1), p0 = at (i), p1 = at (i + 1), p2 = at (i + 2);
        const float c1 = p1 - pm * (1.0f / 3.0f) - p0 * 0.5f - p2 * (1.0f / 6.0f);
        const float c2 = 0.5f * (pm + p1) - p0;
        const float c3 = (p2 - pm) * (1.0f / 6.0f) + 0.5f * (p0 - p1);
        return ((c3 * f + c2) * f + c1) * f + p0;
    }

    static int levelForRate (double r)
    {
        if (r <= 1.0) return 0;
        return juce::jlimit (0, numLevels - 1, (int) std::ceil (std::log2 (r) - 1.0e-9));
    }

    void setupFilter (Cycle& cy, const Chunk& ch)
    {
        auto coeffs = [this] (float hz, float& gg, float& kk)
        {
            hz = juce::jlimit (20.0f, (float) (sampleRate * 0.45), hz);
            gg = (float) std::tan (juce::MathConstants<double>::pi * hz / sampleRate);
            kk = 1.2f;   // gentle resonance (Q ~ 0.83)
        };
        cy.lpOn = ch.lpHz > 0; cy.hpOn = ch.hpHz > 0;
        if (cy.lpOn) coeffs (ch.lpHz, cy.lpG, cy.lpK);
        if (cy.hpOn) coeffs (ch.hpHz, cy.hpG, cy.hpK);
        for (int c = 0; c < 2; ++c) { cy.lp[c].reset(); cy.hp[c].reset(); }
    }

    static float svf (Svf& s, float x, float g, float k, bool high)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1, a3 = g * a2;
        const float v3 = x - s.ic2;
        const float v1 = a1 * s.ic1 + a2 * v3;
        const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
        s.ic1 = 2.0f * v1 - s.ic1;
        s.ic2 = 2.0f * v2 - s.ic2;
        return high ? x - k * v1 - v2 : v2;
    }

    void renderCycle (Cycle& cy, const float* in, float* wet, int nch, bool isMain)
    {
        const auto& p = cy.plan;
        while (cy.k < p.count && cy.t >= p.c[(size_t) cy.k].start + p.c[(size_t) cy.k].length)
            ++cy.k;

        if (cy.k >= p.count)
        {
            cy.active = false;
            if (isMain) { liveEnv = 0.0f; liveStep = (float) (1.0 / fadeInSamples); }
            return;
        }

        const auto& ch = p.c[(size_t) cy.k];
        const double tIn = cy.t - ch.start;
        // tape chunks end where the source slice ends (rolls can be longer than the slice)
        const double eLen = (cy.k > 0 && cy.mode != 1) ? juce::jmin (ch.length, cy.slice / ch.rate) : ch.length;
        const double fo = juce::jmin (cy.fadeOutSamples, eLen * 0.5);
        const double fi = juce::jmin (fadeInSamples, eLen * 0.5);
        float env = fade ((float) ((eLen - tIn) / fo));
        float gainAll = 1.0f;

        if (isMain) { gainAll = fade (cy.entry); cy.entry = juce::jmin (1.0f, cy.entry + (float) (1.0 / abortSamples)); }
        else
        {
            gainAll = fade (cy.tailGain);
            cy.tailGain -= (float) (1.0 / abortSamples);
            if (cy.tailGain <= 0.0f) { cy.active = false; return; }
        }

        if (cy.k == 0)
        {
            // live pass (recording happens in feedDecimators)
            for (int c = 0; c < nch; ++c) wet[c] += in[c] * env * gainAll;
        }
        else
        {
            if (cy.filterChunk != cy.k) { setupFilter (cy, ch); cy.filterChunk = cy.k; }
            env *= fade ((float) (tIn / fi));
            const auto& s = slots[(size_t) cy.slot];
            const double S = cy.slice;
            const float pl = ch.pan > 0 ? 1.0f - ch.pan : 1.0f;
            const float pr = ch.pan < 0 ? 1.0f + ch.pan : 1.0f;

            for (int c = 0; c < nch; ++c)
            {
                const int src = c;
                float x;
                if (cy.mode != 1)   // Tape and Roll
                {
                    const double t0 = tIn * ch.rate;
                    x = readLevel (s, src, levelForRate (ch.rate), t0);
                }
                else
                {
                    // grain size shrinks for high transpositions so one grain never
                    // needs more source than the slice holds (no wrap inside a grain)
                    const double W = juce::jmax (32.0, juce::jmin (0.05 * sampleRate, 0.5 * S, 0.9 * S / juce::jmax (1.0, ch.rate)));
                    const double span = W * ch.rate;
                    const int lvl = levelForRate (ch.rate);
                    x = 0;
                    for (int gIdx = 0; gIdx < 2; ++gIdx)
                    {
                        double ph = tIn / W + 0.5 * gIdx;
                        const double grainStart = tIn - (ph - std::floor (ph)) * W;
                        ph -= std::floor (ph);
                        const double src0 = juce::jlimit (0.0, juce::jmax (0.0, S - span), grainStart);
                        const double tau = src0 + ph * span;
                        const float w = std::sin (juce::MathConstants<float>::pi * (float) ph);
                        x += readLevel (s, src, lvl, tau) * w * w;
                    }
                }
                if (cy.lpOn) x = svf (cy.lp[c], x, cy.lpG, cy.lpK, false);
                if (cy.hpOn) x = svf (cy.hp[c], x, cy.hpG, cy.hpK, true);
                const float pan = nch > 1 ? (c == 0 ? pl : pr) : 1.0f;
                wet[c] += x * env * ch.gain * pan * gainAll;
            }
        }
        cy.t += 1.0;
    }

    // ------------------------------------------------------------ state
    double sampleRate = 44100.0;
    int channels = 2;
    int maxSlice = 1;
    Slot slots[2];
    int lastSlot = 0;
    Decimator dec[2][numLevels];
    float fir[firTaps] {};

    Settings settings;
    float mix = 1.0f, outGain = 1.0f, chance = 0.5f;
    int triggerMode = 0;
    std::atomic<bool> holdParam { false };
    std::atomic<int> notesHeld { 0 };
    juce::Random rng;
    juce::SmoothedValue<float> mixS, outS;

    Cycle cycle, tail;
    Plan scratchPlan;
    float liveEnv = 1.0f, liveStep = 1.0f;
    double fadeInSamples = 22, abortSamples = 88;

    double clockPpq = 0.0;
    juce::int64 lastGridIdx = 0;
    int clockGrid = -1;
    bool wasPlaying = false;
    bool restartPending = false;
    bool resync = false;
};
} // namespace fs
