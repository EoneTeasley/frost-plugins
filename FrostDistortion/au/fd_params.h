// FROST DISTORTION's controls, shared by the audio side (DistortionAU.cpp) and the drawn window (DistortionView.mm).
// The order is the saved order: a project FL saved keeps its knobs by these numbers, so new controls go at the END
// (and new MODE values too: 8..11 were added 2026-11-20 after 0..7).
#pragma once
#include <cstdint>

enum {
    fdDrive = 0,    // how wrecked, 0..100 %
    fdTone,         // dark .. bright tilt around 800 Hz, 50 = flat
    fdWet,          // DISTORTED: the distorted sound's level, 0..100 %
    fdDry,          // CLEAN: the untouched sound mixed in, 0..100 %
    fdOut,          // OUTPUT, -12..+12 dB
    fdMode,         // 0 SOFT 1 TUBE 2 TAPE 3 CLIP 4 FUZZ 5 FLIP 6 BITS 7 RATE 8 GLUE 9 DIODE 10 FOLD 11 CRUSH
    fdAuto,         // AUTO LEVEL: turning DRIVE up does not make it louder
    fdBias,         // BIAS: how lopsided the curve is, 0..100 %
    fdLows,         // CLEAN LOWS: below 5..400 Hz the sound goes round the distortion, 0 = off
    fdHighCut,      // HIGH CUT: low-pass on the distorted sound, 20 kHz .. 1.5 kHz, 0 = off
    fdNumParams
};

struct FdParamSpec { const char *name; float min, max, def; int kind; };   // kind 0 percent, 1 dB, 2 list, 3 on/off

static const FdParamSpec kFdParams[fdNumParams] = {
    {"Drive", 0, 100, 40, 0},
    {"Tone", 0, 100, 50, 0},
    {"Distorted", 0, 100, 100, 0},
    {"Clean", 0, 100, 0, 0},
    {"Output", -12, 12, 0, 1},
    {"Mode", 0, 11, 0, 2},
    {"Auto level", 0, 1, 1, 3},
    {"Bias", 0, 100, 0, 0},
    {"Clean lows", 0, 100, 0, 0},
    {"High cut", 0, 100, 0, 0},
};

constexpr int kFdModes = 12;
static const char *kFdModeNames[kFdModes] = {"Soft", "Tube", "Tape", "Clip", "Fuzz", "Flip", "Bits", "Rate",
                                             "Glue", "Diode", "Fold", "Crush"};

// STARTING POINTS: named settings that set every control at once. They are also the plugin's factory presets (FL's
// preset menu). Values in the controls' own units, in the order above.
struct FdPreset { const char *name; float v[fdNumParams]; };
static const FdPreset kFdPresets[] = {
    //                    drive tone wet  dry  out mode auto bias lows high
    {"FROST DEFAULT",    {40,   50,  100, 0,   0,  0,   1,   0,   0,   0}},
    {"808 GRIT",         {55,   55,  100, 0,   0,  1,   1,   20,  50,  20}},
    {"808 GROWL",        {80,   45,  100, 0,   0,  4,   1,   0,   55,  40}},
    {"DRUM SMASH",       {70,   55,  75,  45,  0,  3,   1,   0,   0,   15}},
    {"VOCAL CRUNCH",     {40,   60,  55,  60,  0,  2,   1,   10,  30,  25}},
    {"BUS GLUE",         {35,   50,  100, 0,   0,  8,   1,   15,  0,   0}},
    {"GUITAR FUZZ",      {85,   60,  100, 0,   0,  4,   1,   30,  0,   35}},
    {"BROKEN SPEAKER",   {75,   70,  100, 0,   0,  9,   1,   50,  60,  55}},
    {"SYNTH FOLD",       {55,   50,  100, 0,   0,  10,  1,   0,   0,   20}},
    {"OCTAVE UP",        {70,   55,  100, 0,   0,  5,   1,   0,   0,   20}},
    {"LO-FI SAMPLER",    {55,   40,  100, 0,   0,  11,  1,   0,   0,   50}},
    {"8-BIT",            {80,   60,  100, 0,   0,  6,   1,   0,   0,   0}},
};
constexpr int kFdPresetCount = sizeof(kFdPresets) / sizeof(kFdPresets[0]);

// private properties the window reads ~30 times a second
enum { kFdLevelProperty = 64000,    // Float32: the output's loudness 0..1, for the picture's shake
       kFdScopeProperty = 64001 };  // FdScope: the waveform, the peak since the last read, and the CLIP count
constexpr int kFdScopeN = 2048;
struct FdScope { float clean[kFdScopeN]; float out[kFdScopeN]; float peak; uint32_t clips; };

// Objective-C class names live in one process-wide namespace: unique to this plugin and version (bump the suffix
// when the window changes; a host that loaded one must not get it back).
#define kFdViewFactoryClass "FrostDistortionViewFactory_4"

// A host may keep the window after it frees the plugin (FL did when switching songs, 2026-11-20: a bus error on its main
// thread, found by Frost Trap). The window calls the plugin only through frost::live::with (FrostSuite/kit/live_au.hpp),
// which runs f only while that instance is alive (and holds it alive while f runs); the plugin tells its windows when it goes.
