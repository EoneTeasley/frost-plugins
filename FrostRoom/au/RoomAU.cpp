// Audio Unit (v2) effect for FL Studio: FROST ROOM (src/frost_room.hpp). Its own bundle (FrostRoom.component,
// FrML/FRom). Mono or stereo. A fixed latency (the players' wow and skips and the consoles' block coding look ahead),
// reported to the host so FL lines it up; the untouched sound is delayed by the same amount inside.
// Health log: ~/Library/Logs/FrostPedals/FrostRoom.log, rewritten every 5 s while it runs.
#include "AudioUnitSDK.h"
#include "fr_params.h"
#include "health.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/au_effect.hpp"   // frost::fillParamInfo, frost::au:: channels, stereo pointers, presets
#include <memory>
#include <cstring>

namespace {

class RoomAU : public ausdk::AUEffectBase {
public:
    explicit RoomAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        Globals()->UseIndexedParameters(frNumParams);
        for (int i = 0; i < frNumParams; i++) SetParameter(i, kFrParams[i].def);
        frost::live::born(GetComponentInstance());   // pins the binary; the window calls only while alive
    }
    ~RoomAU() override { frost::live::gone(GetComponentInstance()); }   // waits for a window call, tells the windows

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        nIn = (int)Input(0).GetStreamFormat().mChannelsPerFrame;
        nOut = (int)Output(0).GetStreamFormat().mChannelsPerFrame;
        engine = std::make_unique<froom::Engine>();
        knobs();
        engine->prepare(GetSampleRate(), std::min(2, std::max(1, nOut)));
        engine->setInputChannels(std::min(2, std::max(1, nIn)));
        health.start(GetSampleRate(), GetMaxFramesPerSlice());
        return noErr;
    }
    void Cleanup() override { health.stop(); engine.reset(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override {
        if (engine) { engine->clear(); knobs(); engine->snap(); }
        return AUEffectBase::Reset(s, e);
    }
    Float64 GetLatency() override { return froom::Engine::latencyFor(GetSampleRate()) / GetSampleRate(); }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return 2.0; }   // the SNES echo and the reverbs ring on
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return frost::au::monoStereoChannels(out); }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)frNumParams) return kAudioUnitErr_InvalidParameter;
        const FrParamSpec &p = kFrParams[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def,
                             p.kind == 0 ? kAudioUnitParameterUnit_Percent : p.kind == 1 ? kAudioUnitParameterUnit_Decibels
                           : p.kind == 2 ? kAudioUnitParameterUnit_Indexed : kAudioUnitParameterUnit_Boolean);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || (id != frTv && id != frCon && id != frPl)) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        const char *const *names = id == frTv ? froom::kTVNames : id == frCon ? froom::kConsoleNames : froom::kPlayerNames;
        int n = id == frTv ? froom::kTVs : id == frCon ? froom::kConsoles : froom::kPlayers;
        CFStringRef s[16];
        for (int i = 0; i < n; i++) s[i] = CFStringCreateWithCString(nullptr, names[i], kCFStringEncodingUTF8);
        *out = CFArrayCreate(nullptr, (const void **)s, n, &kCFTypeArrayCallBacks);
        for (int i = 0; i < n; i++) CFRelease(s[i]);
        return noErr;
    }

    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kFrLevelProperty) { size = sizeof(Float32); writable = false; return noErr; }
            if (id == kFrScopeProperty) { size = sizeof(FrScope); writable = false; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostroom"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kFrViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kFrLevelProperty) {
            *static_cast<Float32 *>(data) = engine ? engine->level.load(std::memory_order_relaxed) : 0.f;
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kFrScopeProperty) {
            auto *sc = static_cast<FrScope *>(data);
            if (!engine) { memset(sc, 0, sizeof(FrScope)); return noErr; }
            engine->copyScope(sc->s, kFrScopeN);
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    OSStatus GetPresets(CFArrayRef *out) const override {
        return frost::au::factoryPresets(kFrPresets, kFrPresetCount, &FrPreset::name, out);
    }
    OSStatus NewFactoryPresetSet(const AUPreset &np) override {
        int i = (int)np.presetNumber;
        if (i < 0 || i >= kFrPresetCount) return kAudioUnitErr_InvalidPropertyValue;
        for (int k = 0; k < frNumParams; k++) SetParameter(k, kFrPresets[i].v[k]);
        SetAFactoryPresetAsCurrent(np);
        PropertyChanged(kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0);
        return noErr;
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!engine) return kAudioUnitErr_Uninitialized;
        uint64_t t0 = health.begin();
        knobs();
        if (!frost::au::processStereo(in, out, [&](const float *const *ip, float *const *op) { engine->process(ip, op, (int)n); }))
            return noErr;
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }

private:
    void knobs() {
        froom::Params &p = engine->p;
        auto idx = [&](int id, int n) { return std::clamp((int)lroundf(GetParameter(id)), 0, n - 1); };
        p.tvOn = GetParameter(frTvOn) >= 0.5f; p.tv = idx(frTv, froom::kTVs); p.tvAmt = GetParameter(frTvAmt) / 100.f;
        p.consoleOn = GetParameter(frConOn) >= 0.5f; p.console = idx(frCon, froom::kConsoles); p.chipAmt = GetParameter(frChipAmt) / 100.f;
        p.playerOn = GetParameter(frPlOn) >= 0.5f; p.player = idx(frPl, froom::kPlayers); p.wear = GetParameter(frWear) / 100.f;
        p.mix = GetParameter(frMix) / 100.f; p.outDb = GetParameter(frOut);
    }
    std::unique_ptr<froom::Engine> engine;
    int nIn = 2, nOut = 2;
    HealthLog health{"Frost: Frost Room", "FrostRoom"};
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, RoomAU)
