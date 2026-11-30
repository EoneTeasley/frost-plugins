// Audio Unit (v2) effects for FL Studio: the DJ booth's FROST REVERB, FROST CHORUS and FROST DELAY (src/boothfx.hpp),
// three plugins in one bundle (FrostBoothFX.component, FrML / FBRv FBCh FBEc). Each is stereo in and out (a mono
// track is used on both sides). DRY is the track, WET the effect, scaled as the booth's sends scale it. No latency:
// the reverb's room works out its first 256 taps directly. The echo's TIME follows FL's tempo (one step = a 16th).
// The reverb's room is rebuilt on a helper thread when its knobs settle for 0.15 s, as the booth did, and crossfaded in.
// Health log: ~/Library/Logs/FrostPedals/Booth<Reverb|Chorus|Echo>.log every 5 s while it runs.
#include "AudioUnitSDK.h"
#include "../src/boothfx.hpp"
#include "fx_params.h"
#include "health.hpp"
#include <dispatch/dispatch.h>
#include <mach/mach_time.h>
#include <memory>
#include <atomic>

namespace {

using namespace boothfx;

template <FxKind K>
class BoothAU : public ausdk::AUEffectBase {
    static const FxSpec &S() { return kSpecs[K]; }
public:
    explicit BoothAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false),
        health(K == kReverb ? "Frost: Booth Reverb" : K == kChorus ? "Frost: Booth Chorus" : "Frost: Booth Echo",
               K == kReverb ? "BoothReverb" : K == kChorus ? "BoothChorus" : "BoothEcho") {
        CreateElements();
        Globals()->UseIndexedParameters(S().nParams);
        for (int i = 0; i < S().nParams; i++) SetParameter(i, (Float32)fxToHost(S().p[i], S().p[i].def));
        for (int i = 0; i < S().nPresets; i++) { presets[i].presetNumber = i; presets[i].presetName = CFStringCreateWithCString(nullptr, S().presets[i].name, kCFStringEncodingUTF8); }
        SetAFactoryPresetAsCurrent(presets[0]);
    }
    ~BoothAU() override { stopHelper(); reverb.dropAll(); delete incoming.exchange(nullptr); for (int i = 0; i < S().nPresets; i++) CFRelease(presets[i].presetName); }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        sr = GetSampleRate(); size_t n = GetMaxFramesPerSlice();
        for (auto *v : {&inL, &inR, &sendL, &sendR, &wetL, &wetR}) v->assign(n, 0.0f);
        wet.setup(sr, 0.02); dry.setup(sr, 0.02);
        read(); wet.jump(vWet); dry.jump(vDry);
        if (K == kReverb) {
            stopHelper(); reverb.dropAll(); delete incoming.exchange(nullptr);
            reverb.k = rk; reverb.setup(sr, n);
            reverb.take(buildRoom(sr, rk).release());
            seenK.store(packRoom(rk)); startHelper();
        } else if (K == kChorus) { chorus.k = ck; chorus.setup(sr); }
        else { echo.k = ek; echo.beat = beat(); echo.setup(sr); }
        health.start(sr, (unsigned)n);
#ifdef BOOTH_PLANT
        { volatile float *p = inL.data(); p[inL.size()] = 1; }      // (a planted overflow: proves the sanitizer is awake)
#endif
        return noErr;
    }
    void Cleanup() override { health.stop(); stopHelper(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override {
        if (K == kReverb) reverb.clear(); else if (K == kChorus) chorus.clear(); else echo.clear();
        return AUEffectBase::Reset(s, e);
    }
    Float64 GetLatency() override { return 0; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return K == kReverb ? 12.0 : K == kChorus ? 0.1 : 20.0; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override {
        static const AUChannelInfo io[] = {{1, 2}, {2, 2}, {1, 1}};
        if (out) *out = io;
        return 3;
    }
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)S().nParams) return kAudioUnitErr_InvalidParameter;
        const FxParam &q = S().p[id];
        info.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable | kAudioUnitParameterFlag_HasCFNameString;
        if (q.nOpts) { info.unit = kAudioUnitParameterUnit_Indexed; info.minValue = 0; info.maxValue = q.nOpts - 1; }
        else { info.unit = kAudioUnitParameterUnit_Percent; info.minValue = 0; info.maxValue = 100; info.flags |= kAudioUnitParameterFlag_ValuesHaveStrings; }
        info.defaultValue = (Float32)fxToHost(q, q.def);
        ausdk::AUBase::FillInParameterName(info, CFStringCreateWithCString(nullptr, q.name, kCFStringEncodingUTF8), true);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || id >= (AudioUnitParameterID)S().nParams || !S().p[id].nOpts) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        const FxParam &q = S().p[id];
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, q.nOpts, &kCFTypeArrayCallBacks);
        for (int i = 0; i < q.nOpts; i++) { CFStringRef s = CFStringCreateWithCString(nullptr, q.opts[i], kCFStringEncodingUTF8); CFArrayAppendValue(a, s); CFRelease(s); }
        *out = a;
        return noErr;
    }
    // ---- the booth's presets (each puts every knob home but WET and DRY, then sets its own)
    OSStatus GetPresets(CFArrayRef *out) const override {
        if (!out) return noErr;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, S().nPresets, nullptr);
        for (int i = 0; i < S().nPresets; i++) CFArrayAppendValue(a, &presets[i]);
        *out = a;
        return noErr;
    }
    OSStatus NewFactoryPresetSet(const AUPreset &preset) override {
        SInt32 n = preset.presetNumber;
        if (n < 0 || n >= S().nPresets) return kAudioUnitErr_InvalidPropertyValue;
        for (int i = 0; i < S().nParams; i++) {
            const FxParam &q = S().p[i];
            if (!strcmp(q.key, "wet") || !strcmp(q.key, "dry")) continue;
            double v = q.def;
            for (auto &s : S().presets[n].set) if (s.key && !strcmp(s.key, q.key)) v = s.v;
            Globals()->SetParameter(i, (Float32)fxToHost(q, v));
        }
        SetAFactoryPresetAsCurrent(presets[n]);
        return noErr;
    }
    // ---- the drawn window (au/BoothView.mm), told which plugin it draws; and each knob's value in the booth's words
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        if (id == kBoothProperty_Kind && scope == kAudioUnitScope_Global) { size = sizeof(UInt32); writable = false; return noErr; }
        if (id == kBoothProperty_InPeak && scope == kAudioUnitScope_Global) { size = sizeof(Float32); writable = false; return noErr; }
        if (id == kAudioUnitProperty_ParameterStringFromValue && scope == kAudioUnitScope_Global) { size = sizeof(AudioUnitParameterStringFromValue); writable = false; return noErr; }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR(kBoothBundleID));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kBoothViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (id == kBoothProperty_Kind && scope == kAudioUnitScope_Global) { *static_cast<UInt32 *>(data) = K; return noErr; }
        if (id == kBoothProperty_InPeak && scope == kAudioUnitScope_Global) { *static_cast<Float32 *>(data) = inPeak.exchange(0.f, std::memory_order_relaxed); return noErr; }
        if (id == kAudioUnitProperty_ParameterStringFromValue && scope == kAudioUnitScope_Global) {
            auto *p = static_cast<AudioUnitParameterStringFromValue *>(data);
            if (p->inParamID >= (AudioUnitParameterID)S().nParams) return kAudioUnitErr_InvalidParameter;
            const FxParam &q = S().p[p->inParamID];
            double h = p->inValue ? *p->inValue : GetParameter(p->inParamID);
            char w[64]; fxWord(q, fxFromHost(q, h), w, sizeof w);
            p->outString = CFStringCreateWithCString(nullptr, w, kCFStringEncodingUTF8);
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (n > inL.size()) return kAudioUnitErr_TooManyFramesToProcess;
        uint64_t t0 = health.begin();
        read(); wet.target = vWet; dry.target = vDry;
        const float *a = static_cast<const float *>(in.mBuffers[0].mData);
        const float *b = in.mNumberBuffers > 1 ? static_cast<const float *>(in.mBuffers[1].mData) : a;
        std::copy(a, a + n, inL.begin()); std::copy(b, b + n, inR.begin());
        {   // the window's rings: the loudest input sample since it last asked (one writer, here; the window reads and clears)
            float pk = 0; for (UInt32 i = 0; i < n; i++) pk = std::max(pk, std::max(std::fabs(a[i]), std::fabs(b[i])));
            if (pk > inPeak.load(std::memory_order_relaxed)) inPeak.store(pk, std::memory_order_relaxed);
        }
        double w0 = wet.v; wet.stepN((int)n); double w1 = wet.v;
        auto wAt = [&](UInt32 i) { return w0 + (w1 - w0) * (i + 1) / n; };
        if (K == kReverb) {
            reverb.set(rk);
            seenK.store(packRoom(rk), std::memory_order_relaxed);      // the helper rebuilds the room when these settle
            Convolver *c = incoming.load(std::memory_order_acquire);
            if (c && reverb.canTake()) { incoming.store(nullptr, std::memory_order_release); reverb.take(c); }
            for (UInt32 i = 0; i < n; i++) sendL[i] = (float)(0.5 * (inL[i] + inR[i]) * wAt(i) * 1.1);   // the browser's speakers down-mix
            reverb.process(sendL.data(), wetL.data(), wetR.data(), n);
        } else if (K == kChorus) {
            chorus.set(ck);
            chorus.process(inL.data(), inR.data(), wetL.data(), wetR.data(), n);
            for (UInt32 i = 0; i < n; i++) { double g = wAt(i) * 0.85; wetL[i] = (float)(wetL[i] * g); wetR[i] = (float)(wetR[i] * g); }
        } else {
            echo.set(ek, beat());
            for (UInt32 i = 0; i < n; i++) { double g = wAt(i) * 0.8; sendL[i] = (float)(inL[i] * g); sendR[i] = (float)(inR[i] * g); }
            echo.process(sendL.data(), sendR.data(), wetL.data(), wetR.data(), n);
        }
        double d0 = dry.v; dry.stepN((int)n); double d1 = dry.v;
        float *oL = static_cast<float *>(out.mBuffers[0].mData);
        float *oR = out.mNumberBuffers > 1 ? static_cast<float *>(out.mBuffers[1].mData) : nullptr;
        for (UInt32 i = 0; i < n; i++) {
            double g = d0 + (d1 - d0) * (i + 1) / n, l = g * inL[i] + wetL[i], r = g * inR[i] + wetR[i];
            if (oR) { oL[i] = (float)l; oR[i] = (float)r; } else oL[i] = (float)(0.5 * (l + r));
        }
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }

