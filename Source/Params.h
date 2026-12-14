#pragma once
// FractalShift - parameter definitions and the cascade "plan".
// The plan is a pure function of the settings, so the audio engine and the
// display compute exactly the same staircase.

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <cmath>

namespace fs
{
// ---------------------------------------------------------------- IDs
// IDs are part of the saved state: never rename or remove, only append.
namespace id
{
    static constexpr const char* grid      = "grid";
    static constexpr const char* pitch     = "pitch";
    static constexpr const char* fine      = "fine";
    static constexpr const char* chunks    = "chunks";
    static constexpr const char* fadeOut   = "fadeOut";
    static constexpr const char* mode      = "mode";
    static constexpr const char* scale     = "scale";
    static constexpr const char* range     = "range";
    static constexpr const char* rangeMode = "rangeMode";
    static constexpr const char* decay     = "decay";
    static constexpr const char* drift     = "drift";
    static constexpr const char* spread    = "spread";
    static constexpr const char* trigger   = "trigger";
    static constexpr const char* chance    = "chance";
    static constexpr const char* hold      = "hold";
    static constexpr const char* mix       = "mix";
    static constexpr const char* output    = "output";
}

// ---------------------------------------------------------------- grid
inline const juce::StringArray& gridNames()
{
    static const juce::StringArray n { "1/32T", "1/32", "1/32D", "1/16T", "1/16", "1/16D",
                                       "1/8T",  "1/8",  "1/8D",  "1/4T",  "1/4",  "1/4D",
                                       "1/2T",  "1/2",  "1/2D",  "1/1T",  "1/1",  "1/1D" };
    return n;
}

inline double gridBeats (int index) // in quarter notes
{
    static const double base[] = { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0 };
    static const double mul[]  = { 2.0 / 3.0, 1.0, 1.5 };
    index = juce::jlimit (0, 17, index);
    return base[index / 3] * mul[index % 3];
}

// ---------------------------------------------------------------- scales
struct Scale { const char* name; std::array<int, 12> steps; int size; };

inline const std::array<Scale, 13>& scales()
{
    static const std::array<Scale, 13> s {{
        { "Off",             { 0 }, 0 },
        { "Major",           { 0, 2, 4, 5, 7, 9, 11 }, 7 },
        { "Minor",           { 0, 2, 3, 5, 7, 8, 10 }, 7 },
        { "Harmonic Minor",  { 0, 2, 3, 5, 7, 8, 11 }, 7 },
        { "Phrygian",        { 0, 1, 3, 5, 7, 8, 10 }, 7 },
        { "Phrygian Dom.",   { 0, 1, 4, 5, 7, 8, 10 }, 7 },
        { "Dorian",          { 0, 2, 3, 5, 7, 9, 10 }, 7 },
        { "Hungarian Minor", { 0, 2, 3, 6, 7, 8, 11 }, 7 },
        { "Pent. Minor",     { 0, 3, 5, 7, 10 }, 5 },
        { "Pent. Major",     { 0, 2, 4, 7, 9 }, 5 },
        { "Whole Tone",      { 0, 2, 4, 6, 8, 10 }, 6 },
        { "Fifths",          { 0, 7 }, 2 },
        { "Octaves",         { 0 }, 1 },
    }};
    return s;
}

inline juce::StringArray scaleNames()
{
    juce::StringArray n;
    for (auto& s : scales()) n.add (s.name);
    return n;
}

inline const juce::StringArray& rangeNames()     { static const juce::StringArray n { "Off", juce::String::fromUTF8 ("\xc2\xb1" "12"), juce::String::fromUTF8 ("\xc2\xb1" "24"), juce::String::fromUTF8 ("\xc2\xb1" "36") }; return n; }
inline const juce::StringArray& rangeModeNames() { static const juce::StringArray n { "Bounce", "Wrap" }; return n; }
inline const juce::StringArray& modeNames()      { static const juce::StringArray n { "Tape", "Clean" }; return n; }
inline const juce::StringArray& triggerNames()   { static const juce::StringArray n { "Always", "Hold", "Chance" }; return n; }

// ---------------------------------------------------------------- settings snapshot
struct Settings
{
    int   grid = 7;
    int   pitch = 7;
    float fine = 0.0f;       // cents
    int   chunks = 4;
    float fadeOutMs = 3.0f;
    int   mode = 0;          // 0 tape, 1 clean
    int   scale = 0;
    int   range = 0;         // 0 off, 1..3 -> 12/24/36 st
    int   rangeMode = 0;     // 0 bounce, 1 wrap
    float decayDb = 0.0f;    // dB per chunk
    float drift = 0.0f;      // -1..1
    float spread = 0.0f;     // 0..1

