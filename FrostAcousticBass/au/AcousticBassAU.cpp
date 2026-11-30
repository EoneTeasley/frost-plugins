// Audio Unit (v2) instrument for FL Studio: FROST ACOUSTIC BASS (FrostAcousticBass.component, aumu FABs FrML). A plucked
// string into a hollow wooden body (src/abass.hpp); WHICH sound is a row of src/sounds.hpp. His ask, 2026-11-24: "can you
// make an accoustic bass sounding instrument as a plugin liek the one the violent femmeds uses". The window
// (AcousticBassView.mm) is the bass itself: click a string at a fret to play it.
#include "AudioUnitSDK.h"
#include "../src/abass.hpp"
#include "ab_params.h"
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU<>, the one instrument base (SUITE.md rule 6)
#include "../../FrostSuite/kit/live_au.hpp"
#include <atomic>
#include <cstring>

namespace {

constexpr float abass::Knobs::*kKnobOf[kAbNumParams] = {   // each knob's place in the engine, in the order of kAbParams
    &abass::Knobs::volumeDb, &abass::Knobs::body, &abass::Knobs::boomDb, &abass::Knobs::bright, &abass::Knobs::ring,
    &abass::Knobs::buzz, &abass::Knobs::finger, &abass::Knobs::squeeze, &abass::Knobs::release, &abass::Knobs::pluck,
    &abass::Knobs::lateMs, &abass::Knobs::life, &abass::Knobs::bendRange};
const CFStringRef kSavedSound = CFSTR("frost-acoustic-bass-sound");

class AcousticBassAU : public frost::InstrumentAU<> {
public:
    explicit AcousticBassAU(AudioComponentInstance au) : InstrumentAU(au, 1, /*tail s*/ 3.0, /*mod wheel*/ false) {
        CreateElements();
        Globals()->UseIndexedParameters(kAbNumParams);
        for (uint32_t p = 0; p < kAbNumParams; p++) Globals()->SetParameter(p, kAbParams[p].def);
        for (auto &k : lit) k.store(0);
        frost::live::born(au);
    }
    ~AcousticBassAU() override { frost::live::gone(GetComponentInstance()); }

