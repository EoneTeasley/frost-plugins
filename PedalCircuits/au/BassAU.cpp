// Audio Unit (v2) effect for FL Studio: BASS MAKER (src/bassmaker.hpp), a guitar in, a bass guitar out.
// Its own bundle (FrostBassMaker.component, FrML/BsMk) so building it never reinstalls another pedal FL may have
// loaded. Mono in (a stereo track is summed), the same signal out on every channel. No latency.
// Since 2026-11-22 on the suite's pedal adapter (FrostSuite/kit/pedal_au.hpp): parameters, the health log
// (~/Library/Logs/FrostPedals/BassMaker.log) and the render loop are the adapter's; the footswitch crossfade is in the
// engine; this file adds only the drawn window (au/BassView.mm). Factory BassAUFactory, as before.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/bassmaker.hpp"
#include "bass_params.h"

namespace {

using Base = frost::PedalAU<bassmaker::Engine, bassmaker::kInfo>;
class BassAU : public Base {
public:
    using Base::Base;
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        return Base::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.bassmaker"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kBassViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        return Base::GetProperty(id, scope, el, data);
    }
};

} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, BassAU)
