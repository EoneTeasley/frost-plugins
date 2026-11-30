// FROST ACOUSTIC BASS: its knobs, and what its window and its audio side tell each other (private Audio Unit properties).
// Saved projects keep knob values by index: only ever append (FrostSuite SUITE.md rule 4). WHICH SOUND is not a knob: a
// project keeps it by the sound's id (src/sounds.hpp), and the window reads and sets it through kAbSoundProperty.
#pragma once
#include <cstdint>

enum AbParam : uint32_t { kAbVolume = 0, kAbBody, kAbBoom, kAbBright, kAbRing, kAbBuzz, kAbFinger, kAbSqueeze, kAbRelease, kAbPluck, kAbLate, kAbLife, kAbBendRange, kAbNumParams };
struct AbParamSpec { const char *name; float min, max, def; int unit; };   // unit: 0 a plain number, 1 dB, 2 seconds, 3 ms, 4 semitones
inline constexpr AbParamSpec kAbParams[kAbNumParams] = {
    {"Volume", -36, 12, 0, 1},
    {"Body", 0, 2, 1, 0},         // the wooden box: 0 none (the bare string) ... 1 the sound's own ... 2 twice its resonances
    {"Boom", -12, 12, 0, 1},      // the box's lowest resonance
    {"Bright", -1, 1, 0, 0},      // a thumb ... a pick
    {"Ring", 0.25f, 3, 1, 0},     // x how long a note rings
    {"Buzz", 0, 2, 1, 0},         // x the fret buzz of a hard pluck
    {"Finger", 0, 2, 1, 0},       // x the finger's scrape and the hand's knock on the top
    {"Squeeze", 0, 2, 0, 0},      // squeeze ADDED to the sound's own: 0 = as the sound is
    {"Release", 0.02f, 1, 0.06f, 2},
    {"Pluck", -1, 1, 0, 0},       // -1 by the bridge (thin) ... +1 over the sound hole (round)
    // appended 2026-11-25 (a review: every strike landed up to 12 ms late with no way to stop it, and the wheel did nothing)
    {"Late", 0, 30, 0, 3},        // each strike up to this many ms late, at random: 0 = on the grid
    {"Life", 0, 1, 1, 0},         // x the sound's strike-to-strike unevenness: 0 = every strike alike
    {"Bend", 0, 12, 2, 4},        // semitones the pitch wheel reaches either way
};

constexpr uint32_t kAbSoundProperty = 70500;   // read and written by the window: the sound's place in the list, a UInt32
constexpr uint32_t kAbLookProperty = 70501;    // read by the window ~30 times a second
struct AbLook { float key[128]; float level; int8_t string[128]; };   // each key's sound now (0..1), the whole plugin's (0..1), each key's string (0 G .. 3 E)

#define kAbViewFactoryClass "FrostAcousticBassViewFactory_1"
