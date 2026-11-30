// Audio Unit (v2) instrument for FL Studio: FROST PIANO (FrostPiano.component, aumu FPno FrML). A piano made of strings
// (src/piano.hpp), and WHICH piano is a row of src/pianos.hpp. The first is Ghost Town, the haunted saloon upright.
// His ask, 2026-11-23: "make a synth that copies this piano sound this will be the first piano we make we will make many
// more so set the plugin up for many pianos in the future like our accoustic guitar thing".
// The window (PianoView.mm) is the piano: its shelf of pianos, its knobs, and 88 keys that light and can be clicked.
#include "AudioUnitSDK.h"
#include "../src/piano.hpp"
#include "pn_params.h"
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU<>, the one instrument base (SUITE.md rule 6)
#include "../../FrostSuite/kit/live_au.hpp"
#include <AudioToolbox/ExtendedAudioFile.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <thread>

namespace {

// THE SHOP COPY (2026-11-25, "Yes, pack them in"): a downloaded plugin carries the recorded upright inside itself, as AAC
// (Contents/Resources/samples/<the sample library's own folder>/, packed by tools/ship.sh). src/recorded.hpp asks for a
// recording through piano::fileReader(); this is the reader the plugin gives it. A WAV still goes through the suite's one
// WAV reader, so on his Mac nothing changes. Anything else (.m4a) is decoded by AudioToolbox with its two SIDES KEPT APART
// (the pack is true stereo, and the piano's air is its two sides), at the file's own sample rate (the map's loop points
// are counted in its samples). ExtAudioFile leaves out an AAC file's priming and padding frames by itself, so a decoded
// note has the WAV's length and starts where the WAV does (measured per file in tools/ship.sh).
bool readSides(const std::string &path, std::vector<std::vector<float>> &sides, double &rate) {
    if (path.size() > 4 && path.compare(path.size() - 4, 4, ".wav") == 0) return frost::wav::readChannels(path, sides, rate);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8 *)path.c_str(), (CFIndex)path.size(), false);
    if (!url) return false;
    ExtAudioFileRef file = nullptr;
    const OSStatus opened = ExtAudioFileOpenURL(url, &file);
    CFRelease(url);
    if (opened != noErr || !file) return false;
    bool good = false;
    std::vector<std::vector<float>> got;
    AudioStreamBasicDescription stored = {}; UInt32 size = sizeof stored;
    if (ExtAudioFileGetProperty(file, kExtAudioFileProperty_FileDataFormat, &size, &stored) == noErr &&
        stored.mChannelsPerFrame >= 1 && stored.mChannelsPerFrame <= 8 && stored.mSampleRate > 0) {
        const UInt32 count = stored.mChannelsPerFrame, block = 8192;
        AudioStreamBasicDescription floats = {};   // one plain float buffer a side
        floats.mSampleRate = stored.mSampleRate; floats.mFormatID = kAudioFormatLinearPCM;
        floats.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved;
        floats.mChannelsPerFrame = count; floats.mBitsPerChannel = 32; floats.mFramesPerPacket = 1;
        floats.mBytesPerFrame = floats.mBytesPerPacket = sizeof(float);
        if (ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof floats, &floats) == noErr) {
            SInt64 frames = 0; size = sizeof frames;
            ExtAudioFileGetProperty(file, kExtAudioFileProperty_FileLengthFrames, &size, &frames);
            got.resize(count);
            for (auto &side : got) side.reserve((size_t)std::max<SInt64>(frames, 0));
            std::vector<std::vector<float>> piece(count, std::vector<float>(block));
            std::vector<char> room(offsetof(AudioBufferList, mBuffers) + count * sizeof(AudioBuffer));
            AudioBufferList *list = reinterpret_cast<AudioBufferList *>(room.data());
            good = true;
            for (;;) {
                list->mNumberBuffers = count;
                for (UInt32 c = 0; c < count; c++) list->mBuffers[c] = {1, (UInt32)(block * sizeof(float)), piece[c].data()};
                UInt32 read = block;
                if (ExtAudioFileRead(file, &read, list) != noErr) { good = false; break; }   // half a note is no note
                if (read == 0) break;
                for (UInt32 c = 0; c < count; c++)
                    for (UInt32 i = 0; i < read; i++) got[c].push_back(std::isfinite(piece[c][i]) ? piece[c][i] : 0.0f);
            }
            good = good && got[0].size() >= 2;
        }
        if (good) rate = stored.mSampleRate;
    }
    ExtAudioFileDispose(file);
    if (good) sides = std::move(got);
    return good;
}
// once for the whole of FL, before any piano is read: the reader above, and where this bundle keeps its own recordings
// (used only when his sample library does not have the pack: src/recorded.hpp recordedIn)
void useOwnRecordings() {
    static std::once_flag done;
    std::call_once(done, [] {
        piano::fileReader() = readSides;
        CFBundleRef own = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostpiano"));
        CFURLRef where = own ? CFBundleCopyResourcesDirectoryURL(own) : nullptr;
        if (!where) return;
        char folder[2048] = "";
        if (CFURLGetFileSystemRepresentation(where, true, (UInt8 *)folder, sizeof folder)) piano::bundledRoot() = std::string(folder) + "/samples";
        CFRelease(where);
    });
}

