// FROST COMPRESSOR's controls, shared by the audio side (CompAU.cpp) and the drawn window (CompView.mm).
// New controls go at the END: a saved FL project keeps each value by its number.
#pragma once

enum {
    kpMode = 0,      // CLEAN, VOCAL, PUNCH, GLUE
    kpThreshold,     // dBFS
    kpRatio,         // 1..20 : 1
    kpAttack,        // ms (time constant)
    kpRelease,       // ms (time constant)
    kpMakeup,        // dB
    kpMix,           // % squeezed (the rest untouched)
    kpOutput,        // dB
    kpAutoGain,      // on/off
    kpCeiling,       // on/off: never past -0.1 dBFS
    kpSidechain,     // on/off: the second input (another FL track) drives it
    kpScLowCut,      // Hz, 0 = off
    kpLookahead,     // on/off: 5 ms
    kpBands,         // on/off: lows / mids / highs
    kpSplitLow,      // Hz
    kpSplitHigh,     // Hz
    kpSqueezeLow,    // %
    kpSqueezeMid,    // %
    kpSqueezeHigh,   // %
    kpTarget,        // what is it on: 808, KICK, VOCAL, GUITAR/BASS, DRUMS
    kpHit,           // %: turning it sets mode, threshold, ratio, attack, release, makeup (and mix for drums)
    kpNumParams
};

enum CompUnit { cuIndexed, cuDb, cuRatio, cuMs, cuPercent, cuToggle, cuHz };
struct CompParamSpec { const char *name; float min, max, def; CompUnit unit; };

static const CompParamSpec kCompParams[kpNumParams] = {
    {"Mode", 0, 3, 0, cuIndexed},
    {"Threshold", -60, 0, -18, cuDb},
    {"Ratio", 1, 20, 4, cuRatio},
    {"Attack", 0.1f, 200, 10, cuMs},
    {"Release", 5, 3000, 120, cuMs},
    {"Makeup", -12, 24, 0, cuDb},
    {"Mix", 0, 100, 100, cuPercent},
    {"Output", -24, 12, 0, cuDb},
    {"Auto gain", 0, 1, 0, cuToggle},
    {"Ceiling", 0, 1, 1, cuToggle},
    {"Sidechain", 0, 1, 0, cuToggle},
    {"Sidechain low cut", 0, 500, 0, cuHz},
    {"Lookahead", 0, 1, 0, cuToggle},
    {"Bands", 0, 1, 0, cuToggle},
    {"Split low", 30, 1000, 150, cuHz},
    {"Split high", 500, 12000, 2500, cuHz},
    {"Squeeze low", 0, 200, 100, cuPercent},
    {"Squeeze mid", 0, 200, 100, cuPercent},
    {"Squeeze high", 0, 200, 100, cuPercent},
    {"What is it on", 0, 4, 0, cuIndexed},
    {"Hit", 0, 100, 0, cuPercent},
};

// The live picture the plugin hands its window (a private property): the newest 800 columns, 100 a second.
enum { kCompProperty_Scope = 64100 };
enum { kCompScopeColumns = 800 };
struct CompScopeColumn { float inPeak, outPeak, gr, grBand[3]; };
struct CompScope {
    unsigned long long written;            // columns ever written; the newest is cols[(written - 1) % N]
    CompScopeColumn cols[kCompScopeColumns];
    float grNow, autoGainDb;               // gain reduction this moment, what AUTO GAIN is adding
    float sampleRate;
    int sidechainConnected;                // the host feeds the second input
};

// Objective-C class names live in one process-wide namespace: bump the suffix when the window changes.
#define kCompViewFactoryClass "FrostCompressorViewFactory_1"
