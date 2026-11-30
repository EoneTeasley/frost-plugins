// FROST SAMPLER: what its two faces and their windows say to each other (private Audio Unit properties). One bundle,
// two plugins: FROST SAMPLER MIC (an effect, on the mic's mixer track: it records) and FROST SAMPLER (an instrument: it
// plays what was recorded, with Frost Acoustic's engine). FL sends a mic's sound to mixer tracks only and notes to
// instrument channels only, so one plugin cannot do both.
#pragma once
#include <cstdint>
#include "../src/player.hpp"                      // the recorder, the player, the lists
#include "../../FrostAcoustic/au/ac_params.h"     // the player's knobs ARE Frost Acoustic's (kAcParams), by path

namespace frostsampler {

// ---- Frost Sampler Mic. The window and the plugin are one binary: the window asks for the plugin's Recorder and
// calls it inside frost::live::with (so the plugin cannot go away under the call).
constexpr uint32_t kMicRecorderProperty = 70310;   // read: Recorder *

// ---- Frost Sampler (the player)
// what the player's window draws
struct PlayerInfo {
    std::string name;          // the instrument being played ("" none yet)
    std::string words;         // "34 notes, 306 sounds" / "Reading its sounds..." / why it cannot play
    bool ready = false;
    int keysWithSound = 0;
    bool key[128] = {};        // which keys make a sound
    char kind[128] = {};       // 'n' note, 'x' extra, 'h' harmonic, 0 none
    bool recorded[128] = {};   // a key that IS a recording (a note's own pitch, an extra, a harmonic); the other note
                               // keys play the nearest recording, moved in pitch
    std::vector<std::string> extras;      // the RECORDED extras, "PALM MUTE E (C1)", in key order
    std::vector<std::string> harmonics;   // the recorded harmonics, "E3 (C7)"
    int extrasLast = -1, harmonicsLast = -1;   // the highest key each zone has a sound on (-1 none)
    std::vector<std::string> all;         // every instrument Frost Sampler has saved, newest first
    float level[128] = {};     // each key's loudest sound now (0..1)
};
struct PlayerDoor {            // what the window may call (each safe from the main thread)
    virtual PlayerInfo info() = 0;
    virtual void choose(const std::string &name) = 0;   // play another recorded instrument
    virtual void tap(int key, int velocity) = 0;         // a click on a key in the window (0 = let go)
    virtual ~PlayerDoor() = default;
};
constexpr uint32_t kPlayerDoorProperty = 70311;    // read: PlayerDoor *

}  // namespace frostsampler

#ifdef AUSDK_COMPONENT_ENTRY   // only where the Audio Unit SDK is in (the two faces' .cpp files)
namespace frostsampler {
// What both faces answer about their window and their one private pointer, written once for the two of them.
// size(): GetPropertyInfo's answer for the window's class and for `mine`; false = not one of those two.
inline bool doorSize(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitPropertyID mine, UInt32 &size, bool &writable) {
    if (scope != kAudioUnitScope_Global || (id != kAudioUnitProperty_CocoaUI && id != mine)) return false;
    size = id == mine ? sizeof(void *) : sizeof(AudioUnitCocoaViewInfo); writable = false;
    return true;
}
// GetProperty's answer for the window's class: this bundle, and the factory class named
inline OSStatus windowClass(void *data, const char *factoryClass) {
    CFBundleRef bundle = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostsampler"));
    if (!bundle) return kAudioUnitErr_InvalidProperty;
    AudioUnitCocoaViewInfo *v = static_cast<AudioUnitCocoaViewInfo *>(data);
    v->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(bundle);
    v->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, factoryClass, kCFStringEncodingUTF8);
    return noErr;
}
// a string kept in, and read back from, a saved project's state (ClassInfo) under `key`
inline void keepText(CFPropertyListRef *state, CFStringRef key, const std::string &text) {
    if (!state || !*state || CFGetTypeID(*state) != CFDictionaryGetTypeID()) return;
    CFMutableDictionaryRef mine = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)*state);
    if (CFStringRef s = CFStringCreateWithCString(nullptr, text.c_str(), kCFStringEncodingUTF8)) { CFDictionarySetValue(mine, key, s); CFRelease(s); }
    CFRelease(*state); *state = mine;
}
inline std::string keptText(CFPropertyListRef state, CFStringRef key) {
    char text[512] = "";
    if (state && CFGetTypeID(state) == CFDictionaryGetTypeID())
        if (CFStringRef s = (CFStringRef)CFDictionaryGetValue((CFDictionaryRef)state, key); s && CFGetTypeID(s) == CFStringGetTypeID()) CFStringGetCString(s, text, sizeof text, kCFStringEncodingUTF8);
    return text;
}
}  // namespace frostsampler
#endif

#define kFsMicViewFactoryClass "FrostSamplerMicViewFactory_1"
#define kFsPlayerViewFactoryClass "FrostSamplerViewFactory_1"
