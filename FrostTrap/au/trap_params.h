// Frost Trap's controls, as the AU (and FL's automation) sees them. NEW CONTROLS GO AT THE END: a saved project
// stores them by number.
#pragma once
#include "../src/trap_library.h"
#include <cstdio>
#include "../src/trap_kit.hpp"           // trap::kDrumTypes, and the Frost 808 engine through it

enum {
    tpPattern = 0,      // which rhythm (0 .. kTrapNumPatterns-1)
    tpPlay,             // 1 = play the rhythm whenever FL's song plays
    tpSwing,            // 0..1
    tpKey,              // the 808's key, 0 = C .. 11 = B
    tpMaster,           // 0..1
    tpDrive,            // 0..1, the whole kit into a soft clip
    tpLaneBase,         // then per drum: TUNE, DECAY, LEVEL, PAN, DRIVE
};
enum { tlTune, tlDecay, tlLevel, tlPan, tlDrive, kTrapLaneParams };
constexpr int kTrapNumDrums = kTrapNumLanes - 1;     // the 808 lane has no kit controls (the Frost 808 engine plays it)
// after the drums (new controls only ever go on the end): the 808, played by the Frost 808 engine
constexpr int tp808Sound = tpLaneBase + kTrapNumDrums * kTrapLaneParams;   // f808::kPresets index
constexpr int tp808Level = tp808Sound + 1;                                 // 0..1
constexpr int tpTypeBase = tp808Level + 1;                                // then per drum: which made-in-code sound (trap::kDrumTypes)
// (2026-11-23, "the plugin does not auto switch to those sounds") then per drum, and last the 808: 1 = play the record's
// own sound when the rhythm is one taken from a record. Picking a record rhythm turns them all on; choosing a drum's sound
// (or the 808's) in the window turns that one off.
constexpr int tpRecordBase = tpTypeBase + kTrapNumDrums;
constexpr int tpRecord808 = tpRecordBase + kTrapNumDrums;
constexpr int kTrapNumParams = tpRecord808 + 1;
inline int laneParam(int lane, int which) { return tpLaneBase + lane * kTrapLaneParams + which; }

static const char *const kTrapKeyNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
// a little mix so the drums sit like a trap beat out of the box (level 0..1)
static const float kTrapDefaultLevel[kTrapNumDrums] = {0.95f, 0.8f, 0.85f, 0.7f, 0.55f, 0.5f, 0.6f, 0.45f, 0.45f, 0.75f, 0.75f, 0.75f, 0.35f};
static const float kTrapDefaultPan[kTrapNumDrums] = {0.5f, 0.5f, 0.5f, 0.42f, 0.56f, 0.6f, 0.38f, 0.5f, 0.62f, 0.4f, 0.6f, 0.47f, 0.66f};

struct TrapParamSpec { const char *name; float min, max, def; int kind; };   // kind: 0 number, 1 toggle, 2 list
inline TrapParamSpec trapParamSpec(int id) {
    static char names[kTrapNumParams][48];
    switch (id) {
        case tpPattern: return {"Rhythm", 0, (float)(kTrapNumPatterns - 1), 0, 2};
        case tpPlay: return {"Play with song", 0, 1, 1, 1};
        case tpSwing: return {"Swing", 0, 1, 0, 0};
        case tpKey: return {"808 key", 0, 11, (float)(kTrapPatterns[0].root % 12), 2};   // the first rhythm in its own key (a record one: Look At Me!, F)
        case tpMaster: return {"Master", 0, 1, 0.65f, 0};
        case tpDrive: return {"Kit drive", 0, 1, 0, 0};
        case tp808Sound: return {"808 sound", 0, (float)(f808::kNumPresets - 1), 0, 2};
        case tp808Level: return {"808 level", 0, 1, 0.6f, 0};
    }
    if (id == tpRecord808) return {"808 from record", 0, 1, 1, 1};
    if (id >= tpRecordBase) { int l = id - tpRecordBase; snprintf(names[id], sizeof names[id], "%s from record", kTrapLaneNames[l]); return {names[id], 0, 1, 1, 1}; }
    if (id >= tpTypeBase) { int l = id - tpTypeBase; snprintf(names[id], sizeof names[id], "%s sound", kTrapLaneNames[l]);
        return {names[id], 0, (float)(trap::kDrumTypes[l].n - 1), 0, 2}; }
    int l = (id - tpLaneBase) / kTrapLaneParams, w = (id - tpLaneBase) % kTrapLaneParams;
    static const char *what[kTrapLaneParams] = {"tune", "decay", "level", "pan", "drive"};
    snprintf(names[id], sizeof names[id], "%s %s", kTrapLaneNames[l], what[w]);
    switch (w) {
        case tlTune: return {names[id], -24, 24, 0, 0};
        case tlDecay: return {names[id], 0.25f, 4, 1, 0};
        case tlLevel: return {names[id], 0, 1, kTrapDefaultLevel[l], 0};
        case tlPan: return {names[id], 0, 1, kTrapDefaultPan[l], 0};
        default: return {names[id], 0, 1, 0, 0};
    }
}

// what the window reads from the plugin, many times a second
enum { kTrapProperty_State = 64200, kTrapProperty_Sample = 64201, kTrapProperty_Audition = 64202, kTrapProperty_Bounce = 64203, kTrapProperty_SendToken = 64204,
       kTrapProperty_Record = 64205 };
// for the window: which drums (bit per lane) of the current rhythm have a sound cut from its record, and whether its 808 does
struct TrapRecordInfo { unsigned laneMask; int bass; };
struct TrapState { double beat; float bpm; int playing; float meters[kTrapNumDrums]; float meter808; };
struct TrapSampleSlot { int lane; char path[1024]; };    // path "" = back to the made-in-code drum
struct TrapAudition { int lane; float vel; };
// SEND TO FL: bounce the rhythm as it sounds now, only the instruments in laneMask (bit per lane, bit 13 the 808), one
// loop at bpm, to a WAV at path; and the marker the send writes into the saved state to find this Frost Trap in the song
struct TrapBounce { unsigned laneMask; float bpm; char path[1024]; };
struct TrapSendToken { char token[64]; };
#define kTrapViewFactoryClass "FrostTrapViewFactory_1"

#include <functional>
// The window and the plugin are one binary. FL can free the plugin while it still holds the window (FL crashed switching
// songs with Frost Trap's window open, 2026-11-20; tools/close_check.mm): the guard is the suite's frost::live
// (FrostSuite/kit/live_au.hpp), used by TrapAU.cpp (born/gone) and TrapView.mm (with/onGone).
