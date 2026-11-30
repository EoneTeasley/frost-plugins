// FROST ACOUSTIC: the instruments it can be. Data only: one row per body, read by src/acoustic.hpp.
// His ask, 2026-11-23: "model it as the chekerboard guitar put this into a accoustic guitar sim plugin that plans on having
// banjo resonator etc". His pick for the banjo and the resonator: "Record yours" -- each becomes a row here once he has
// recorded it into his FL sample library the same way (the voice booth's list, cut into the same folders). No placeholder
// rows until then: a body is only ever his own recordings.
//
// A body's folder (under ~/Music/FL Samples) holds:
//   1 Notes/<note>/<note> NN (soft|medium|hard).wav   plucked notes; <note> is its pitch (E2, A#3); the word is its loudness
//   2 Palm mutes, 3 Chk (muted strums), 4 Body hits, 5 Noises (...), 6 Harmonics   the extras, by file name (kExtras below)
#pragma once

namespace acoustic {

// a key below the notes that plays one kind of extra: files in `folder` whose names start with `prefix`, from file number
// `from` to `to` (1-based, inclusive; 0 = all), taken in turn (round robin)
struct Extra { int key; const char *label; const char *folder; const char *prefix; int from, to; };
// a harmonic: its files, its pitch (MIDI) and the key that plays it
struct Harmonic { int key; const char *label; const char *prefix; int midi; };

struct Body {
    const char *id;          // saved with a project: never change it
    const char *name;        // what the window calls it
    const char *folder;      // under ~/Music/FL Samples
    int tuning[6];           // open strings, low to high (MIDI)
    int frets;               // the highest fret the window offers
    int lowKey, highKey;     // the keys that play notes (each repitched from the nearest recorded note)
    const Extra *extras; int nExtras;
    const Harmonic *harmonics; int nHarmonics;
    const char *model;       // the window's 3D model (a file in the bundle's web folder)
};

// ---- the checkerboard Hagstrom (his own acoustic, recorded 2026-11-23 through its pickup, cut from "Take 4")
// The body hits are numbered, not named: the list asked for kick, snare, tap and click, and the take holds 18 hits in five
// runs (files 1-3, 4-6, 7-12, 13-15, 16-18), so each run is one key and nobody has said which run is which.
inline constexpr Extra kHagstromExtras[] = {
    {24, "PALM E", "2 Palm mutes", "Palm mute E ", 0, 0},
    {25, "PALM A", "2 Palm mutes", "Palm mute A ", 0, 0},
    {26, "PALM D", "2 Palm mutes", "Palm mute D ", 0, 0},
    {27, "CHK DOWN", "3 Chk (muted strums)", "Chk down ", 0, 0},
    {28, "CHK UP", "3 Chk (muted strums)", "Chk up ", 0, 0},
    {29, "BODY 1", "4 Body hits", "Body hit ", 1, 3},
    {30, "BODY 2", "4 Body hits", "Body hit ", 4, 6},
    {31, "BODY 3", "4 Body hits", "Body hit ", 7, 12},
    {32, "BODY 4", "4 Body hits", "Body hit ", 13, 15},
    {33, "BODY 5", "4 Body hits", "Body hit ", 16, 18},
    {34, "NOISE", "5 Noises (squeaks, scrapes, taps)", "Noise ", 0, 0},
};
// in pitch order on C7 and up. "A" is the A string over the 12th fret (A3): the take has it though the list did not.
inline constexpr Harmonic kHagstromHarmonics[] = {
    {96, "E3", "Harmonic E3 ", 52}, {97, "A3", "Harmonic A ", 57}, {98, "B3", "Harmonic B3 ", 59},
    {99, "E4", "Harmonic E4 ", 64}, {100, "E5", "Harmonic E5 ", 76}, {101, "B5", "Harmonic B5 ", 83},
    {102, "E6", "Harmonic E6 ", 88},
};

inline constexpr Body kBodies[] = {
    {"hagstrom", "Checkerboard Hagstrom", "My Acoustic Guitar", {40, 45, 50, 55, 59, 64}, 20, 36, 95,
     kHagstromExtras, (int)(sizeof kHagstromExtras / sizeof *kHagstromExtras),
     kHagstromHarmonics, (int)(sizeof kHagstromHarmonics / sizeof *kHagstromHarmonics),
     "checkerboard-guitar.glb"},
};
inline constexpr int kNumBodies = (int)(sizeof kBodies / sizeof *kBodies);

}  // namespace acoustic
