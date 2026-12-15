// Offline tests for FractalShift. Build with -DFS_BUILD_TESTS=ON and run FractalShiftTests.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) std::printf ("  ok    %s\n", msg); else { std::printf ("  FAIL  %s\n", msg); ++failures; } } while (0)

struct FakePlayHead : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
        return p;
    }
};

struct Rig
{
    FractalShiftProcessor proc;
    FakePlayHead ph;
    double sr = 48000; int block = 512;

    explicit Rig (int channels = 2)
    {
        proc.setPlayConfigDetails (channels, channels, sr, block);
        proc.setPlayHead (&ph);
        proc.prepareToPlay (sr, block);
    }
    void set (const char* id, float real)
    {
        auto* p = proc.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (real));
    }
    // renders `in` (mono source copied to all channels) and returns channel 0 (and 1)
    std::vector<float> run (const std::vector<float>& in, std::vector<float>* right = nullptr, std::function<void(int)> perBlock = {})
    {
        std::vector<float> out (in.size());
        if (right) right->assign (in.size(), 0.0f);
        const int nch = proc.getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf (nch, block);
        juce::MidiBuffer midi;
        for (size_t pos = 0; pos < in.size(); pos += (size_t) block)
        {
            const int n = (int) juce::jmin ((size_t) block, in.size() - pos);
            buf.setSize (nch, n, false, false, true);
            for (int c = 0; c < nch; ++c)
                for (int i = 0; i < n; ++i) buf.setSample (c, i, in[pos + (size_t) i]);
            if (perBlock) perBlock ((int) pos);
            proc.processBlock (buf, midi);
            for (int i = 0; i < n; ++i) out[pos + (size_t) i] = buf.getSample (0, i);
            if (right) for (int i = 0; i < n; ++i) (*right)[pos + (size_t) i] = buf.getSample (nch > 1 ? 1 : 0, i);
            ph.ppq += n * ph.bpm / 60.0 / sr;
        }
        return out;
    }
};

static juce::AudioBuffer<float>& zeroBuf() { static juce::AudioBuffer<float> b (2, 512); b.clear(); return b; }

static std::vector<float> sine (double f, double sr, int n, float a = 0.5f)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = a * (float) std::sin (2.0 * juce::MathConstants<double>::pi * f * i / sr);
    return v;
}

// frequency estimate by rising zero crossings with interpolation
static double freqOf (const std::vector<float>& v, int a, int b, double sr)
{
    double first = -1, last = -1; int count = 0;
    for (int i = a + 1; i < b; ++i)
        if (v[(size_t) i - 1] < 0 && v[(size_t) i] >= 0)
        {
            const double t = i - 1 + v[(size_t) i - 1] / (v[(size_t) i - 1] - v[(size_t) i]);
            if (first < 0) first = t; last = t; ++count;
        }
    return count > 1 ? (count - 1) * sr / (last - first) : 0.0;
}

static double rms (const std::vector<float>& v, int a, int b)
{
    double s = 0; for (int i = a; i < b; ++i) s += (double) v[(size_t) i] * v[(size_t) i];
    return std::sqrt (s / juce::jmax (1, b - a));
}