    // Settings that change the shape of a running cascade (restart on change).
    bool structureEquals (const Settings& o) const
    {
        return grid == o.grid && pitch == o.pitch && std::abs (fine - o.fine) < 0.01f
            && chunks == o.chunks && mode == o.mode && scale == o.scale
            && range == o.range && rangeMode == o.rangeMode;
    }
};

struct Chunk
{
    float  semis = 0.0f;
    double rate = 1.0;      // playback-rate of the slice (tape) / transposition (clean)
    double length = 0.0;    // output samples
    double start = 0.0;     // output samples from cycle start
    float  gain = 1.0f;
    float  pan = 0.0f;      // -1..1
    float  lpHz = 0.0f;     // 0 = off
    float  hpHz = 0.0f;     // 0 = off
};

static constexpr int maxChunks = 128;

struct Plan
{
    std::array<Chunk, maxChunks> c {};
    int count = 0;
    double total = 0.0;
};

// Folds x into [0, R] (bounce) or (0, R] (wrap), keeping the sign of the movement.
inline double applyRange (double x, double R, int rangeMode)
{
    if (R <= 0.0 || std::abs (x) < 1.0e-9) return x;
    const double s = x < 0 ? -1.0 : 1.0;
    double a = std::abs (x);
    if (rangeMode == 0)
    {
        const double p = std::fmod (a, 2.0 * R);
        a = p <= R ? p : 2.0 * R - p;
    }
    else
    {
        a = a - R * std::floor ((a - 1.0e-9) / R);
    }
    return s * a;
}

inline float semisForChunk (const Settings& s, int k)
{
    const double R = s.range * 12.0;
    const auto& sc = scales()[(size_t) juce::jlimit (0, (int) scales().size() - 1, s.scale)];

    if (sc.size == 0) // chromatic: k x (pitch + fine)
        return (float) applyRange (k * (s.pitch + s.fine / 100.0), R, s.rangeMode);

    // Scale lock: pitch counts scale degrees
    double deg = (double) k * s.pitch;
    if (R > 0.0) deg = applyRange (deg, R / 12.0 * sc.size, s.rangeMode);
    const int d = (int) std::lround (deg);
    const int oct = (int) std::floor ((double) d / sc.size);
    const int idx = d - oct * sc.size;
    return (float) (oct * 12 + sc.steps[(size_t) idx]);
}

// sliceLen: one grid in samples. maxTotal: cap for the whole cascade (samples).
inline void computePlan (const Settings& s, double sliceLen, double maxTotal, double sampleRate, Plan& plan)
{
    plan.count = 0;
    plan.total = 0.0;
    const int n = juce::jlimit (1, maxChunks, s.chunks);
    const double minLen = 0.001 * sampleRate;

    for (int k = 0; k < n; ++k)
    {
        Chunk ch;
        ch.semis = k == 0 ? 0.0f : semisForChunk (s, k);
        ch.rate = std::pow (2.0, ch.semis / 12.0);
        ch.length = (s.mode == 0 && k > 0) ? sliceLen / ch.rate : sliceLen;
        ch.start = plan.total;

        if (k > 0 && ch.length < minLen) break;           // too short to be audible
        if (k > 0 && ch.start >= maxTotal - minLen) break; // cascade cap reached
        if (ch.start + ch.length > maxTotal) ch.length = maxTotal - ch.start;

        ch.gain = (float) juce::Decibels::decibelsToGain (-s.decayDb * k, -120.0f);
        ch.pan = k == 0 ? 0.0f : ((k & 1) ? -s.spread : s.spread);
        if (k > 0 && std::abs (s.drift) > 0.001f)
        {
            const double oct = std::abs (s.drift) * k;
            if (s.drift < 0) ch.lpHz = (float) juce::jmax (60.0, 18000.0 / std::pow (2.0, oct));
            else             ch.hpHz = (float) juce::jmin (12000.0, 25.0 * std::pow (2.0, oct));
        }
        plan.c[(size_t) plan.count++] = ch;
        plan.total += ch.length;
    }
}

// ---------------------------------------------------------------- layout
inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + " %"; };

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { id::grid, 1 }, "Grid", gridNames(), 7));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { id::pitch, 1 }, "Pitch", -12, 12, 7,
              AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + String (v); })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::fine, 1 }, "Fine", NormalisableRange<float> (-50.0f, 50.0f, 1.0f), 0.0f,
              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " ct"; })));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { id::chunks, 1 }, "Chunks", 1, maxChunks, 4));
    NormalisableRange<float> fr (0.1f, 50.0f, 0.01f); fr.setSkewForCentre (5.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::fadeOut, 1 }, "Fade Out", fr, 3.0f,
              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 1 : 0) + " ms"; })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { id::mode, 1 }, "Mode", modeNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { id::scale, 1 }, "Scale Lock", scaleNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { id::range, 1 }, "Range", rangeNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { id::rangeMode, 1 }, "Range Mode", rangeModeNames(), 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::decay, 1 }, "Decay", NormalisableRange<float> (0.0f, 12.0f, 0.01f), 0.0f,
              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return "-" + String (v, 1) + " dB/chunk"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::drift, 1 }, "Filter Drift", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f,
              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                  if (std::abs (v) < 0.005f) return String ("Off");
                  return String (roundToInt (std::abs (v) * 100.0f)) + (v < 0 ? " % darker" : " % thinner"); })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::spread, 1 }, "Ping-Pong", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f,
              AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { id::trigger, 1 }, "Trigger", triggerNames(), 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::chance, 1 }, "Chance", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f,
              AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { id::hold, 1 }, "Hold", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f,
              AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id::output, 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f,
              AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}
} // namespace fs
