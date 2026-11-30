// The Audio Unit (v2) EFFECT for FL Studio: FROST EQ (src/frost_eq.hpp), aufx FrEQ FrML, "Frost: Frost EQ".
// Stereo (or mono) in and out. No delay in normal mode; in clean master mode (or with colour on) the delay is told to the
// host, which lines the track back up. Built on Apple's AudioUnitSDK (the suite's one: FrostSuite/third_party/AudioUnitSDK, Apache 2.0).
// The window (au/EqView.mm) reads the engine through one private property (kEQProperty_Link): the sound before and
// after, the dynamic bands' live moves, and the board the Frost EQs see each other on. A timer on a utility thread puts
// this one's spectrum on that board 15 times a second, so the 808's Frost EQ can see the kick's with its window shut.
#include "AudioUnitSDK.h"
#include "../src/eq_params.h"
#include "eq_link.h"
#include "health.hpp"
#include <dlfcn.h>
#include <dispatch/dispatch.h>
#include <random>

using namespace frosteq;

namespace {

// This bundle's code stays loaded for the life of the process (frost::live::born pins it): a window FL keeps after
// the last Frost EQ is freed still runs our code (its timer, its drawing).

class EqAU : public ausdk::AUEffectBase {
public:
    explicit EqAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        SetNumberOfElements(kAudioUnitScope_Input, 2);                       // bus 1: the outside side chain (his answer)
        Inputs().GetElement(0)->SetName(CFSTR("Input"));
        Inputs().GetElement(1)->SetName(CFSTR("Sidechain"));
        for (unsigned id : allIds()) Globals()->SetParameter(id, spec(id).def);
        settingsTo(kStarts[0].bands, kStarts[0].n, [&](unsigned id, float v) { Globals()->SetParameter(id, v); });   // FLAT: the ready bands
        for (int i = 0; i < kNumStarts; i++) { presets[i].presetNumber = i; presets[i].presetName = CFStringCreateWithCString(nullptr, kStarts[i].name, kCFStringEncodingUTF8); }
        SetAFactoryPresetAsCurrent(presets[0]);
        std::random_device rd; uint64_t id = ((uint64_t)rd() << 32) ^ rd() ^ (uint64_t)(uintptr_t)this; if (!id) id = 1;
        board = std::make_unique<Board>(id);
        link.engine = &engine; link.board = board.get(); link.magic = kEQLinkMagic;
        frost::live::born(GetComponentInstance());   // pins this bundle's code too
        startBoardTimer();
    }
    ~EqAU() override {
        frost::live::gone(GetComponentInstance());   // first: waits for a window mid-draw, then every window stops touching us
        stopBoardTimer();
        for (auto &p : presets) if (p.presetName) CFRelease(p.presetName);
        board->leave();
    }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        sr = GetSampleRate();
        engine.set(current()); engine.prepare(sr, true); engine.snap();
        lastLatency = engine.latency();
        size_t m = GetMaxFramesPerSlice(); for (auto &b : bufs) b.assign(m, 0.0f);
        health.start(sr, (unsigned)m);
        return noErr;
    }
    void Cleanup() override { health.stop(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { engine.set(current()); engine.reset(); engine.snap(); return AUEffectBase::Reset(s, e); }

    bool StreamFormatWritable(AudioUnitScope, AudioUnitElement) override { return !IsInitialized(); }
    OSStatus ChangeStreamFormat(AudioUnitScope scope, AudioUnitElement element, const AudioStreamBasicDescription &prev,
                                const AudioStreamBasicDescription &next) override {
        if (scope == kAudioUnitScope_Input && element == 1 && (next.mChannelsPerFrame < 1 || next.mChannelsPerFrame > 2)) return kAudioUnitErr_FormatNotSupported;
        return AUEffectBase::ChangeStreamFormat(scope, element, prev, next);
    }
    // pull the side chain (bus 1) first, then AUEffectBase pulls the main input and calls ProcessBufferLists
    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &ts, UInt32 n) override {
        scBuf = nullptr;
        if (HasInput(1)) {
            AudioUnitRenderActionFlags f = 0; auto &in = Input(1);
            if (in.PullInput(f, ts, 1, n) == noErr) scBuf = &in.GetBufferList();
        }
        return AUEffectBase::Render(flags, ts, n);
    }

    Float64 GetLatency() override { return sr > 0 ? engine.latency() / sr : 0; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return 0.25; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override {
        static const AUChannelInfo io[] = {{1, 1}, {1, 2}, {2, 2}};
        if (out) *out = io;
        return 3;
    }

    // ---- controls: the plugin's own 0..99, band b's control p at 1000 + 100 b + p
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        int b, p; if (!splitId(id, b, p)) return kAudioUnitErr_InvalidParameter;
        const ParamSpec &s = spec(id);
        info.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable;
        switch (s.unit) {
            case uDb: info.unit = kAudioUnitParameterUnit_Decibels; break;
            case uToggle: info.unit = kAudioUnitParameterUnit_Boolean; break;
            case uPercent: info.unit = kAudioUnitParameterUnit_Percent; break;
            case uHz: info.unit = kAudioUnitParameterUnit_Hertz; info.flags |= kAudioUnitParameterFlag_DisplayLogarithmic; break;
            case uQ: info.unit = kAudioUnitParameterUnit_Generic; info.flags |= kAudioUnitParameterFlag_DisplayLogarithmic; break;
            case uList: info.unit = kAudioUnitParameterUnit_Indexed; break;
            case uMs: info.unit = kAudioUnitParameterUnit_Milliseconds; info.flags |= kAudioUnitParameterFlag_DisplayLogarithmic; break;
        }
        info.minValue = s.min; info.maxValue = s.max; info.defaultValue = s.def;
        char name[64]; if (b < 0) snprintf(name, sizeof name, "%s", s.name); else snprintf(name, sizeof name, "Band %d %s", b + 1, s.name);
        ausdk::AUBase::FillInParameterName(info, CFStringCreateWithCString(nullptr, name, kCFStringEncodingUTF8), true);
        if (b >= 0) ausdk::AUBase::HasClump(info, (UInt32)b + 1);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        int b, p; if (scope != kAudioUnitScope_Global || !splitId(id, b, p) || spec(id).unit != uList) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i <= (int)spec(id).max; i++) { CFStringRef s = CFStringCreateWithCString(nullptr, spec(id).list[i], kCFStringEncodingUTF8); CFArrayAppendValue(a, s); CFRelease(s); }
        *out = a; return noErr;
    }
    OSStatus CopyClumpName(AudioUnitScope scope, UInt32 clump, UInt32, CFStringRef *out) override {
        if (scope != kAudioUnitScope_Global || clump < 1 || clump > kMaxBands) return kAudioUnitErr_InvalidPropertyValue;
        char n[32]; snprintf(n, sizeof n, "Band %u", clump); *out = CFStringCreateWithCString(nullptr, n, kCFStringEncodingUTF8); return noErr;
    }

    // ---- starting points (factory presets)
    OSStatus GetPresets(CFArrayRef *out) const override {
        if (!out) return noErr;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, kNumStarts, nullptr);
        for (int i = 0; i < kNumStarts; i++) CFArrayAppendValue(a, &presets[i]);
        *out = a; return noErr;
    }
    OSStatus NewFactoryPresetSet(const AUPreset &preset) override {
        SInt32 n = preset.presetNumber;
        if (n < 0 || n >= kNumStarts) return kAudioUnitErr_InvalidPropertyValue;
        settingsTo(kStarts[n].bands, kStarts[n].n, [&](unsigned id, float v) { Globals()->SetParameter(id, v); });
        SetAFactoryPresetAsCurrent(presets[n]);
        return noErr;
    }

    // ---- the window, and the private link to it
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        if (scope == kAudioUnitScope_Global && id == kEQProperty_Link) { size = sizeof(EqLink *); writable = false; return noErr; }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kEQProperty_Link) { *static_cast<EqLink **>(data) = &link; return noErr; }
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frosteq"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kEQViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (n > bufs[0].size()) return kAudioUnitErr_TooManyFramesToProcess;
        uint64_t t0 = health.begin();
        engine.set(current());
        const float *iL = static_cast<const float *>(in.mBuffers[0].mData);
        const float *iR = in.mNumberBuffers > 1 ? static_cast<const float *>(in.mBuffers[1].mData) : iL;
        float *oL = static_cast<float *>(out.mBuffers[0].mData);
        bool two = out.mNumberBuffers > 1;
        float *oR = two ? static_cast<float *>(out.mBuffers[1].mData) : bufs[1].data();
        if (!two) { std::memcpy(bufs[0].data(), iL, n * sizeof(float)); iL = iR = bufs[0].data(); }   // (in place is fine; a mono out sums)
        const float *sL = nullptr, *sR = nullptr;
        if (scBuf && scBuf->mNumberBuffers >= 1 && scBuf->mBuffers[0].mData && scBuf->mBuffers[0].mDataByteSize >= n * sizeof(float)) {
            sL = static_cast<const float *>(scBuf->mBuffers[0].mData);
            sR = scBuf->mNumberBuffers > 1 && scBuf->mBuffers[1].mData ? static_cast<const float *>(scBuf->mBuffers[1].mData) : sL;
        }
        engine.process(iL, iR, oL, oR, (int)n, sL, sR);
        if (!two) for (UInt32 i = 0; i < n; i++) oL[i] = 0.5f * (oL[i] + oR[i]);
        int lat = engine.latency();
        if (lat != lastLatency) { lastLatency = lat; latencyMoved.store(true); }
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }

