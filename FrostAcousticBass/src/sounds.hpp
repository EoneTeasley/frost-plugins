// FROST ACOUSTIC BASS: the sounds it can be. Data only: one row per sound, read by src/abass.hpp.
// His ask, 2026-11-24: "can you make an accoustic bass sounding instrument as a plugin liek the one the violent femmeds
// uses so download one of their songs to ocmpare". Brian Ritchie plays a big hollow-body acoustic bass guitar (an Ernie
// Ball Earthwood is the one he is written up with; README says what is and is not sourced). The record compared against
// is his bass solo in "Please Do Not Go" (Violent Femmes, 1983, 2:20-2:38; README "The record" says why not Blister).
// A NEW SOUND IS ONE ROW, appended (a saved project keeps its sound by id: never move or rename one).
#pragma once

namespace abass {

constexpr int kModes = 5;   // the body's resonances a row can hold

struct Mode { float hz, q, db; };   // one resonance of the wooden body: where, how sharp (and so how long it rings), how loud

struct Sound {
    const char *id;       // never change it
    const char *name;     // what the window calls it
    const char *about;    // one short line
    // ---- the string
    float soft;           // the finger: 0 a hard pick ... 1 the soft flesh of a thumb (how rounded the pluck's push is)
    float pluckAt;        // where along the string it is plucked, from the bridge (0.25 = a quarter of the way)
    float ring;           // seconds for the fundamental of a low E to fall 60 dB
    float topRing;        // seconds for its 1 kHz overtones to fall 60 dB (an acoustic's top dies fast)
    // ---- the body (a hollow box: a high-pass for the deep lows it cannot make, the resonances, the mic's top)
    float lowCutHz;       // the box makes little below this (the air mode is the lowest thing it says)
    float highCutHz;      // the mic's top
    Mode modes[kModes];   // the body's resonances (hz 0 = unused)
    // ---- the hand
    float buzz;           // the string slapping the frets on a hard pluck, 0 none ... 1 plenty
    float finger;         // the finger's scrape at the strike, 0 none ... 1 plain (the fit wanted about 3)
    float thump;          // the knock of the hand on the top at each strike (through the body's air mode), 0 none ... 1 plain
    float squeeze;        // 0 none ... 1 held as level as a record (the suite's compressor)
    float trimDb;         // so every sound is as loud as the others with Volume at 0
    float life;           // 0 every strike alike ... 1 as uneven as a hand
    float lateMs;         // each strike lands up to this many ms late, at random (one lateness per instant)
};

// The rows. "femmes" is FITTED to the record (tools/fit.py, README "Femmes"); the others are that row moved one way on
// purpose, each saying how in its about line and its comment.
inline constexpr Sound kSounds[] = {
    // FITTED (tools/fit.py on the whole bass solo of "Please Do Not Go", 2:20-2:38, the same album and bassist as Blister in the
    // Sun; README "Femmes"): every number below is the fit, rounded to 3 figures, but buzz: refitted alone (0.45) after its curve changed. lateMs 0: on the grid (12 was a guess, and a review caught it smearing a sequenced part; the Late knob adds lateness on purpose).
    {"femmes", "Femmes", "Fitted to the record",
     0.236f, 0.373f, 3.4f, 3.8f,
     40.6f, 14120.0f,
     {{60.5f, 1.4f, 10.2f}, {226.0f, 1.32f, 8.89f}, {441.0f, 0.7f, -10.0f}, {1640.0f, 7.95f, -12.0f}, {2410.0f, 4.29f, -6.79f}},
     0.45f, 2.91f, 0.0f, 0.0f, 9.5f, 1.0f, 0.0f},
    // the fitted row played softer, nearer the soft of the thumb, with no fret buzz: a BOUNDED move off femmes, chosen by
    // tools/variant.py (soft and finger; no knock on the top: 7.0 from the record by tools/score.py, femmes 3.5, the record from itself 5.1).
    // The first thumb (soft 0.75) was 35 from the record: a review caught it near a sine above 700 Hz.
    {"thumb", "Femmes Thumb", "Rounder: softer, no buzz",
     0.30f, 0.373f, 3.4f, 3.8f,
     40.6f, 14120.0f,
     {{60.5f, 1.4f, 10.2f}, {226.0f, 1.32f, 8.89f}, {441.0f, 0.7f, -10.0f}, {1640.0f, 7.95f, -12.0f}, {2410.0f, 4.29f, -6.79f}},
     0.0f, 2.6f, 0.0f, 0.0f, 9.9f, 1.0f, 0.0f},
    // the fitted row played harder and nearer the bridge, as with a pick: a BOUNDED move off femmes (tools/variant.py: soft,
    // pluckAt, finger; 11.7 from the record). The first pick (soft 0.02, pluckAt 0.14) was 22: 20 semitones too bright.
    {"pick", "Femmes Pick", "Harder: nearer the bridge",
     0.12f, 0.28f, 3.4f, 3.8f,
     40.6f, 14120.0f,
     {{60.5f, 1.4f, 10.2f}, {226.0f, 1.32f, 8.89f}, {441.0f, 0.7f, -10.0f}, {1640.0f, 7.95f, -12.0f}, {2410.0f, 4.29f, -6.79f}},
     0.45f, 1.5f, 0.0f, 0.0f, 8.9f, 1.0f, 0.0f},
};
inline constexpr int kNumSounds = (int)(sizeof kSounds / sizeof *kSounds);

}  // namespace abass
