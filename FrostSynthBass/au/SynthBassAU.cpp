// Audio Unit (v2) instrument for FL Studio: FROST SYNTH BASS (FrostSynthBass.component, aumu FSyB FrML). One voice:
// two oscillators an octave apart into a resonant low-pass that every new note throws open (src/synth.hpp); WHICH
// sound is a row of src/sounds.hpp. His ask, 2026-11-24: "can you make a synth that sounds like the bass in holy ghost
// by the bar-kays". The window is SynthBassView.mm.
#include "AudioUnitSDK.h"
#include "../src/synth.hpp"
#include "sb_params.h"
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU<>, the suite's one instrument base
#include "../../FrostSuite/kit/live_au.hpp"
#include <atomic>
#include <cstring>

namespace {

// where each knob of kSbParams lands in the engine, in the same order
constexpr float fsyn::Knobs::*kLands[kSbNumParams] = {
    &fsyn::Knobs::volumeDb, &fsyn::Knobs::glide, &fsyn::Knobs::cutoff, &fsyn::Knobs::peak, &fsyn::Knobs::sweep, &fsyn::Knobs::fall,
    &fsyn::Knobs::under, &fsyn::Knobs::apart, &fsyn::Knobs::drive, &fsyn::Knobs::weight, &fsyn::Knobs::release, &fsyn::Knobs::tune};
constexpr AudioUnitParameterUnit kUnits[] = {kAudioUnitParameterUnit_Generic, kAudioUnitParameterUnit_Decibels, kAudioUnitParameterUnit_Seconds, kAudioUnitParameterUnit_Cents};
#define SB_STATE_KEY CFSTR("frost-synth-bass-sound")
#define SB_BUNDLE_ID CFSTR("com.frostmilano.frostsynthbass")

class SynthBassAU : public frost::InstrumentAU<> {
public:
    explicit SynthBassAU(AudioComponentInstance instance) : InstrumentAU(instance, 1, /*tail, s*/ 1.0, /*the mod wheel*/ false) {
        CreateElements();
        Globals()->UseIndexedParameters(kSbNumParams);
        for (uint32_t i = 0; i < kSbNumParams; i++) Globals()->SetParameter(i, kSbParams[i].def);
        std::memset(&shown, 0, sizeof shown); shown.pitchKey = -1;
        frost::live::born(instance);
    }
    ~SynthBassAU() override { frost::live::gone(GetComponentInstance()); }

