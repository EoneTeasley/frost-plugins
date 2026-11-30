// FROST PIANO: its knobs, and what the window and the audio side say to each other (private Audio Unit properties).
// Saved projects keep knob values by index: only ever append (FrostSuite SUITE.md rule 4).
// WHICH PIANO is not a knob: it is saved in the project by the piano's id (src/pianos.hpp), so adding pianos never
// changes what a saved song plays, and it is read and set by the window through kPnPianoProperty.
#pragma once
#include <cstdint>

enum PnParam : uint32_t { kPnVolume = 0, kPnTone, kPnHammer, kPnOutOfTune, kPnRing, kPnRelease, kPnRoom, kPnWobble, kPnWidth, kPnTouch,
                          // a Clavinet's six tabs and its mute slider (2026-11-25, his pick "Make them work"; src/pianos.hpp
                          // withTabs): drawn on the Clavinet itself in the window, not as knobs on the board
                          kPnClavBrilliant, kPnClavTreble, kPnClavMedium, kPnClavSoft, kPnClavAB, kPnClavCD, kPnClavMute,
                          kPnNumParams };
constexpr int kPnNumDials = 10;   // the knobs on the board: the first ten
constexpr int kPnFirstTab = kPnClavBrilliant;   // the tabs in src/pianos.hpp's order (kTabBrilliant ... kTabCD)
// unit: 0 a plain number, 1 dB, 2 seconds, 3 on/off
struct PnParamSpec { const char *name; float min, max, def; int unit; };
inline constexpr PnParamSpec kPnParams[kPnNumParams] = {
    {"Volume", -36, 12, 0, 1},
    {"Tone", -1, 1, 0, 0},            // darker ... brighter
    {"Hammer", -1, 1, 0, 0},          // softer felt ... harder
    {"Out of tune", 0, 2, 1, 0},      // 1 = as far out as the piano is
    {"Ring", 0.25f, 2, 1, 0},         // 1 = the piano's own ring time
    {"Release", 0.2f, 4, 1, 0},       // 1 = the piano's own dampers
    {"Room", 0, 2, 1, 0},             // 1 = the piano's own room
    {"Wobble", 0, 1, 0, 0},           // an old tape's pitch drift
    {"Width", 0, 2, 1, 0},            // 1 = the piano's own width
    {"Touch", 0, 1, 0.6f, 0},         // how much softer a soft blow is
    // a Clavinet's tabs: 0 where the sound has the tab, 1 flipped the other way; Mute: added to the sound's own
    {"Clav Brilliant tab flipped", 0, 1, 0, 3},
    {"Clav Treble tab flipped", 0, 1, 0, 3},
    {"Clav Medium tab flipped", 0, 1, 0, 3},
    {"Clav Soft tab flipped", 0, 1, 0, 3},
    {"Clav A/B tab flipped", 0, 1, 0, 3},
    {"Clav C/D tab flipped", 0, 1, 0, 3},
    {"Clav Mute", 0, 1, 0, 0},
};

// read and written by the window: which piano (its place in src/pianos.hpp's list), a UInt32
constexpr uint32_t kPnPianoProperty = 70300;
// read by the window ~30 times a second: each key's sound now, 0..1 (what lights a key), and whether the pedal is down
constexpr uint32_t kPnLevelsProperty = 70301;
// state: 0 ready, 1 the piano's recordings are still being read, 2 they are not on this Mac
struct PnLevels { float key[128]; float pedal; float state; };

#define kPnViewFactoryClass "FrostPianoViewFactory_1"