private:
    // the knobs, in the booth's 0..1
    void read() {
        double v[kMaxParams];
        for (int i = 0; i < S().nParams; i++) v[i] = fxFromHost(S().p[i], GetParameter(i));
        auto at = [&](const char *key) { for (int i = 0; i < S().nParams; i++) if (!strcmp(S().p[i].key, key)) return v[i]; return 0.0; };
        vWet = at("wet"); vDry = at("dry");
        if (K == kReverb) { rk.pre = at("pre"); rk.size = at("size"); rk.diff = at("diff"); rk.decay = at("decay"); rk.damp = at("damp");
            rk.locut = at("locut"); rk.hicut = at("hicut"); rk.er = at("er"); rk.sep = at("sep"); }
        else if (K == kChorus) { ck.delay = at("delay"); ck.depth = at("depth"); ck.stereo = at("stereo"); ck.lfo1 = at("lfo1"); ck.lfo2 = at("lfo2");
            ck.lfo3 = at("lfo3"); ck.wave = at("wave"); ck.xtype = at("xtype"); ck.cross = at("cross"); }
        else { ek.mode = at("mode"); ek.time = at("time"); ek.fb = at("fb"); ek.cutoff = at("cutoff"); ek.offset = at("offset"); }
    }
    double beat() {        // one beat of FL's tempo, in seconds (120 when the host says nothing)
        Float64 b = 0, t = 0;
        if (CallHostBeatAndTempo(&b, &t) == noErr && t > 1) return 60.0 / t;
        return 0.5;
    }
    // the room's six knobs as one 64-bit word (10 bits each, finer than any knob turn FL sends at 0..100)
    static uint64_t packRoom(const ReverbKnobs &k) {
        uint64_t w = 0; for (double x : {k.size, k.diff, k.decay, k.damp, k.er, k.sep}) w = (w << 10) | (uint64_t)std::lround(std::clamp(x, 0.0, 1.0) * 1023);
        return w;
    }
    static ReverbKnobs unpackRoom(uint64_t w, ReverbKnobs k) {
        double *f[6] = {&k.sep, &k.er, &k.damp, &k.decay, &k.diff, &k.size};
        for (auto *x : f) { *x = (double)(w & 1023) / 1023; w >>= 10; }
        return k;
    }
    // ---- the helper thread: every 50 ms, a room whose knobs have held still 0.15 s and differ from the one built is
    // built and handed over; rooms the audio thread is done with are freed here
    void startHelper() {
        builtK = seenK.load(); lastK = builtK; stillMs = 0;
        q = dispatch_queue_create("com.frostmilano.boothfx.room", DISPATCH_QUEUE_SERIAL);
        timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
        dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 50 * NSEC_PER_MSEC), 50 * NSEC_PER_MSEC, 10 * NSEC_PER_MSEC);
        dispatch_source_set_event_handler(timer, ^{ tick(); });
        dispatch_resume(timer);
    }
    void stopHelper() {
        if (!timer) return;
        dispatch_source_cancel(timer); dispatch_sync(q, ^{});
        dispatch_release(timer); dispatch_release(q); timer = nullptr; q = nullptr;
        delete reverb.takeRetired();
    }
    void tick() {
        delete reverb.takeRetired();
        uint64_t k = seenK.load(std::memory_order_relaxed);
        if (k != lastK) { lastK = k; stillMs = 0; return; }
        stillMs += 50;
        if (k == builtK || stillMs < 150 || incoming.load(std::memory_order_acquire)) return;
        Convolver *c = buildRoom(sr, unpackRoom(k, ReverbKnobs{})).release();
        incoming.store(c, std::memory_order_release); builtK = k;
    }

    double sr = 48000, vWet = 0.35, vDry = 1;
    ReverbKnobs rk; ChorusKnobs ck; EchoKnobs ek;
    Reverb reverb; Chorus chorus; Echo echo;
    wa::Glide wet, dry;
    std::vector<float> inL, inR, sendL, sendR, wetL, wetR;
    std::atomic<Convolver *> incoming{nullptr};
    std::atomic<float> inPeak{0.f};
    std::atomic<uint64_t> seenK{0}; uint64_t builtK = 0, lastK = 0; int stillMs = 0;
    dispatch_queue_t q = nullptr; dispatch_source_t timer = nullptr;
    AUPreset presets[8];
    HealthLog health;
};

class BoothReverbAU : public BoothAU<kReverb> { public: using BoothAU::BoothAU; };
class BoothChorusAU : public BoothAU<kChorus> { public: using BoothAU::BoothAU; };
class BoothEchoAU : public BoothAU<kEcho> { public: using BoothAU::BoothAU; };

} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, BoothReverbAU)
AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, BoothChorusAU)
AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, BoothEchoAU)
