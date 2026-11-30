// Audio Unit (v2) INSTRUMENT for FL Studio: FROST WATER HARP (src/frost_waterharp.hpp) -- a bowed waterphone.
// Keys in (MIDI): a key = the bow on that rod, velocity = how hard it presses, the mod wheel tilts the bow (ANGLE), the pitch
// wheel bends +-2. Stereo out, no latency. Its own bundle (FrostWaterHarp.component, aumu FWHp FrML).
// Notes go through a small locked queue and are acted on inside Render at their sample (Frost Chip's way). The window's
// bow arrives as a property (rod + speed) and is read once per buffer.
#include "AudioUnitSDK.h"
#include <AudioUnitSDK/MusicDeviceBase.h>
#include "../../FrostSuite/kit/instrument_au.hpp"   // the suite's one instrument AU base (note queue, MIDI handlers, channels, tail)
#include "../src/frost_waterharp.hpp"
#include "FrostWaterHarpShared.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <set>
#include "../../FrostSuite/kit/live_au.hpp"   // the suite's one is-the-plugin-alive guard (born/gone/with, pins the binary)

namespace {

using Event = frost::NoteEvent;   // kind: note on, note off, bend (a lsb, b msb), mod wheel, all off
enum { evOn = Event::On, evOff = Event::Off, evBend = Event::Bend, evMod = Event::Mod, evAllOff = Event::AllOff };

class FrostWaterHarpAU : public frost::InstrumentAU<> {
public:
    explicit FrostWaterHarpAU(AudioComponentInstance au) : InstrumentAU(au, 1, /*tail: the longest RING (13.5 s) and the room after it*/ 16.0, /*cc 1 = ANGLE*/ true) {
        CreateElements();
        Globals()->UseIndexedParameters(fwh::kNumParams);
        float v[fwh::kNumParams]; fwh::defaults(v); fwh::applyPreset(0, v);
        for (int i = 0; i < fwh::kNumParams; i++) Globals()->SetParameter(i, v[i]);
        presets.make([](int i) { return fwh::presetName(i); });
        SetAFactoryPresetAsCurrent(presets[0]);
        for (auto &r : rod) r.store(0);
        frost::live::born(GetComponentInstance());
    }
    ~FrostWaterHarpAU() override {
        void *me = GetComponentInstance();
        frost::live::gone(me);   // waits for a window call in flight, then tells the windows
    }

    OSStatus Initialize() override {
        if (OSStatus e = monoOrStereoOutputs(1)) return e;
        OSStatus r = MusicDeviceBase::Initialize();
        if (r != noErr) return r;
        int maxF = (int)GetMaxFramesPerSlice();
        inst = std::make_unique<fwh::Instrument>();
        knobs(); inst->prepare(Output(0).GetStreamFormat().mSampleRate, std::min(maxF, 1024));
        spare.assign(std::max(maxF, 64), 0.0f);
        notes.clear();
        return noErr;
    }
    void Cleanup() override { inst.reset(); MusicDeviceBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (inst) inst->clear(); notes.clear(); return MusicDeviceBase::Reset(s, e); }


