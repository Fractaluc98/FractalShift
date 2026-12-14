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
            std::vector<float> right;
            auto in = sine (55, sr, (int) sr * 6, 0.5f);
            auto out = r.run (in, &right);
            bool finite = true; float peak = 0;
            for (size_t k = 0; k < out.size(); ++k) { finite &= std::isfinite (out[k]) && std::isfinite (right[k]); peak = juce::jmax (peak, std::abs (out[k]), std::abs (right[k])); }
            const float j = juce::jmax (maxJump (out, 0, (int) out.size()), maxJump (right, 0, (int) right.size()));
            const int cycles = r.proc.engine.uiCycleCount.load();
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
        juce::File f2 (juce::File::getCurrentWorkingDirectory().getChildFile ("shots/ui_small.png")); f2.deleteFile();
        juce::FileOutputStream os2 (f2); juce::PNGImageFormat().writeImageToStream (small, os2);
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures);
    return failures == 0 ? 0 : 1;
}