class PianoAU : public frost::InstrumentAU<> {
public:
    explicit PianoAU(AudioComponentInstance au) : InstrumentAU(au, 1, /*tail s*/ 6.0, /*mod wheel*/ true) {
        CreateElements();
        Globals()->UseIndexedParameters(kPnNumParams);
        for (int i = 0; i < kPnNumParams; i++) Globals()->SetParameter(i, kPnParams[i].def);
        for (auto &l : level) l.store(0, std::memory_order_relaxed);
        useOwnRecordings();
        // a piano's room is built here, off the audio thread, when the piano changes; Render only swaps pointers
        helper = std::thread([this] {
            while (!quit.load(std::memory_order_acquire)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                delete used.exchange(nullptr);
                // a recorded piano's notes, read from his sample library, or from this bundle on a Mac without it (once
                // for the whole of FL: recordedIn keeps them)
                if (int index = notesWanted.exchange(-1); index >= 0 && piano::kPianos[index].recorded) {
                    notesFor.store(index);
                    notes_.store(piano::recordedIn(piano::kPianos[index].recorded, piano::kPianos[index].map));
                }
                int want = roomWanted.load(); double sr = rate.load();
                if (want < 0 || sr <= 0 || made.load()) continue;
                madeFor.store(want); made.store(piano::Engine::buildRoom(sr, piano::kPianos[want]).release());
                roomWanted.compare_exchange_strong(want, -1);
            }
        });
        frost::live::born(au);
    }
    ~PianoAU() override {
        quit.store(true, std::memory_order_release);
        if (helper.joinable()) helper.join();
        delete made.exchange(nullptr); delete used.exchange(nullptr); delete spare;
        frost::live::gone(GetComponentInstance());
    }

