// FrostVocals.component: three FL plugins from one source each.
//   Frost: Vocals        the rack (src/frostvocals.hpp)
//   Frost: Tune          src/tune.hpp, through the suite's one-line pedal adapter
//   Frost: Vocal Double  src/double.hpp, the same way
//   Frost: Deep Voice    src/deep.hpp, the same way (2026-11-25)
// Build against FrostSuite/third_party/AudioUnitSDK (au/build.sh). The rack's window is the ice cave (au/VocalsView.mm,
// web/); Tune and Vocal Double alone open the same cave with their one station (au/VocalsView.mm, "solo"), and get the
// adapter's footswitch On after their own knobs (saved projects keep every knob).
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/frostvocals.hpp"
#include "../../FrostSuite/kit/helper_timer.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "vocals_view.h"
#include <AudioToolbox/AUCocoaUIView.h>

// FROST_PEDAL_AU_WINDOW's class, plus the live register (kit/live_au.hpp born / gone): the cave window only writes to a
// plugin the register says is alive, so without it every knob the window turned was dropped (windowtest found it)
namespace {
constexpr char kSoloBundle[] = kVocalsBundleID, kTuneView[] = kTuneViewFactoryClass, kDoubleView[] = kDoubleViewFactoryClass, kDeepView[] = kDeepViewFactoryClass;
template <class Base> class LivePedal : public Base {
public:
    explicit LivePedal(AudioComponentInstance au) : Base(au) { frost::live::born(au); }
    ~LivePedal() override { frost::live::gone(this->GetComponentInstance()); }
};
// (named frosttune_ because the factory FL finds, frosttune_PedalAUFactory, is made from this name: the engine's own
// namespace became vocaltune on 2026-11-25 so it no longer clashes with Frost Tuner's frosttune)
using frosttune_PedalAU = LivePedal<frost::WindowPedalAU<vocaltune::Engine, vocaltune::kInfo, kSoloBundle, kTuneView>>;
using vocaldouble_PedalAU = LivePedal<frost::WindowPedalAU<vocaldouble::Engine, vocaldouble::kInfo, kSoloBundle, kDoubleView>>;
using vocaldeep_PedalAU = LivePedal<frost::WindowPedalAU<vocaldeep::Engine, vocaldeep::kInfo, kSoloBundle, kDeepView>>;
}  // namespace
AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, frosttune_PedalAU)
AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, vocaldouble_PedalAU)
AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, vocaldeep_PedalAU)

