// Audio Unit (v2) instrument for FL Studio: FROST STRINGS (FrostStrings.component, aumu FStr FrML). A string section:
// every key is several players, each a sawtooth with its own tuning, wander and vibrato (src/strings.hpp); WHICH
// section is a row of src/sounds.hpp. His ask, 2026-11-25: the strings of Jamiroquai's Canned Heat as a synth.
// The window is StringsView.mm.
#include "AudioUnitSDK.h"
#include "../src/strings.hpp"
#include "fs_params.h"
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU<>, the suite's one instrument base
#include "../../FrostSuite/kit/live_au.hpp"
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>

namespace {

constexpr AudioUnitParameterUnit kUnitOf[] = {kAudioUnitParameterUnit_Generic, kAudioUnitParameterUnit_Decibels, kAudioUnitParameterUnit_Cents};
const CFStringRef kStateKey = CFSTR("frost-strings-sound");
const CFStringRef kBundleId = CFSTR("com.frostmilano.froststrings");

// one side at a time on the engine: the audio side never waits (a buffer it cannot have is a silent one), the other
// side waits its turn. Held only while a sound's room is made or everything is cleared.
struct Turn {
    std::atomic_flag taken = ATOMIC_FLAG_INIT;
    bool tryTake() { return !taken.test_and_set(std::memory_order_acquire); }
    void waitAndTake() { while (!tryTake()) std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    void give() { taken.clear(std::memory_order_release); }
};

class StringsAU : public frost::InstrumentAU<> {
public:
    explicit StringsAU(AudioComponentInstance instance) : InstrumentAU(instance, 1, /*tail, s*/ 4.0, /*the mod wheel: more vibrato*/ true) {
        CreateElements();
        Globals()->UseIndexedParameters(kFsNumParams);
        for (uint32_t p = 0; p < kFsNumParams; p++) Globals()->SetParameter(p, kFsParams[p].def);
        std::memset(&shown, 0, sizeof shown);
        frost::live::born(instance);
    }
    ~StringsAU() override { frost::live::gone(GetComponentInstance()); }

    OSStatus Initialize() override {
        if (OSStatus bad = monoOrStereoOutputs(1)) return bad;
        if (OSStatus bad = InstrumentAU::Initialize()) return bad;
        engineTurn.waitAndTake();
        rate = Output(0).GetStreamFormat().mSampleRate;
        section.prepare(rate, chosen.load()); ready = true;
        notes.clear();
        engineTurn.give();
        return noErr;
    }
    OSStatus Reset(AudioUnitScope, AudioUnitElement) override {
        engineTurn.waitAndTake(); section.reset(); notes.clear(); engineTurn.give();
        return noErr;
    }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global || id >= kFsNumParams) return kAudioUnitErr_InvalidParameter;
        frost::fillParamInfo(info, kFsParams[id].name, kFsParams[id].min, kFsParams[id].max, kFsParams[id].def, kUnitOf[kFsParams[id].unit]);
        return noErr;
    }

