// The Audio Unit (v2): three sections in a row, the octave section (dry, -2, -1, +1, +2 levels, POLY/MONO; digital,
// src/octaver.hpp), the MXR Blue Box's fuzz and the MXR Phase 90, each with its own switch, and its own drawn window
// (au/PedalView.mm). Since 2026-11-22 the light engine (src/bluebox90.hpp: the circuits' numbers, no per-sample
// circuit solve) on the suite's pedal adapter (FrostSuite/kit/pedal_au.hpp); this file adds only the drawn window.
// Mono in (a stereo track is summed), the same signal out on every channel. One component: FrML/BBP9, factory
// PedalAUFactory, as before, so his saved FL projects open it.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/bluebox90.hpp"
#include "params.h"

namespace {

class PedalAU : public frost::PedalAU<bluebox90::Engine, bluebox90::kInfo> {
public:
    using frost::PedalAU<bluebox90::Engine, bluebox90::kInfo>::PedalAU;
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        return frost::PedalAU<bluebox90::Engine, bluebox90::kInfo>::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.pedalcircuits"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        return frost::PedalAU<bluebox90::Engine, bluebox90::kInfo>::GetProperty(id, scope, el, data);
    }
};

} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, PedalAU)
