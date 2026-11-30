// Audio Unit (v2) instrument for FL Studio: FROST FUNK BASS (FrostFunkBass.component, aumu FFnk FrML). A plucked bass
// string into an envelope filter (src/bass.hpp); WHICH sound is a row of src/sounds.hpp. His ask, 2026-11-24: "can you
// make a synth that does what thunder cats bass does in his hit". The window (BassView.mm) shows the filter moving.
#include "AudioUnitSDK.h"
#include "../src/bass.hpp"
#include "fb_params.h"
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU<>, the one instrument base (SUITE.md rule 6)
#include "../../FrostSuite/kit/live_au.hpp"
#include <atomic>
#include <cstring>

namespace {

// each knob's place in the engine, in the order of kFbParams
constexpr float fbass::Knobs::*kKnob[kFbNumParams] = {
    &fbass::Knobs::volumeDb, &fbass::Knobs::quack, &fbass::Knobs::sweep, &fbass::Knobs::speed, &fbass::Knobs::bright, &fbass::Knobs::sub,
    &fbass::Knobs::octave, &fbass::Knobs::drive, &fbass::Knobs::squeeze, &fbass::Knobs::release, &fbass::Knobs::filter, &fbass::Knobs::middle};
const CFStringRef kSoundKey = CFSTR("frost-funk-bass-sound");

class BassAU : public frost::InstrumentAU<> {
public:
    explicit BassAU(AudioComponentInstance au) : InstrumentAU(au, 1, /*tail s*/ 2.0, /*mod wheel*/ false) {
        CreateElements();
        Globals()->UseIndexedParameters(kFbNumParams);
        for (uint32_t p = 0; p < kFbNumParams; p++) Globals()->SetParameter(p, kFbParams[p].def);
        for (auto &k : lit) k.store(0);
        frost::live::born(au);
    }
    ~BassAU() override { frost::live::gone(GetComponentInstance()); }

