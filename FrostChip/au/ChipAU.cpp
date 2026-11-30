// Audio Unit (v2) INSTRUMENT for FL Studio: FROST CHIP (src/chip.hpp), an old games console's sound chip.
// Keys in (MIDI), sound out in stereo: the same in both ears, as the console was mono, until the ROOM or the SPACE moves
// it (left/right, behind you, round your head, a stone room). No latency.
// Its own bundle (FrostChip.component, aumu FrCh FrML).
// Notes can arrive from two threads -- the host's audio thread and the window (clicking a sound's name plays it) --
// so they go through a small locked queue and are only ever acted on inside Render, at their sample.
#include "AudioUnitSDK.h"
#include <AudioUnitSDK/MusicDeviceBase.h>
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU, NoteQueue, fillParamInfo (SUITE.md rule 1)
#include "../src/chip.hpp"
#include "../src/bitify.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <thread>
#include <vector>
#include <functional>
#include <mutex>
// FL can free the plugin while it still holds the window (it crashed FL switching songs, 2026-11-20; FrostTrap's
// tools/close_check.mm): the suite's one guard, frost::live (born/gone here, with/onGone in ChipView.mm).
#include "../../FrostSuite/kit/live_au.hpp"
#include <memory>

namespace {

using Event = frost::NoteEvent;          // the kit's key events: On, Off, Bend (a = lsb, b = msb), Mod (the wheel), AllOff
enum { evOn = Event::On, evOff = Event::Off, evBend = Event::Bend, evWheel = Event::Mod, evAllOff = Event::AllOff };

class ChipAU : public frost::InstrumentAU<> {
public:
    explicit ChipAU(AudioComponentInstance au) : InstrumentAU(au, 1 + chip::Engine::kKitOuts, 4.0, true) {
        CreateElements();
        Output(0).SetName(CFSTR("MAIN"));                    // then each kit drum's own (DRUM OUTS), named as FL lists them
        for (int d = 0; d < chip::Engine::kKitOuts; d++) { CFStringRef s = CFStringCreateWithCString(nullptr, kChipKit[d].name, kCFStringEncodingUTF8); Output(1 + d).SetName(s); CFRelease(s); }
        Globals()->UseIndexedParameters(kcNumParams);
        float v[kcNumParams]; chipPresetValues(0, v);
        for (int i = 0; i < kcNumParams; i++) Globals()->SetParameter(i, v[i]);
        presets.make([](int i) { return kChipPresets[i].name; });
        SetAFactoryPresetAsCurrent(presets[0]);
        frost::live::born(au);                               // pins this binary, then counts the copy alive
        yourWorker = std::thread([this] { yourLoop(); });
    }
    ~ChipAU() override {
        void *me = GetComponentInstance();
        frost::live::gone(me);                               // waits for a window call in flight, then stops the windows
        { std::lock_guard<std::mutex> lk(yourIn); yourQuit = true; }
        yourWake.notify_all(); if (yourWorker.joinable()) yourWorker.join();
    }

    OSStatus Initialize() override {
        if (OSStatus e = monoOrStereoOutputs(Outputs().GetNumberOfElements())) return e;      // the console was mono: one or two speakers, the same in both
        OSStatus r = MusicDeviceBase::Initialize();
        if (r != noErr) return r;
        engine = std::make_unique<chip::Engine>();
        knobs(); engine->prepare(Output(0).GetStreamFormat().mSampleRate);
        engine->setUserWave(userWave.v); engine->setSculpt(sculpt);
        notes.clear();
        engineRate.store(Output(0).GetStreamFormat().mSampleRate);
        { std::lock_guard<std::mutex> lk(yourIn); yourForce = true; } yourWake.notify_all();     // YOUR SOUND rebuilt at this rate
        return noErr;
    }
    void Cleanup() override { engine.reset(); MusicDeviceBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (engine) engine->clear(); notes.clear(); return MusicDeviceBase::Reset(s, e); }