    OSStatus Initialize() override {
        if (OSStatus r = monoOrStereoOutputs(1)) return r;
        if (OSStatus r = InstrumentAU::Initialize()) return r;
        const double sr = Output(0).GetStreamFormat().mSampleRate;
        rate.store(0); roomWanted.store(-1);          // the helper stands still while the engine is rebuilt
        delete made.exchange(nullptr);
        engine.prepare(sr, chosen.load());
        rate.store(sr);
        notes.clear(); pedalNow = false;
        return noErr;
    }
    void Cleanup() override { engine.allOff(); InstrumentAU::Cleanup(); }
    OSStatus Reset(AudioUnitScope, AudioUnitElement) override { engine.reset(); notes.clear(); pedalNow = false; return noErr; }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global || id >= kPnNumParams) return kAudioUnitErr_InvalidParameter;
        const PnParamSpec &p = kPnParams[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def,
                             p.unit == 1 ? kAudioUnitParameterUnit_Decibels : p.unit == 2 ? kAudioUnitParameterUnit_Seconds : p.unit == 3 ? kAudioUnitParameterUnit_Boolean : kAudioUnitParameterUnit_Generic);
        return noErr;
    }

    // ---- the window's properties
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope != kAudioUnitScope_Global) return InstrumentAU::GetPropertyInfo(id, scope, el, size, writable);
        switch (id) {
            case kAudioUnitProperty_CocoaUI: size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr;
            case kPnPianoProperty: size = sizeof(UInt32); writable = true; return noErr;
            case kPnLevelsProperty: size = sizeof(PnLevels); writable = false; return noErr;
            default: return InstrumentAU::GetPropertyInfo(id, scope, el, size, writable);
        }
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope != kAudioUnitScope_Global) return InstrumentAU::GetProperty(id, scope, el, data);
        switch (id) {
            case kAudioUnitProperty_CocoaUI: {
                CFBundleRef bundle = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostpiano"));
                if (!bundle) return kAudioUnitErr_InvalidProperty;
                AudioUnitCocoaViewInfo view;
                view.mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(bundle);
                view.mCocoaAUViewClass[0] = CFSTR(kPnViewFactoryClass);
                memcpy(data, &view, sizeof view);
                return noErr;
            }
            case kPnPianoProperty: *static_cast<UInt32 *>(data) = (UInt32)chosen.load(); return noErr;
            case kPnLevelsProperty: {
                PnLevels out;
                for (int k = 0; k < 128; k++) out.key[k] = level[k].load(std::memory_order_relaxed);
                out.pedal = pedalWanted.load() ? 1.0f : 0.0f;
                out.state = (float)state.load();
                memcpy(data, &out, sizeof out);
                return noErr;
            }
            default: return InstrumentAU::GetProperty(id, scope, el, data);
        }
    }
    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, const void *data, UInt32 size) override {
        if (scope == kAudioUnitScope_Global && id == kPnPianoProperty) {
            if (size < sizeof(UInt32)) return kAudioUnitErr_InvalidPropertyValue;
            UInt32 index; memcpy(&index, data, sizeof index);
            if (index >= (UInt32)piano::kNumPianos) return kAudioUnitErr_InvalidPropertyValue;
            chosen.store((int)index);
            return noErr;
        }
        return InstrumentAU::SetProperty(id, scope, el, data, size);
    }

    // ---- a saved project keeps its piano by id
    OSStatus SaveState(CFPropertyListRef *out) override {
        OSStatus r = InstrumentAU::SaveState(out);
        if (r != noErr || !out || !*out || CFGetTypeID(*out) != CFDictionaryGetTypeID()) return r;
        CFMutableDictionaryRef with = CFDictionaryCreateMutableCopy(nullptr, 0, static_cast<CFDictionaryRef>(*out));
        CFStringRef id = CFStringCreateWithCString(nullptr, piano::kPianos[chosen.load()].id, kCFStringEncodingUTF8);
        CFDictionarySetValue(with, CFSTR("frost-piano"), id);
        CFRelease(id); CFRelease(*out);
        *out = with;
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef plist) override {
        OSStatus r = InstrumentAU::RestoreState(plist);
        if (r != noErr || !plist || CFGetTypeID(plist) != CFDictionaryGetTypeID()) return r;
        const void *id = CFDictionaryGetValue(static_cast<CFDictionaryRef>(plist), CFSTR("frost-piano"));
        char name[96];
        if (id && CFGetTypeID(id) == CFStringGetTypeID() && CFStringGetCString(static_cast<CFStringRef>(id), name, sizeof name, kCFStringEncodingUTF8))
            for (int i = 0; i < piano::kNumPianos; i++) if (!strcmp(name, piano::kPianos[i].id)) chosen.store(i);
        return noErr;
    }

    OSStatus HandleControlChange(UInt8 ch, UInt8 cc, UInt8 value, UInt32 frame) override {
        if (cc == 64) { pedalWanted.store(value >= 64); return noErr; }   // the right pedal
        return InstrumentAU::HandleControlChange(ch, cc, value, frame);
    }

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 n) override {
        AudioBufferList &bl = Output(0).GetBufferList();
        float *L = static_cast<float *>(bl.mBuffers[0].mData);
        float *R = bl.mNumberBuffers > 1 ? static_cast<float *>(bl.mBuffers[1].mData) : nullptr;
        // the piano, and its room once the helper has built it
        if (int want = chosen.load(); want != engine.piano()) engine.setPiano(want);
        if (engine.roomPiano() != engine.piano()) {
            if (boothfx::Convolver *c = made.load()) {
                if (madeFor.load() != engine.piano()) { if (!spare) { spare = made.exchange(nullptr); } }   // built for a piano since left
                else if (engine.canTakeRoom()) { made.store(nullptr); engine.giveRoom(c, engine.piano()); }
            } else roomWanted.store(engine.piano());
        }
        if (engine.wantsRecorded()) {   // its recordings, once the helper has read them
            const piano::Recorded *r = notes_.load();
            if (r && notesFor.load() == engine.piano()) { notes_.store(nullptr); engine.giveRecorded(r, engine.piano()); }
            else notesWanted.store(engine.piano());
        }
        state.store(engine.state(), std::memory_order_relaxed);
        if (!spare) spare = engine.oldRoom();
        if (spare) { boothfx::Convolver *none = nullptr; if (used.compare_exchange_strong(none, spare)) spare = nullptr; }   // the helper frees it

        piano::Knobs &k = engine.knobs;
        k.volumeDb = Globals()->GetParameter(kPnVolume); k.tone = Globals()->GetParameter(kPnTone); k.hammer = Globals()->GetParameter(kPnHammer);
        k.outOfTune = Globals()->GetParameter(kPnOutOfTune); k.ring = Globals()->GetParameter(kPnRing); k.release = Globals()->GetParameter(kPnRelease);
        k.room = Globals()->GetParameter(kPnRoom); k.wobble = Globals()->GetParameter(kPnWobble); k.width = Globals()->GetParameter(kPnWidth);
        k.velocity = Globals()->GetParameter(kPnTouch);
        for (int t = 0; t < piano::kTabs; t++) k.clavFlip[t] = Globals()->GetParameter(kPnFirstTab + t);   // a Clavinet's tabs and mute slider
        k.clavMute = Globals()->GetParameter(kPnClavMute);
        if (bool pedal = pedalWanted.load(); pedal != pedalNow) { engine.pedal(pedal); pedalNow = pedal; }

        frost::NoteEvent ev[kMaxEvents]; const int count = notes.drain(ev);
        float loudest[128] = {};
        UInt32 at = 0; int next = 0;
        while (at < n) {
            for (; next < count && std::min(ev[next].frame, n - 1) <= at; next++) {
                const frost::NoteEvent &e = ev[next];
                if (e.kind == frost::NoteEvent::On) engine.noteOn(e.a, e.b);
                else if (e.kind == frost::NoteEvent::Off) engine.noteOff(e.a);
                else if (e.kind == frost::NoteEvent::Mod) engine.modWheel(e.a);   // an organ's Leslie, slow / fast
                else if (e.kind == frost::NoteEvent::AllOff) { engine.allOff(); pedalWanted.store(false); pedalNow = false; }
            }
            const UInt32 until = next < count ? std::max(at + 1, std::min(ev[next].frame, n)) : n;
            engine.process(L + at, R ? R + at : nullptr, (int)(until - at));
            for (int q = piano::kLowKey; q <= piano::kHighKey; q++) loudest[q] = std::max(loudest[q], engine.keyLevel[q]);
            at = until;
        }
        for (UInt32 c = 2; c < bl.mNumberBuffers; c++) memcpy(bl.mBuffers[c].mData, L, n * sizeof(float));
        for (int q = 0; q < 128; q++) level[q].store(loudest[q], std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    piano::Engine engine;
    std::atomic<int> chosen{piano::kDefaultPiano};    // the piano the project or the window asked for
    std::atomic<int> notesWanted{-1}, notesFor{-1}, state{0};
    std::atomic<const piano::Recorded *> notes_{nullptr};   // a recorded piano's notes, read by the helper
    std::atomic<bool> pedalWanted{false}; bool pedalNow = false;
    std::atomic<float> level[128];
    // the room maker
    std::thread helper; std::atomic<bool> quit{false};
    std::atomic<double> rate{0};
    std::atomic<int> roomWanted{-1}, madeFor{-1};
    std::atomic<boothfx::Convolver *> made{nullptr}, used{nullptr};
    boothfx::Convolver *spare = nullptr;              // a room the audio thread is done with, waiting for the helper
};
}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, PianoAU)
