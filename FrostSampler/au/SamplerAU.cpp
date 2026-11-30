// Audio Unit (v2) instrument for FL Studio: FROST SAMPLER (FrostSampler.component, aumu FSmp FrML). It plays an
// instrument Frost Sampler Mic recorded, from the keys, with FROST ACOUSTIC'S ENGINE (src/player.hpp includes it by
// path), and its knobs are Frost Acoustic's own (kAcParams). When the Mic face saves, this face reads the folder again.
#include "AudioUnitSDK.h"
#include "fs_params.h"
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU<>, the one instrument base (SUITE.md rule 6)
#include "../../FrostSuite/kit/live_au.hpp"
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

namespace {
using namespace frostsampler;
const CFStringRef kPlayedKey = CFSTR("frost-sampler-plays");

class SamplerAU : public frost::InstrumentAU<>, public PlayerDoor {
public:
    explicit SamplerAU(AudioComponentInstance au) : InstrumentAU(au, 1, /*tail s*/ 8.0, /*mod wheel*/ false) {
        CreateElements();
        Globals()->UseIndexedParameters(kAcNumParams);
        for (int i = 0; i < kAcNumParams; i++) Globals()->SetParameter(i, kAcParams[i].def);
        for (auto &l : levels) l.store(0, std::memory_order_relaxed);
        { std::lock_guard<std::mutex> g(savedNews().m); newsSeen = savedNews().count; }
        reader = std::thread([this] { readLoop(); });
        frost::live::born(au);
    }
    ~SamplerAU() override {
        frost::live::gone(GetComponentInstance());
        { std::lock_guard<std::mutex> g(m); quit = true; }
        cv.notify_all(); reader.join();
    }

    OSStatus Initialize() override {
        OSStatus r = monoOrStereoOutputs(1);
        if (r == noErr) r = InstrumentAU::Initialize();
        if (r != noErr) return r;
        notes.clear();
        playing = nullptr;   // Render hands the engine its library again
        engine.prepare(Output(0).GetStreamFormat().mSampleRate);
        return noErr;
    }
    OSStatus Reset(AudioUnitScope, AudioUnitElement) override { notes.clear(); engine.allOff(); return noErr; }
    void Cleanup() override { engine.allOff(); InstrumentAU::Cleanup(); }

