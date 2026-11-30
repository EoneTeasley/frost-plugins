// Audio Unit (v2) instrument for FL Studio: FROST ACOUSTIC (FrostAcoustic.component, aumu FAco FrML). His own checkerboard
// Hagstrom, recorded into his FL sample library, played from the keys by src/acoustic.hpp. The window (AcousticView.mm) is
// the guitar in 3D: click a string at a fret to play it, and a string lights while it rings.
// His ask, 2026-11-23: "model it as the chekerboard guitar put this into a accoustic guitar sim plugin that plans on
// having banjo resonator etc" -- a new body is a row in src/bodies.hpp once he has recorded it.
#include "AudioUnitSDK.h"
#include "../src/acoustic.hpp"
#include "ac_params.h"
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU<>, the one instrument base (SUITE.md rule 6)
#include "../../FrostSuite/kit/live_au.hpp"
#include <AudioToolbox/ExtendedAudioFile.h>
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

namespace {

std::string jsonText(const std::string &s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}

// a recording that is not a WAV (the .m4a copies a downloaded plugin carries), read through AudioToolbox and mixed to mono;
// a WAV still goes through the suite's one WAV reader
bool readAny(const std::string &path, std::vector<float> &data, double &rate) {
    if (path.size() > 4 && path.compare(path.size() - 4, 4, ".wav") == 0) return frost::wav::readMono(path, data, rate);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8 *)path.c_str(), (CFIndex)path.size(), false);
    if (!url) return false;
    ExtAudioFileRef f = nullptr; OSStatus e = ExtAudioFileOpenURL(url, &f); CFRelease(url);
    if (e || !f) return false;
    AudioStreamBasicDescription in = {}; UInt32 sz = sizeof in;
    ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileDataFormat, &sz, &in);
    UInt32 ch = in.mChannelsPerFrame ? in.mChannelsPerFrame : 1;
    AudioStreamBasicDescription out = {};
    out.mSampleRate = in.mSampleRate; out.mFormatID = kAudioFormatLinearPCM;
    out.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked; out.mChannelsPerFrame = ch;
    out.mBitsPerChannel = 32; out.mBytesPerFrame = out.mBytesPerPacket = 4 * ch; out.mFramesPerPacket = 1;
    if (ExtAudioFileSetProperty(f, kExtAudioFileProperty_ClientDataFormat, sizeof out, &out)) { ExtAudioFileDispose(f); return false; }
    data.clear(); std::vector<float> buf(4096 * ch);
    for (;;) {
        AudioBufferList bl; bl.mNumberBuffers = 1; bl.mBuffers[0] = {ch, (UInt32)(buf.size() * 4), buf.data()};
        UInt32 frames = 4096; if (ExtAudioFileRead(f, &frames, &bl) || frames == 0) break;
        for (UInt32 i = 0; i < frames; i++) { float m = 0; for (UInt32 c = 0; c < ch; c++) m += buf[i * ch + c]; data.push_back(m / ch); }
    }
    ExtAudioFileDispose(f);
    rate = in.mSampleRate;
    return !data.empty();
}
// once per process: the reader above, and this bundle's own recordings (Resources/samples) for a Mac without his library
void useBundle() {
    static std::once_flag once;
    std::call_once(once, [] {
        acoustic::fileReader() = readAny;
        if (CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostacoustic")))
            if (CFURLRef u = CFBundleCopyResourcesDirectoryURL(b)) {
                char dir[2048] = "";
                if (CFURLGetFileSystemRepresentation(u, true, (UInt8 *)dir, sizeof dir)) acoustic::bundledRoot() = std::string(dir) + "/samples";
                CFRelease(u);
            }
    });
}

class AcousticAU : public frost::InstrumentAU<> {
public:
    explicit AcousticAU(AudioComponentInstance au) : InstrumentAU(au, 1, /*tail s*/ 6.0, /*mod wheel*/ false) {
        CreateElements();
        Globals()->UseIndexedParameters(kAcNumParams);
        for (int i = 0; i < kAcNumParams; i++) Globals()->SetParameter(i, kAcParams[i].def);
        for (auto &l : levels) l.store(0, std::memory_order_relaxed);
        useBundle();
        // his recordings are read off the audio thread; until they are, the plugin is silent and the window says "loading"
        loader = std::thread([this] {
            auto l = acoustic::shared(acoustic::kBodies[body]);
            { std::lock_guard<std::mutex> g(libLock); lib = l; }
            ready.store(l.get(), std::memory_order_release);
        });
        frost::live::born(au);
    }
    ~AcousticAU() override {
        if (loader.joinable()) loader.join();
        frost::live::gone(GetComponentInstance());
    }

    OSStatus Initialize() override {
        if (OSStatus r = monoOrStereoOutputs(1)) return r;
        OSStatus r = InstrumentAU::Initialize();
        if (r != noErr) return r;
        engine.prepare(Output(0).GetStreamFormat().mSampleRate);
        playing = nullptr;   // Render hands the engine the library again
        notes.clear();
        return noErr;
    }
    void Cleanup() override { engine.allOff(); InstrumentAU::Cleanup(); }
    OSStatus Reset(AudioUnitScope, AudioUnitElement) override { engine.allOff(); notes.clear(); return noErr; }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global || id >= kAcNumParams) return kAudioUnitErr_InvalidParameter;
        const AcParamSpec &p = kAcParams[id];
        static const AudioUnitParameterUnit units[] = {kAudioUnitParameterUnit_Generic, kAudioUnitParameterUnit_Decibels,
                                                        kAudioUnitParameterUnit_Seconds, kAudioUnitParameterUnit_Boolean};
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def, units[p.unit]);
        return noErr;
    }

    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kAcInfoProperty) { size = sizeof(AcInfo); writable = false; return noErr; }
            if (id == kAcLevelsProperty) { size = sizeof(AcLevels); writable = false; return noErr; }
        }
        return InstrumentAU::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostacoustic"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kAcViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kAcInfoProperty) {
            std::string j = infoJson();
            auto *o = static_cast<AcInfo *>(data);
            strlcpy(o->json, j.size() < sizeof o->json ? j.c_str() : "{\"state\":\"missing\",\"why\":\"info too long\"}", sizeof o->json);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kAcLevelsProperty) {
            auto *o = static_cast<AcLevels *>(data);
            for (int k = 0; k < 128; k++) o->key[k] = levels[k].load(std::memory_order_relaxed);
            return noErr;
        }
        return InstrumentAU::GetProperty(id, scope, el, data);
    }

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 n) override {
        AudioBufferList &bl = Output(0).GetBufferList();
        float *L = static_cast<float *>(bl.mBuffers[0].mData);
        float *R = bl.mNumberBuffers > 1 ? static_cast<float *>(bl.mBuffers[1].mData) : nullptr;
        const acoustic::Library *now = ready.load(std::memory_order_acquire);
        if (now != playing) { engine.setLibrary(now); playing = now; }   // once, when his recordings have loaded
        engine.volumeDb = Globals()->GetParameter(kAcVolume);
        engine.release = Globals()->GetParameter(kAcRelease);
        engine.velSens = Globals()->GetParameter(kAcVelocity);
        engine.inTune = Globals()->GetParameter(kAcInTune) >= 0.5f;
        bool ring = Globals()->GetParameter(kAcLetRing) >= 0.5f;
        if (engine.letRing && !ring) {   // Let ring turned off: what is not held lets go
            engine.letRing = false;
            for (int q = 0; q < 128; q++) if (!held[q]) engine.noteOff(q);
        }
        engine.letRing = ring;

        frost::NoteEvent ev[kMaxEvents]; int ne = notes.drain(ev);
        float peak[128] = {};
        UInt32 pos = 0; int k = 0;
        while (pos < n) {
            while (k < ne && std::min(ev[k].frame, n - 1) <= pos) act(ev[k++]);
            UInt32 next = k < ne ? std::max(pos + 1, std::min(ev[k].frame, n)) : n;
            engine.process(L + pos, R ? R + pos : nullptr, (int)(next - pos));
            for (int q = 0; q < 128; q++) peak[q] = std::max(peak[q], engine.keyLevel[q]);
            pos = next;
        }
        for (UInt32 c = 2; c < bl.mNumberBuffers; c++) memcpy(bl.mBuffers[c].mData, L, n * sizeof(float));
        for (int q = 0; q < 128; q++) levels[q].store(peak[q], std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    void act(const frost::NoteEvent &e) {
        if (e.kind == frost::NoteEvent::On) { held[e.a] = true; engine.noteOn(e.a, e.b); }
        else if (e.kind == frost::NoteEvent::Off) { held[e.a] = false; engine.noteOff(e.a); }
        else if (e.kind == frost::NoteEvent::AllOff) { for (bool &h : held) h = false; engine.allOff(); }
    }
    // what the window needs: the body, whether it has loaded (and if not, why), and what is on which key
    std::string infoJson() {
        const acoustic::Body &b = acoustic::kBodies[body];
        std::shared_ptr<const acoustic::Library> l; { std::lock_guard<std::mutex> g(libLock); l = lib; }
        std::string state = !l ? "loading" : l->why.empty() ? "ready" : "missing";
        char num[160];
        std::string j = "{\"state\":" + jsonText(state) + ",\"body\":" + jsonText(b.id) + ",\"name\":" + jsonText(b.name) + ",\"model\":" + jsonText(b.model);
        snprintf(num, sizeof num, ",\"frets\":%d,\"lowKey\":%d,\"highKey\":%d,\"tuning\":[%d,%d,%d,%d,%d,%d]", b.frets, b.lowKey, b.highKey,
                 b.tuning[0], b.tuning[1], b.tuning[2], b.tuning[3], b.tuning[4], b.tuning[5]);
        j += num;
        if (l) { snprintf(num, sizeof num, ",\"files\":%d,\"seconds\":%.1f", l->files, l->seconds); j += num;
                 j += ",\"folder\":" + jsonText(l->folder) + ",\"why\":" + jsonText(l->why); }
        j += ",\"extras\":[";
        for (int i = 0; i < b.nExtras; i++) { snprintf(num, sizeof num, "%s{\"key\":%d,\"label\":", i ? "," : "", b.extras[i].key); j += num; j += jsonText(b.extras[i].label) + "}"; }
        j += "],\"harmonics\":[";
        for (int i = 0; i < b.nHarmonics; i++) { snprintf(num, sizeof num, "%s{\"key\":%d,\"label\":", i ? "," : "", b.harmonics[i].key); j += num; j += jsonText(b.harmonics[i].label) + "}"; }
        j += "],\"bodies\":[";
        for (int i = 0; i < acoustic::kNumBodies; i++) j += (i ? "," : "") + jsonText(acoustic::kBodies[i].name);
        return j + "]}";
    }

    int body = 0;   // the Hagstrom: the only body until he records another (bodies.hpp)
    acoustic::Engine engine;
    std::mutex libLock;
    std::shared_ptr<const acoustic::Library> lib;      // kept alive while the plugin is
    std::atomic<const acoustic::Library *> ready{nullptr};
    const acoustic::Library *playing = nullptr;        // what the engine was last handed (audio thread)
    std::thread loader;
    bool held[128] = {};
    std::atomic<float> levels[128];
};
}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, AcousticAU)
