// What Frost Cab's plugin (FrostCabAU.cpp), its window (CabView.mm) and its check (tools/cab_check.mm) share.
#pragma once
#define kCabBundleId "com.frostmilano.frostcab"
// Objective-C class names live in one process-wide namespace: unique to this plugin and version (bump the suffix when
// the window changes; a host that loaded one must not get it back). _2 = the stage window of 2026-11-22.
#define kCabViewFactoryClass "FrostCabViewFactory_2"
#define CAB_VIEW_CLASS FrostCabView_2
#define CAB_FACTORY_CLASS FrostCabViewFactory_2
enum { kCabLevelProperty = 64100 };   // Float32: the output's peak, falling, for the window's lamp

// The window's click areas, by kind (the check asks the window where each one is).
enum CabHotKind {
    kHotKnob,        // id = a parameter: drag, scroll, double-click
    kHotStep,        // id = an Indexed parameter, dir = -1 / +1
    kHotToggle,      // id = a Switch parameter
    kHotPreset,      // dir = -1 / +1
    kHotTheme,       // id = the theme
    kHotSelect,      // id = the piece: kPieceHead, kPieceCab, or a board pedal's index
    kHotAdd,         // the empty spot on the floor: puts the next pedal down
    kHotSwap,        // dir: the selected pedal for the next one not on the floor
    kHotTakeOff,     // the selected pedal off the floor
};
enum { kPieceHead = 1000, kPieceCab = 1001 };
// The smallest words the window draws, in points (he asked for readable words: "lots of the cab has unreadable text").
#define kCabMinTextPt 13.0