    // the knobs are Frost Acoustic's own table
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        static const AudioUnitParameterUnit kUnit[] = {kAudioUnitParameterUnit_Generic, kAudioUnitParameterUnit_Decibels, kAudioUnitParameterUnit_Seconds, kAudioUnitParameterUnit_Boolean};
        if (id >= kAcNumParams || scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidParameter;
        frost::fillParamInfo(info, kAcParams[id].name, kAcParams[id].min, kAcParams[id].max, kAcParams[id].def, kUnit[kAcParams[id].unit]);
        return noErr;
    }
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        return doorSize(id, scope, kPlayerDoorProperty, size, writable) ? noErr : InstrumentAU::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope != kAudioUnitScope_Global) return InstrumentAU::GetProperty(id, scope, el, data);
        if (id == kAudioUnitProperty_CocoaUI) return windowClass(data, kFsPlayerViewFactoryClass);
        if (id == kPlayerDoorProperty) { *static_cast<PlayerDoor **>(data) = this; return noErr; }
        return InstrumentAU::GetProperty(id, scope, el, data);
    }

    // ---- a saved project keeps which instrument it plays, by its folder's name
    OSStatus SaveState(CFPropertyListRef *state) override {
        const OSStatus r = InstrumentAU::SaveState(state);
        if (r != noErr) return r;
        std::string name; { std::lock_guard<std::mutex> g(m); name = current ? current->name : wanted; }
        keepText(state, kPlayedKey, name);
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef state) override {
        const OSStatus r = InstrumentAU::RestoreState(state);
        if (r != noErr) return r;
        const std::string name = keptText(state, kPlayedKey);
        if (!name.empty()) choose(name);
        return noErr;
    }

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 n) override {
        // FIRST, before anything touches the engine: the instrument that has been read since last time. Nothing of
        // the one before is used after this line, which is what lets the reader thread let go of it.
        if (const acoustic::Library *now = ready.load(std::memory_order_acquire); now != playing) { engine.setLibrary(now); playing = now; }
        takeKnobs();
        AudioBufferList &out = Output(0).GetBufferList();
        float *const L = static_cast<float *>(out.mBuffers[0].mData), *const R = out.mNumberBuffers > 1 ? static_cast<float *>(out.mBuffers[1].mData) : nullptr;
        Event ev[kMaxEvents];
        const int ne = notes.drain(ev);
        float loudest[128] = {};
        UInt32 at = 0;
        auto run = [&](UInt32 until) {   // the engine up to sample `until` of this block
            if (until <= at) return;
            engine.process(L + at, R ? R + at : nullptr, (int)(until - at));
            for (int k = 0; k < 128; k++) loudest[k] = std::max(loudest[k], engine.keyLevel[k]);
            at = until;
        };
        for (int i = 0; i < ne; i++) {
            run(std::min<UInt32>(ev[i].frame, n));
            if (ev[i].kind == Event::On) engine.noteOn(ev[i].a, ev[i].b);
            else if (ev[i].kind == Event::Off) engine.noteOff(ev[i].a);
            else if (ev[i].kind == Event::AllOff) engine.allOff();
        }
        run(n);
        for (int k = 0; k < 128; k++) levels[k].store(loudest[k], std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

    // Frost Acoustic's knobs onto its engine (the order of its kAcParams)
    void takeKnobs() {
        const auto knob = [this](AcParam p) { return Globals()->GetParameter(p); };
        engine.inTune = knob(kAcInTune) >= 0.5f; engine.letRing = knob(kAcLetRing) >= 0.5f;
        engine.velSens = knob(kAcVelocity); engine.release = knob(kAcRelease); engine.volumeDb = knob(kAcVolume);
    }

    // ---- the window's door
    PlayerInfo info() override {
        PlayerInfo i;
        std::lock_guard<std::mutex> g(m);
        i.words = words; i.all = all;
        if (current) {
            i.name = current->name; i.ready = current->lib && current->lib->why.empty(); i.keysWithSound = current->keysWithSound;
            const acoustic::Body &b = current->body;
            if (i.ready) {
                for (int k = b.lowKey; k <= b.highKey && k < 128; k++) { i.key[k] = true; i.kind[k] = 'n'; }
                for (const auto &z : current->lib->notes) if (z.root >= 0 && z.root < 128) i.recorded[z.root] = true;
                // only what was recorded is a key that plays, and only that is named
                for (int x = 0; x < b.nExtras; x++) if (!current->lib->extras[x].s.empty()) {
                    const int k = b.extras[x].key; i.key[k] = true; i.recorded[k] = true; i.kind[k] = 'x'; i.extrasLast = std::max(i.extrasLast, k);
                    i.extras.push_back(std::string(b.extras[x].label) + " (" + noteWithOctave(k) + ")");
                }
                for (int h = 0; h < b.nHarmonics; h++) {
                    const auto &L = current->lib->harmonics[h].layer;
                    if (L[0].empty() && L[1].empty() && L[2].empty()) continue;
                    const int k = b.harmonics[h].key; i.key[k] = true; i.recorded[k] = true; i.kind[k] = 'h'; i.harmonicsLast = std::max(i.harmonicsLast, k);
                    i.harmonics.push_back(std::string(b.harmonics[h].label) + " (" + noteWithOctave(k) + ")");
                }
            }
        } else i.name = wanted;
        for (int k = 0; k < 128; k++) i.level[k] = levels[k].load(std::memory_order_relaxed);
        return i;
    }
    void choose(const std::string &name) override { { std::lock_guard<std::mutex> g(m); wanted = name; asked = true; } cv.notify_all(); }
    void tap(int key, int velocity) override {
        if (key < 0 || key > 127) return;
        notes.push({0, (UInt8)(velocity > 0 ? Event::On : Event::Off), (UInt8)key, (UInt8)std::min(127, std::max(0, velocity))});
    }

private:
    // The reader thread: reads an instrument's folder when one is asked for, when none is chosen yet (the newest), and
    // again whenever Frost Sampler Mic saves it. Never the audio thread.
    void readLoop() {
        std::unique_lock<std::mutex> lk(m);
        bool first = true;
        while (!quit) {
            if (!first) cv.wait_for(lk, std::chrono::milliseconds(250));
            if (quit) break;
            const std::string root = instrumentsRoot();
            bool load = asked; asked = false;
            { SavedNews &n = savedNews(); std::lock_guard<std::mutex> g(n.m);
              if (n.count != newsSeen) {   // the Mic face saved: play that one if it is ours, or if nothing is chosen yet
                  newsSeen = n.count;
                  const std::string saved = std::filesystem::path(n.folder).filename().string();
                  if (wanted.empty() || wanted == saved) { wanted = saved; load = true; }
              } }
            lk.unlock();
            std::vector<std::string> found = recordedInstruments(root);
            lk.lock();
            all = found;
            if (first && wanted.empty() && !all.empty()) { wanted = all[0]; load = true; }
            first = false;
            if (wanted.empty()) { words = "Nothing is recorded yet. Record with Frost Sampler Mic on the mic's track, then press PLAY IT."; continue; }
            if (!load) continue;
            const std::string name = wanted;
            words = "Reading its sounds...";
            lk.unlock();
            std::unique_ptr<Recorded> r = loadRecorded(root, name);   // slow: off every lock
            lk.lock();
            const bool ok = r->lib->why.empty();
            const int pitches = (int)r->lib->notes.size();
            char b[200]; snprintf(b, sizeof b, "%d recorded note%s, %d sounds, %d keys play", pitches, pitches == 1 ? "" : "s", r->lib->files, r->keysWithSound);
            words = ok ? std::string(b) : r->lib->why;
            // the one before is kept until the next read: by then Render has long moved to the new one (it does so first
            // thing in every block and never touches the old one after)
            retired = std::move(current); current = std::move(r);
            ready.store(ok ? current->lib.get() : nullptr, std::memory_order_release);
        }
    }

    acoustic::Engine engine;
    const acoustic::Library *playing = nullptr;        // the audio thread's
    std::atomic<const acoustic::Library *> ready{nullptr};
    std::atomic<float> levels[128];

    std::mutex m; std::condition_variable cv; std::thread reader; bool quit = false;   // m: everything below
    std::unique_ptr<Recorded> current, retired;
    std::string wanted, words = "Looking for recorded instruments...";
    std::vector<std::string> all;
    bool asked = false;
    uint64_t newsSeen = 0;
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, SamplerAU)
