// FROST ROOM's controls, shared by the audio side (RoomAU.cpp) and the drawn window (RoomView.mm).
// The order is the saved order: a project FL saved keeps its controls by these numbers, so new controls go at the END,
// and new TVs, consoles or players are added at the end of their lists (src/frost_room.hpp).
#pragma once
#include <cstdint>
#include "../src/frost_room.hpp"

enum {
    frTvOn = 0,     // the TV is on (click the TV)
    frTv,           // which TV (the arrows under it): 0 black & white .. 5 laptop, 6 old telephone, 7 radio
    frTvAmt,        // TV SPEAKER: how much of the TV's speaker, 0..100 %
    frConOn,        // the console is on (click it)
    frCon,          // which console: 0 NES .. 7 Xbox Series X
    frChipAmt,      // CONSOLE CHIP: how much of the console's chip, 0..100 %
    frPlOn,         // the player is on (click it)
    frPl,           // which player: 0 vinyl, 1 mixtape, 2 CD
    frWear,         // WEAR: how worn the record / tape / disc is, 0..100 %
    frMix,          // MIX: the room against the untouched sound, 0..100 %
    frOut,          // OUTPUT, -12..+12 dB
    frNumParams
};

struct FrParamSpec { const char *name; float min, max, def; int kind; };   // kind 0 percent, 1 dB, 2 list, 3 on/off

static const FrParamSpec kFrParams[frNumParams] = {
    {"TV on", 0, 1, 1, 3},
    {"TV", 0, froom::kTVs - 1, 3, 2},
    {"TV speaker", 0, 100, 100, 0},
    {"Console on", 0, 1, 1, 3},
    {"Console", 0, froom::kConsoles - 1, 5, 2},
    {"Console chip", 0, 100, 100, 0},
    {"Player on", 0, 1, 0, 3},
    {"Player", 0, froom::kPlayers - 1, 0, 2},
    {"Wear", 0, 100, 40, 0},
    {"Mix", 0, 100, 100, 0},
    {"Output", -12, 12, 0, 1},
};

// STARTING POINTS (FL's preset menu): whole rooms at once. Values in the controls' own units, in the order above.
struct FrPreset { const char *name; float v[frNumParams]; };
static const FrPreset kFrPresets[] = {
    //                         tvOn tv tvAmt conOn con chip plOn pl wear mix out
    {"FROST ROOM DEFAULT",    {1,   3, 100,  1,    5,  100, 0,   0, 40,  100, 0}},
    {"SATURDAY MORNING 96",   {1,   3, 100,  1,    4,  100, 0,   0, 40,  100, 0}},
    {"ARCADE 1987",           {1,   2, 100,  1,    0,  100, 0,   0, 40,  100, 0}},
    {"SNES ON GRANDMA'S TV",  {1,   1, 100,  1,    2,  100, 0,   0, 40,  100, 0}},
    {"GAME BOY UNDER THE COVERS", {1, 0, 60,  1,    1,  100, 0,   0, 40,  100, 0}},
    {"DORM ROOM 2003",        {1,   3, 80,   1,    6,  100, 1,   2, 20,  100, 0}},
    {"OLD RECORD",            {0,   3, 100,  0,    5,  100, 1,   0, 70,  100, 0}},
    {"ROAD TRIP MIXTAPE",     {0,   3, 100,  0,    5,  100, 1,   1, 65,  100, 0}},
    {"SKIPPING CD",           {0,   3, 100,  0,    5,  100, 1,   2, 90,  100, 0}},
    {"LAPTOP LO-FI",          {1,   5, 100,  0,    5,  100, 1,   0, 55,  100, 0}},
    {"OLD TELEPHONE",         {1,   6, 100,  0,    5,  100, 0,   0, 40,  100, 0}},   // FL's Old Telephone, through Frost EQ
    {"RADIO",                 {1,   7, 100,  0,    5,  100, 0,   0, 40,  100, 0}},   // FL's Radio, through Frost EQ
};
constexpr int kFrPresetCount = sizeof(kFrPresets) / sizeof(kFrPresets[0]);

// private properties the window reads ~30 times a second
enum { kFrLevelProperty = 64100,    // Float32: the output's loudness 0..1
       kFrScopeProperty = 64101 };  // FrScope: the newest output samples, for the TV screen
constexpr int kFrScopeN = 512;
struct FrScope { float s[kFrScopeN]; };

// Objective-C class names live in one process-wide namespace: unique to this plugin and version (bump the suffix
// when the window changes; a host that loaded one must not get it back).
#define kFrViewFactoryClass "FrostRoomViewFactory_2"

// A host may keep the window after it frees the plugin (FL did when switching songs, 2026-11-20, found by Frost Trap).
// The window calls the plugin only through frost::live::with (FrostSuite/kit/live_au.hpp), which runs f only while
// that instance is alive.
