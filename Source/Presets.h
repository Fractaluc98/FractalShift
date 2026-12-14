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
};

// grid index: 1=1/32 4=1/16 6=1/8T 7=1/8 8=1/8D 10=1/4 13=1/2
// mode: 0 Tape 1 Clean | scale: 0 Off 1 Maj 2 Min 3 HarmMin 4 Phryg 5 PhrygDom 6 Dor 7 HungMin 8 PentMin 9 PentMaj 10 Whole 11 Fifths 12 Oct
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
    };
    return p;
}
} // namespace fs
