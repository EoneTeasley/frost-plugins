#pragma once
// FROST SUITE: turns any pedal (kit/pedal.hpp contract) into an FL Audio Unit effect. Parameter names, ranges and
// defaults come from the pedal's own kParams, the health-log name from its kInfo: nothing is retyped here, so the
// plugin and every chain that holds the pedal can never disagree about what it is called or what its knobs are.
//
//   #include "../../FrostSuite/kit/pedal_au.hpp"
//   #include "../src/fuzzface.hpp"
//   FROST_PEDAL_AU(fuzzface)          // one line: the AU class + AUSDK_COMPONENT_ENTRY
//
// A pedal with its own drawn window (PedalCircuits/au/<Name>View.mm, built into the same bundle) uses instead
//   FROST_PEDAL_AU_WINDOW(fuzzface, "com.frostmilano.fuzzface", "FrostFuzzFaceViewFactory_2")
// which also hands FL the window (kAudioUnitProperty_CocoaUI: the bundle id, the view factory's class) and adds the
// footswitch: one more parameter, "On", after the pedal's own (index kInfo.paramCount, so saved projects keep every
// knob; a project saved before it opens with the pedal on). Off passes the dry signal; the change fades over 5 ms so
// it does not click. The engine never sees it and keeps running, so a tail is still there when it comes back on.
//
// Build against ../../FrostSuite/third_party/AudioUnitSDK (never a copy of the SDK).
#include "AudioUnitSDK.h"
#include "pedal.hpp"
#include "health.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace frost {

inline AudioUnitParameterUnit auUnit(Unit u) {
    switch (u) {
        case Unit::Percent: return kAudioUnitParameterUnit_Percent;
        case Unit::Decibels: return kAudioUnitParameterUnit_Decibels;
        case Unit::Hertz: return kAudioUnitParameterUnit_Hertz;
        case Unit::Milliseconds: return kAudioUnitParameterUnit_Milliseconds;
        case Unit::Seconds: return kAudioUnitParameterUnit_Seconds;
        case Unit::Switch: return kAudioUnitParameterUnit_Boolean;
        case Unit::Indexed: return kAudioUnitParameterUnit_Indexed;
        default: return kAudioUnitParameterUnit_Generic;
    }
}

inline constexpr Param kFootswitch = {"On", 0, 1, 1, Unit::Switch};   // FROST_PEDAL_AU_WINDOW's extra parameter

