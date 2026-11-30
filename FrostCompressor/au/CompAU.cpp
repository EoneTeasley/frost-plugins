// Audio Unit (v2) effect for FL Studio: FROST COMPRESSOR (src/frostcomp.hpp). Its own bundle
// (FrostCompressor.component, aufx FrCp FrML). Mono or stereo, plus a SECOND INPUT (bus 1, "Sidechain") that drives
// the squeeze when SIDECHAIN is on: in FL, route the kick's mixer track to this track's sidechain.
// Latency 5 ms while LOOKAHEAD is on, 0 while it is off (the host is told when it changes).
// HIT: when "Hit" or "What is it on" changes (from the window, FL's automation or a knob), the plugin writes the
// settings frostcomp::hitSettings gives into the other controls and tells the host and the window, so the knobs move.
// Health log ~/Library/Logs/FrostPedals/Compressor.log every 5 s (buffer sizes, late buffers, core share).
#include "AudioUnitSDK.h"
#include "../src/frostcomp.hpp"
#include "comp_params.h"
#include "health.hpp"
#include <AudioToolbox/AudioUnitUtilities.h>
#include <atomic>
#include <memory>
#include <vector>
#include <functional>
// FL can free the plugin while its window is still alive (Frost Trap crashed FL that way 2026-11-20, EBusError on the
// main thread): the window calls the plugin only through frost::live::with, and the plugin says born/gone (the suite's one guard).
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/au_effect.hpp"   // the suite's one parameter-info filler and channel-table body

