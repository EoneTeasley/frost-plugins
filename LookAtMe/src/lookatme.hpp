// LOOK AT ME: the whole instrument with no plugin parts in it -- the 808 (frost808.hpp) and the trap sounds
// (frostsynth.hpp) behind one list of controls and one list of sounds. The Audio Unit, its window and the checks all
// use this file, so the plugin and the offline renders cannot drift apart.
//
// Control ids (append-only: a saved FL project remembers controls by these numbers):
//   0            PLAYS: 808 or TRAP SOUNDS (which engine the keys go to)
//   1 .. 21      the 808's controls, f808::Param + 1
//   22 .. 65     the trap sounds' controls, fsyn::Param + 22
//   66 .. 68     SOUND Stereo delay, Swell, Swell from (appended 2026-11-20 for DEAD CENTER BASS)
//   69 .. 71     SOUND Reed, Reed octave, Reed tone (appended 2026-11-20 for DEAD CENTER BASS V2)
#pragma once
#include "frost808.hpp"
#include "frostsynth.hpp"

namespace lam {

enum { kPlays = 0, k808 = 1, kSyn = 1 + f808::kNumParams, kNumParams = kSyn + fsyn::kNumParams };
enum { side808 = 0, sideSounds = 1 };
enum { kindKnob = 0, kindChoice = 1 };

struct Spec { const char *name; float min, max, def; int kind; const char *unit; const char *const *choices; };
static const char *const kPlaysChoices[2] = {"808", "TRAP SOUNDS"};

// a control's name as the host lists it: the 808's start "808", the trap sounds' "SOUND", so FL's automation list
// reads in two clear families
static inline Spec spec(int id) {
    static char names[kNumParams][48];
    static bool made = false;
    if (!made) {
        for (int i = 0; i < f808::kNumParams; i++) snprintf(names[k808 + i], 48, "808 %s", f808::kParams[i].name);
        for (int i = 0; i < fsyn::kNumParams; i++) snprintf(names[kSyn + i], 48, "SOUND %s", fsyn::kParams[i].name);
        made = true;
    }
    if (id == kPlays) return {"PLAYS", 0, 1, 0, kindChoice, "", kPlaysChoices};
    if (id >= k808 && id < kSyn) { const auto &s = f808::kParams[id - k808]; return {names[id], s.min, s.max, s.def, s.kind == f808::pkChoice ? kindChoice : kindKnob, s.unit, s.choices}; }
    const auto &s = fsyn::kParams[id - kSyn]; return {names[id], s.min, s.max, s.def, s.kind == fsyn::pkChoice ? kindChoice : kindKnob, s.unit, s.choices};
}
static inline const char *shortName(int id) {       // without the family word, for the window
    if (id == kPlays) return "PLAYS";
    return id < kSyn ? f808::kParams[id - k808].name : fsyn::kParams[id - kSyn].name;
}

// ---- the sounds: the 808s first, then the trap sounds
static const int kNum808 = f808::kNumPresets, kNumPresets = f808::kNumPresets + fsyn::kNumPresets;
static inline int presetSide(int i) { return i < kNum808 ? side808 : sideSounds; }
static inline const char *presetName(int i) { return i < kNum808 ? f808::kPresets[i].name : fsyn::kPresets[i - kNum808].name; }
// the sound the plugin opens on, and the one listed first on its shelf: the 808 of the song it is named after
static inline int startSound() { for (int i = 0; i < kNum808; i++) if (!strcmp(f808::kPresets[i].name, "LOOK AT ME")) return i; return 0; }
static inline bool listedFirst(int i) { return i < kNum808 && !strncmp(f808::kPresets[i].name, "LOOK AT ME", 10); }
// the shelf a sound sits on in the window: the 808's groups first, then the trap sounds' groups
static const int kShelves808 = f808::kNumGroups;
static const int kNumShelves = kShelves808 + fsyn::kNumGroups;
static inline int presetShelf(int i) { return i < kNum808 ? f808::kPresets[i].group : kShelves808 + fsyn::kPresets[i - kNum808].group; }
static inline const char *shelfName(int s) { return s < kShelves808 ? f808::kGroupNames[s] : fsyn::kGroupNames[s - kShelves808]; }
static inline void defaults(float *all) {
    for (int i = 0; i < kNumParams; i++) all[i] = spec(i).def;
}
// loading a sound sets PLAYS and that engine's controls; the other engine keeps what it had
static inline void applyPreset(int i, float *all) {
    if (i < 0 || i >= kNumPresets) return;
    all[kPlays] = (float)presetSide(i);
    if (i < kNum808) f808::presetValues(i, all + k808);
    else fsyn::presetValues(i - kNum808, all + kSyn);
}

// the two engines, keys sent to the one PLAYS names. Letting go of a key reaches both, so switching PLAYS with a key
// down never leaves a note stuck.
class Instrument {
public:
    f808::Engine e8;
    fsyn::Engine es;
    float p[kNumParams];
    Instrument() { defaults(p); }
    void prepare(double sr) { e8.prepare(sr); es.prepare(sr); knobs(); }
    void clear() { e8.clear(); es.clear(); }
    void knobs() { std::memcpy(e8.p, p + k808, sizeof e8.p); std::memcpy(es.p, p + kSyn, sizeof es.p); }
    int side() const { return p[kPlays] >= 0.5f ? sideSounds : side808; }
    void noteOn(int note, float vel) { if (side() == side808) e8.noteOn(note, vel); else es.noteOn(note, vel); }
    void noteOff(int note) { e8.noteOff(note); es.noteOff(note); }
    void allOff() { e8.allOff(); es.allOff(); }
    // the pitch wheel, -1..1: the 808's BEND RANGE sets how far, for both
    void wheel(double w) { const double st = w * p[k808 + f808::kBendRange]; e8.setBend(st); es.setBend(st); }
    void next(float &L, float &R) {
        float sL, sR; es.next(sL, sR);
        const float m = e8.next();
        L = m + sL; R = m + sR;
    }
};

} // namespace lam
