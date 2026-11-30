// The 13 recordings of HIS Bassbreaker 15's line out (measure/README.md): which file, and the dials he was told to set
// (a dial's rotation 0..1: noon 0.5, nine o'clock 0.2, eleven o'clock 0.4, three o'clock 0.8). Test tools only.
#pragma once
#include "../src/bassbreaker15.hpp"
#include <string>
#include <vector>
namespace bb15takes {
using namespace bassbreaker15;
struct Take { const char *file, *what; int structure; double gain, bass, mid, treb, master, reverb; bool bright; bool quiet; };
inline const std::vector<Take> &takes() {
    static const std::vector<Take> t = {
        {"Take 01", "LOW, all at noon", 0, .5, .5, .5, .5, .5, 0, false, false},
        {"Take 02", "LOW, Gain 9 o'clock", 0, .2, .5, .5, .5, .5, 0, false, false},
        {"Take 02 extra - gain at 11 oclock", "LOW, Gain 11 o'clock", 0, .4, .5, .5, .5, .5, 0, false, false},
        {"Take 03", "LOW, Gain 3 o'clock", 0, .8, .5, .5, .5, .5, 0, false, false},
        {"Take 04", "LOW, BRIGHT in", 0, .5, .5, .5, .5, .5, 0, true, false},
        {"Take 05", "LOW, tones all up", 0, .5, 1, 1, 1, .5, 0, false, false},
        {"Take 06", "LOW, tones all down", 0, .5, 0, 0, 0, .5, 0, false, true},
        {"Take 07", "LOW, Reverb at noon", 0, .5, .5, .5, .5, .5, .5, false, false},
        {"Take 08", "MEDIUM, Gain noon", 1, .5, .5, .5, .5, .5, 0, false, false},
        {"Take 09", "MEDIUM, Gain 3 o'clock", 1, .8, .5, .5, .5, .5, 0, false, false},
        {"Take 10", "HIGH, Gain noon", 2, .5, .5, .5, .5, .5, 0, false, false},
        {"Take 11", "HIGH, Gain 3 o'clock", 2, .8, .5, .5, .5, .5, 0, false, false},
        {"Take 12", "LOW, Master 3 o'clock", 0, .5, .5, .5, .5, .8, 0, false, false},
    };
    return t;
}
inline std::string path(const Take &t) { return std::string(getenv("HOME")) + "/Music/FL Samples/6 My Recordings/Bassbreaker 15 measurement/Takes/" + t.file + " - direct out.wav"; }
// the engine set as the take was, on the line out with CABINET EMULATION in (as his amp's button was)
inline void dial(Engine &e, const Take &t) {
    e.set(pStructure, (float)t.structure); e.set(pGain, (float)(10 * t.gain)); e.set(pBass, (float)(10 * t.bass)); e.set(pMid, (float)(10 * t.mid));
    e.set(pTreb, (float)(10 * t.treb)); e.set(pMaster, (float)(10 * t.master)); e.set(pReverb, (float)(10 * t.reverb)); e.set(pBright, t.bright ? 1.f : 0.f);
    e.set(pOutput, (float)kLineCab);
}
}  // namespace bb15takes