private:
    Settings current() { return settingsFrom([this](unsigned id) { return Globals()->GetParameter(id); }); }

    // this one's spectrum on the board, 15 times a second, window open or not; a delay change is told to the host
    void startBoardTimer() {
        q = dispatch_queue_create("com.frostmilano.frosteq.board", DISPATCH_QUEUE_SERIAL);
        dispatch_set_target_queue(q, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0));
        timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
        dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 0), NSEC_PER_SEC / 15, NSEC_PER_SEC / 60);
        dispatch_source_set_event_handler(timer, ^{ boardTick(); });
        dispatch_resume(timer);
    }
    void stopBoardTimer() {
        if (!timer) return;
        dispatch_source_cancel(timer); dispatch_sync(q, ^{}); dispatch_release(timer); dispatch_release(q); timer = nullptr; q = nullptr;
    }
    void boardTick() {
        uint32_t w = engine.shared.written.load(std::memory_order_acquire);
        if (w != lastWritten && sr > 0) { analyzer.compute(engine.shared.post, w, sr, bins); lastWritten = w; quietTicks = 0; }
        else if (++quietTicks > 3) for (float &b : bins) b = -140;
        int label = (int)std::lround(Globals()->GetParameter(gThisIs));
        char name[48] = {0};
        CFStringRef ctx = GetContextName();
        if (ctx) CFStringGetCString(ctx, name, sizeof name, kCFStringEncodingUTF8);
        if (!name[0]) snprintf(name, sizeof name, "%s", label > 0 && label < kNumLabels ? kLabels[label] : "FROST EQ");
        std::snprintf(link.name, sizeof link.name, "%s", name);
        board->publish(label, name, bins);
        if (latencyMoved.exchange(false)) {
            ausdk::AUBase *self = this;
            dispatch_async(dispatch_get_main_queue(), ^{ self->PropertyChanged(kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0); });
        }
    }

    Engine engine;
    const AudioBufferList *scBuf = nullptr;
    double sr = 0;
    std::vector<float> bufs[2];
    std::unique_ptr<Board> board;
    EqLink link;
    Analyzer analyzer; float bins[kBins] = {}; uint32_t lastWritten = 0; int quietTicks = 0;
    dispatch_queue_t q = nullptr; dispatch_source_t timer = nullptr;
    int lastLatency = 0; std::atomic<bool> latencyMoved{false};
    AUPreset presets[kNumStarts] = {};
    HealthLog health{"Frost: Frost EQ", "FrostEQ"};
};

} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, EqAU)