    // ---- controls
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)fwh::kNumParams) return kAudioUnitErr_InvalidParameter;
        const fwh::Spec p = fwh::spec((int)id);
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def);
        return noErr;
    }

    // ---- the starting points (the moons)
    OSStatus GetPresets(CFArrayRef *out) const override { return presets.list(out); }
    OSStatus NewFactoryPresetSet(const AUPreset &preset) override {
        SInt32 n = preset.presetNumber;
        if (n < 0 || n >= fwh::kNumPresets) return kAudioUnitErr_InvalidPropertyValue;
        float v[fwh::kNumParams]; for (int i = 0; i < fwh::kNumParams; i++) v[i] = Globals()->GetParameter(i);
        fwh::applyPreset(n, v);
        for (int i = 0; i < fwh::kNumParams; i++) Globals()->SetParameter(i, v[i]);
        SetAFactoryPresetAsCurrent(presets[n]);
        return noErr;
    }

    // ---- the window (au/FrostWaterHarpView.mm, same bundle), its meter and its bow
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kFwhProperty_Meter) { size = sizeof(FwhMeter); writable = false; return noErr; }
            if (id == kFwhProperty_Bow) { size = sizeof(FwhBow); writable = true; return noErr; }
        }
        return MusicDeviceBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id == kFwhProperty_Meter && scope == kAudioUnitScope_Global) {
            auto *m = static_cast<FwhMeter *>(data);
            for (int i = 0; i < kFwhRods; i++) m->rod[i] = rod[i].load(std::memory_order_relaxed);
            m->level = level.load(std::memory_order_relaxed); m->bowRod = bowRod.load(std::memory_order_relaxed);
            m->bowSpeed = bowSpeed.load(std::memory_order_relaxed);
            m->sloshX = sloshX.load(std::memory_order_relaxed); m->sloshY = sloshY.load(std::memory_order_relaxed);
            m->count = renders.load(std::memory_order_relaxed); m->angle = angle.load(std::memory_order_relaxed);
            m->hand = hand.load(std::memory_order_relaxed); m->handOn = handOn.load(std::memory_order_relaxed);
            return noErr;
        }
        if (id == kFwhProperty_Bow && scope == kAudioUnitScope_Global) {
            auto *b = static_cast<FwhBow *>(data); b->rod = mRod.load(); b->speed = mSpeed.load(); return noErr;
        }
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR(kFwhBundleId));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kFwhViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        return MusicDeviceBase::GetProperty(id, scope, el, data);
    }
    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, const void *data, UInt32 size) override {
        if (id == kFwhProperty_Bow && scope == kAudioUnitScope_Global) {
            if (size < sizeof(FwhBow)) return kAudioUnitErr_InvalidPropertyValue;
            const auto *b = static_cast<const FwhBow *>(data);
            mRod.store(b->rod >= 0 && b->rod < kFwhRods ? b->rod : -1); mSpeed.store(std::max(0.0f, std::min(1.0f, b->speed)));
            return noErr;
        }
        return MusicDeviceBase::SetProperty(id, scope, el, data, size);
    }

    // ---- keys

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 n) override {
        if (!inst) return kAudioUnitErr_Uninitialized;
        AudioBufferList &bl = Output(0).GetBufferList();
        knobs();
        inst->mouseBow(mRod.load(std::memory_order_relaxed), mSpeed.load(std::memory_order_relaxed));
        Event ev[kMaxEvents]; int ne = notes.drain(ev);
        float *out0 = static_cast<float *>(bl.mBuffers[0].mData);
        float *out1 = bl.mNumberBuffers > 1 ? static_cast<float *>(bl.mBuffers[1].mData) : nullptr;
        if (!out1) { if (spare.size() < n) return kAudioUnitErr_TooManyFramesToProcess; out1 = spare.data(); }
        auto act = [&](const Event &e) {
            switch (e.kind) {
                case evOn: inst->noteOn(e.a, e.b / 127.0f); break;
                case evOff: inst->noteOff(e.a); break;
                case evBend: inst->wheel(((((int)e.b << 7) | e.a) - 8192) / 8192.0); break;
                case evMod: inst->modWheel(e.a / 127.0f); break;
                default: inst->allOff(); break;
            }
        };
        UInt32 at = 0; int next = 0;
        while (at < n) {
            while (next < ne && ev[next].frame <= at) act(ev[next++]);
            UInt32 until = next < ne ? std::min<UInt32>(n, std::max<UInt32>(ev[next].frame, at + 1)) : n;
            inst->process(out0 + at, out1 + at, (int)(until - at));
            at = until;
        }
        while (next < ne) act(ev[next++]);                    // stamped past this buffer: act on it now, not never
        double sum = 0;
        if (bl.mNumberBuffers == 1) for (UInt32 i = 0; i < n; i++) { out0[i] = 0.5f * (out0[i] + out1[i]); sum += (double)out0[i] * out0[i]; }
        else for (UInt32 i = 0; i < n; i++) sum += 0.5 * ((double)out0[i] * out0[i] + (double)out1[i] * out1[i]);
        for (UInt32 c = 2; c < bl.mNumberBuffers; c++) memcpy(bl.mBuffers[c].mData, out0, n * sizeof(float));
        for (int i = 0; i < kFwhRods; i++) rod[i].store(inst->rodLevel[i], std::memory_order_relaxed);
        level.store(n ? (float)std::sqrt(sum / n) : 0.0f, std::memory_order_relaxed);
        bowRod.store(inst->bowRod, std::memory_order_relaxed); bowSpeed.store(inst->bowSpeed, std::memory_order_relaxed);
        sloshX.store(inst->sloshX, std::memory_order_relaxed); sloshY.store(inst->sloshY, std::memory_order_relaxed);
        angle.store(inst->angleNow(), std::memory_order_relaxed);
        hand.store(inst->bowHand, std::memory_order_relaxed); handOn.store(inst->bowHandOn ? 1 : 0, std::memory_order_relaxed);
        renders.fetch_add(1, std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    void knobs() { for (int i = 0; i < fwh::kNumParams; i++) inst->p[i] = Globals()->GetParameter(i); inst->knobs(); }

    std::unique_ptr<fwh::Instrument> inst;
    std::vector<float> spare;
    frost::au::PresetList<fwh::kNumPresets> presets;
    std::atomic<float> rod[kFwhRods], level{0}, bowSpeed{0}, sloshX{0}, sloshY{0}, mSpeed{0}, angle{0}, hand{0};
    std::atomic<int32_t> handOn{0};
    std::atomic<int> bowRod{-1}, mRod{-1};
    std::atomic<uint32_t> renders{0};
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, FrostWaterHarpAU)
