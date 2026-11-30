// Audio Unit (v2) effect for FL Studio: FROST TUNER (src/frost_tuner.hpp). Its own bundle (FrostTuner.component,
// aufx FTun FrML). The sound passes through untouched (or not at all with MUTE on); the audio thread only copies it
// into the pitch finder's ring. The finding happens when the window asks (~30 times a second, on the main thread),
// so a tuner with its window closed costs nothing but the copy.
#include "AudioUnitSDK.h"
#include "../src/frost_tuner.hpp"
#include "ft_params.h"
#include "../../FrostSuite/kit/live_au.hpp"
#include <memory>
#include <cstring>
#include <mach/mach_time.h>

static double nowSeconds() {
    static mach_timebase_info_data_t tb; if (!tb.denom) mach_timebase_info(&tb);
    return (double)mach_absolute_time() * tb.numer / tb.denom * 1e-9;
}

namespace {

class TunerAU : public ausdk::AUEffectBase {
public:
    explicit TunerAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        Globals()->UseIndexedParameters(ftNumParams);
        for (int i = 0; i < ftNumParams; i++) SetParameter(i, kFtParams[i].def);
        frost::live::born(GetComponentInstance());   // pins the binary; the window calls only while alive
    }
    ~TunerAU() override { frost::live::gone(GetComponentInstance()); }   // waits for a window call in flight, tells the windows

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        std::lock_guard<std::mutex> g(readLock);
        finder = std::make_unique<frosttune::Analyser>();
        finder->prepare(GetSampleRate());
        tracker = frosttune::Tracker();
        return noErr;
    }
    void Cleanup() override { std::lock_guard<std::mutex> g(readLock); finder.reset(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { return AUEffectBase::Reset(s, e); }
    Float64 GetLatency() override { return 0; }
    Float64 GetTailTime() override { return 0; }
    bool SupportsTail() override { return true; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override {
        static const AUChannelInfo io[] = {{1, 1}, {1, 2}, {2, 2}};
        if (out) *out = io;
        return 3;
    }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)ftNumParams) return kAudioUnitErr_InvalidParameter;
        const FtParamSpec &p = kFtParams[id];
        info.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable;
        info.unit = p.kind == 0 ? kAudioUnitParameterUnit_Hertz : p.kind == 2 ? kAudioUnitParameterUnit_Indexed : kAudioUnitParameterUnit_Boolean;
        info.minValue = p.min; info.maxValue = p.max; info.defaultValue = p.def;
        ausdk::AUBase::FillInParameterName(info, CFStringCreateWithCString(nullptr, p.name, kCFStringEncodingUTF8), true);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || id != ftInstrument) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        CFStringRef s[frosttune::kInstrumentCount];
        for (int i = 0; i < frosttune::kInstrumentCount; i++) s[i] = CFStringCreateWithCString(nullptr, frosttune::kInstruments[i].name, kCFStringEncodingUTF8);
        *out = CFArrayCreate(nullptr, (const void **)s, frosttune::kInstrumentCount, &kCFTypeArrayCallBacks);
        for (auto x : s) CFRelease(x);
        return noErr;
    }

    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kFtReadingProperty) { size = sizeof(FtReading); writable = false; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frosttuner"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kFtViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kFtReadingProperty) {   // the pitch finder runs here, on the asker's thread
            auto *r = static_cast<FtReading *>(data);
            std::lock_guard<std::mutex> g(readLock);
            if (!finder) { *r = {0, 0, -120, 0}; return noErr; }
            auto o = tracker.update(finder->analyse(), nowSeconds());
            *r = {o.hz, o.clarity, o.rmsDb, o.pitched ? 1 : o.held ? 2 : 0};
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!finder) return kAudioUnitErr_Uninitialized;
        UInt32 ni = in.mNumberBuffers, no = out.mNumberBuffers;
        if (!ni || !no) return noErr;
        const float *a = static_cast<const float *>(in.mBuffers[0].mData);
        const float *b = ni > 1 ? static_cast<const float *>(in.mBuffers[1].mData) : nullptr;
        if (a) finder->push(a, b, (int)n);
        bool mute = GetParameter(ftMute) >= 0.5f;
        for (UInt32 c = 0; c < no; c++) {
            float *o = static_cast<float *>(out.mBuffers[c].mData);
            const float *s = static_cast<const float *>(in.mBuffers[std::min(c, ni - 1)].mData);
            if (!o) continue;
            if (mute || !s) memset(o, 0, n * sizeof(float));
            else if (o != s) memcpy(o, s, n * sizeof(float));
        }
        if (mute) flags |= kAudioUnitRenderAction_OutputIsSilence; else flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    std::unique_ptr<frosttune::Analyser> finder;
    frosttune::Tracker tracker;
    std::mutex readLock;
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, TunerAU)
