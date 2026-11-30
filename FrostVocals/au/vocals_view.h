// What Frost: Vocals' window (au/VocalsView.mm) reads from the plugin (au/VocalsAU.cpp) besides its knobs.
#pragma once
#include <cstdint>

// the window's meters, read about 30 times a second (peaks are read-and-clear: the loudest sample since the last read)
constexpr uint32_t kVocalsMetersProperty = 70300;
struct VocalsMeters {
    float inPeak, outPeak;          // the voice coming in, the rack's output
    float voiced;                   // 1 while TUNE hears a note
    float heardMidi, sungMidi;      // the note TUNE heard and the note it sings out (MIDI, with cents as the fraction)
    float echoSeconds;              // the echo's repeat time at FL's tempo now
    float squeezeDb;                // how many dB COMPRESSOR is pushing the voice down (0 when it is off)
};
#define kVocalsBundleID "com.frostmilano.vocals"
// Objective-C class names live in one process-wide namespace: bump the suffix when the window changes
#define kVocalsViewFactoryClass "FrostVocalsViewFactory_3"
#define kTuneViewFactoryClass "FrostTuneViewFactory_3"
#define kDoubleViewFactoryClass "FrostVocalDoubleViewFactory_3"
#define kDeepViewFactoryClass "FrostDeepVoiceViewFactory_3"