    // ---- controls
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)kcNumParams) return kAudioUnitErr_InvalidParameter;
        const ChipParamSpec &p = kChipParams[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def, p.kind == ckToggle ? kAudioUnitParameterUnit_Boolean : (p.kind == ckChoice ? kAudioUnitParameterUnit_Indexed : kAudioUnitParameterUnit_Generic));
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || id >= (AudioUnitParameterID)kcNumParams || kChipParams[id].kind != ckChoice) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i <= (int)kChipParams[id].max; i++) {
            CFStringRef s = CFStringCreateWithCString(nullptr, kChipParams[id].choices[i], kCFStringEncodingUTF8);
            CFArrayAppendValue(a, s); CFRelease(s);
        }
        *out = a;
        return noErr;
    }

    // ---- the factory sounds
    OSStatus GetPresets(CFArrayRef *out) const override { return presets.list(out); }
    OSStatus NewFactoryPresetSet(const AUPreset &preset) override {
        SInt32 n = preset.presetNumber;
        if (n < 0 || n >= kNumChipPresets) return kAudioUnitErr_InvalidPropertyValue;
        float v[kcNumParams]; chipPresetValues(n, v);
        for (int i = 0; i < kcNumParams; i++) if (!chipKeptOnLoad(i)) Globals()->SetParameter(i, v[i]);      // the picture, the grab and the room are where you hold a sound, not the sound
        SetAFactoryPresetAsCurrent(presets[n]);
        return noErr;
    }

    // ---- the drawn window lives in this same bundle (au/ChipView.mm)
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        if (id == kChipProperty_Scope && scope == kAudioUnitScope_Global) { size = sizeof(ChipScope); writable = false; return noErr; }
        if (id == kChipProperty_UserWave && scope == kAudioUnitScope_Global) { size = sizeof(ChipUserWave); writable = true; return noErr; }
        if (id == kChipProperty_Sculpt && scope == kAudioUnitScope_Global) { size = sizeof(ChipSculpt); writable = true; return noErr; }
        if (id == kChipProperty_YourSound && scope == kAudioUnitScope_Global) { size = sizeof(ChipYourSoundHead); writable = true; return noErr; }
        if (id == kChipProperty_YourSoundInfo && scope == kAudioUnitScope_Global) { size = sizeof(ChipYourSoundInfo); writable = false; return noErr; }
        return MusicDeviceBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id == kChipProperty_Scope && scope == kAudioUnitScope_Global) {      // read by the window's timer; a sample torn mid-copy only costs one pixel for one frame
            auto *s = static_cast<ChipScope *>(data);
            uint32_t w = ringW.load(std::memory_order_relaxed);
            for (int i = 0; i < kChipScopeN; i++) s->samples[i] = ring[(w + i) & (kChipScopeN - 1)];
            s->hz = ringHz.load(std::memory_order_relaxed); s->count = w; s->sampleRate = (float)Output(0).GetStreamFormat().mSampleRate;
            for (int i = 0; i < 8; i++) { s->notes[i] = vNote[i].load(std::memory_order_relaxed); s->gains[i] = vGain[i].load(std::memory_order_relaxed); }
            s->landPos = landPos.load(std::memory_order_relaxed); s->orbit = orbit.load(std::memory_order_relaxed);
            s->roomX = roomX.load(std::memory_order_relaxed); s->roomZ = roomZ.load(std::memory_order_relaxed);
            return noErr;
        }
        if (id == kChipProperty_UserWave && scope == kAudioUnitScope_Global) { *static_cast<ChipUserWave *>(data) = userWave; return noErr; }
        if (id == kChipProperty_Sculpt && scope == kAudioUnitScope_Global) { *static_cast<ChipSculpt *>(data) = sculpt; return noErr; }
        if (id == kChipProperty_YourSoundInfo && scope == kAudioUnitScope_Global) { std::lock_guard<std::mutex> lk(yourOut); *static_cast<ChipYourSoundInfo *>(data) = yourInfo; return noErr; }
        if (id == kChipProperty_YourSound && scope == kAudioUnitScope_Global) {
            auto *h = static_cast<ChipYourSoundHead *>(data); std::lock_guard<std::mutex> lk(yourIn);
            h->frames = (unsigned)yourRec.size(); h->rate = yourRate; memcpy(h->name, yourName, sizeof h->name); return noErr;
        }
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostchip"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kChipViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        return MusicDeviceBase::GetProperty(id, scope, el, data);
    }

    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, const void *data, UInt32 size) override {
        if (id == kChipProperty_UserWave && scope == kAudioUnitScope_Global) {
            if (size < sizeof(ChipUserWave)) return kAudioUnitErr_InvalidPropertyValue;
            userWave = *static_cast<const ChipUserWave *>(data);
            for (auto &x : userWave.v) x = std::min<unsigned char>(15, x);
            if (engine) engine->setUserWave(userWave.v);
            PropertyChanged(kChipProperty_UserWave, kAudioUnitScope_Global, 0);
            return noErr;
        }
        if (id == kChipProperty_Sculpt && scope == kAudioUnitScope_Global) {
            if (size < sizeof(ChipSculpt)) return kAudioUnitErr_InvalidPropertyValue;
            sculpt = *static_cast<const ChipSculpt *>(data);
            for (auto &row : sculpt.h) for (auto &x : row) x = (signed char)std::max(-100, std::min(100, (int)x));
            if (engine) engine->setSculpt(sculpt);
            PropertyChanged(kChipProperty_Sculpt, kAudioUnitScope_Global, 0);
            return noErr;
        }
        if (id == kChipProperty_YourSound && scope == kAudioUnitScope_Global) {      // a dropped recording (frames 0: forget it)
            if (size < sizeof(ChipYourSoundHead)) return kAudioUnitErr_InvalidPropertyValue;
            const auto *h = static_cast<const ChipYourSoundHead *>(data);
            if (h->frames && !(h->rate >= 1000 && h->rate <= 400000)) return kAudioUnitErr_InvalidPropertyValue;
            size_t n = std::min<size_t>({(size_t)h->frames, (size - sizeof *h) / sizeof(float), (size_t)(kChipYourMaxSeconds * h->rate)});
            std::vector<float> x(n); memcpy(x.data(), static_cast<const char *>(data) + sizeof *h, n * sizeof(float));
            setYour(std::move(x), h->rate, h->name);
            return noErr;
        }
        return MusicDeviceBase::SetProperty(id, scope, el, data, size);
    }
    // the wave you draw is saved with the project, beside the controls
    OSStatus SaveState(CFPropertyListRef *out) override {
        OSStatus r = MusicDeviceBase::SaveState(out);
        if (r != noErr || !out || !*out || CFGetTypeID(*out) != CFDictionaryGetTypeID()) return r;
        CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)*out);
        CFDataRef w = CFDataCreate(nullptr, userWave.v, sizeof userWave.v);
        CFDictionarySetValue(d, CFSTR("frostchip-your-own-wave"), w); CFRelease(w);
        CFDataRef sc = CFDataCreate(nullptr, (const UInt8 *)&sculpt, sizeof sculpt);
        CFDictionarySetValue(d, CFSTR("frostchip-sculpt"), sc); CFRelease(sc);
        {   // YOUR SOUND, as recorded: its head then 16-bit samples (a 16-bit recording comes back exactly)
            std::lock_guard<std::mutex> lk(yourIn);
            if (!yourRec.empty()) {
                ChipYourSoundHead h{(unsigned)yourRec.size(), yourRate, {}}; memcpy(h.name, yourName, sizeof h.name);
                std::vector<UInt8> b(sizeof h + yourRec.size() * 2); memcpy(b.data(), &h, sizeof h);
                for (size_t i = 0; i < yourRec.size(); i++) { int16_t q = (int16_t)std::max(-32768L, std::min(32767L, std::lround(yourRec[i] * 32768.0))); memcpy(&b[sizeof h + 2 * i], &q, 2); }
                CFDataRef ys = CFDataCreate(nullptr, b.data(), (CFIndex)b.size());
                CFDictionarySetValue(d, CFSTR("frostchip-your-sound"), ys); CFRelease(ys);
            }
        }
        CFRelease(*out); *out = d;
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef plist) override {
        OSStatus r = MusicDeviceBase::RestoreState(plist);
        if (r == noErr && plist && CFGetTypeID(plist) == CFDictionaryGetTypeID()) {
            CFDataRef w = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)plist, CFSTR("frostchip-your-own-wave"));
            if (w && CFGetTypeID(w) == CFDataGetTypeID() && CFDataGetLength(w) == (CFIndex)sizeof userWave.v) {
                CFDataGetBytes(w, CFRangeMake(0, sizeof userWave.v), userWave.v);
                for (auto &x : userWave.v) x = std::min<unsigned char>(15, x);
                if (engine) engine->setUserWave(userWave.v);
                PropertyChanged(kChipProperty_UserWave, kAudioUnitScope_Global, 0);
            }
            CFDataRef sc = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)plist, CFSTR("frostchip-sculpt"));
            if (sc && CFGetTypeID(sc) == CFDataGetTypeID() && CFDataGetLength(sc) == (CFIndex)sizeof sculpt) {
                CFDataGetBytes(sc, CFRangeMake(0, sizeof sculpt), (UInt8 *)&sculpt);
                for (auto &row : sculpt.h) for (auto &x : row) x = (signed char)std::max(-100, std::min(100, (int)x));
                if (engine) engine->setSculpt(sculpt);
                PropertyChanged(kChipProperty_Sculpt, kAudioUnitScope_Global, 0);
            }
            CFDataRef ys = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)plist, CFSTR("frostchip-your-sound"));      // none: the project has no sound dropped
            std::vector<float> x; float rate = 0; char name[64] = {};
            if (ys && CFGetTypeID(ys) == CFDataGetTypeID() && CFDataGetLength(ys) >= (CFIndex)sizeof(ChipYourSoundHead)) {
                const UInt8 *b = CFDataGetBytePtr(ys); ChipYourSoundHead h; memcpy(&h, b, sizeof h);
                size_t n = std::min<size_t>(h.frames, (size_t)(CFDataGetLength(ys) - sizeof h) / 2);
                x.resize(n); for (size_t i = 0; i < n; i++) { int16_t q; memcpy(&q, b + sizeof h + 2 * i, 2); x[i] = q / 32768.0f; }
                rate = h.rate; memcpy(name, h.name, sizeof name);
            }
            setYour(std::move(x), rate, name);
        }
        return r;
    }

    // ---- keys

    OSStatus RenderBus(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &ts, UInt32 bus, UInt32 n) override {
        renderingBus = bus;                                   // the one output the host has already set up for this pull
        return MusicDeviceBase::RenderBus(flags, ts, bus, n);
    }
    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 n) override {
        if (!engine) return kAudioUnitErr_Uninitialized;
        // every output's buffer: the host may pull any of them first, and this one Render fills them all. The bus being
        // pulled is already set up; the others get their own memory, unless the host has said it brings its own (then
        // that drum's output is skipped; the main one must have somewhere to go).
        const UInt32 nOut = Outputs().GetNumberOfElements();
        auto busList = [&](UInt32 o) -> AudioBufferList * {
            if (o == renderingBus) return &Output(o).GetBufferList();
            return Output(o).WillAllocateBuffer() ? &Output(o).PrepareBuffer(n) : nullptr;
        };
        AudioBufferList *mainList = busList(0);
        float *kit[chip::Engine::kKitOuts][2] = {};
        for (int d = 0; d < chip::Engine::kKitOuts && 1 + d < (int)nOut; d++) {
            AudioBufferList *kb = busList(1 + d);
            if (!kb) continue;
            kit[d][0] = static_cast<float *>(kb->mBuffers[0].mData); kit[d][1] = kb->mNumberBuffers > 1 ? static_cast<float *>(kb->mBuffers[1].mData) : nullptr;
        }
        if (!mainList) return kAudioUnitErr_InvalidPropertyValue;
        AudioBufferList &bl = *mainList;
        knobs();
        Float64 beat = 0, bpm = 0;                            // the host's tempo, for an arp matched to it
        if (CallHostBeatAndTempo(&beat, &bpm) == noErr && bpm > 20 && bpm < 999) engine->tempo = bpm;
        { Boolean playing = false, changed = false, cyc = false; Float64 at = 0, c0 = 0, c1 = 0; if (CallHostTransportState(&playing, &changed, &at, &cyc, &c0, &c1) == noErr) engine->syncBeat(beat, playing); }
        if (yourReady.load(std::memory_order_acquire) && yourOut.try_lock()) {     // the worker's newest YOUR SOUND: a swap, never a free, here
            yourLive.swap(yourFresh); yourReady.store(false, std::memory_order_relaxed);
            engine->setYourSound(yourLive.data(), yourLive.size()); yourOut.unlock();
        }
        Event ev[kMaxEvents]; int ne = notes.drain(ev);
        float *out0 = static_cast<float *>(bl.mBuffers[0].mData);
        float *out1 = bl.mNumberBuffers > 1 ? static_cast<float *>(bl.mBuffers[1].mData) : nullptr;
        uint32_t w = ringW.load(std::memory_order_relaxed);
        int next = 0;
        for (UInt32 i = 0; i < n; i++) {
            while (next < ne && ev[next].frame <= i) {
                const Event &e = ev[next++];
                switch (e.kind) {
                    case evOn: engine->noteOn(e.a, e.b); break;
                    case evOff: engine->noteOff(e.a); break;
                    case evBend: engine->bend = 2.0 * ((((int)e.b << 7) | e.a) - 8192) / 8192.0; break;
                    case evWheel: engine->wheel = e.a / 127.0; break;
                    default: engine->allOff(); break;
                }
            }
            double L = engine->process(), R = engine->lastR;
            if (out1) { out0[i] = (float)L; out1[i] = (float)R; } else out0[i] = (float)(0.5 * (L + R));
            ring[w & (kChipScopeN - 1)] = (float)(0.5 * (L + R)); w++;
            for (int d = 0; d < chip::Engine::kKitOuts; d++) if (kit[d][0]) { kit[d][0][i] = engine->kitOut[d]; if (kit[d][1]) kit[d][1][i] = engine->kitOut[d]; }
        }
        ringW.store(w, std::memory_order_relaxed); ringHz.store((float)engine->scopeHz, std::memory_order_relaxed);
        for (int i = 0; i < 8; i++) { vNote[i].store(engine->voiceNote[i], std::memory_order_relaxed); vGain[i].store(engine->voiceGain[i], std::memory_order_relaxed); }
        landPos.store((float)engine->landPos, std::memory_order_relaxed); orbit.store((float)engine->roomAng, std::memory_order_relaxed);
        roomX.store((float)engine->roomXNow, std::memory_order_relaxed); roomZ.store((float)engine->roomZNow, std::memory_order_relaxed);
        while (next < ne) {                                   // an event stamped past this buffer: act on it now, not never
            const Event &e = ev[next++];
            if (e.kind == evOn) engine->noteOn(e.a, e.b); else if (e.kind == evOff) engine->noteOff(e.a); else if (e.kind == evAllOff) engine->allOff();
        }
        for (UInt32 c = 2; c < bl.mNumberBuffers; c++) memcpy(bl.mBuffers[c].mData, out0, n * sizeof(float));
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    // ---- YOUR SOUND: the recording as dropped, kept and saved; the worker 8-bitifies it for the keys whenever it, the rate or
    // the YOUR SOUND controls change (checked 20 times a second), and leaves the result for Render to swap in
    void setYour(std::vector<float> x, float rate, const char *name) {
        double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v));
        if (pk > 1) for (float &v : x) v = (float)(v / pk);                // kept inside -1..1 (the 8-bit sound is brought to full level anyway)
        { std::lock_guard<std::mutex> lk(yourIn); yourRec = std::move(x); yourRate = yourRec.empty() ? 0 : rate; memset(yourName, 0, sizeof yourName);
          if (!yourRec.empty() && name) strncpy(yourName, name, sizeof yourName - 1); yourRecVersion++; }
        yourWake.notify_all();
    }
    void yourLoop() {
        unsigned builtVer = ~0u; double builtFs = -1; chip::BitifySettings builtS; unsigned published = 0;
        std::unique_lock<std::mutex> lk(yourIn);
        while (!yourQuit) {
            yourWake.wait_for(lk, std::chrono::milliseconds(50));
            if (yourQuit) break;
            float v[kcNumParams]; for (int i = 0; i < kcNumParams; i++) v[i] = Globals()->GetParameter(i);
            const chip::BitifySettings st = chip::yourSettings(v); const double fs = engineRate.load();
            const bool same = builtVer == yourRecVersion && builtFs == fs && st.noise == builtS.noise && st.rate == builtS.rate && st.metal == builtS.metal;
            if (fs <= 0 || (same && !yourForce)) continue;
            yourForce = false;
            const std::vector<float> rec = yourRec; const float rate = yourRate; const unsigned ver = yourRecVersion; char name[64]; memcpy(name, yourName, sizeof name);
            lk.unlock();
            std::vector<float> out = chip::yourSound(rec, rate, fs, st);
            ChipYourSoundInfo info{}; info.version = ++published; info.frames = (unsigned)rec.size(); info.rate = rate; info.seconds = rate > 0 ? (float)(rec.size() / rate) : 0; memcpy(info.name, name, sizeof name);
            double pk = 0; for (float x : rec) pk = std::max(pk, (double)std::fabs(x));
            for (int c = 0; c < kChipYourCols && pk > 0; c++) {
                size_t a = rec.size() * c / kChipYourCols, b = std::max(a + 1, rec.size() * (c + 1) / kChipYourCols);
                for (size_t i = a; i < b && i < rec.size(); i++) info.before[c] = std::max(info.before[c], (float)(std::fabs(rec[i]) / pk));
                size_t a2 = out.size() * c / kChipYourCols, b2 = std::max(a2 + 1, out.size() * (c + 1) / kChipYourCols);
                for (size_t i = a2; i < b2 && i < out.size(); i++) info.after[c] = std::max(info.after[c], std::fabs(out[i]));
            }
            { std::lock_guard<std::mutex> o(yourOut); yourFresh = std::move(out); yourInfo = info; yourReady.store(true, std::memory_order_release); }
            lk.lock(); builtVer = ver; builtFs = fs; builtS = st;
        }
    }
    std::mutex yourIn; std::condition_variable yourWake; bool yourQuit = false, yourForce = false;
    std::vector<float> yourRec; float yourRate = 0; char yourName[64] = {}; unsigned yourRecVersion = 0;
    std::mutex yourOut; std::vector<float> yourFresh, yourLive; std::atomic<bool> yourReady{false}; ChipYourSoundInfo yourInfo{};
    std::atomic<double> engineRate{0};
    std::thread yourWorker;          // last: started once everything above it exists

    void knobs() { for (int i = 0; i < kcNumParams; i++) engine->p.v[i] = Globals()->GetParameter(i); }

    std::unique_ptr<chip::Engine> engine;
    UInt32 renderingBus = 0;
    frost::au::PresetList<kNumChipPresets> presets;
    float ring[kChipScopeN] = {}; std::atomic<uint32_t> ringW{0}; std::atomic<float> ringHz{0};
    std::atomic<float> vNote[8] = {}, vGain[8] = {};
    std::atomic<float> landPos{0}, orbit{0}, roomX{0}, roomZ{0.5f};
    ChipSculpt sculpt = {};          // a smooth ball until you dent it
    ChipUserWave userWave = [] { ChipUserWave w; chipWaveShape(0, w.v); return w; }();
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, ChipAU)
