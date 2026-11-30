// FROST TUNER's controls, shared by the audio side (TunerAU.cpp) and the drawn window (TunerView.mm).
// The order is the saved order: new controls go at the END, and new INSTRUMENT values too.
#pragma once
#include <cstdint>
#include <functional>

enum {
    ftInstrument = 0,   // 0 CHROMATIC 1 BAJO SEXTO 2 BAJO QUINTO 3 BAJO SEXTO SOLO 4 BASS 4 5 BASS 5 6 BANJO 7 GUITAR 8 BANJO LOW A
    ftRefA,             // the A the tuner is tuned to, 430..450 Hz
    ftMute,             // MUTE: no sound comes out while you tune
    ftNumParams
};

struct FtParamSpec { const char *name; float min, max, def; int kind; };   // kind 0 Hz, 2 list, 3 on/off

static const FtParamSpec kFtParams[ftNumParams] = {
    {"Instrument", 0, 8, 1, 2},
    {"A =", 430, 450, 440, 0},
    {"Mute", 0, 1, 0, 3},
};

// private property the window reads ~30 times a second: the newest pitch
constexpr uint32_t kFtReadingProperty = 70210;
struct FtReading { float hz, clarity, rmsDb; int32_t state; };   // state 0 nothing, 1 a note now, 2 the last note, held

#define kFtViewFactoryClass "FrostTunerViewFactory_1"

// the window calls the plugin only while it is alive, through frost::live::with (FrostSuite/kit/live_au.hpp); the
// plugin tells the windows when it goes
