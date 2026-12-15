#pragma once
// Factory presets. Values are written in real units; the processor converts them.
#include "Params.h"

namespace fs
{
struct PresetData
{
    const char* name;
    const char* category;
    int grid; int pitch; float fine; int chunks; float fadeMs; int mode; int scale;
    int range; int rangeMode; float decay; float drift; float spread;
    int trigger; float chance; float mix; float outDb;
    // STEP mode (mode = 2): sensitivity 0..1, loop index (5 = 16 bars), reset-after index (0 = off)
    float sens = 0.6f; int loop = 5; int resetAfter = 0;
    // ROLL mode (mode = 3): length 0=1/2 1=1 2=2 3=4 bars | from 0=1/4 1=1/8 2=1/16 | to 0=1/8 1=1/16 2=1/32 3=1/64 | shape 0 Steps 1 Smooth
    int rollLen = 1; int rollFrom = 0; int rollTo = 2; int rollShape = 0; float rollPitch = 12.0f; float rollBuild = 0.5f;
    // STEP snippet detection: 0 Auto (detects hits and note changes) 1=1/4 2=1/2 3=1 Bar 4=2 Bars (fixed, locked to the song)
    int detect = 0;
};

// grid index: 1=1/32 4=1/16 6=1/8T 7=1/8 8=1/8D 10=1/4 13=1/2
// mode: 0 Tape 1 Clean 2 Step | loop: 0 Off 1=1 2=2 3=4 4=8 5=16 6=32 7=64 bars | resetAfter: 0 Off 1=2 2=4 3=8 4=12 5=16 6=24 7=32
// scale: 0 Off 1 Maj 2 Min 3 HarmMin 4 Phryg 5 PhrygDom 6 Dor 7 HungMin 8 PentMin 9 PentMaj 10 Whole 11 Fifths 12 Oct
// range: 0 Off 1 +-12 2 +-24 3 +-36 | rangeMode 0 Bounce 1 Wrap | trigger 0 Always 1 Hold 2 Chance
inline const std::vector<PresetData>& factoryPresets()
{
    static const std::vector<PresetData> p {
        //  name                 cat       grid pit  fine ch  fade  mo sc rg rm dec   drift  spr  trg ch   mix  out
        { "Octave Climb",       "Rise",    7,  12, 0.f,  6, 3.0f, 0, 0, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f },
        { "Rising Roll",        "Rise",    4,   1, 0.f, 16, 2.0f, 0, 0, 0, 0, 0.3f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f },
        { "Wrap Sparkles",      "Rise",    1,   7, 0.f, 32, 1.0f, 0, 0, 2, 1, 0.2f,  0.15f, 0.6f, 0, .5f, 1.f, 0.f },
        { "Glissando Blur",     "Rise",   10,   1, 0.f,128,20.0f, 0, 0, 0, 0, 0.0f,  0.20f, 0.3f, 0, .5f, 1.f, 0.f },
        { "Tape Drop Roll",     "Fall",    7,  -2, 0.f, 12, 4.0f, 0, 0, 0, 0, 1.5f, -0.30f, 0.0f, 0, .5f, 1.f, 0.f },
        { "Ping-Pong Fall",     "Fall",    4,  -5, 0.f,  8, 3.0f, 0, 0, 0, 0, 1.0f,  0.00f, 1.0f, 0, .5f, 1.f, 0.f },
        { "Dark Spiral",        "Fall",    6,  -1, 0.f, 24, 6.0f, 0, 0, 0, 0, 0.6f, -0.25f, 0.4f, 0, .5f, 1.f, 0.f },
        { "Slow Down",          "Fall",   10,  -1, 0.f, 24,10.0f, 0, 0, 0, 0, 0.3f, -0.10f, 0.0f, 0, .5f, 1.f, 0.f },
        { "Phrygian Arp",       "Scale",   4,   1, 0.f,  8, 2.0f, 1, 5, 1, 0, 0.0f,  0.00f, 0.3f, 0, .5f, 1.f, 0.f },
        { "Hungarian Steps",    "Scale",   4,   1, 0.f,  7, 2.0f, 1, 7, 1, 0, 0.4f,  0.00f, 0.3f, 0, .5f, 1.f, 0.f },
        { "Fifth Ladder",       "Scale",   7,   1, 0.f,  6, 3.0f, 1,11, 2, 0, 0.5f,  0.00f, 0.5f, 0, .5f, 1.f, 0.f },
        { "Minor Bounce",       "Scale",   4,   2, 0.f, 16, 2.0f, 1, 2, 1, 0, 0.0f,  0.10f, 0.4f, 0, .5f, 1.f, 0.f },
        { "Hitech Stutter",     "Rhythm",  1,   0, 0.f,  8, 1.5f, 0, 0, 0, 0, 0.5f,  0.00f, 0.4f, 0, .5f, 1.f, 0.f },
        { "Bounce Machine",     "Rhythm",  4,   5, 0.f, 16, 2.0f, 1, 0, 1, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f },
        { "Random Glitch",      "Rhythm",  4,  12, 0.f,  4, 1.0f, 0, 0, 0, 0, 0.0f,  0.00f, 0.5f, 2, .3f, 1.f, 0.f },
        { "Vocal Splinter",     "Rhythm",  7,   2, 0.f,  6, 8.0f, 1, 2, 0, 0, 0.8f,  0.00f, 0.2f, 0, .5f, .8f, 0.f },
        { "Fill Before Drop",   "Hold",    4,   1, 0.f, 32, 2.0f, 0, 0, 0, 0, 0.0f,  0.10f, 0.0f, 1, .5f, 1.f, 0.f },
        { "Hold Octave Roll",   "Hold",    1,  12, 0.f, 12, 1.0f, 0, 0, 2, 0, 0.0f,  0.00f, 0.5f, 1, .5f, 1.f, 0.f },
        // ---- v0.2 cascade presets
        { "Psy Laser Up",       "Rise",    1,  12, 0.f,  8, 1.0f, 0, 0, 2, 0, 0.3f,  0.10f, 0.6f, 0, .5f, 1.f, 0.f },
        { "Snare Rush",         "Rise",    1,   1, 0.f, 24, 1.0f, 0, 0, 0, 0, 0.0f,  0.20f, 0.2f, 0, .5f, 1.f, 0.f },
        { "Harmonic Minor Rise","Scale",   4,   1, 0.f,  8, 2.0f, 1, 3, 1, 0, 0.2f,  0.00f, 0.3f, 0, .5f, 1.f, 0.f },
        { "Triplet Spiral",     "Rhythm",  6,   5, 0.f, 12, 2.0f, 1, 0, 2, 1, 0.3f,  0.00f, 0.5f, 0, .5f, 1.f, 0.f },
        { "Sub Drop",           "Fall",   10, -12, 0.f,  3, 5.0f, 0, 0, 0, 0, 2.0f, -0.40f, 0.0f, 0, .5f, 1.f, 0.f },
        { "Dotted Echo Fall",   "Fall",    8,  -3, 0.f,  6, 4.0f, 0, 0, 0, 0, 2.0f, -0.15f, 0.7f, 0, .5f, .7f, 0.f },
        { "Glitch Chance Down", "Rhythm",  4,  -7, 0.f,  4, 1.0f, 0, 0, 0, 0, 0.5f,  0.00f, 0.8f, 2, .25f,1.f, 0.f },
        { "Vocal Octaver",      "Rhythm",  7,  12, 0.f,  2, 6.0f, 1, 0, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, .6f, 0.f },
        // ---- v0.2 STEP presets: every new snippet one step further
        { "Step Up Semitone",   "Step",    7,   1, 0.f,  4, 3.0f, 2, 0, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 5, 0 },
        { "Step Up 8 Bars",     "Step",    7,   1, 0.f,  4, 3.0f, 2, 0, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 4, 0 },
        { "Step Down Semitone", "Step",    7,  -1, 0.f,  4, 3.0f, 2, 0, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 5, 0 },
        { "Step Octave Wrap",   "Step",    7,   1, 0.f,  4, 3.0f, 2, 0, 1, 1, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 0, 0 },
        { "Step Whole Tones",   "Step",    7,   2, 0.f,  4, 3.0f, 2, 0, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 4, 0 },
        { "Step Minor x4",      "Step",    7,   1, 0.f,  4, 3.0f, 2, 2, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 0, 2 },
        { "Step Phrygian Dom.", "Step",    7,   1, 0.f,  4, 3.0f, 2, 5, 1, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 5, 0 },
        { "Step Hungarian",     "Step",    7,   1, 0.f,  4, 3.0f, 2, 7, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 5, 0 },
        { "Step Fifths x4",     "Step",    7,   1, 0.f,  4, 3.0f, 2,11, 0, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 0, 2 },
        { "Step Pent. Bounce",  "Step",    7,   1, 0.f,  4, 3.0f, 2, 8, 1, 0, 0.0f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 5, 0 },
        // ---- v0.2 ROLL presets: kick rolls in the last bar(s) of every 4 bars (Hitech Roll: every 8) (or while HOLD / a MIDI note is held)
        //  name                    cat    grid pit fine ch fade mo sc rg rm dec  drift  spr  trg ch  mix out  sens loop rst  len from to shape pitch build
        { "Kick Roll Classic",     "Roll",  7, 0, 0.f, 4, 3.0f, 3, 0, 0, 0, 0.f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 3, 0,   1, 0, 2, 0,  12.f, .5f },
        { "Kick Roll Smooth Rise", "Roll",  7, 0, 0.f, 4, 2.0f, 3, 0, 0, 0, 0.f,  0.40f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 3, 0,   1, 0, 3, 1,  12.f, .7f },
        { "Kick Roll 2 Bar Tension","Roll", 7, 0, 0.f, 4, 2.0f, 3, 0, 0, 0, 0.f,  0.30f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 3, 0,   2, 0, 2, 0,  24.f, .8f },
        { "Kick Roll Drop Down",   "Roll",  7, 0, 0.f, 4, 3.0f, 3, 0, 0, 0, 0.f, -0.30f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 3, 0,   1, 1, 2, 0, -12.f, .3f },
        { "Kick Roll Minor Steps", "Roll",  7, 0, 0.f, 4, 3.0f, 3, 2, 0, 0, 0.f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 3, 0,   1, 0, 1, 0,  12.f, .4f },
        { "Kick Roll Half Bar",    "Roll",  7, 0, 0.f, 4, 2.0f, 3, 0, 0, 0, 0.f,  0.20f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 3, 0,   0, 1, 2, 0,   7.f, .4f },
        { "Kick Roll Ping-Pong",   "Roll",  7, 0, 0.f, 4, 2.0f, 3, 0, 0, 0, 0.f,  0.10f, 0.6f, 0, .5f, 1.f, 0.f, .6f, 3, 0,   1, 0, 2, 1,   5.f, .5f },
        { "Kick Roll Hold",        "Roll",  7, 0, 0.f, 4, 3.0f, 3, 0, 0, 0, 0.f,  0.20f, 0.0f, 1, .5f, 1.f, 0.f, .6f, 3, 0,   1, 0, 2, 0,  12.f, .5f },
        { "Hitech Roll 4 Bars",    "Roll",  7, 0, 0.f, 4, 1.5f, 3, 0, 0, 0, 0.f,  0.50f, 0.2f, 0, .5f, 1.f, 0.f, .6f, 4, 0,   3, 0, 3, 0,  24.f, .9f },
        // ---- v0.3 STEP presets with a fixed snippet length (one snippet per bar / per half bar)
        { "Step Every Bar",        "Step",  7, 1, 0.f, 4, 3.0f, 2, 0, 0, 0, 0.f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 5, 0,   1, 0, 2, 0,  12.f, .5f, 3 },
        { "Step Half Bar Minor",   "Step",  7, 1, 0.f, 4, 3.0f, 2, 2, 0, 0, 0.f,  0.00f, 0.0f, 0, .5f, 1.f, 0.f, .6f, 3, 0,   1, 0, 2, 0,  12.f, .5f, 2 },
    };
    return p;
}
} // namespace fs