namespace {

class CompAU : public ausdk::AUEffectBase {
public:
    explicit CompAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        SetNumberOfElements(kAudioUnitScope_Input, 2);
        Inputs().GetElement(0)->SetName(CFSTR("Input"));
        Inputs().GetElement(1)->SetName(CFSTR("Sidechain"));
        Globals()->UseIndexedParameters(kpNumParams);
        for (int i = 0; i < kpNumParams; i++) SetParameter(i, kCompParams[i].def);
        scope = std::make_unique<CompScope>();
        std::memset(scope.get(), 0, sizeof(CompScope));
        health.extra = [this] {   // proof of what the host feeds, readable without a screen
            char b[400];
            snprintf(b, sizeof b, "sidechain switch: %s; buffers with something on the sidechain input: %llu of %llu; loudest sidechain sample %.1f dBFS\n"
                     "loudest input sample %.1f dBFS; most it pushed down %.1f dB\n",
                     scOn.load() ? "ON" : "off", (unsigned long long)scBuffers.load(), (unsigned long long)allBuffers.load(),
                     20 * std::log10(std::max(1e-9f, scPeak.load())), 20 * std::log10(std::max(1e-9f, inPeak.load())), grMax.load());
            return std::string(b);
        };
        syncHit();
        frost::live::born(GetComponentInstance());   // pins the binary too
    }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        engine = std::make_unique<frostcomp::Compressor>();
        engine->s = settings();
        engine->prepare(GetSampleRate(), (int)Output(0).GetStreamFormat().mChannelsPerFrame);
        scope->sampleRate = (float)GetSampleRate();
        lastLookahead = engine->s.lookahead;
        syncHit();
        health.start(GetSampleRate(), GetMaxFramesPerSlice());
        return noErr;
    }
    void Cleanup() override { health.stop(); engine.reset(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (engine) { engine->s = settings(); engine->clear(); }   // a reset jumps straight to the knobs, no glide
        return AUEffectBase::Reset(s, e); }
    Float64 GetLatency() override { return GetParameter(kpLookahead) >= 0.5f ? frostcomp::kLookaheadMs * 0.001 : 0.0; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return GetParameter(kpLookahead) >= 0.5f ? frostcomp::kLookaheadMs * 0.001 : 0.0; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override {
        static const AUChannelInfo io[] = {{1, 1}, {2, 2}};
        return frost::au::channelTable(io, out);
    }
    bool StreamFormatWritable(AudioUnitScope scope, AudioUnitElement element) override { return !IsInitialized(); }
    OSStatus ChangeStreamFormat(AudioUnitScope scope, AudioUnitElement element, const AudioStreamBasicDescription &prev,
                                const AudioStreamBasicDescription &next) override {
        if (scope == kAudioUnitScope_Input && element == 1 && (next.mChannelsPerFrame < 1 || next.mChannelsPerFrame > 2)) return kAudioUnitErr_FormatNotSupported;
        return AUEffectBase::ChangeStreamFormat(scope, element, prev, next);
    }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)kpNumParams) return kAudioUnitErr_InvalidParameter;
        const CompParamSpec &p = kCompParams[id];
        AudioUnitParameterUnit unit = kAudioUnitParameterUnit_Generic; bool logScale = false;
        switch (p.unit) {
        case cuIndexed: unit = kAudioUnitParameterUnit_Indexed; break;
        case cuDb: unit = kAudioUnitParameterUnit_Decibels; break;
        case cuRatio: unit = kAudioUnitParameterUnit_Ratio; break;
        case cuMs: unit = kAudioUnitParameterUnit_Milliseconds; logScale = true; break;
        case cuPercent: unit = kAudioUnitParameterUnit_Percent; break;
        case cuToggle: unit = kAudioUnitParameterUnit_Boolean; break;
        case cuHz: unit = kAudioUnitParameterUnit_Hertz; logScale = id != kpScLowCut; break;
        }
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def, unit);
        if (logScale) info.flags |= kAudioUnitParameterFlag_DisplayLogarithmic;
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || (id != kpMode && id != kpTarget)) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        const char *const *names = id == kpMode ? frostcomp::kModeNames : frostcomp::kTargetNames;
        int n = id == kpMode ? frostcomp::kNumModes : frostcomp::kNumTargets;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, n, &kCFTypeArrayCallBacks);
        for (int i = 0; i < n; i++) { CFStringRef s = CFStringCreateWithCString(nullptr, names[i], kCFStringEncodingUTF8); CFArrayAppendValue(a, s); CFRelease(s); }
        *out = a;
        return noErr;
    }

    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope sc, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (sc == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        if (sc == kAudioUnitScope_Global && id == kCompProperty_Scope) { size = sizeof(CompScope); writable = false; return noErr; }
        return AUEffectBase::GetPropertyInfo(id, sc, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope sc, AudioUnitElement el, void *data) override {
        if (sc == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.compressor"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kCompViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (sc == kAudioUnitScope_Global && id == kCompProperty_Scope) {
            std::memcpy(data, scope.get(), sizeof(CompScope));   // a torn column only draws one odd pixel
            return noErr;
        }
        return AUEffectBase::GetProperty(id, sc, el, data);
    }
    OSStatus RestoreState(CFPropertyListRef state) override {
        OSStatus r = AUEffectBase::RestoreState(state);
        syncHit();   // a saved project brings its own knobs: do not let its HIT value re-set them
        return r;
    }

    // Pull the sidechain (bus 1) first, then let AUEffectBase pull the main input and call ProcessBufferLists.
    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &ts, UInt32 n) override {
        scBuf = nullptr;
        if (HasInput(1)) {
            AudioUnitRenderActionFlags f = 0;
            auto &in = Input(1);
            if (in.PullInput(f, ts, 1, n) == noErr) scBuf = &in.GetBufferList();
        }
        scope->sidechainConnected = scBuf ? 1 : 0;
        return AUEffectBase::Render(flags, ts, n);
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!engine) return kAudioUnitErr_Uninitialized;
        uint64_t t0 = health.begin();
        applyHit();
        engine->s = settings();
        if (engine->s.lookahead != lastLookahead) {   // the host must hear about the new latency, off the audio thread
            lastLookahead = engine->s.lookahead;
            PropertyChangedLater(kAudioUnitProperty_Latency);
        }
        int ch = (int)std::min<UInt32>(std::min(in.mNumberBuffers, out.mNumberBuffers), frostcomp::kMaxCh);
        const float *ip[frostcomp::kMaxCh]; float *op[frostcomp::kMaxCh];
        for (int c = 0; c < ch; c++) { ip[c] = static_cast<const float *>(in.mBuffers[c].mData); op[c] = static_cast<float *>(out.mBuffers[c].mData); }
        const float *sp[frostcomp::kMaxCh] = {nullptr, nullptr}; int scch = 0;
        if (scBuf) { scch = (int)std::min<UInt32>(scBuf->mNumberBuffers, frostcomp::kMaxCh); for (int c = 0; c < scch; c++) sp[c] = static_cast<const float *>(scBuf->mBuffers[c].mData); }
        engine->process(ip, op, ch, scch ? sp : nullptr, scch, (int)n);
        allBuffers.fetch_add(1, std::memory_order_relaxed); scOn.store(engine->s.sidechain, std::memory_order_relaxed);
        if (scch) { float m = 0; for (int c = 0; c < scch; c++) for (UInt32 i = 0; i < n; i++) m = std::max(m, std::fabs(sp[c][i]));
                    if (m > 0) scBuffers.fetch_add(1, std::memory_order_relaxed); if (m > scPeak.load(std::memory_order_relaxed)) scPeak.store(m, std::memory_order_relaxed); }
        { float m = 0; for (int c = 0; c < ch; c++) for (UInt32 i = 0; i < n; i++) m = std::max(m, std::fabs(ip[c][i])); if (m > inPeak.load(std::memory_order_relaxed)) inPeak.store(m, std::memory_order_relaxed); }
        for (const auto &c : engine->columns) {
            if (c.gr > grMax.load(std::memory_order_relaxed)) grMax.store(c.gr, std::memory_order_relaxed);
            CompScopeColumn &d = scope->cols[scope->written % kCompScopeColumns];
            d.inPeak = c.inPeak; d.outPeak = c.outPeak; d.gr = c.gr; for (int k = 0; k < 3; k++) d.grBand[k] = c.grBand[k];
            scope->written++;
        }
        engine->columns.clear();
        scope->grNow = (float)engine->lastGR; scope->autoGainDb = engine->s.autogain ? (float)engine->autoGainDb() : 0.f;
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }

