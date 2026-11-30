// Audio Unit (v2) effect for FL Studio: FROST DISTORTION (src/frost_distortion.hpp). Its own bundle
// (FrostDistortion.component, FrML/FDst). Mono or stereo. 39 samples of latency (the 8x oversampling's filters),
// reported to the host so FL lines it up; the CLEAN signal is delayed by the same amount inside, so the two blend
// without combing.
// Health log: ~/Library/Logs/FrostPedals/FrostDistortion.log, rewritten every 5 s while it runs.
#include "AudioUnitSDK.h"
#include "../src/frost_distortion.hpp"
#include "fd_params.h"
#include "health.hpp"
#include "../../FrostSuite/kit/live_au.hpp"   // the suite's is-the-plugin-alive guard (born/gone; the window calls through with)
#include "../../FrostSuite/kit/au_effect.hpp"  // the suite's AU pieces: parameter info, channel table, stereo pointers, presets
#include <memory>
#include <cstring>

namespace {

class DistortionAU : public ausdk::AUEffectBase {
public:
    explicit DistortionAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        Globals()->UseIndexedParameters(fdNumParams);
        for (int i = 0; i < fdNumParams; i++) SetParameter(i, kFdParams[i].def);
        frost::live::born(GetComponentInstance());   // pins the binary too
    }
    ~DistortionAU() override {
        void *me = GetComponentInstance();
        frost::live::gone(me);   // waits for a window call in flight, then tells the windows
    }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        nIn = (int)Input(0).GetStreamFormat().mChannelsPerFrame;
        nOut = (int)Output(0).GetStreamFormat().mChannelsPerFrame;
        engine = std::make_unique<frostdist::Engine>();
        knobs();
        engine->prepare(GetSampleRate(), std::min(2, std::max(1, nOut)));
        engine->setInputChannels(std::min(2, std::max(1, nIn)));
        health.start(GetSampleRate(), GetMaxFramesPerSlice());
        return noErr;
    }
    void Cleanup() override { health.stop(); engine.reset(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override {
        if (engine) { engine->clear(); knobs(); engine->snapSmoothers(); }
        return AUEffectBase::Reset(s, e);
    }
    Float64 GetLatency() override { return frostdist::Engine::latency() / GetSampleRate(); }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return 0.05; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return frost::au::monoStereoChannels(out); }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)fdNumParams) return kAudioUnitErr_InvalidParameter;
        const FdParamSpec &p = kFdParams[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def,
                             p.kind == 0 ? kAudioUnitParameterUnit_Percent : p.kind == 1 ? kAudioUnitParameterUnit_Decibels
                           : p.kind == 2 ? kAudioUnitParameterUnit_Indexed : kAudioUnitParameterUnit_Boolean);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || id != fdMode) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        CFStringRef s[kFdModes];
        for (int i = 0; i < kFdModes; i++) s[i] = CFStringCreateWithCString(nullptr, kFdModeNames[i], kCFStringEncodingUTF8);
        *out = CFArrayCreate(nullptr, (const void **)s, kFdModes, &kCFTypeArrayCallBacks);
        for (auto x : s) CFRelease(x);
        return noErr;
    }

    // the drawn window lives in this same bundle (au/DistortionView.mm); the level is for its picture
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kFdLevelProperty) { size = sizeof(Float32); writable = false; return noErr; }
            if (id == kFdScopeProperty) { size = sizeof(FdScope); writable = false; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostdistortion"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kFdViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kFdLevelProperty) {
            *static_cast<Float32 *>(data) = engine ? engine->level.load(std::memory_order_relaxed) : 0.f;
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kFdScopeProperty) {   // the window's waveform, peak and CLIP count
            auto *sc = static_cast<FdScope *>(data);
            if (!engine) { memset(sc, 0, sizeof(FdScope)); return noErr; }
            engine->copyScope(sc->clean, sc->out, kFdScopeN);
            sc->peak = engine->peak.exchange(0.f, std::memory_order_relaxed);
            sc->clips = engine->clips.load(std::memory_order_relaxed);
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    // STARTING POINTS are the factory presets: FL's preset menu lists them, and the window's arrows step through them
    OSStatus GetPresets(CFArrayRef *out) const override {
        return frost::au::factoryPresets(kFdPresets, kFdPresetCount, &FdPreset::name, out);
    }
    OSStatus NewFactoryPresetSet(const AUPreset &np) override {
        int i = (int)np.presetNumber;
        if (i < 0 || i >= kFdPresetCount) return kAudioUnitErr_InvalidPropertyValue;
        for (int k = 0; k < fdNumParams; k++) SetParameter(k, kFdPresets[i].v[k]);
        SetAFactoryPresetAsCurrent(np);
        PropertyChanged(kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0);
        return noErr;
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!engine) return kAudioUnitErr_Uninitialized;
        uint64_t t0 = health.begin();
        knobs();
        if (!frost::au::processStereo(in, out, [&](const float **ip, float **op) { engine->process(ip, op, (int)n); })) return noErr;
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }

private:
    void knobs() {
        frostdist::Params &p = engine->p;
        p.drive = GetParameter(fdDrive) / 100.f; p.tone = GetParameter(fdTone) / 100.f;
        p.wet = GetParameter(fdWet) / 100.f; p.dry = GetParameter(fdDry) / 100.f;
        p.outDb = GetParameter(fdOut);
        p.mode = std::clamp((int)lroundf(GetParameter(fdMode)), 0, kFdModes - 1);
        p.autoLevel = GetParameter(fdAuto) >= 0.5f;
        p.bias = GetParameter(fdBias) / 100.f; p.lows = GetParameter(fdLows) / 100.f;
        p.highCut = GetParameter(fdHighCut) / 100.f;
    }
    std::unique_ptr<frostdist::Engine> engine;
    int nIn = 2, nOut = 2;
    HealthLog health{"Frost: Frost Distortion", "FrostDistortion"};
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, DistortionAU)