template <class Engine, const PedalInfo &Info, bool Footswitch = false>
class PedalAU : public ausdk::AUEffectBase {
    static constexpr std::size_t kCount = Info.paramCount + (Footswitch ? 1 : 0);
    static const Param &spec(std::size_t id) { return id < Info.paramCount ? Info.params[id] : kFootswitch; }
public:
    explicit PedalAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        Globals()->UseIndexedParameters((UInt32)kCount);
        for (std::size_t i = 0; i < kCount; i++) SetParameter((UInt32)i, spec(i).def);
    }
    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        engine = std::make_unique<Engine>();
        engine->prepare(GetSampleRate(), (int)GetMaxFramesPerSlice());
        pushAll();
        L.assign(GetMaxFramesPerSlice(), 0.f); R.assign(GetMaxFramesPerSlice(), 0.f);
        if (Footswitch) { DL.assign(GetMaxFramesPerSlice(), 0.f); DR.assign(GetMaxFramesPerSlice(), 0.f); }
        fade = 1 - std::exp(-1.0 / (0.005 * GetSampleRate()));          // 5 ms
        health.start(GetSampleRate(), GetMaxFramesPerSlice());
        return noErr;
    }
    void Cleanup() override { health.stop(); engine.reset(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (engine) engine->reset(); return AUEffectBase::Reset(s, e); }
    Float64 GetLatency() override { return engine ? engine->latency() / GetSampleRate() : 0; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return engine ? engine->tail() : 0.5; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override {
        static const AUChannelInfo io[] = {{1, 1}, {1, 2}, {2, 2}};
        if (out) *out = io;
        return 3;
    }
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= kCount) return kAudioUnitErr_InvalidParameter;
        const Param &p = spec(id);
        info.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable;
        info.unit = auUnit(p.unit); info.minValue = p.min; info.maxValue = p.max; info.defaultValue = p.def;
        CFStringRef name = CFStringCreateWithCString(nullptr, p.name, kCFStringEncodingUTF8);
        ausdk::AUBase::FillInParameterName(info, name, true);   // true: the info owns (releases) it
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || id >= kCount || !spec(id).choices) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        const Param &p = spec(id);
        int n = (int)(p.max - p.min + 1);
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, n, &kCFTypeArrayCallBacks);
        for (int i = 0; i < n; i++) {
            CFStringRef s = CFStringCreateWithCString(nullptr, p.choices[i], kCFStringEncodingUTF8);
            CFArrayAppendValue(a, s); CFRelease(s);
        }
        *out = a;
        return noErr;
    }
    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!engine || n > L.size()) return kAudioUnitErr_TooManyFramesToProcess;
        uint64_t t0 = health.begin();
        pushAll();
        const UInt32 nin = in.mNumberBuffers;
        const float *a = static_cast<const float *>(in.mBuffers[0].mData);
        const float *b = nin > 1 ? static_cast<const float *>(in.mBuffers[1].mData) : a;
        if (Info.io == Io::MonoIn) { for (UInt32 i = 0; i < n; i++) L[i] = nin > 1 ? 0.5f * (a[i] + b[i]) : a[i]; }
        else { for (UInt32 i = 0; i < n; i++) { L[i] = a[i]; R[i] = b[i]; } }
        float *r = Info.io == Io::MonoIn ? L.data() : R.data();
        if (Footswitch) { std::copy_n(L.data(), n, DL.data()); std::copy_n(r, n, DR.data()); }
        engine->process(L.data(), r, (int)n);
        if (Footswitch) {                                                // the footswitch: wet <-> dry, faded
            const double to = GetParameter((UInt32)Info.paramCount) >= 0.5f ? 1 : 0;
            for (UInt32 i = 0; i < n; i++) {
                on += (to - on) * fade;
                L[i] = (float)(DL[i] + on * (L[i] - DL[i]));
                if (r != L.data()) r[i] = (float)(DR[i] + on * (r[i] - DR[i]));
            }
        }
        for (UInt32 c = 0; c < out.mNumberBuffers; c++) {
            float *d = static_cast<float *>(out.mBuffers[c].mData);
            const float *s = (c == 1 && Info.io == Io::Stereo) ? R.data() : L.data();
            for (UInt32 i = 0; i < n; i++) d[i] = s[i];
        }
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }
private:
    void pushAll() { for (std::size_t i = 0; i < Info.paramCount; i++) engine->set((int)i, GetParameter((UInt32)i)); }
    std::unique_ptr<Engine> engine;
    std::vector<float> L, R, DL, DR;                                  // DL/DR: the dry copy, footswitch pedals only
    double on = 1, fade = 1;
    HealthLog health{(std::string(kVendor) + ": " + Info.name).c_str(), Info.shortName};
};

// a pedal with its own drawn window: the footswitch, and FL is told where the window is (see the top of this file)
template <class Engine, const PedalInfo &Info, const char *BundleId, const char *ViewFactory>
class WindowPedalAU : public PedalAU<Engine, Info, true> {
    using Base = PedalAU<Engine, Info, true>;
public:
    using Base::Base;
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (id != kAudioUnitProperty_CocoaUI || scope != kAudioUnitScope_Global) return Base::GetPropertyInfo(id, scope, el, size, writable);
        size = sizeof(AudioUnitCocoaViewInfo); writable = false;
        return noErr;
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id != kAudioUnitProperty_CocoaUI || scope != kAudioUnitScope_Global) return Base::GetProperty(id, scope, el, data);
        CFStringRef bid = CFStringCreateWithCString(nullptr, BundleId, kCFStringEncodingUTF8);
        CFBundleRef bundle = CFBundleGetBundleWithIdentifier(bid);
        CFRelease(bid);
        if (!bundle) return kAudioUnitErr_InvalidProperty;
        AudioUnitCocoaViewInfo *view = static_cast<AudioUnitCocoaViewInfo *>(data);
        view->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(bundle);
        view->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, ViewFactory, kCFStringEncodingUTF8);
        return noErr;
    }
};

}  // namespace frost

#define FROST_PEDAL_AU(ns)                                                   \
    namespace { using ns##_PedalAU = frost::PedalAU<ns::Engine, ns::kInfo>; } \
    AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, ns##_PedalAU)

#define FROST_PEDAL_AU_WINDOW(ns, bundleId, viewFactory)                                                  \
    namespace {                                                                                           \
    constexpr char ns##_BundleId[] = bundleId, ns##_ViewFactory[] = viewFactory;                          \
    using ns##_PedalAU = frost::WindowPedalAU<ns::Engine, ns::kInfo, ns##_BundleId, ns##_ViewFactory>;    \
    }                                                                                                     \
    AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, ns##_PedalAU)
