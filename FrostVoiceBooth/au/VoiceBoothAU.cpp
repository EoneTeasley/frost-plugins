// Audio Unit (v2) effect for FL Studio: FROST VOICE BOOTH. Its own bundle (FrostVoiceBooth.component, aufx FVBo FrML).
// Put it on the mixer track you record on: the sound passes through untouched, and while the booth's page (in the plugin's
// window) is recording, the track is written to a take by src/take_recorder.hpp. The window sends the take to the booth.
#include "AudioUnitSDK.h"
#include "../src/take_recorder.hpp"
#include "vb_params.h"
#include "../../FrostSuite/kit/au_effect.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include <memory>
#include <cstring>

namespace {

std::string tempFolder() {
    const char *t = getenv("TMPDIR");
    std::string d = t && *t ? t : "/tmp";
    while (d.size() > 1 && d.back() == '/') d.pop_back();
    return d;
}

class VoiceBoothAU : public ausdk::AUEffectBase {
public:
    explicit VoiceBoothAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false), recorder(tempFolder()) {
        CreateElements();
        Globals()->UseIndexedParameters(0);
        frost::live::born(GetComponentInstance());
    }
    ~VoiceBoothAU() override {
        recorder.stop("the plugin was taken off the track");
        frost::live::gone(GetComponentInstance());
    }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        recorder.prepare(GetSampleRate());
        return noErr;
    }
    Float64 GetLatency() override { return 0; }
    Float64 GetTailTime() override { return 0; }
    bool SupportsTail() override { return true; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return frost::au::monoStereoChannels(out); }

    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kVbStatusProperty) { size = sizeof(VbStatus); writable = false; return noErr; }
            if (id == kVbCommandProperty) { size = sizeof(uint32_t); writable = true; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostvoicebooth"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kVbViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kVbStatusProperty) {
            auto *o = static_cast<VbStatus *>(data);
            auto s = recorder.status();
            memset(o, 0, sizeof *o);
            o->state = (int32_t)s.state; o->channels = s.channels; o->seconds = s.seconds; o->peak = s.peak;
            o->level = recorder.takeLevel(); o->sinceAudio = recorder.sinceAudio(); o->dropped = s.dropped;
            strlcpy(o->path, s.path.c_str(), sizeof o->path);
            strlcpy(o->why, (s.why.empty() ? lastWhy : s.why).c_str(), sizeof o->why);
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }
    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, const void *data, UInt32 size) override {
        if (scope == kAudioUnitScope_Global && id == kVbCommandProperty) {
            if (size < sizeof(uint32_t)) return kAudioUnitErr_InvalidPropertyValue;
            uint32_t c = *static_cast<const uint32_t *>(data);
            if (c == kVbStart) { lastWhy.clear(); return recorder.start(lastWhy) ? noErr : kAudioUnitErr_FailedInitialization; }
            if (c == kVbStop) { recorder.stop(); return noErr; }
            if (c == kVbClear) { recorder.clear(); return noErr; }
            return kAudioUnitErr_InvalidPropertyValue;
        }
        return AUEffectBase::SetProperty(id, scope, el, data, size);
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        const float *ip[2]; float *op[2];
        if (!frost::au::stereoPointers(in, out, ip, op)) return noErr;
        if (ip[0]) recorder.process(ip[0], in.mNumberBuffers > 1 ? ip[1] : nullptr, (int)n);
        for (UInt32 c = 0; c < std::min<UInt32>(2, out.mNumberBuffers); c++)
            if (op[c] && ip[c] && op[c] != ip[c]) memcpy(op[c], ip[c], n * sizeof(float));
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    voicebooth::TakeRecorder recorder;
    std::string lastWhy;
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, VoiceBoothAU)
