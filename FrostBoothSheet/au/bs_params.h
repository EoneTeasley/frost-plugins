// FROST BOOTH SHEET's controls, shared by the audio side (BoothSheetAU.cpp) and the drawn window (BoothSheetView.mm).
// They are where you are on the sheet, so FL saves the session's progress with the project. The order is the saved
// order: new controls go at the END.
#pragma once
#include <cstdint>
#include "../src/booth_sheet.hpp"

enum {
    bsLine = 0,   // the line being recorded (0-based; kLineCount = the sheet is finished)
    bsTake,       // takes done on that line
    bsListen,     // LISTEN: count takes from the mic by itself (off: only the buttons move it)
    bsNumParams
};

struct BsParamSpec { const char *name; float min, max, def; int kind; };   // kind 2 a number, 3 on/off

static const BsParamSpec kBsParams[bsNumParams] = {
    {"Line", 0, (float)boothsheet::kLineCount, 0, 2},
    {"Take", 0, (float)boothsheet::kMaxTakes, 0, 2},
    {"Listen", 0, 1, 1, 3},
};

// private property the window reads ~30 times a second: hits, levels and the newest pitch
constexpr uint32_t kBsReadingProperty = 70230;
struct BsReading {
    uint32_t hits;      // hits found so far
    float lastPeakDb;   // the newest hit's peak
    float levelDb;      // input meter
    float hz;           // pitch finder: the note ringing now (0 = none)
    float clarity;
    int32_t state;      // 0 nothing, 1 a note now, 2 the last note, held
};

#define kBsViewFactoryClass "FrostBoothSheetViewFactory_1"
