// Audio Unit (v2) effect for FL Studio: FROST CAB (src/frostcab.hpp), a whole guitar rig in one plugin. Its own
// bundle (FrostCab.component, FrML/FCab). Mono or stereo in (summed to mono: a guitar), stereo out.
// Parameters are the rig's table (src/frostcab.hpp): ids fixed per slot, names and ranges the pieces' own.
// Factory presets: the rig presets (FL lists them in the plugin's preset menu); choosing one sets every knob.
// Health log: ~/Library/Logs/FrostPedals/FrostCab.log while it runs.
#include "AudioUnitSDK.h"
#include "../src/frostcab.hpp"
#include "../../FrostSuite/kit/health.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "cab_ui.h"
#include <AudioToolbox/AudioUnitUtilities.h>
#include <atomic>
#include <cstring>
#include <map>
#include <memory>

namespace {

inline AudioUnitParameterUnit auUnit(frost::Unit u) {
    switch (u) {
        case frost::Unit::Percent: return kAudioUnitParameterUnit_Percent;
        case frost::Unit::Decibels: return kAudioUnitParameterUnit_Decibels;
        case frost::Unit::Hertz: return kAudioUnitParameterUnit_Hertz;
        case frost::Unit::Milliseconds: return kAudioUnitParameterUnit_Milliseconds;
        case frost::Unit::Seconds: return kAudioUnitParameterUnit_Seconds;
        case frost::Unit::Switch: return kAudioUnitParameterUnit_Boolean;
        case frost::Unit::Indexed: return kAudioUnitParameterUnit_Indexed;
        default: return kAudioUnitParameterUnit_Generic;
    }
}

class FrostCabAU : public ausdk::AUEffectBase {
public:
    explicit FrostCabAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false), table(frostcab::buildParams()) {
        CreateElements();
        for (auto &d : table) { SetParameter(d.id, d.p.def); index[d.id] = &d; }
        frost::live::born(GetComponentInstance());
    }
    ~FrostCabAU() override { frost::live::gone(GetComponentInstance()); }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        auto e = std::make_unique<frostcab::Engine>();
        for (auto &d : table) e->set(d.id, GetParameter(d.id));
        e->prepare(GetSampleRate(), (int)GetMaxFramesPerSlice());
        engine = std::move(e);
        L.assign(GetMaxFramesPerSlice(), 0.f); R.assign(GetMaxFramesPerSlice(), 0.f);
        health.start(GetSampleRate(), GetMaxFramesPerSlice());
        return noErr;
    }
    void Cleanup() override { health.stop(); engine.reset(); AUEffectBase::Cleanup(); }
    // a host reset starts the rig at the knobs it has NOW (a preset just picked, say), not at the old ones followed by a
    // glide: hand the engine every knob first, then clear its state (cab_check runs every preset in turn to hold this)
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override {
        if (engine) { for (auto &d : table) engine->set(d.id, GetParameter(d.id)); engine->reset(); }
        return AUEffectBase::Reset(s, e);
    }
    Float64 GetLatency() override { return engine ? engine->latency() / GetSampleRate() : 0; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return engine ? engine->tail() : 2.0; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override {
        static const AUChannelInfo io[] = {{1, 1}, {1, 2}, {2, 2}};
        if (out) *out = io;
        return 3;
    }

    // ---- parameters: the rig's table
    OSStatus GetParameterList(AudioUnitScope scope, AudioUnitParameterID *list, UInt32 &n) override {
        if (scope != kAudioUnitScope_Global) { n = 0; return noErr; }
        n = (UInt32)table.size();
        if (list) for (UInt32 i = 0; i < n; i++) list[i] = table[i].id;
        return noErr;
    }
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        auto it = index.find(id);
        if (it == index.end()) return kAudioUnitErr_InvalidParameter;
        const frostcab::ParamDesc &d = *it->second;
        info.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable;
        info.unit = auUnit(d.p.unit); info.minValue = d.p.min; info.maxValue = d.p.max; info.defaultValue = d.p.def;
        CFStringRef name = CFStringCreateWithCString(nullptr, d.name.c_str(), kCFStringEncodingUTF8);
        ausdk::AUBase::FillInParameterName(info, name, true);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        auto it = index.find(id);
        if (scope != kAudioUnitScope_Global || it == index.end() || !it->second->p.choices) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        const frost::Param &p = it->second->p;
        int n = (int)(p.max - p.min + 1);
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, n, &kCFTypeArrayCallBacks);
        for (int i = 0; i < n; i++) {
            CFStringRef s = CFStringCreateWithCString(nullptr, p.choices[i], kCFStringEncodingUTF8);
            CFArrayAppendValue(a, s); CFRelease(s);
        }
        *out = a;
        return noErr;
    }

    // ---- factory presets: the rig presets, by number
    OSStatus GetPresets(CFArrayRef *out) const override {
        if (!out) return noErr;
        auto &ps = frostcab::presets();
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, (CFIndex)ps.size(), nullptr);
        static std::vector<AUPreset> keep;   // AUPreset structs must outlive the array (the SDK's own pattern)
        if (keep.empty()) for (size_t i = 0; i < ps.size(); i++)
            keep.push_back({(SInt32)i, CFStringCreateWithCString(nullptr, ps[i].name, kCFStringEncodingUTF8)});
        for (auto &p : keep) CFArrayAppendValue(a, &p);
        *out = a;
        return noErr;
    }
    OSStatus NewFactoryPresetSet(const AUPreset &p) override {
        auto &ps = frostcab::presets();
        if (p.presetNumber < 0 || p.presetNumber >= (SInt32)ps.size()) return kAudioUnitErr_InvalidProperty;
        frostcab::Engine scratch;              // resolve the preset on a scratch rig, then copy its knobs into the AU's
        scratch.load(ps[p.presetNumber]);
        for (auto &d : table) SetParameter(d.id, scratch.get(d.id));
        SetAFactoryPresetAsCurrent(p);
        for (auto &d : table) {                // tell the window and FL every knob moved
            AudioUnitEvent ev{}; ev.mEventType = kAudioUnitEvent_ParameterValueChange;
            ev.mArgument.mParameter = {GetComponentInstance(), d.id, kAudioUnitScope_Global, 0};
            AUEventListenerNotify(nullptr, nullptr, &ev);
        }
        return noErr;
    }

    // ---- the drawn window lives in this same bundle (au/CabView.mm)
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kCabLevelProperty) { size = sizeof(Float32); writable = false; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR(kCabBundleId));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kCabViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kCabLevelProperty) {
            *static_cast<Float32 *>(data) = level.load(std::memory_order_relaxed);
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!engine || n > L.size()) return kAudioUnitErr_TooManyFramesToProcess;
        uint64_t t0 = health.begin();
        for (auto &d : table) engine->set(d.id, GetParameter(d.id));   // set() returns at once when a knob has not moved
        const UInt32 nin = in.mNumberBuffers;
        const float *a = static_cast<const float *>(in.mBuffers[0].mData);
        const float *b = nin > 1 ? static_cast<const float *>(in.mBuffers[1].mData) : a;
        for (UInt32 i = 0; i < n; i++) L[i] = nin > 1 ? 0.5f * (a[i] + b[i]) : a[i];
        engine->process(L.data(), R.data(), (int)n);
        float pk = 0;
        for (UInt32 c = 0; c < out.mNumberBuffers; c++) {
            float *d = static_cast<float *>(out.mBuffers[c].mData);
            const float *s = c == 1 ? R.data() : L.data();
            for (UInt32 i = 0; i < n; i++) { d[i] = s[i]; pk = std::max(pk, std::fabs(s[i])); }
        }
        float lv = level.load(std::memory_order_relaxed);
        level.store(pk > lv ? pk : lv * 0.97f, std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }

private:
    std::vector<frostcab::ParamDesc> table;
    std::map<AudioUnitParameterID, const frostcab::ParamDesc *> index;
    std::unique_ptr<frostcab::Engine> engine;
    std::vector<float> L, R;
    std::atomic<float> level{0};
    HealthLog health{(std::string(frost::kVendor) + ": " + frostcab::kName).c_str(), "FrostCab"};
};

}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, FrostCabAU)
