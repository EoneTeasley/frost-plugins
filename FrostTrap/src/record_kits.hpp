// The record kits (2026-11-23): each rhythm taken from a record plays with that record's own drums and 808, cut from its
// Demucs stems (tools/kit_song.py) into kits/<pattern.kit>/<lane>.wav and bundled in the plugin's Resources/kits/.
// A drum you dropped a sample on keeps your sample; every other drum of that rhythm plays the record's; the 808 lane plays
// the record's 808 note, repitched (Kit::setBassSample). Header-only, no SDK: the plugin and traptool both read the WAVs here.
#pragma once
#include "trap_library.h"
#include "trap_kit.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace trap {

// a WAV as mono floats: the suite's one reader (FrostSuite/kit/wav.hpp, moved there 2026-11-23; the old body is in
// attic/record_kits.before-kit-wav-2026-11-23.hpp)
inline std::unique_ptr<Sample> readWav(const std::string &path) {
    auto s = std::make_unique<Sample>();
    if (!frost::wav::readMono(path, s->data, s->rate)) return nullptr;
    return s;
}

struct RecordKit { std::unique_ptr<Sample> drum[kNumDrums]; std::unique_ptr<Sample> bass; float bassRoot = 0; bool any = false; };

// Every record rhythm's kit, from dir (the bundle's Resources/kits, or the repo's kits/). laneLevel: the plugin's default
// LEVEL per drum; each record drum is scaled so that at the default knobs it sounds at the kick's level, i.e. the drums keep
// the balance they had on the record (the kit's defaults were set for the made-in-code drums). bassGain does the same for the 808.
inline std::vector<RecordKit> loadRecordKits(const std::string &dir, const float *laneLevel = nullptr, double bassGain = 1.0) {
    static const struct { const char *file; int lane; } kLaneFiles[] = {{"kick", kKick}, {"snare", kSnare}, {"clap", kClap}, {"snap", kSnap},
                                                                         {"rim", kRim}, {"hat", kHat}, {"ohat", kOpenHat}};
    std::vector<RecordKit> kits(kTrapNumPatterns);
    for (int p = 0; p < kTrapNumPatterns; p++) {
        const char *k = kTrapPatterns[p].kit; if (!k) continue;
        RecordKit &rk = kits[p];
        for (auto &lf : kLaneFiles) {
            auto s = readWav(dir + "/" + k + "/" + lf.file + ".wav"); if (!s) continue;
            if (laneLevel && laneLevel[lf.lane] > 0) { float g = laneLevel[kKick] / laneLevel[lf.lane]; for (auto &x : s->data) x *= g; }
            rk.drum[lf.lane] = std::move(s); rk.any = true;
        }
        if (auto s = readWav(dir + "/" + k + "/bass.wav")) { for (auto &x : s->data) x *= (float)bassGain; rk.bass = std::move(s); rk.bassRoot = kTrapPatterns[p].kitRoot; rk.any = true; }
    }
    return kits;
}

// put a rhythm's record kit on the kit. A drum whose record switch is on (rec[l], null = all on) plays the record's drum
// when the record has one; otherwise user[l] (your sample, or null), else the made-in-code drum. The 808 the same with recBass.
// (Until 2026-11-23 your sample always won, so a sample left in a slot hid the record's drum: "the plugin does not auto
// switch to those sounds". Picking a record rhythm now turns every switch on.)
inline void useRecordKit(Kit &kit, int pattern, const std::vector<RecordKit> &kits, const Sample *const *user,
                         const bool *rec = nullptr, bool recBass = true) {
    const RecordKit *rk = pattern >= 0 && pattern < (int)kits.size() && kits[pattern].any ? &kits[pattern] : nullptr;
    for (int l = 0; l < kNumDrums; l++) {
        const Sample *r = rk && (!rec || rec[l]) ? rk->drum[l].get() : nullptr;
        kit.setSample(l, r ? r : user && user[l] ? user[l] : nullptr);
    }
    bool b = rk && rk->bass && recBass;
    kit.setBassSample(b ? rk->bass.get() : nullptr, b ? rk->bassRoot : 0);
}
// which drums (bit per lane) the rhythm's record kit has
inline unsigned recordLaneMask(int pattern, const std::vector<RecordKit> &kits) {
    unsigned m = 0; if (pattern < 0 || pattern >= (int)kits.size()) return 0;
    for (int l = 0; l < kNumDrums; l++) if (kits[pattern].drum[l]) m |= 1u << l;
    return m;
}

} // namespace trap