    OSStatus Initialize() override {
        if (OSStatus bad = monoOrStereoOutputs(1)) return bad;
        if (OSStatus bad = InstrumentAU::Initialize()) return bad;
        synth.prepare(Output(0).GetStreamFormat().mSampleRate, chosen.load());
        notes.clear();
        return noErr;
    }
    OSStatus Reset(AudioUnitScope, AudioUnitElement) override { synth.reset(); notes.clear(); return noErr; }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global || id >= kSbNumParams) return kAudioUnitErr_InvalidParameter;
        const SbParamSpec &p = kSbParams[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def, kUnits[p.unit]);
        return noErr;
    }

    // ---- the three things only this plugin answers: its window's class, which sound, and what the window draws
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) switch (id) {
            case kAudioUnitProperty_CocoaUI: size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr;
            case kSbSoundProperty: size = sizeof(UInt32); writable = true; return noErr;
            case kSbLookProperty: size = sizeof(SbLook); writable = false; return noErr;
        }
        return InstrumentAU::GetPropertyInfo(id, scope, element, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, void *out) override {
        if (scope == kAudioUnitScope_Global) switch (id) {
            case kAudioUnitProperty_CocoaUI: {
                CFBundleRef bundle = CFBundleGetBundleWithIdentifier(SB_BUNDLE_ID);
                if (!bundle) return kAudioUnitErr_InvalidProperty;
                AudioUnitCocoaViewInfo info = {CFBundleCopyBundleURL(bundle), {CFSTR(kSbViewFactoryClass)}};
                std::memcpy(out, &info, sizeof info);
                return noErr;
            }
            case kSbSoundProperty: { const UInt32 place = (UInt32)chosen.load(); std::memcpy(out, &place, sizeof place); return noErr; }
            case kSbLookProperty: {
                while (lookBusy.test_and_set(std::memory_order_acquire)) {}
                std::memcpy(out, &shown, sizeof shown);
                lookBusy.clear(std::memory_order_release);
                return noErr;
            }
        }
        return InstrumentAU::GetProperty(id, scope, element, out);
    }
    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, const void *in, UInt32 size) override {
        if (scope != kAudioUnitScope_Global || id != kSbSoundProperty) return InstrumentAU::SetProperty(id, scope, element, in, size);
        UInt32 place = ~0u;
        if (size >= sizeof place) std::memcpy(&place, in, sizeof place);
        if (place >= (UInt32)fsyn::kNumSounds) return kAudioUnitErr_InvalidPropertyValue;
        chosen.store((int)place);
        return noErr;
    }

    // ---- a saved project names its sound by id, so a list that grows or is re-ordered still opens on the same sound
    OSStatus SaveState(CFPropertyListRef *state) override {
        if (OSStatus bad = InstrumentAU::SaveState(state)) return bad;
        if (!state || !*state || CFGetTypeID(*state) != CFDictionaryGetTypeID()) return noErr;
        CFMutableDictionaryRef withSound = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)*state);
        CFStringRef id = CFStringCreateWithCString(nullptr, fsyn::kSounds[chosen.load()].id, kCFStringEncodingUTF8);
        CFDictionarySetValue(withSound, SB_STATE_KEY, id);
        CFRelease(id); CFRelease(*state);
        *state = withSound;
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef state) override {
        if (OSStatus bad = InstrumentAU::RestoreState(state)) return bad;
        if (!state || CFGetTypeID(state) != CFDictionaryGetTypeID()) return noErr;
        CFTypeRef saved = CFDictionaryGetValue((CFDictionaryRef)state, SB_STATE_KEY);
        char id[64] = "";
        if (saved && CFGetTypeID(saved) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)saved, id, sizeof id, kCFStringEncodingUTF8);
        for (int s = 0; s < fsyn::kNumSounds; s++) if (std::strcmp(id, fsyn::kSounds[s].id) == 0) chosen.store(s);
        return noErr;
    }

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 frames) override {
        AudioBufferList &buffers = Output(0).GetBufferList();
        float *left = (float *)buffers.mBuffers[0].mData;
        float *right = buffers.mNumberBuffers > 1 ? (float *)buffers.mBuffers[1].mData : nullptr;
        synth.setSound(chosen.load());
        for (uint32_t i = 0; i < kSbNumParams; i++) synth.knobs.*kLands[i] = Globals()->GetParameter(i);
        Event due[kMaxEvents]; const int waiting = notes.drain(due);
        SbLook now; std::memset(&now, 0, sizeof now);
        int next = 0; UInt32 at = 0;
        while (at < frames) {
            for (; next < waiting && due[next].frame <= at; next++) {
                const Event &e = due[next];
                if (e.kind == Event::On) synth.noteOn(e.a, e.b);
                else if (e.kind == Event::Off) synth.noteOff(e.a);
                else if (e.kind == Event::Bend) synth.bend(((int)e.a | ((int)e.b << 7)) / 8192.0f - 1.0f);   // the pitch wheel, 14 bits, 8192 = centre
                else if (e.kind == Event::AllOff) synth.allOff();
            }
            const UInt32 upTo = next < waiting ? std::min(frames, std::max(at + 1, due[next].frame)) : frames;
            synth.process(left + at, right ? right + at : nullptr, (int)(upTo - at));
            for (int k = fsyn::kLowKey; k <= fsyn::kHighKey; k++) { now.key[k] = std::max(now.key[k], synth.keyLevel[k]); now.level = std::max(now.level, synth.keyLevel[k]); }
            at = upTo;
        }
        for (UInt32 extra = 2; extra < buffers.mNumberBuffers; extra++) std::memcpy(buffers.mBuffers[extra].mData, left, frames * sizeof(float));
        const fsyn::Sound &row = synth.row();
        now.cutoffHz = synth.cutoffNow; now.pitchKey = synth.pitchNow;
        now.restHz = (float)fsyn::restOf(row, synth.knobs.cutoff); now.openHz = (float)fsyn::openOf(row, synth.knobs.cutoff, synth.knobs.sweep);
        if (!lookBusy.test_and_set(std::memory_order_acquire)) { shown = now; lookBusy.clear(std::memory_order_release); }   // never waits on the window
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    fsyn::Engine synth;
    std::atomic<int> chosen{0};
    SbLook shown; std::atomic_flag lookBusy = ATOMIC_FLAG_INIT;
};
}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, SynthBassAU)