    // ---- what only this plugin answers: its window's class, which sound, and what the window draws
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, UInt32 &size, bool &writable) override {
        if (scope != kAudioUnitScope_Global) return InstrumentAU::GetPropertyInfo(id, scope, element, size, writable);
        if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        if (id == kFsSoundProperty) { size = sizeof(UInt32); writable = true; return noErr; }
        if (id == kFsLookProperty) { size = sizeof(FsLook); writable = false; return noErr; }
        return InstrumentAU::GetPropertyInfo(id, scope, element, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, void *out) override {
        if (scope != kAudioUnitScope_Global) return InstrumentAU::GetProperty(id, scope, element, out);
        if (id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef mine = CFBundleGetBundleWithIdentifier(kBundleId);
            if (!mine) return kAudioUnitErr_InvalidProperty;
            const AudioUnitCocoaViewInfo window = {CFBundleCopyBundleURL(mine), {CFSTR(kFsViewFactoryClass)}};
            std::memcpy(out, &window, sizeof window);
            return noErr;
        }
        if (id == kFsSoundProperty) { const UInt32 place = (UInt32)chosen.load(); std::memcpy(out, &place, sizeof place); return noErr; }
        if (id == kFsLookProperty) {
            while (lookBusy.test_and_set(std::memory_order_acquire)) {}
            std::memcpy(out, &shown, sizeof shown);
            lookBusy.clear(std::memory_order_release);
            return noErr;
        }
        return InstrumentAU::GetProperty(id, scope, element, out);
    }
    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, const void *in, UInt32 size) override {
        if (scope != kAudioUnitScope_Global || id != kFsSoundProperty) return InstrumentAU::SetProperty(id, scope, element, in, size);
        UInt32 place = ~0u;
        if (size >= sizeof place) std::memcpy(&place, in, sizeof place);
        if (place >= (UInt32)fstr::kNumSounds) return kAudioUnitErr_InvalidPropertyValue;
        choose((int)place);
        return noErr;
    }

    // ---- a saved project names its sound by id, so a list that grows still opens on the same sound
    OSStatus SaveState(CFPropertyListRef *state) override {
        if (OSStatus bad = InstrumentAU::SaveState(state)) return bad;
        if (!state || !*state || CFGetTypeID(*state) != CFDictionaryGetTypeID()) return noErr;
        CFMutableDictionaryRef named = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)*state);
        CFStringRef id = CFStringCreateWithCString(nullptr, fstr::kSounds[chosen.load()].id, kCFStringEncodingUTF8);
        CFDictionarySetValue(named, kStateKey, id);
        CFRelease(id); CFRelease(*state);
        *state = named;
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef state) override {
        if (OSStatus bad = InstrumentAU::RestoreState(state)) return bad;
        if (!state || CFGetTypeID(state) != CFDictionaryGetTypeID()) return noErr;
        char id[64] = "";
        CFTypeRef saved = CFDictionaryGetValue((CFDictionaryRef)state, kStateKey);
        if (saved && CFGetTypeID(saved) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)saved, id, sizeof id, kCFStringEncodingUTF8);
        for (int s = 0; s < fstr::kNumSounds; s++) if (std::strcmp(id, fstr::kSounds[s].id) == 0) choose(s);
        return noErr;
    }

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 frames) override {
        AudioBufferList &buffers = Output(0).GetBufferList();
        float *left = (float *)buffers.mBuffers[0].mData;
        float *right = buffers.mNumberBuffers > 1 ? (float *)buffers.mBuffers[1].mData : nullptr;
        if (!engineTurn.tryTake()) {   // a sound's room is being made: this buffer is silent
            for (UInt32 b = 0; b < buffers.mNumberBuffers; b++) std::memset(buffers.mBuffers[b].mData, 0, frames * sizeof(float));
            flags |= kAudioUnitRenderAction_OutputIsSilence;
            return noErr;
        }
        for (uint32_t p = 0; p < kFsNumParams; p++) section.knobs.*(kFsParams[p].lands) = Globals()->GetParameter(p);
        Event due[kMaxEvents]; const int waiting = notes.drain(due);
        FsLook now; std::memset(&now, 0, sizeof now);
        int next = 0;
        for (UInt32 at = 0; at < frames;) {
            for (; next < waiting && due[next].frame <= at; next++) act(due[next]);
            const UInt32 upTo = next < waiting ? std::min(frames, std::max(at + 1, due[next].frame)) : frames;
            section.process(left + at, right ? right + at : nullptr, (int)(upTo - at));
            for (int k = fstr::kLowKey; k <= fstr::kHighKey; k++) now.key[k] = std::max(now.key[k], section.keyLevel[k]);
            now.level = std::max(now.level, section.levelNow); now.players = std::max(now.players, (float)section.playersNow);
            for (int d = 0; d < 2; d++) now.desk[d] = std::max(now.desk[d], (float)section.deskNow[d]);
            at = upTo;
        }
        for (; next < waiting; next++) act(due[next]);   // (an event stamped past the buffer's end)
        engineTurn.give();
        for (UInt32 extra = 2; extra < buffers.mNumberBuffers; extra++) std::memcpy(buffers.mBuffers[extra].mData, left, frames * sizeof(float));
        if (!lookBusy.test_and_set(std::memory_order_acquire)) { shown = now; lookBusy.clear(std::memory_order_release); }   // never waits on the window
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    void act(const Event &e) {
        if (e.kind == Event::On) section.noteOn(e.a, e.b);
        else if (e.kind == Event::Off) section.noteOff(e.a);
        else if (e.kind == Event::Bend) section.bend(((int)e.a | ((int)e.b << 7)) / 8192.0f - 1.0f);   // 14 bits, 8192 = centre
        else if (e.kind == Event::Mod) section.modWheel(e.a / 127.0f);
        else if (e.kind == Event::AllOff) section.allOff();
    }
    // another sound: its room is made here, off the audio thread, with the audio side held off (silent) meanwhile
    void choose(int place) {
        if (place == chosen.load()) return;
        engineTurn.waitAndTake();
        chosen.store(place);
        if (ready) section.prepare(rate, place);
        engineTurn.give();
    }

    fstr::Engine section; Turn engineTurn; bool ready = false; double rate = 48000;
    std::atomic<int> chosen{0};
    FsLook shown; std::atomic_flag lookBusy = ATOMIC_FLAG_INIT;
};
}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, StringsAU)