    OSStatus Initialize() override {
        OSStatus r = monoOrStereoOutputs(1);
        if (r == noErr) r = InstrumentAU::Initialize();
        if (r == noErr) { engine.prepare(Output(0).GetStreamFormat().mSampleRate, sound.load()); notes.clear(); }
        return r;
    }
    OSStatus Reset(AudioUnitScope, AudioUnitElement) override { engine.reset(); notes.clear(); return noErr; }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global || id >= kFbNumParams) return kAudioUnitErr_InvalidParameter;
        static const AudioUnitParameterUnit unit[] = {kAudioUnitParameterUnit_Generic, kAudioUnitParameterUnit_Decibels, kAudioUnitParameterUnit_Seconds};
        frost::fillParamInfo(info, kFbParams[id].name, kFbParams[id].min, kFbParams[id].max, kFbParams[id].def, unit[kFbParams[id].unit]);
        return noErr;
    }

    // ---- what the window asks
    static UInt32 ownSize(AudioUnitPropertyID id) {
        return id == kAudioUnitProperty_CocoaUI ? sizeof(AudioUnitCocoaViewInfo) : id == kFbSoundProperty ? sizeof(UInt32) : id == kFbLookProperty ? sizeof(FbLook) : 0;
    }
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        const UInt32 own = scope == kAudioUnitScope_Global ? ownSize(id) : 0;
        if (!own) return InstrumentAU::GetPropertyInfo(id, scope, el, size, writable);
        size = own; writable = id == kFbSoundProperty;
        return noErr;
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *out) override {
        if (scope != kAudioUnitScope_Global || !ownSize(id)) return InstrumentAU::GetProperty(id, scope, el, out);
        if (id == kFbSoundProperty) { const UInt32 at = (UInt32)sound.load(); memcpy(out, &at, sizeof at); return noErr; }
        if (id == kFbLookProperty) {
            FbLook look; const fbass::Sound &s = fbass::kSounds[sound.load()];
            for (int k = 0; k < 128; k++) look.key[k] = lit[k].load(std::memory_order_relaxed);
            look.cutoffHz = cutoff.load(std::memory_order_relaxed); look.shutHz = s.shutHz; look.openHz = s.openHz;
            memcpy(out, &look, sizeof look); return noErr;
        }
        CFBundleRef me = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostfunkbass"));
        if (!me) return kAudioUnitErr_InvalidProperty;
        AudioUnitCocoaViewInfo window = {CFBundleCopyBundleURL(me), {CFSTR(kFbViewFactoryClass)}};
        memcpy(out, &window, sizeof window);
        return noErr;
    }
    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, const void *in, UInt32 size) override {
        if (scope != kAudioUnitScope_Global || id != kFbSoundProperty) return InstrumentAU::SetProperty(id, scope, el, in, size);
        UInt32 at = 0; if (size >= sizeof at) memcpy(&at, in, sizeof at);
        if (size < sizeof at || at >= (UInt32)fbass::kNumSounds) return kAudioUnitErr_InvalidPropertyValue;
        sound.store((int)at);
        return noErr;
    }

    // ---- a saved project keeps its sound by id
    OSStatus SaveState(CFPropertyListRef *state) override {
        const OSStatus r = InstrumentAU::SaveState(state);
        if (r == noErr && state && *state && CFGetTypeID(*state) == CFDictionaryGetTypeID()) {
            CFMutableDictionaryRef mine = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)*state);
            CFStringRef id = CFStringCreateWithCString(nullptr, fbass::kSounds[sound.load()].id, kCFStringEncodingUTF8);
            CFDictionarySetValue(mine, kSoundKey, id); CFRelease(id);
            CFRelease(*state); *state = mine;
        }
        return r;
    }
    OSStatus RestoreState(CFPropertyListRef state) override {
        const OSStatus r = InstrumentAU::RestoreState(state);
        if (r != noErr || !state || CFGetTypeID(state) != CFDictionaryGetTypeID()) return r;
        char id[96] = "";
        if (CFStringRef saved = (CFStringRef)CFDictionaryGetValue((CFDictionaryRef)state, kSoundKey); saved && CFGetTypeID(saved) == CFStringGetTypeID())
            CFStringGetCString(saved, id, sizeof id, kCFStringEncodingUTF8);
        for (int i = 0; i < fbass::kNumSounds; i++) if (!strcmp(id, fbass::kSounds[i].id)) sound.store(i);
        return noErr;
    }

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 frames) override {
        AudioBufferList &out = Output(0).GetBufferList();
        float *left = (float *)out.mBuffers[0].mData, *right = out.mNumberBuffers > 1 ? (float *)out.mBuffers[1].mData : nullptr;
        engine.setSound(sound.load());
        for (uint32_t p = 0; p < kFbNumParams; p++) engine.knobs.*kKnob[p] = Globals()->GetParameter(p);
        frost::NoteEvent waiting[kMaxEvents]; const int count = notes.drain(waiting);
        float most[128] = {};
        for (UInt32 done = 0, e = 0; done < frames;) {
            while ((int)e < count && waiting[e].frame <= done) {
                const frost::NoteEvent &n = waiting[e++];
                switch (n.kind) {
                    case frost::NoteEvent::On: engine.noteOn(n.a, n.b); break;
                    case frost::NoteEvent::Off: engine.noteOff(n.a); break;
                    case frost::NoteEvent::AllOff: engine.allOff(); break;
                    default: break;
                }
            }
            const UInt32 stop = (int)e < count ? std::min(frames, std::max(done + 1, waiting[e].frame)) : frames;
            engine.process(left + done, right ? right + done : nullptr, (int)(stop - done));
            for (int k = fbass::kLowKey; k <= fbass::kHighKey; k++) most[k] = std::max(most[k], engine.keyLevel[k]);
            done = stop;
        }
        for (UInt32 c = 2; c < out.mNumberBuffers; c++) memcpy(out.mBuffers[c].mData, left, frames * sizeof(float));
        for (int k = 0; k < 128; k++) lit[k].store(most[k], std::memory_order_relaxed);
        cutoff.store(engine.cutoffNow, std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    fbass::Engine engine;
    std::atomic<int> sound{0};
    std::atomic<float> lit[128], cutoff{0};
};
}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, BassAU)