    OSStatus Initialize() override {
        OSStatus r = monoOrStereoOutputs(1);
        if (r == noErr) r = InstrumentAU::Initialize();
        if (r == noErr) { bass.prepare(Output(0).GetStreamFormat().mSampleRate, chosen.load()); notes.clear(); }
        return r;
    }
    OSStatus Reset(AudioUnitScope, AudioUnitElement) override { bass.reset(); notes.clear(); return noErr; }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global || id >= kAbNumParams) return kAudioUnitErr_InvalidParameter;
        const AudioUnitParameterUnit units[5] = {kAudioUnitParameterUnit_Generic, kAudioUnitParameterUnit_Decibels, kAudioUnitParameterUnit_Seconds, kAudioUnitParameterUnit_Milliseconds, kAudioUnitParameterUnit_RelativeSemiTones};
        const AbParamSpec &p = kAbParams[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def, units[p.unit]);
        return noErr;
    }

    // ---- the window's own properties: the sound (read and written), the lights (read)
    static UInt32 sizeOf(AudioUnitPropertyID id) {
        switch (id) {
            case kAudioUnitProperty_CocoaUI: return sizeof(AudioUnitCocoaViewInfo);
            case kAbSoundProperty: return sizeof(UInt32);
            case kAbLookProperty: return sizeof(AbLook);
            default: return 0;
        }
    }
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope != kAudioUnitScope_Global || !sizeOf(id)) return InstrumentAU::GetPropertyInfo(id, scope, el, size, writable);
        size = sizeOf(id); writable = id == kAbSoundProperty;
        return noErr;
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *out) override {
        if (scope != kAudioUnitScope_Global || !sizeOf(id)) return InstrumentAU::GetProperty(id, scope, el, out);
        if (id == kAbSoundProperty) { const UInt32 at = (UInt32)chosen.load(); memcpy(out, &at, sizeof at); return noErr; }
        if (id == kAbLookProperty) {
            AbLook look;
            for (int k = 0; k < 128; k++) look.key[k] = lit[k].load(std::memory_order_relaxed);
            look.level = level.load(std::memory_order_relaxed);
            for (int k = 0; k < 128; k++) look.string[k] = (int8_t)onString[k].load(std::memory_order_relaxed);
            memcpy(out, &look, sizeof look); return noErr;
        }
        CFBundleRef bundle = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostacousticbass"));
        if (!bundle) return kAudioUnitErr_InvalidProperty;
        AudioUnitCocoaViewInfo view = {CFBundleCopyBundleURL(bundle), {CFSTR(kAbViewFactoryClass)}};
        memcpy(out, &view, sizeof view);
        return noErr;
    }
    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, const void *in, UInt32 size) override {
        if (scope != kAudioUnitScope_Global || id != kAbSoundProperty) return InstrumentAU::SetProperty(id, scope, el, in, size);
        if (size < sizeof(UInt32)) return kAudioUnitErr_InvalidPropertyValue;
        UInt32 at; memcpy(&at, in, sizeof at);
        if (at >= (UInt32)abass::kNumSounds) return kAudioUnitErr_InvalidPropertyValue;
        chosen.store((int)at);
        return noErr;
    }

    // ---- a saved project names its sound by id, so a new row never moves an old project's sound
    OSStatus SaveState(CFPropertyListRef *state) override {
        const OSStatus r = InstrumentAU::SaveState(state);
        if (r != noErr || !state || !*state || CFGetTypeID(*state) != CFDictionaryGetTypeID()) return r;
        CFMutableDictionaryRef copy = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)*state);
        CFStringRef name = CFStringCreateWithCString(nullptr, abass::kSounds[chosen.load()].id, kCFStringEncodingUTF8);
        CFDictionarySetValue(copy, kSavedSound, name); CFRelease(name);
        CFRelease(*state); *state = copy;
        return r;
    }
    OSStatus RestoreState(CFPropertyListRef state) override {
        const OSStatus r = InstrumentAU::RestoreState(state);
        if (r != noErr || !state || CFGetTypeID(state) != CFDictionaryGetTypeID()) return r;
        CFStringRef saved = (CFStringRef)CFDictionaryGetValue((CFDictionaryRef)state, kSavedSound);
        if (!saved || CFGetTypeID(saved) != CFStringGetTypeID()) return noErr;
        char name[96] = ""; CFStringGetCString(saved, name, sizeof name, kCFStringEncodingUTF8);
        for (int i = 0; i < abass::kNumSounds; i++) if (!strcmp(name, abass::kSounds[i].id)) { chosen.store(i); break; }
        return noErr;
    }

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 frames) override {
        AudioBufferList &buffers = Output(0).GetBufferList();
        float *l = (float *)buffers.mBuffers[0].mData, *r = buffers.mNumberBuffers > 1 ? (float *)buffers.mBuffers[1].mData : nullptr;
        bass.setSound(chosen.load());
        for (uint32_t p = 0; p < kAbNumParams; p++) bass.knobs.*kKnobOf[p] = Globals()->GetParameter(p);
        frost::NoteEvent ev[kMaxEvents]; const int count = notes.drain(ev);
        float bright[128] = {};
        UInt32 done = 0; int next = 0;
        while (done < frames) {
            for (; next < count && ev[next].frame <= done; next++) {
                if (ev[next].kind == frost::NoteEvent::On) bass.noteOn(ev[next].a, ev[next].b);
                else if (ev[next].kind == frost::NoteEvent::Off) bass.noteOff(ev[next].a);
                else if (ev[next].kind == frost::NoteEvent::AllOff) bass.allOff();
                else if (ev[next].kind == frost::NoteEvent::Bend) bass.bend((((int)ev[next].b << 7 | ev[next].a) - 8192) / 8192.0f);
            }
            UInt32 until = frames;
            if (next < count) until = std::min(frames, std::max(done + 1, ev[next].frame));
            bass.process(l + done, r ? r + done : nullptr, (int)(until - done));
            for (int k = abass::kLowKey; k <= abass::kHighKey; k++) { bright[k] = std::max(bright[k], bass.keyLevel[k]); if (bass.keyLevel[k] > 0) onString[k].store(bass.keyString[k], std::memory_order_relaxed); }
            done = until;
        }
        for (UInt32 c = 2; c < buffers.mNumberBuffers; c++) memcpy(buffers.mBuffers[c].mData, l, frames * sizeof(float));
        float top = 0; for (UInt32 i = 0; i < frames; i++) top = std::max(top, std::fabs(l[i]));
        for (int k = 0; k < 128; k++) lit[k].store(bright[k], std::memory_order_relaxed);
        level.store(std::max(top, level.load(std::memory_order_relaxed) * 0.85f), std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    abass::Engine bass;
    std::atomic<int> chosen{0};
    std::atomic<float> lit[128], level{0}; std::atomic<int> onString[128] = {};
};
}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, AcousticBassAU)