static float maxJump (const std::vector<float>& v, int a, int b)
{
    float m = 0; for (int i = juce::jmax (1, a); i < b; ++i) m = juce::jmax (m, std::abs (v[(size_t) i] - v[(size_t) i - 1]));
    return m;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000;

    std::printf ("\n[1] one chunk = transparent\n");
    {
        Rig r; r.set (fs::id::chunks, 1);
        auto in = sine (440, sr, 96000);
        auto out = r.run (in);
        float err = 0; for (size_t i = 0; i < in.size(); ++i) err = juce::jmax (err, std::abs (out[i] - in[i]));
        CHECK (err < 1.0e-6f, "output equals input");
    }

    std::printf ("\n[2] timing: pitch 0, 2 chunks repeats the slice sample-accurately\n");
    {
        Rig r; r.set (fs::id::grid, 10); r.set (fs::id::pitch, 0); r.set (fs::id::chunks, 2); r.set (fs::id::fadeOut, 0.1f);
        const int S = 24000; // 1/4 at 120 bpm
        juce::Random rnd (1);
        std::vector<float> in ((size_t) S * 4, 0.0f);
        for (int i = 0; i < S; ++i) in[(size_t) i] = rnd.nextFloat() - 0.5f;
        auto out = r.run (in);
        float err = 0; for (int i = 200; i < S - 200; ++i) err = juce::jmax (err, std::abs (out[(size_t) (S + i)] - in[(size_t) i]));
        CHECK (err < 1.0e-5f, "chunk 1 = exact copy of chunk 0");
        CHECK (rms (out, 2 * S + 100, 3 * S) < 1.0e-6, "then back to live input (silence)");
    }

    std::printf ("\n[3] Tape pitch: +12 doubles, -12 halves, length follows\n");
    {
        Rig r; r.set (fs::id::grid, 10); r.set (fs::id::pitch, 12); r.set (fs::id::chunks, 2);
        const int S = 24000;
        auto out = r.run (sine (440, sr, S * 4));
        const double f = freqOf (out, S + 500, S + S / 2 - 500, sr);
        std::printf ("        chunk1 %.2f Hz\n", f);
        CHECK (std::abs (f - 880) < 1.0, "+12 -> 880 Hz");
        const double f2 = freqOf (out, S + S / 2 + 300, 2 * S - 300, sr);
        CHECK (std::abs (f2 - 440) < 1.0, "after the half-length chunk: live again until next grid");

        Rig d; d.set (fs::id::grid, 10); d.set (fs::id::pitch, -12); d.set (fs::id::chunks, 2);
        auto o2 = d.run (sine (440, sr, S * 4));
        const double f3 = freqOf (o2, S + 500, 3 * S - 500, sr);
        std::printf ("        chunk1 %.2f Hz\n", f3);
        CHECK (std::abs (f3 - 220) < 1.0, "-12 -> 220 Hz over two grids");
    }

    std::printf ("\n[4] anti-aliasing: 15 kHz pitched +12 must not fold back\n");
    {
        Rig r; r.set (fs::id::grid, 10); r.set (fs::id::pitch, 12); r.set (fs::id::chunks, 2);
        const int S = 24000;
        auto out = r.run (sine (15000, sr, S * 3));
        const double lvl = rms (out, S + 600, S + S / 2 - 600) / rms (out, 200, S - 200);
        std::printf ("        residual %.1f dB\n", juce::Decibels::gainToDecibels (lvl));
        CHECK (lvl < 0.03, "aliased level below -30 dB");
    }

    std::printf ("\n[5] Clean mode keeps the grid length\n");
    {
        Rig r; r.set (fs::id::grid, 10); r.set (fs::id::pitch, 12); r.set (fs::id::chunks, 3); r.set (fs::id::mode, 1);
        const int S = 24000;
        auto out = r.run (sine (440, sr, S * 4));
        const double f1 = freqOf (out, S + 2000, 2 * S - 2000, sr);
        const double f2 = freqOf (out, 2 * S + 2000, 3 * S - 2000, sr);
        std::printf ("        chunk1 %.1f Hz  chunk2 %.1f Hz\n", f1, f2);
        CHECK (std::abs (f1 - 880) < 15, "chunk 1 ~880 Hz for a full grid");
        CHECK (std::abs (f2 - 1760) < 30, "chunk 2 ~1760 Hz for a full grid");
    }

    std::printf ("\n[6] scale lock: Phrygian Dom. degrees\n");
    {
        fs::Settings s; s.pitch = 1; s.scale = 5; s.chunks = 8;
        juce::String seq; for (int k = 0; k < 8; ++k) seq << fs::semisForChunk (s, k) << " ";
        std::printf ("        %s\n", seq.toRawUTF8());
        CHECK (seq.trim() == "0 1 4 5 7 8 10 12", "0 1 4 5 7 8 10 12");
        s.pitch = -1; seq.clear(); for (int k = 0; k < 4; ++k) seq << fs::semisForChunk (s, k) << " ";
        CHECK (seq.trim() == "0 -2 -4 -5", "downwards -2 -4 -5");
        s = {}; s.pitch = 7; s.range = 1; s.rangeMode = 0; seq.clear();
        for (int k = 0; k < 5; ++k) seq << fs::semisForChunk (s, k) << " ";
        std::printf ("        bounce +-12: %s\n", seq.toRawUTF8());
        CHECK (seq.trim() == "0 7 10 3 4", "bounce stays within 0..12");
    }

    std::printf ("\n[7] all factory presets: no clicks, no NaN, sensible level\n");
    {
        const auto& f = fs::factoryPresets();
        for (int i = 0; i < (int) f.size(); ++i)
        {
            Rig r; r.proc.loadFactory (i);
            if (f[(size_t) i].trigger == 1) r.set (fs::id::hold, 1);
            if (f[(size_t) i].trigger == 2) r.set (fs::id::chance, 1);
            const bool stepPreset = f[(size_t) i].mode == 2;
            std::vector<float> right;
            auto in = sine (55, sr, (int) sr * 6, 0.5f);
            if (f[(size_t) i].mode == 3 && f[(size_t) i].trigger == 0) in = sine (55, sr, (int) sr * 34, 0.5f);   // rolls come at the end of 8/16-bar loops
            if (stepPreset)   // snippets: 0.3 s tone, 0.2 s pause
                for (size_t k = 0; k < in.size(); ++k) if ((k % 24000) >= 14400) in[k] = 0.0f;
            auto out = r.run (in, &right);
            bool finite = true; float peak = 0;
            for (size_t k = 0; k < out.size(); ++k) { finite &= std::isfinite (out[k]) && std::isfinite (right[k]); peak = juce::jmax (peak, std::abs (out[k]), std::abs (right[k])); }
            const float j = juce::jmax (maxJump (out, 0, (int) out.size()), maxJump (right, 0, (int) right.size()));
            const int cycles = stepPreset ? r.proc.stepEngine.uiOnsets.load() : r.proc.engine.uiCycleCount.load();
            std::printf ("        %-18s peak %.2f  max step %.3f  cycles %d\n", f[(size_t) i].name, peak, j, cycles);
            CHECK (finite && peak < 1.0f && peak > 0.05f && cycles > 0, f[(size_t) i].name);
            CHECK (j < 0.2f, "  no click (sample jump < 0.2)");
        }
    }

    std::printf ("\n[8] presets really change the parameters, state round trip\n");
    {
        Rig r;
        r.proc.loadFactory (4);  // Tape Drop Roll
        const auto s = r.proc.currentSettings();
        CHECK (s.pitch == -2 && s.chunks == 12 && std::abs (s.drift + 0.3f) < 0.01f, "factory preset applied");
        CHECK (r.proc.getPresetName() == "Tape Drop Roll", "preset name");

        juce::MemoryBlock mb; r.proc.getStateInformation (mb);
        r.proc.initPreset();
        CHECK (r.proc.currentSettings().pitch == 7, "init resets");
        r.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (r.proc.currentSettings().pitch == -2 && r.proc.getPresetName() == "Tape Drop Roll", "state restored");

        CHECK (r.proc.saveUserPreset ("zz test preset"), "user preset saved");
        r.proc.initPreset();
        auto file = FractalShiftProcessor::userPresetFolder().getChildFile ("zz test preset.fspreset");
        CHECK (r.proc.loadUserPreset (file) && r.proc.currentSettings().pitch == -2, "user preset loads");
        file.deleteFile();

        r.proc.switchAB();   // B = copy of A
        r.set (fs::id::pitch, 5);
        r.proc.switchAB();   // back to A
        CHECK (r.proc.currentSettings().pitch == -2, "A/B: A unchanged");
        r.proc.switchAB();
        CHECK (r.proc.currentSettings().pitch == 5, "A/B: B kept its change");
    }

    std::printf ("\n[9] trigger modes\n");
    {
        Rig r; r.set (fs::id::trigger, 1); r.set (fs::id::pitch, 12);
        auto in = sine (440, sr, 96000);
        auto out = r.run (in);
        float err = 0; for (size_t i = 0; i < in.size(); ++i) err = juce::jmax (err, std::abs (out[i] - in[i]));
        CHECK (err < 1.0e-6f && r.proc.engine.uiCycleCount.load() == 0, "Hold mode, nothing held: transparent");
        r.proc.engine.noteOn();
        r.run (in);
        CHECK (r.proc.engine.uiCycleCount.load() > 0, "MIDI note starts cascades");

        Rig c; c.set (fs::id::trigger, 2); c.set (fs::id::chance, 0.0f);
        c.run (in);
        CHECK (c.proc.engine.uiCycleCount.load() == 0, "Chance 0 % never fires");
    }

    std::printf ("\n[10] robustness: silence, transport jumps, tempo change, mono, 44.1k/96k\n");
    {
        Rig r; r.proc.loadFactory (3);
        auto out = r.run (std::vector<float> (48000 * 3, 0.0f));
        CHECK (rms (out, 0, (int) out.size()) == 0.0, "silence in -> silence out");

        Rig j; j.proc.loadFactory (0);
        auto in = sine (55, sr, 48000 * 4);   // low tone: a +60 st chunk is still slow enough to spot real clicks
        auto o = j.run (in, nullptr, [&] (int pos) { if (pos == 512 * 50) j.ph.ppq = 0.3; if (pos == 512 * 200) { j.ph.bpm = 174; } if (pos == 512 * 300) j.ph.playing = false; });
        bool fin = true; for (auto v : o) fin &= std::isfinite (v);
        int at = 0; float mj = 0; for (int i = 1; i < (int) o.size(); ++i) if (std::abs (o[(size_t) i] - o[(size_t) i - 1]) > mj) { mj = std::abs (o[(size_t) i] - o[(size_t) i - 1]); at = i; }
        std::printf ("        max step %.3f at sample %d (block %d)\n", mj, at, at / 512);
        CHECK (fin && mj < 0.2f, "loop jump + tempo change + stop: no click / NaN");

        Rig m (1); m.proc.loadFactory (5);
        auto mo = m.run (sine (220, sr, 48000 * 2));
        CHECK (rms (mo, 0, (int) mo.size()) > 0.05, "mono works");

        for (double rate : { 44100.0, 96000.0 })
        {
            Rig x; x.sr = rate; x.proc.prepareToPlay (rate, 512); x.set (fs::id::grid, 10); x.set (fs::id::pitch, 12); x.set (fs::id::chunks, 2);
            const int S = (int) (rate / 2);
            auto ox = x.run (sine (440, rate, S * 3));
            const double fx = freqOf (ox, S + 500, S + S / 2 - 500, rate);
            CHECK (std::abs (fx - 880) < 1.0, rate < 50000 ? "44.1 kHz pitch correct" : "96 kHz pitch correct");
        }
    }

    std::printf ("\n[12] STEP mode: every snippet one semitone higher\n");
    {
        auto bursts = [&] (int count, double period, double len, double f0)
        {
            std::vector<float> v ((size_t) (period * sr * count + sr), 0.0f);
            for (int b = 0; b < count; ++b)
                for (int i = 0; i < (int) (len * sr); ++i)
                {
                    const float env = juce::jmin (1.0f, i / 48.0f) * juce::jmin (1.0f, ((float) (len * sr) - i) / 480.0f);
                    v[(size_t) (b * period * sr + i)] = 0.5f * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * f0 * i / sr);
                }
            return v;
        };
        Rig r; r.set (fs::id::mode, 2); r.set (fs::id::pitch, 1); r.set (fs::id::loopBars, 0);
        r.proc.processBlock (zeroBuf(), *std::make_unique<juce::MidiBuffer>());
        const int lat = r.proc.stepEngine.getLatency();
        std::printf ("        latency %d samples (%.1f ms)\n", lat, lat * 1000.0 / sr);
        CHECK (lat > 0 && lat < sr * 0.2, "latency reported and below 200 ms");
        auto in = bursts (6, 0.5, 0.3, 440);
        r.ph.ppq = 0;
        auto out = r.run (in);
        bool ok = true;
        for (int b = 0; b < 6; ++b)
        {
            const int a0 = (int) (b * 0.5 * sr) + lat + 3000, a1 = (int) (b * 0.5 * sr) + lat + 12000;
            const double f = freqOf (out, a0, a1, sr), want = 440.0 * std::pow (2.0, b / 12.0);
            std::printf ("        snippet %d: %.1f Hz (want %.1f)\n", b + 1, f, want);
            ok &= std::abs (f - want) < want * 0.004;
        }
        CHECK (ok, "snippet k is k semitones up");
        std::printf ("        onsets %d step %d mode %d\n", r.proc.stepEngine.uiOnsets.load(), r.proc.stepEngine.uiStep.load(), (int) r.proc.isStepMode());
        CHECK (r.proc.stepEngine.uiOnsets.load() == 6, "exactly 6 snippets detected");
        CHECK (maxJump (out, 0, (int) out.size()) < 0.12f, "no clicks at the switches");

        // loop length: 1 bar = 2 s at 120 bpm, 4 snippets per bar -> 0 1 2 3 0 1 2 3
        Rig l; l.set (fs::id::mode, 2); l.set (fs::id::pitch, 1); l.set (fs::id::loopBars, 1);
        auto o2 = l.run (bursts (8, 0.5, 0.3, 440));
        juce::String seq;
        for (int b = 0; b < 8; ++b)
        {
            const double f = freqOf (o2, (int) (b * 0.5 * sr) + lat + 3000, (int) (b * 0.5 * sr) + lat + 12000, sr);
            seq << juce::roundToInt (12.0 * std::log2 (f / 440.0)) << " ";
        }
        std::printf ("        loop 1 bar: %s\n", seq.toRawUTF8());
        CHECK (seq.trim() == "0 1 2 3 0 1 2 3", "loop length restarts the count on every bar");

        Rig c; c.set (fs::id::mode, 2); c.set (fs::id::pitch, 2); c.set (fs::id::loopBars, 0); c.set (fs::id::resetCount, 1);
        auto o3 = c.run (bursts (5, 0.5, 0.3, 440));
        seq.clear();
        for (int b = 0; b < 5; ++b)
        {
            const double f = freqOf (o3, (int) (b * 0.5 * sr) + lat + 3000, (int) (b * 0.5 * sr) + lat + 12000, sr);
            seq << juce::roundToInt (12.0 * std::log2 (f / 440.0)) << " ";
        }
        std::printf ("        reset after 2, +2 st: %s\n", seq.toRawUTF8());
        CHECK (seq.trim() == "0 2 0 2 0", "reset after N snippets");

        // realistic: 8 kicks (pitch sweep, long decay) over a constant pad at -14 dB
        for (float sensV : { 0.3f, 0.6f, 0.9f })
        {
            Rig k; k.set (fs::id::mode, 2); k.set (fs::id::sens, sensV);
            std::vector<float> v ((size_t) (sr * 4.5), 0.0f);
            for (size_t i = 0; i < v.size(); ++i) v[i] = 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 180.0 * i / sr);
            for (int h = 0; h < 8; ++h)
            {
                double ph = 0;
                for (int i = 0; i < (int) (0.45 * sr); ++i)
                {
                    const double tt = i / sr, f = 45.0 + 200.0 * std::exp (-tt * 40.0);
                    ph += 2.0 * juce::MathConstants<double>::pi * f / sr;
                    v[(size_t) (h * 0.5 * sr + i)] += 0.7f * (float) (std::sin (ph) * std::exp (-tt * 7.0));
                }
            }
            k.run (v);
            const int on = k.proc.stepEngine.uiOnsets.load();
            std::printf ("        kicks over pad, sensitivity %.0f %%: %d of 8 detected\n", sensV * 100, on);
            if (sensV >= 0.6f) CHECK (on == 8, "kick detection exact");
        }

        Rig d; d.set (fs::id::mode, 2); d.set (fs::id::mix, 0.0f);
        d.proc.processBlock (zeroBuf(), *std::make_unique<juce::MidiBuffer>());
        auto src = sine (300, sr, 48000);
        auto o4 = d.run (src);
        float err = 0;
        for (int i = lat + 512 + 1000; i < 47000; ++i) err = juce::jmax (err, std::abs (o4[(size_t) i] - src[(size_t) (i - lat)]));
        CHECK (err < 1.0e-5f, "Mix 0 = dry, exactly latency-aligned");
    }

    std::printf ("\n[13] ROLL mode: kick roll at the end of the loop\n");
    {
        fs::Settings st; st.mode = 3; st.rollLen = 1; st.rollFrom = 0; st.rollTo = 2; st.rollShape = 0;
        fs::Plan pl; fs::computeRollPlan (st, 24000.0, sr, pl);
        juce::String hits; for (int k = 0; k < pl.count; ++k) hits << pl.c[(size_t) k].start / 24000.0 << " ";
        std::printf ("        steps hits (beats): %s\n", hits.toRawUTF8());
        CHECK (hits.trim() == "0 1 2 2.5 3 3.25 3.5 3.625 3.75 3.875", "classic 1/4 > 1/8 > 1/16 > 1/32");
        CHECK (std::abs (pl.total - 4 * 24000.0) < 1, "roll lasts exactly one bar");
        st.rollShape = 1; fs::computeRollPlan (st, 24000.0, sr, pl);
        bool mono = true; for (int k = 2; k < pl.count; ++k) mono &= pl.c[(size_t) k].length <= pl.c[(size_t) k - 1].length + 1;
        CHECK (mono && pl.count > 10, "smooth roll keeps accelerating");

        // kick every beat, roll every 2 bars, 1 bar long -> bar 2 is the roll
        Rig r; r.set (fs::id::mode, 3); r.set (fs::id::loopBars, 2); r.set (fs::id::rollPitch, 12.0f); r.set (fs::id::rollBuild, 0.0f);
        std::vector<float> v ((size_t) (sr * 4 * 2 + 4800), 0.0f);
        for (int beat = 0; beat < 16; ++beat)
        {
            double ph = 0;
            for (int i = 0; i < 20000; ++i)
            {
                const double tt = i / sr, f = 50.0 + 150.0 * std::exp (-tt * 30.0);
                ph += 2.0 * juce::MathConstants<double>::pi * f / sr;
                v[(size_t) (beat * 24000 + i)] = 0.7f * (float) (std::sin (ph) * std::exp (-tt * 6.0));
            }
        }
        int maxChunk = -1;
        auto out = r.run (v, nullptr, [&] (int) { maxChunk = juce::jmax (maxChunk, r.proc.engine.uiChunk.load()); });
        const int rolls = r.proc.engine.uiCycleCount.load();
        std::printf ("        rolls started: %d\n", rolls);
        CHECK (rolls == 2, "one roll per 2-bar loop (bar 2 and bar 4)");
        float err = 0; for (int i = 0; i < 4 * 24000; ++i) err = juce::jmax (err, std::abs (out[(size_t) i] - v[(size_t) i]));
        CHECK (err < 1.0e-6f, "bar 1 untouched");
        std::printf ("        last hit reached: %d of 10\n", maxChunk + 1);
        CHECK (maxChunk >= 8, "the roll plays through to the 1/32 hits");
        CHECK (maxJump (out, 0, (int) out.size()) < 0.2f, "no clicks");
    }

    // ------------------------------------------------------------------ v0.3 fixes
    const double beat = sr / 2.0;   // 120 bpm
    auto kickLoop = [&] (int beats)
    {
        std::vector<float> v ((size_t) (beats * beat), 0.0f);
        for (int b = 0; b < beats; ++b)
        {
            double ph = 0;
            for (int i = 0; i < (int) (0.4 * sr); ++i)
            {
                const double tt = i / sr, f = 50.0 + 100.0 * std::exp (-tt * 30.0);
                ph += 2.0 * juce::MathConstants<double>::pi * f / sr;
                v[(size_t) (b * beat + i)] = 0.8f * (float) (std::sin (ph) * std::exp (-tt * 12.0));
            }
        }
        return v;
    };

    std::printf ("\n[14] preset change while playing: the cascade stays on the beat\n");
    {
        Rig r;
        r.proc.loadFactory (13);                                   // Bounce Machine
        auto pre = kickLoop (8);
        pre.resize ((size_t) (7.3 * beat));
        r.ph.ppq = 0; r.run (pre);                                 // ends between two beats
        int stutter = -1;
        for (int i = 0; i < (int) fs::factoryPresets().size(); ++i)
            if (juce::String (fs::factoryPresets()[(size_t) i].name) == "Hitech Stutter") stutter = i;
        r.proc.loadFactory (stutter);
        // continue the same kick pattern from where the song is now
        auto in = kickLoop (16);
        const int offset = (int) (pre.size() % (size_t) beat);
        std::vector<float> cont (in.size() - (size_t) beat);
        for (size_t i = 0; i < cont.size(); ++i) cont[i] = in[i + (size_t) offset];
        auto out = r.run (cont);
        // every kick attack (first 50 ms after each beat) must come through
        double worst = 1.0e9;
        for (int b = 2; b < 14; ++b)
        {
            const int a = (int) (b * beat) - offset;
            if (a < 0) continue;
            worst = juce::jmin (worst, rms (out, a, a + 2400) / rms (cont, a, a + 2400));
        }
        std::printf ("        weakest kick after the change: %.2f x input\n", worst);
        CHECK (worst > 0.7, "Hitech Stutter after a preset change still plays every kick");
    }

    std::printf ("\n[15] ROLL presets: a roll in the last bar of every 4 bars\n");
    {
        Rig r;
        r.proc.loadFactory (36);                                   // Kick Roll Classic
        CHECK (juce::String (fs::factoryPresets()[36].name) == "Kick Roll Classic", "preset index");
        auto in = kickLoop (32);
        auto out = r.run (in);
        juce::String bars;
        for (int b = 0; b < 8; ++b)
        {
            double d = 0, e = 0;
            for (int i = (int) (b * 4 * beat); i < (int) ((b + 1) * 4 * beat); ++i) { d += std::pow (out[(size_t) i] - in[(size_t) i], 2.0); e += in[(size_t) i] * in[(size_t) i]; }
            bars << (std::sqrt (d / e) > 0.1 ? "R" : ".");
        }
        std::printf ("        bars 1-8: %s\n", bars.toRawUTF8());
        CHECK (bars == "...R...R", "roll in bar 4 and bar 8, other bars untouched");
    }

    std::printf ("\n[16] STEP detection: new notes without a level drop, no false snippets\n");
    {
        auto runStep = [&] (const std::vector<float>& in, int detect, float sensV, juce::String* seq = nullptr)
        {
            Rig k; k.set (fs::id::mode, 2); k.set (fs::id::pitch, 1); k.set (fs::id::loopBars, 0);
            k.set (fs::id::sens, sensV); k.set (fs::id::stepDetect, (float) detect);
            auto out = k.run (in);
            if (seq != nullptr)
            {
                const int lat = k.proc.stepEngine.getLatency();
                for (int b = 0; b < 4; ++b)
                {
                    const int a0 = (int) (b * 2 * beat) + lat + 6000;
                    const double f = freqOf (out, a0, a0 + 24000, sr), f0 = freqOf (in, a0 - lat, a0 - lat + 24000, sr);
                    *seq << juce::roundToInt (12.0 * std::log2 (f / f0)) << " ";
                }
            }
            return k.proc.stepEngine.uiOnsets.load();
        };
        // one held note per half bar (2 s / 2), changes without any gap
        const int notes[] = { 0, 3, 7, 5, 10, 8, 2, 12 };
        std::vector<float> legato ((size_t) (8 * beat * 2), 0.0f);
        double ph = 0;
        for (size_t i = 0; i < legato.size(); ++i)
        {
            const int n = notes[(i / (size_t) (2 * beat)) % 8];
            ph += 2.0 * juce::MathConstants<double>::pi * 220.0 * std::pow (2.0, n / 12.0) / sr;
            legato[i] = 0.3f * (float) std::sin (ph);
        }
        const int on = runStep (legato, 0, 0.6f);
        std::printf ("        legato note changes (Auto): %d of 8\n", on);
        CHECK (on == 8, "every new note is a new snippet");

        std::vector<float> vib ((size_t) (8 * beat), 0.0f), noise (vib.size());
        juce::Random rnd (3);
        ph = 0;
        for (size_t i = 0; i < vib.size(); ++i)
        {
            ph += 2.0 * juce::MathConstants<double>::pi * 220.0 * std::pow (2.0, 0.5 / 12.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.0 * i / sr)) / sr;
            vib[i] = 0.25f * (float) (2.0 * (ph / (2.0 * juce::MathConstants<double>::pi) - std::floor (ph / (2.0 * juce::MathConstants<double>::pi))) - 1.0);
            noise[i] = 0.1f * (rnd.nextFloat() * 2.0f - 1.0f);
        }
        const int ov = runStep (vib, 0, 0.6f), on2 = runStep (noise, 0, 0.6f);
        std::printf ("        steady saw with vibrato: %d, steady noise: %d snippet(s)\n", ov, on2);
        CHECK (ov == 1 && on2 == 1, "a steady sound stays one snippet");

        juce::String seq;
        const int fixedOn = runStep (legato, 2, 0.6f, &seq);   // Every 1/2 = one snippet per 2 beats
        std::printf ("        Every 1/2: %d snippets, steps %s\n", fixedOn, seq.toRawUTF8());
        CHECK (fixedOn == 8 && seq.trim() == "0 1 2 3", "fixed grid: one snippet per half bar, locked to the song");
    }

    std::printf ("\n[11] UI snapshot\n");
    {
        Rig r; r.proc.loadFactory (8);
        r.run (sine (220, sr, 48000));
        std::unique_ptr<juce::AudioProcessorEditor> ed (r.proc.createEditor());
        ed->setSize (FractalShiftEditor::baseW, FractalShiftEditor::baseH);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File outFile (juce::File::getCurrentWorkingDirectory().getChildFile ("shots/ui.png"));
        outFile.getParentDirectory().createDirectory();
        outFile.deleteFile();
        juce::FileOutputStream os (outFile);
        juce::PNGImageFormat().writeImageToStream (img, os);
        CHECK (img.isValid(), "editor renders");
        ed->setSize (FractalShiftEditor::baseW * 3 / 4, FractalShiftEditor::baseH * 3 / 4);
        auto small = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        ed->setSize (FractalShiftEditor::baseW, FractalShiftEditor::baseH);
        auto byName = [] (const char* n) { for (int i = 0; i < (int) fs::factoryPresets().size(); ++i) if (juce::String (fs::factoryPresets()[(size_t) i].name) == n) return i; return 0; };
        r.proc.loadFactory (byName ("Step Every Bar"));
        r.run (sine (220, sr, 4800));
        std::unique_ptr<juce::AudioProcessorEditor> ed2 (r.proc.createEditor());   // constructor syncs the mode layout
        auto stepImg = ed2->createComponentSnapshot (ed2->getLocalBounds(), true, 1.0f);
        juce::File f3 (juce::File::getCurrentWorkingDirectory().getChildFile ("shots/ui_step.png")); f3.deleteFile();
        juce::FileOutputStream os3 (f3); juce::PNGImageFormat().writeImageToStream (stepImg, os3);
        r.proc.loadFactory (byName ("Kick Roll Hold"));
        std::unique_ptr<juce::AudioProcessorEditor> ed3 (r.proc.createEditor());
        auto rollImg = ed3->createComponentSnapshot (ed3->getLocalBounds(), true, 1.0f);
        juce::File f4 (juce::File::getCurrentWorkingDirectory().getChildFile ("shots/ui_roll.png")); f4.deleteFile();
        juce::FileOutputStream os4 (f4); juce::PNGImageFormat().writeImageToStream (rollImg, os4);
        juce::File f2 (juce::File::getCurrentWorkingDirectory().getChildFile ("shots/ui_small.png")); f2.deleteFile();
        juce::FileOutputStream os2 (f2); juce::PNGImageFormat().writeImageToStream (small, os2);
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures);
    return failures == 0 ? 0 : 1;
}
