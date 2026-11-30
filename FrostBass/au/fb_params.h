// FROST FUNK BASS: its knobs, and what its window and its audio side tell each other (private Audio Unit properties).
// Saved projects keep knob values by index: only ever append (FrostSuite SUITE.md rule 4). WHICH SOUND is not a knob: a
// project keeps it by the sound's id (src/sounds.hpp), and the window reads and sets it through kFbSoundProperty.
#pragma once
#include <cstdint>

enum FbParam : uint32_t { kFbVolume = 0, kFbQuack, kFbSweep, kFbSpeed, kFbBright, kFbSub, kFbOctave, kFbDrive, kFbSqueeze, kFbRelease, kFbFilter, kFbMiddle, kFbNumParams };
struct FbParamSpec { const char *name; float min, max, def; int unit; };   // unit: 0 a plain number, 1 dB, 2 seconds
inline constexpr FbParamSpec kFbParams[kFbNumParams] = {
    {"Volume", -36, 12, 0, 1},
    {"Quack", 0, 2, 1, 0},          // the filter's resonance: 0 none, 1 the sound's own, 2 just short of whistling
    {"Sweep", 0.25f, 2, 1, 0},      // how far a pluck opens the filter, x the sound's own
    {"Speed", 0.25f, 4, 1, 0},      // how fast it falls shut, x the sound's own
    {"Bright", -1, 1, 0, 0},        // a duller or a brighter pluck
    {"Sub", -24, 12, 0, 1},         // the pure tone under the string
    {"Octave", 0, 1, 0, 0},         // the same string an octave up
    {"Drive", 0, 2, 1, 0},
    {"Squeeze", 0, 2, 1, 0},
    {"Release", 0.02f, 1, 0.08f, 2},
    {"Filter", 0, 1, 1, 0},         // 0 the bare string ... 1 all of it through the filter
    {"Middle", -18, 12, 0, 1},      // dB added to the sound's own middle (a bell at 500 Hz): 0 as it is (2026-11-25, his yes to a MIDDLE knob)
};

constexpr uint32_t kFbSoundProperty = 70400;   // read and written by the window: the sound's place in the list, a UInt32
constexpr uint32_t kFbLookProperty = 70401;    // read by the window ~30 times a second
struct FbLook { float key[128]; float cutoffHz, shutHz, openHz; };   // each key's sound now (0..1), and where the filter stands

#define kFbViewFactoryClass "FrostFunkBassViewFactory_1"