class FrostVocalsAU : public ausdk::AUEffectBase {
public:
    explicit FrostVocalsAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        for (const auto &p : frostvocals::params()) Globals()->SetParameter((AudioUnitParameterID)p.id, p.def);
        const auto &sp = frostvocals::startingPoints();
        for (std::size_t i = 0; i < sp.size(); i++) presets.push_back({(SInt32)i, CFStringCreateWithCString(nullptr, sp[i].name, kCFStringEncodingUTF8)});
        frost::live::born(au);
    }
    ~FrostVocalsAU() override {
        for (auto &p : presets) if (p.presetName) CFRelease(p.presetName);
        frost::live::gone(GetComponentInstance());
    }
    // the window (the ice cave) and what it reads
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kVocalsMetersProperty) { size = sizeof(VocalsMeters); writable = false; return noErr; }
            // Order's words (40320 orders: no list, the words are made from the number, frostvocals::orderText)
            if (id == kAudioUnitProperty_ParameterStringFromValue) { size = sizeof(AudioUnitParameterStringFromValue); writable = false; return noErr; }
            if (id == kAudioUnitProperty_ParameterValueFromString) { size = sizeof(AudioUnitParameterValueFromString); writable = false; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR(kVocalsBundleID));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kVocalsViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_ParameterStringFromValue) {
            auto *q = static_cast<AudioUnitParameterStringFromValue *>(data);
            if (q->inParamID != (AudioUnitParameterID)frostvocals::idOf(frostvocals::sGlobal, frostvocals::gOrder)) return kAudioUnitErr_InvalidPropertyValue;
            float v = q->inValue ? *q->inValue : Globals()->GetParameter(q->inParamID);
            char t[160]; frostvocals::orderText((int)std::lround(v), t, sizeof t);
            q->outString = CFStringCreateWithCString(nullptr, t, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_ParameterValueFromString) {
            auto *q = static_cast<AudioUnitParameterValueFromString *>(data);
            if (q->inParamID != (AudioUnitParameterID)frostvocals::idOf(frostvocals::sGlobal, frostvocals::gOrder) || !q->inString) return kAudioUnitErr_InvalidPropertyValue;
            char t[256]; if (!CFStringGetCString(q->inString, t, sizeof t, kCFStringEncodingUTF8)) return kAudioUnitErr_InvalidPropertyValue;
            int k = frostvocals::orderFromText(t); if (k < 0) return kAudioUnitErr_InvalidPropertyValue;
            q->outValue = (AudioUnitParameterValue)k;
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kVocalsMetersProperty) {
            auto *m = static_cast<VocalsMeters *>(data);
            m->inPeak = inPeak.exchange(0.f, std::memory_order_relaxed); m->outPeak = outPeak.exchange(0.f, std::memory_order_relaxed);
            m->voiced = voiced.load(std::memory_order_relaxed); m->heardMidi = heard.load(std::memory_order_relaxed);
            m->sungMidi = sung.load(std::memory_order_relaxed); m->echoSeconds = echoSec.load(std::memory_order_relaxed);
            m->squeezeDb = squeeze.load(std::memory_order_relaxed);
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }
    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        rack = std::make_unique<frostvocals::Rack>();
        rack->prepare(GetSampleRate(), (int)GetMaxFramesPerSlice());
        push(); rack->setBeat(beat()); rack->roomNow(); rack->reset();
        L.assign(GetMaxFramesPerSlice(), 0.f); R.assign(GetMaxFramesPerSlice(), 0.f);
        saidLatency = rack->latency(); lastRoom = rack->wantedRoom(); still = 0;
        health.start(GetSampleRate(), GetMaxFramesPerSlice());
        startHelper();
        return noErr;
    }
    void Cleanup() override { stopHelper(); health.stop(); rack.reset(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (rack) { push(); rack->reset(); } return AUEffectBase::Reset(s, e); }
    Float64 GetLatency() override { return rack ? rack->latency() / GetSampleRate() : 0; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return rack ? rack->tail() : 1.0; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override {
        static const AUChannelInfo io[] = {{1, 1}, {1, 2}, {2, 2}};
        if (out) *out = io;
        return 3;
    }
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        int i = frostvocals::indexOfId((int)id);
        if (i < 0) return kAudioUnitErr_InvalidParameter;
        const frostvocals::RackParam &p = frostvocals::params()[i];
        info.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable;
        info.unit = frost::auUnit(p.unit); info.minValue = p.min; info.maxValue = p.max; info.defaultValue = p.def;
        if (p.id == frostvocals::idOf(frostvocals::sGlobal, frostvocals::gOrder)) info.flags |= kAudioUnitParameterFlag_ValuesHaveStrings;
        // "TUNE: Speed": the block's word, then the block's own name for the knob
        std::string name = std::string(frostvocals::slotWord(p.slot)) + ": " + p.name;
        CFStringRef cf = CFStringCreateWithCString(nullptr, name.c_str(), kCFStringEncodingUTF8);
        ausdk::AUBase::FillInParameterName(info, cf, true);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        int i = frostvocals::indexOfId((int)id);
        if (scope != kAudioUnitScope_Global || i < 0 || !frostvocals::params()[i].choices) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        const frostvocals::RackParam &p = frostvocals::params()[i];
        int n = (int)(p.max - p.min + 1);
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, n, &kCFTypeArrayCallBacks);
        for (int k = 0; k < n; k++) { CFStringRef s = CFStringCreateWithCString(nullptr, p.choices[k], kCFStringEncodingUTF8); CFArrayAppendValue(a, s); CFRelease(s); }
        *out = a;
        return noErr;
    }
    // the starting points, as FL's preset list
    OSStatus GetPresets(CFArrayRef *out) const override {
        if (!out) return noErr;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, (CFIndex)presets.size(), nullptr);
        for (const auto &p : presets) CFArrayAppendValue(a, &p);
        *out = a;
        return noErr;
    }
    OSStatus NewFactoryPresetSet(const AUPreset &preset) override {
        const auto &sp = frostvocals::startingPoints();
        if (preset.presetNumber < 0 || preset.presetNumber >= (SInt32)sp.size()) return kAudioUnitErr_InvalidPropertyValue;
        for (const auto &p : frostvocals::params()) Globals()->SetParameter((AudioUnitParameterID)p.id, p.def);
        for (int s = 0; s < frostvocals::kNumSlots; s++) Globals()->SetParameter((AudioUnitParameterID)frostvocals::idOf(s, 0), 0);
        for (const auto &x : sp[preset.presetNumber].set) { int id = frostvocals::idNamed(x.slot, x.knob); if (id >= 0) Globals()->SetParameter((AudioUnitParameterID)id, x.value); }
        SetAFactoryPresetAsCurrent(presets[preset.presetNumber]);
        return noErr;
    }
    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!rack || n > L.size()) return kAudioUnitErr_TooManyFramesToProcess;
        uint64_t t0 = health.begin();
        push(); double bt = beat(); rack->setBeat(bt);
        const float *a = static_cast<const float *>(in.mBuffers[0].mData);
        const float *b = in.mNumberBuffers > 1 ? static_cast<const float *>(in.mBuffers[1].mData) : a;
        float pin = 0, pout = 0;
        for (UInt32 i = 0; i < n; i++) { L[i] = a[i]; R[i] = b[i]; pin = std::max(pin, std::max(std::fabs(a[i]), std::fabs(b[i]))); }
        rack->process(L.data(), R.data(), (int)n);
        for (UInt32 i = 0; i < n; i++) pout = std::max(pout, std::max(std::fabs(L[i]), std::fabs(R[i])));
        // the window's meters (au/vocals_view.h): peaks kept until the window reads them, and what TUNE hears
        if (pin > inPeak.load(std::memory_order_relaxed)) inPeak.store(pin, std::memory_order_relaxed);
        if (pout > outPeak.load(std::memory_order_relaxed)) outPeak.store(pout, std::memory_order_relaxed);
        const vocaltune::Engine &t = rack->tuner();
        voiced.store(t.heardVoiced() ? 1.f : 0.f, std::memory_order_relaxed);
        heard.store((float)t.heardMidi(), std::memory_order_relaxed); sung.store((float)t.sungMidi(), std::memory_order_relaxed);
        squeeze.store((float)rack->compSqueeze(), std::memory_order_relaxed);
        { int ti = frostvocals::idNamed(frostvocals::sEcho, "Time");
          int steps = 1 + (int)std::lround(rack->get(ti) / 100.0 * 15);
          echoSec.store((float)std::clamp(std::clamp(bt, 0.2, 2.0) * steps / 4, 0.03, 3.6), std::memory_order_relaxed); }
        for (UInt32 c = 0; c < out.mNumberBuffers; c++) {
            float *d = static_cast<float *>(out.mBuffers[c].mData);
            if (out.mNumberBuffers == 1) for (UInt32 i = 0; i < n; i++) d[i] = 0.5f * (L[i] + R[i]);
            else { const float *s = c == 1 ? R.data() : L.data(); for (UInt32 i = 0; i < n; i++) d[i] = s[i]; }
        }
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }

