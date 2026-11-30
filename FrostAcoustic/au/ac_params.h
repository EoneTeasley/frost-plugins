// FROST ACOUSTIC: its knobs, and what the window and the audio side say to each other (private Audio Unit properties).
// Saved projects keep knob values by index: only ever append (FrostSuite SUITE.md rule 4).
#pragma once
#include <cstdint>

enum AcParam : uint32_t { kAcVolume = 0, kAcRelease, kAcVelocity, kAcLetRing, kAcInTune, kAcNumParams };
struct AcParamSpec { const char *name; float min, max, def; int unit; };   // unit: 0 generic, 1 dB, 2 seconds, 3 on/off
inline constexpr AcParamSpec kAcParams[kAcNumParams] = {
    {"Volume", -36, 12, 0, 1},
    {"Release", 0.02f, 3, 0.35f, 2},
    {"Velocity", 0, 1, 0.5f, 0},
    {"Let ring", 0, 1, 0, 3},
    {"In tune", 0, 1, 1, 3},      // each recording nudged onto its note (src/acoustic.hpp "tuning"); off: exactly as he recorded it
};

// read by the window: the body, whether its recordings have loaded, and what is on which key (JSON text, NUL-ended)
constexpr uint32_t kAcInfoProperty = 70250;
struct AcInfo { char json[8192]; };
// read by the window ~30 times a second: each key's loudest sound now, 0..1 (what lights a string)
constexpr uint32_t kAcLevelsProperty = 70251;
struct AcLevels { float key[128]; };

#define kAcViewFactoryClass "FrostAcousticViewFactory_1"
