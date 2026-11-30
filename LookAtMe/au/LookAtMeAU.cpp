// Audio Unit (v2) INSTRUMENT for FL Studio: LOOK AT ME (src/lookatme.hpp) -- 808s and trap sounds.
// Keys in (MIDI), stereo out. No latency. Its own bundle (LookAtMe.component, aumu LkMe FrML).
// Notes can arrive from two threads -- the host's audio thread and the window (clicking a sound's name plays it) --
// so they go through a small locked queue and are only acted on inside Render, at their sample (Frost Chip's way).
#include "AudioUnitSDK.h"
#include <AudioUnitSDK/MusicDeviceBase.h>
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU, NoteQueue, fillParamInfo (SUITE.md rule 1)
#include "../src/lookatme.hpp"
#include "LookAtMeShared.h"
#include <atomic>
#include <memory>
#include <mutex>

namespace {

using Event = frost::NoteEvent;          // the kit's key events: On, Off, Bend (a = lsb, b = msb), Mod (the wheel), AllOff
enum { evOn = Event::On, evOff = Event::Off, evBend = Event::Bend, evAllOff = Event::AllOff };

class LookAtMeAU : public frost::InstrumentAU<> {
public:
    explicit LookAtMeAU(AudioComponentInstance au) : InstrumentAU(au, 1, 10.0, false) {
        CreateElements();
        Globals()->UseIndexedParameters(lam::kNumParams);
        float v[lam::kNumParams]; lam::defaults(v); lam::applyPreset(lam::startSound(), v);
        for (int i = 0; i < lam::kNumParams; i++) Globals()->SetParameter(i, v[i]);
        presets.make([](int i) { return lam::presetName(i); });
        SetAFactoryPresetAsCurrent(presets[lam::startSound()]);
        frost::live::born(au);                               // pins this binary, then counts the copy alive (LookAtMeShared.h)
    }
    ~LookAtMeAU() override {
        void *me = GetComponentInstance();
        frost::live::gone(me);                               // waits for a window call in flight, then stops the windows
    }

    OSStatus Initialize() override {
        if (OSStatus e = monoOrStereoOutputs(1)) return e;
        OSStatus r = MusicDeviceBase::Initialize();
        if (r != noErr) return r;
        inst = std::make_unique<lam::Instrument>();
        knobs(); inst->prepare(Output(0).GetStreamFormat().mSampleRate);
        notes.clear();
        return noErr;
    }
    void Cleanup() override { inst.reset(); MusicDeviceBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (inst) inst->clear(); notes.clear(); return MusicDeviceBase::Reset(s, e); }


    // ---- controls
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)lam::kNumParams) return kAudioUnitErr_InvalidParameter;
        const lam::Spec p = lam::spec((int)id);
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def, p.kind == lam::kindChoice ? kAudioUnitParameterUnit_Indexed : kAudioUnitParameterUnit_Generic);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || id >= (AudioUnitParameterID)lam::kNumParams) return kAudioUnitErr_InvalidProperty;
        const lam::Spec p = lam::spec((int)id);
        if (p.kind != lam::kindChoice) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i <= (int)p.max; i++) {
            CFStringRef s = CFStringCreateWithCString(nullptr, p.choices[i], kCFStringEncodingUTF8);
            CFArrayAppendValue(a, s); CFRelease(s);
        }
        *out = a;
        return noErr;
    }

    // ---- the factory sounds
    OSStatus GetPresets(CFArrayRef *out) const override { return presets.list(out); }
    OSStatus NewFactoryPresetSet(const AUPreset &preset) override {
        SInt32 n = preset.presetNumber;
        if (n < 0 || n >= lam::kNumPresets) return kAudioUnitErr_InvalidPropertyValue;
        float v[lam::kNumParams]; for (int i = 0; i < lam::kNumParams; i++) v[i] = Globals()->GetParameter(i);
        lam::applyPreset(n, v);
        for (int i = 0; i < lam::kNumParams; i++) Globals()->SetParameter(i, v[i]);
        SetAFactoryPresetAsCurrent(presets[n]);
        return noErr;
    }

    // ---- the window lives in this same bundle (au/LookAtMeView.mm); the meter feeds its pumping speaker
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        if (id == kLamProperty_Meter && scope == kAudioUnitScope_Global) { size = sizeof(LamMeter); writable = false; return noErr; }
        return MusicDeviceBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id == kLamProperty_Meter && scope == kAudioUnitScope_Global) {
            auto *m = static_cast<LamMeter *>(data);
            m->level = meter.load(std::memory_order_relaxed); m->hz = meterHz.load(std::memory_order_relaxed); m->count = renders.load(std::memory_order_relaxed);
            return noErr;
        }
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR(kLamBundleId));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kLamViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        return MusicDeviceBase::GetProperty(id, scope, el, data);
    }

    // ---- keys

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 n) override {
        if (!inst) return kAudioUnitErr_Uninitialized;
        AudioBufferList &bl = Output(0).GetBufferList();
        knobs();
        Event ev[kMaxEvents]; int ne = notes.drain(ev);
        float *out0 = static_cast<float *>(bl.mBuffers[0].mData);
        float *out1 = bl.mNumberBuffers > 1 ? static_cast<float *>(bl.mBuffers[1].mData) : nullptr;
        int next = 0; double sum = 0;
        auto act = [&](const Event &e) {
            switch (e.kind) {
                case evOn: inst->noteOn(e.a, e.b / 127.0f); break;
                case evOff: inst->noteOff(e.a); break;
                case evBend: inst->wheel(((((int)e.b << 7) | e.a) - 8192) / 8192.0); break;
                default: inst->allOff(); break;
            }
        };
        for (UInt32 i = 0; i < n; i++) {
            while (next < ne && ev[next].frame <= i) act(ev[next++]);
            float L, R; inst->next(L, R);
            if (out1) { out0[i] = L; out1[i] = R; } else out0[i] = 0.5f * (L + R);
            sum += 0.5 * ((double)L * L + (double)R * R);
        }
        while (next < ne) act(ev[next++]);                    // an event stamped past this buffer: act on it now, not never
        for (UInt32 c = 2; c < bl.mNumberBuffers; c++) memcpy(bl.mBuffers[c].mData, out0, n * sizeof(float));
        meter.store(n ? (float)std::sqrt(sum / n) : 0.0f, std::memory_order_relaxed);
        meterHz.store((float)inst->e8.nowHz(), std::memory_order_relaxed);
        renders.fetch_add(1, std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    void knobs() { for (int i = 0; i < lam::kNumParams; i++) inst->p[i] = Globals()->GetParameter(i); inst->knobs(); }

    std::unique_ptr<lam::Instrument> inst;
    frost::au::PresetList<lam::kNumPresets> presets;
    std::atomic<float> meter{0}, meterHz{0}; std::atomic<uint32_t> renders{0};
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, LookAtMeAU)