private:
    void push() { for (const auto &p : frostvocals::params()) rack->set(p.id, Globals()->GetParameter((AudioUnitParameterID)p.id)); }
    double beat() {                       // one beat of FL's tempo, in seconds (120 when the host says nothing)
        Float64 b = 0, t = 0;
        if (CallHostBeatAndTempo(&b, &t) == noErr && t > 1) return 60.0 / t;
        return 0.5;
    }
    // every 50 ms, off the audio thread (kit/helper_timer.hpp): a reverb room whose knobs have held still 0.15 s is
    // built and handed over, used-up rooms are freed, and FL is told when the delay changes (TUNE's Live switch)
    void startHelper() { helper.start(50, [this] { tick(); }); }
    void stopHelper() { helper.stop(); }
    void tick() {
        if (!rack) return;
        boothfx::ReverbKnobs k = rack->wantedRoom();
        if (!boothfx::sameRoom(k, lastRoom)) { lastRoom = k; still = 0; } else if (still < 1000) still += 50;
        if (still >= 150) rack->serviceRoom();
        int lat = rack->latency();
        if (lat != saidLatency) { saidLatency = lat; PropertyChanged(kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0); }
    }
    std::unique_ptr<frostvocals::Rack> rack;
    std::vector<float> L, R; std::vector<AUPreset> presets;
    frost::HelperTimer helper;
    boothfx::ReverbKnobs lastRoom; int still = 0, saidLatency = 0;
    std::atomic<float> inPeak{0}, outPeak{0}, voiced{0}, heard{0}, sung{0}, echoSec{0.25f}, squeeze{0};
    HealthLog health{(std::string(frost::kVendor) + ": " + frostvocals::kInfo.name).c_str(), frostvocals::kInfo.shortName};
};
AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, FrostVocalsAU)