private:
    frostcomp::Settings settings() {
        frostcomp::Settings s;
        s.mode = (int)std::lround(GetParameter(kpMode));
        s.threshold = GetParameter(kpThreshold); s.ratio = GetParameter(kpRatio);
        s.attack_ms = GetParameter(kpAttack); s.release_ms = GetParameter(kpRelease);
        s.makeup_db = GetParameter(kpMakeup); s.mix = GetParameter(kpMix) / 100.0; s.output_db = GetParameter(kpOutput);
        s.autogain = GetParameter(kpAutoGain) >= 0.5f; s.ceiling = GetParameter(kpCeiling) >= 0.5f;
        s.sidechain = GetParameter(kpSidechain) >= 0.5f; s.sc_lowcut_hz = GetParameter(kpScLowCut);
        s.lookahead = GetParameter(kpLookahead) >= 0.5f;
        s.bands = GetParameter(kpBands) >= 0.5f; s.split_lo = GetParameter(kpSplitLow); s.split_hi = GetParameter(kpSplitHigh);
        s.amount[0] = GetParameter(kpSqueezeLow) / 100.0; s.amount[1] = GetParameter(kpSqueezeMid) / 100.0; s.amount[2] = GetParameter(kpSqueezeHigh) / 100.0;
        return s;
    }
    void syncHit() { lastHit = GetParameter(kpHit); lastTarget = GetParameter(kpTarget); }
    // HIT or "what is it on" moved: write what they set into the knobs, then tell everyone listening.
    void applyHit() {
        float h = GetParameter(kpHit), t = GetParameter(kpTarget);
        if (h == lastHit && t == lastTarget) return;
        lastHit = h; lastTarget = t;
        frostcomp::Settings s = frostcomp::hitSettings((int)std::lround(t), h / 100.0, settings());
        const std::pair<int, float> set[] = {{kpMode, (float)s.mode}, {kpThreshold, (float)s.threshold}, {kpRatio, (float)s.ratio},
            {kpAttack, (float)s.attack_ms}, {kpRelease, (float)s.release_ms}, {kpMakeup, (float)s.makeup_db}, {kpMix, (float)(s.mix * 100)}};
        for (auto &p : set) Globals()->SetParameter(p.first, p.second);
        AudioComponentInstance me = GetComponentInstance(); std::shared_ptr<std::atomic<bool>> alive = aliveFlag;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!alive->load()) return;
            for (int id : {(int)kpMode, (int)kpThreshold, (int)kpRatio, (int)kpAttack, (int)kpRelease, (int)kpMakeup, (int)kpMix}) {
                AudioUnitParameter p{me, (AudioUnitParameterID)id, kAudioUnitScope_Global, 0};
                AUParameterListenerNotify(nullptr, nullptr, &p);
            }
        });
    }
    void PropertyChangedLater(AudioUnitPropertyID id) {
        CompAU *self = this; std::shared_ptr<std::atomic<bool>> alive = aliveFlag;
        dispatch_async(dispatch_get_main_queue(), ^{ if (alive->load()) self->PropertyChanged(id, kAudioUnitScope_Global, 0); });
    }
public:
    ~CompAU() override {
        aliveFlag->store(false);
        void *me = GetComponentInstance();
        frost::live::gone(me);   // waits for a window call in flight, then tells the windows
    }
private:
    std::unique_ptr<frostcomp::Compressor> engine;
    std::unique_ptr<CompScope> scope;
    const AudioBufferList *scBuf = nullptr;
    float lastHit = 0, lastTarget = 0; bool lastLookahead = false;
    std::atomic<unsigned long long> scBuffers{0}, allBuffers{0}; std::atomic<float> scPeak{0}, inPeak{0}, grMax{0}; std::atomic<bool> scOn{false};
    std::shared_ptr<std::atomic<bool>> aliveFlag = std::make_shared<std::atomic<bool>>(true);
    HealthLog health{"Frost Compressor", "Compressor"};
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, CompAU)
