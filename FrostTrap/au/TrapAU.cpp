// Audio Unit (v2) INSTRUMENT for FL Studio: FROST TRAP, a trap drum machine.
//  - plays the chosen rhythm from its library in time with FL's song (src/trap_player.hpp) when PLAY WITH SONG is on;
//  - plays a drum for every key you press (kTrapKeyLane: General MIDI drum keys, and 60..84 the tuned hat strip);
//  - every drum is made in code (src/trap_kit.hpp), or plays a sample you drop on it (kept with the project by path).
// The 808 lane is not sounded here: the Frost 808 engine will play it (one 808 in the suite).
#include "AudioUnitSDK.h"
#include <AudioUnitSDK/MusicDeviceBase.h>
#include <AudioToolbox/ExtendedAudioFile.h>
#include <AudioToolbox/AudioUnitUtilities.h>   // AUParameterListenerNotify: the window and FL see KEY follow a record rhythm
#include "../src/trap_player.hpp"
#include "../src/record_kits.hpp"
#include "trap_params.h"
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include <mutex>
#include <set>
#include <dlfcn.h>
#include "../../FrostSuite/kit/live_au.hpp"    // the suite's is-the-plugin-alive guard (born/gone; the window uses with)

namespace {

struct Event { UInt32 frame; UInt8 kind, a, b; };          // kind: 0 key on, 1 key off, 2 all off, 3 audition (a = lane, b = vel)
enum { evOn = 0, evOff, evAllOff, evAudition, evBassOn, evBassOff };   // evBass*: a channel-2 key, played on the 808

// read any audio file macOS can open, as mono floats at the file's own rate
std::unique_ptr<trap::Sample> loadSample(const char *path) {
    ExtAudioFileRef f = nullptr;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8 *)path, (CFIndex)strlen(path), false);
    OSStatus e = ExtAudioFileOpenURL(url, &f); CFRelease(url);
    if (e || !f) return nullptr;
    AudioStreamBasicDescription in{}; UInt32 sz = sizeof in;
    ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileDataFormat, &sz, &in);
    int ch = std::max<UInt32>(1, in.mChannelsPerFrame);
    AudioStreamBasicDescription out{in.mSampleRate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, (UInt32)(4 * ch), 1, (UInt32)(4 * ch), (UInt32)ch, 32, 0};
    if (ExtAudioFileSetProperty(f, kExtAudioFileProperty_ClientDataFormat, sizeof out, &out)) { ExtAudioFileDispose(f); return nullptr; }
    auto s = std::make_unique<trap::Sample>(); s->rate = in.mSampleRate;
    std::vector<float> buf(4096 * ch);
    for (;;) {
        AudioBufferList bl; bl.mNumberBuffers = 1; bl.mBuffers[0] = {(UInt32)ch, (UInt32)(buf.size() * 4), buf.data()};
        UInt32 frames = 4096; if (ExtAudioFileRead(f, &frames, &bl) || frames == 0) break;
        for (UInt32 i = 0; i < frames; i++) { float m = 0; for (int c = 0; c < ch; c++) m += buf[i * ch + c]; m /= ch; s->data.push_back(std::isfinite(m) ? std::max(-4.0f, std::min(4.0f, m)) : 0.0f); }   // a broken file must not blow up the mix
        if (s->data.size() > (size_t)(in.mSampleRate * 20)) break;     // a drum is not a song: 20 seconds at most
    }
    ExtAudioFileDispose(f);
    if (s->data.size() < 2) return nullptr;
    return s;
}

class TrapAU : public ausdk::MusicDeviceBase {
public:
    explicit TrapAU(AudioComponentInstance au) : ausdk::MusicDeviceBase(au, 0, 1) {
        CreateElements();
        Globals()->UseIndexedParameters(kTrapNumParams);
        for (int i = 0; i < kTrapNumParams; i++) Globals()->SetParameter(i, trapParamSpec(i).def);
        for (auto &p : pending) p.store(nullptr);
        // the record rhythms' own drums and 808, from this bundle's Resources/kits (src/record_kits.hpp)
        if (CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frosttrap")))
            if (CFURLRef u = CFBundleCopyResourcesDirectoryURL(b)) { char dir[2048] = "";
                if (CFURLGetFileSystemRepresentation(u, true, (UInt8 *)dir, sizeof dir)) recKits = trap::loadRecordKits(std::string(dir) + "/kits", kTrapDefaultLevel, kRecordBassGain);
                CFRelease(u); }
        frost::live::born(au);                    // pins this binary too
    }
    ~TrapAU() override {
        void *me = GetComponentInstance();
        frost::live::gone(me);                    // waits for a window call in flight, then tells the windows
    }

    OSStatus Initialize() override {
        UInt32 ch = Output(0).GetStreamFormat().mChannelsPerFrame;
        if (ch < 1 || ch > 2) return kAudioUnitErr_FormatNotSupported;
        OSStatus r = MusicDeviceBase::Initialize();
        if (r != noErr) return r;
        kit = std::make_unique<trap::Kit>(); kit->prepare(Output(0).GetStreamFormat().mSampleRate);
        useKit(*kit, (int)Globals()->GetParameter(tpPattern));
        lock(); count = 0; unlock();
        return noErr;
    }
    void Cleanup() override { kit.reset(); MusicDeviceBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (kit) kit->clear(); auditionOff = 0; lock(); count = 0; unlock(); return MusicDeviceBase::Reset(s, e); }

    bool CanScheduleParameters() const override { return false; }
    // picking a rhythm taken from a record sets the 808 KEY to the record's (you can move it after); RestoreState sets the
    // element directly, so a saved project keeps its own KEY
    OSStatus SetParameter(AudioUnitParameterID id, AudioUnitScope scope, AudioUnitElement el, AudioUnitParameterValue v, UInt32 off) override {
        int before = (int)Globals()->GetParameter(tpPattern);
        OSStatus r = MusicDeviceBase::SetParameter(id, scope, el, v, off);
        if (r == noErr && id == tpPattern && scope == kAudioUnitScope_Global) {
            int p = std::max(0, std::min(kTrapNumPatterns - 1, (int)v));
            auto tell = [&](int pid, float val) { Globals()->SetParameter(pid, val);
                AudioUnitParameter ap{GetComponentInstance(), (AudioUnitParameterID)pid, kAudioUnitScope_Global, 0};
                AUParameterListenerNotify(nullptr, nullptr, &ap); };
            if (p != before && kTrapPatterns[p].root) tell(tpKey, (float)trap::defaultKey(p));
            // and to that record's own drums and 808: every "from record" switch back on
            if (p != before && kTrapPatterns[p].kit) { for (int l = 0; l < kTrapNumDrums; l++) tell(tpRecordBase + l, 1); tell(tpRecord808, 1); }
        }
        return r;
    }
    bool StreamFormatWritable(AudioUnitScope, AudioUnitElement) override { return !IsInitialized(); }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { static const AUChannelInfo io[] = {{0, 1}, {0, 2}}; if (out) *out = io; return 2; }
    Float64 GetLatency() override { return 0; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return 4.5; }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)kTrapNumParams) return kAudioUnitErr_InvalidParameter;
        TrapParamSpec p = trapParamSpec((int)id);
        info.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable;
        info.unit = p.kind == 1 ? kAudioUnitParameterUnit_Boolean : p.kind == 2 ? kAudioUnitParameterUnit_Indexed : kAudioUnitParameterUnit_Generic;
        if (id >= tpLaneBase && (id - tpLaneBase) % kTrapLaneParams == tlTune) info.unit = kAudioUnitParameterUnit_RelativeSemiTones;
        info.minValue = p.min; info.maxValue = p.max; info.defaultValue = p.def;
        ausdk::AUBase::FillInParameterName(info, CFStringCreateWithCString(nullptr, p.name, kCFStringEncodingUTF8), true);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || (id != tpPattern && id != tpKey && id != tp808Sound && (id < tpTypeBase || id >= tpRecordBase))) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
        int n = id >= tpTypeBase ? trap::kDrumTypes[id - tpTypeBase].n : id == tpKey ? 12 : id == tp808Sound ? f808::kNumPresets : kTrapNumPatterns;
        for (int i = 0; i < n; i++) {
            char s[96]; if (id >= tpTypeBase) snprintf(s, sizeof s, "%s", trap::kDrumTypes[id - tpTypeBase].names[i]);
            else if (id == tpKey) snprintf(s, sizeof s, "%s", kTrapKeyNames[i]);
            else if (id == tp808Sound) snprintf(s, sizeof s, "%s: %s", f808::kGroupNames[f808::kPresets[i].group], f808::kPresets[i].name); else snprintf(s, sizeof s, "%s: %s", kTrapPatterns[i].style, kTrapPatterns[i].name);
            CFStringRef c = CFStringCreateWithCString(nullptr, s, kCFStringEncodingUTF8); CFArrayAppendValue(a, c); CFRelease(c);
        }
        *out = a; return noErr;
    }

    // ---- the window (au/TrapView.mm, same bundle) and what it reads and sends
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kTrapProperty_State) { size = sizeof(TrapState); writable = false; return noErr; }
            if (id == kTrapProperty_Sample) { size = sizeof(TrapSampleSlot); writable = true; return noErr; }
            if (id == kTrapProperty_Audition) { size = sizeof(TrapAudition); writable = true; return noErr; }
            if (id == kTrapProperty_Bounce) { size = sizeof(TrapBounce); writable = true; return noErr; }
            if (id == kTrapProperty_SendToken) { size = sizeof(TrapSendToken); writable = true; return noErr; }
            if (id == kTrapProperty_Record) { size = sizeof(TrapRecordInfo); writable = false; return noErr; }
        }
        return MusicDeviceBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kTrapProperty_State) {
            auto *s = static_cast<TrapState *>(data);
            s->beat = beatNow.load(std::memory_order_relaxed); s->bpm = bpmNow.load(std::memory_order_relaxed); s->playing = playingNow.load(std::memory_order_relaxed);
            for (int l = 0; l < kTrapNumDrums; l++) s->meters[l] = meters[l].load(std::memory_order_relaxed);
            s->meter808 = meter808.load(std::memory_order_relaxed);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kTrapProperty_Record) {
            auto *s = static_cast<TrapRecordInfo *>(data);
            int p = std::max(0, std::min(kTrapNumPatterns - 1, (int)Globals()->GetParameter(tpPattern)));
            s->laneMask = trap::recordLaneMask(p, recKits); s->bass = p < (int)recKits.size() && recKits[p].bass ? 1 : 0;
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kTrapProperty_Sample) {          // in: lane; out: its path
            auto *s = static_cast<TrapSampleSlot *>(data);
            std::lock_guard<std::mutex> g(pathLock);
            if (s->lane < 0 || s->lane >= kTrapNumDrums) return kAudioUnitErr_InvalidPropertyValue;
            snprintf(s->path, sizeof s->path, "%s", paths[s->lane].c_str()); return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frosttrap"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kTrapViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        return MusicDeviceBase::GetProperty(id, scope, el, data);
    }
    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, const void *data, UInt32 size) override {
        if (scope == kAudioUnitScope_Global && id == kTrapProperty_Sample) {
            if (size < sizeof(TrapSampleSlot)) return kAudioUnitErr_InvalidPropertyValue;
            const auto *s = static_cast<const TrapSampleSlot *>(data);
            if (s->lane < 0 || s->lane >= kTrapNumDrums) return kAudioUnitErr_InvalidPropertyValue;
            std::string path(s->path, strnlen(s->path, sizeof s->path));
            if (!setSample(s->lane, path)) return kAudioUnitErr_InvalidFile;
            if (!path.empty()) {                       // a sample you give a drum takes that drum off the record
                Globals()->SetParameter(tpRecordBase + s->lane, 0);
                AudioUnitParameter ap{GetComponentInstance(), (AudioUnitParameterID)(tpRecordBase + s->lane), kAudioUnitScope_Global, 0};
                AUParameterListenerNotify(nullptr, nullptr, &ap); }
            PropertyChanged(kTrapProperty_Sample, kAudioUnitScope_Global, 0);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kTrapProperty_Audition) {
            if (size < sizeof(TrapAudition)) return kAudioUnitErr_InvalidPropertyValue;
            const auto *a = static_cast<const TrapAudition *>(data);
            if (a->lane >= 0 && a->lane <= trap::k808) push({0, evAudition, (UInt8)a->lane, (UInt8)std::max(1, std::min(127, (int)(a->vel * 127)))});
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kTrapProperty_SendToken) {
            if (size < sizeof(TrapSendToken)) return kAudioUnitErr_InvalidPropertyValue;
            const auto *t = static_cast<const TrapSendToken *>(data);
            std::lock_guard<std::mutex> g(pathLock); sendToken.assign(t->token, strnlen(t->token, sizeof t->token)); return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kTrapProperty_Bounce) {
            if (size < sizeof(TrapBounce)) return kAudioUnitErr_InvalidPropertyValue;
            return bounce(*static_cast<const TrapBounce *>(data));
        }
        return MusicDeviceBase::SetProperty(id, scope, el, data, size);
    }
    // your samples are saved with the project (by path), and so is the rhythm's NAME, so a bigger library later
    // still opens your project on the same rhythm
    OSStatus SaveState(CFPropertyListRef *out) override {
        OSStatus r = MusicDeviceBase::SaveState(out);
        if (r != noErr || !out || !*out || CFGetTypeID(*out) != CFDictionaryGetTypeID()) return r;
        CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)*out);
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, kTrapNumDrums, &kCFTypeArrayCallBacks);
        { std::lock_guard<std::mutex> g(pathLock); for (auto &p : paths) { CFStringRef s = CFStringCreateWithCString(nullptr, p.c_str(), kCFStringEncodingUTF8); CFArrayAppendValue(a, s); CFRelease(s); } }
        CFDictionarySetValue(d, CFSTR("frosttrap-samples"), a); CFRelease(a);
        int pat = (int)Globals()->GetParameter(tpPattern); pat = std::max(0, std::min(kTrapNumPatterns - 1, pat));
        CFStringRef nm = CFStringCreateWithCString(nullptr, kTrapPatterns[pat].name, kCFStringEncodingUTF8);
        CFDictionarySetValue(d, CFSTR("frosttrap-rhythm"), nm); CFRelease(nm);
        { std::lock_guard<std::mutex> g(pathLock); if (!sendToken.empty()) { CFStringRef t = CFStringCreateWithCString(nullptr, sendToken.c_str(), kCFStringEncodingUTF8); CFDictionarySetValue(d, CFSTR("frosttrap-send"), t); CFRelease(t); } }
        CFRelease(*out); *out = d; return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef plist) override {
        OSStatus r = MusicDeviceBase::RestoreState(plist);
        if (r != noErr || !plist || CFGetTypeID(plist) != CFDictionaryGetTypeID()) return r;
        auto d = (CFDictionaryRef)plist;
        auto a = (CFArrayRef)CFDictionaryGetValue(d, CFSTR("frosttrap-samples"));
        if (a && CFGetTypeID(a) == CFArrayGetTypeID())
            for (CFIndex i = 0; i < std::min<CFIndex>(CFArrayGetCount(a), kTrapNumDrums); i++) {
                auto s = (CFStringRef)CFArrayGetValueAtIndex(a, i); char buf[1024] = "";
                if (s && CFGetTypeID(s) == CFStringGetTypeID()) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
                setSample((int)i, buf);                       // a sample that has moved comes back as the made-in-code drum
            }
        auto nm = (CFStringRef)CFDictionaryGetValue(d, CFSTR("frosttrap-rhythm"));
        if (nm && CFGetTypeID(nm) == CFStringGetTypeID()) {
            char buf[128] = ""; CFStringGetCString(nm, buf, sizeof buf, kCFStringEncodingUTF8);
            for (int i = 0; i < kTrapNumPatterns; i++) if (!strcmp(kTrapPatterns[i].name, buf)) { Globals()->SetParameter(tpPattern, (float)i); break; }
        }
        PropertyChanged(kTrapProperty_Sample, kAudioUnitScope_Global, 0);
        return noErr;
    }

    // ---- keys
    // MIDI channel 2 (in FL: a note's channel / colour 2) plays the 808 at the key's own pitch and lets go with the key, so
    // a rhythm dragged or sent into FL sounds here as it does in the window; every other channel plays the drums
    OSStatus HandleNoteOn(UInt8 ch, UInt8 note, UInt8 vel, UInt32 frame) override {
        if (!vel) return HandleNoteOff(ch, note, 0, frame);
        push({frame, (UInt8)(ch == 1 ? evBassOn : evOn), note, vel}); return noErr; }
    OSStatus HandleNoteOff(UInt8 ch, UInt8 note, UInt8, UInt32 frame) override { if (ch == 1) push({frame, evBassOff, note, 0}); return noErr; }   // drums play out
    OSStatus HandleControlChange(UInt8, UInt8 cc, UInt8, UInt32 frame) override { if (cc == 120 || cc == 123) push({frame, evAllOff, 0, 0}); return noErr; }
    OSStatus HandleAllNotesOff(UInt8) override { return noErr; }
    OSStatus HandleAllSoundOff(UInt8) override { push({0, evAllOff, 0, 0}); return noErr; }
    OSStatus StartNote(MusicDeviceInstrumentID, MusicDeviceGroupID group, NoteInstanceID *outId, UInt32 frame, const MusicDeviceNoteParams &p) override {
        int note = std::min(127, std::max(0, (int)std::lround(p.mPitch))), vel = std::min(127, std::max(0, (int)std::lround(p.mVelocity)));
        if (outId) *outId = (NoteInstanceID)note;
        if (vel) push({frame, (UInt8)(group == 1 ? evBassOn : evOn), (UInt8)note, (UInt8)vel});
        return noErr;
    }
    OSStatus StopNote(MusicDeviceGroupID group, NoteInstanceID id, UInt32 frame) override { if (group == 1) push({frame, evBassOff, (UInt8)id, 0}); return noErr; }

    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 n) override {
        if (!kit) return kAudioUnitErr_Uninitialized;
        AudioBufferList &bl = Output(0).GetBufferList();
        knobs();
        useKit(*kit, (int)Globals()->GetParameter(tpPattern));
        double sr = Output(0).GetStreamFormat().mSampleRate;

        // where FL's song is, and whether it is playing
        Float64 beat = 0, bpm = 120; Boolean playing = false;
        bool haveBeat = CallHostBeatAndTempo(&beat, &bpm) == noErr && bpm > 20 && bpm < 999;
        { Boolean changed = false, cyc = false; Float64 at = 0, c0 = 0, c1 = 0; if (CallHostTransportState(&playing, &changed, &at, &cyc, &c0, &c1) != noErr) playing = false; }
        if (!haveBeat) { bpm = 120; playing = false; }

        // the rhythm's hits in this buffer (and where its 808 notes let go), and the keys
        struct Hit { int off; bool end; TrapEvent e; int key; bool rhythm; double semis; int bassNote; };
        Hit hits[512]; int nh = 0;
        const bool rhythmOn = playing && Globals()->GetParameter(tpPlay) >= 0.5f;
        const double b1 = beat + n * bpm / 60.0 / sr;
        // the 808 lets go when the song stops, PLAY WITH SONG goes off, or FL jumps (a held note would hang otherwise)
        if (nextBeat > -1e8 && (!rhythmOn || std::fabs(beat - nextBeat) > 1e-3)) kit->bassAllOff();
        nextBeat = rhythmOn ? b1 : -1e9;
        if (rhythmOn) {
            player.pattern = (int)Globals()->GetParameter(tpPattern); player.swing = Globals()->GetParameter(tpSwing); player.key = (int)Globals()->GetParameter(tpKey);
            player.run(beat, b1, (int)n, [&](int off, const TrapEvent &e, bool end) { if (nh < 512) hits[nh++] = {off, end, e, player.key, true, 0.0, -1}; });
        }
        Event ev[kMaxEvents]; int ne;
        lock(); ne = count; for (int i = 0; i < ne; i++) ev[i] = queue[i]; count = 0; unlock();
        for (int i = 0; i < ne && nh < 512; i++) {
            const Event &e = ev[i]; UInt32 fr = std::min(e.frame, n - 1);
            auto drum = [&](int off, int lane, int vel, double semis) { TrapEvent t{0, (uint8_t)lane, (uint8_t)vel, 0, 0}; hits[nh++] = {off, false, t, 0, false, semis, -1}; };
            if (e.kind == evOn) { int lane = kTrapKeyLane[e.a]; if (lane >= 0 && lane < kTrapNumDrums) drum((int)fr, lane, e.b, lane == trap::kHat && e.a >= 60 && e.a <= 84 ? e.a - 84.0 : 0.0); }
            else if (e.kind == evAudition) {
                if (e.a == trap::k808) { TrapEvent t{0, (uint8_t)trap::k808, e.b, 0, 0}; int key = (int)Globals()->GetParameter(tpKey);
                    hits[nh++] = {0, false, t, key, true, 0, -1}; auditionOff = (int)(0.6 * sr); auditionNote = trap::note808(t, key, trap::base808((int)Globals()->GetParameter(tpPattern))); }
                else drum(0, e.a, e.b, 0.0);
            }
            else if (e.kind == evBassOn || e.kind == evBassOff) { TrapEvent t{0, (uint8_t)trap::k808, e.b, 0, 0}; hits[nh++] = {(int)fr, e.kind == evBassOff, t, 0, false, 0, (int)e.a}; }
            else if (e.kind == evAllOff) kit->clear();
        }
        std::stable_sort(hits, hits + nh, [](const Hit &a, const Hit &b) { return trap::cueBefore(a, b); });

        float *out0 = static_cast<float *>(bl.mBuffers[0].mData);
        float *out1 = bl.mNumberBuffers > 1 ? static_cast<float *>(bl.mBuffers[1].mData) : nullptr;
        int k = 0;
        for (UInt32 i = 0; i < n; i++) {
            if (auditionOff > 0 && --auditionOff == 0) kit->bassOff(auditionNote);      // the 808 pad holds its note 0.6 s
            while (k < nh && hits[k].off <= (int)i) { const Hit &h = hits[k++];
                if (h.bassNote >= 0) { if (h.end) kit->bassOff(h.bassNote); else kit->bassOn(h.bassNote, h.e.vel / 127.0); }
                else if (h.rhythm) trap::playCue(*kit, h.e, h.end, h.key, trap::base808(player.pattern)); else kit->hit(h.e.lane, h.e.vel / 127.0, h.semis); }
            double L, R; kit->process(L, R);
            if (out1) { out0[i] = (float)L; out1[i] = (float)R; } else out0[i] = (float)(0.5 * (L + R));
        }
        for (UInt32 c = 2; c < bl.mNumberBuffers; c++) memcpy(bl.mBuffers[c].mData, out0, n * sizeof(float));
        beatNow.store(beat, std::memory_order_relaxed); bpmNow.store((float)bpm, std::memory_order_relaxed); playingNow.store(playing ? 1 : 0, std::memory_order_relaxed);
        for (int l = 0; l < kTrapNumDrums; l++) meters[l].store((float)kit->meter[l], std::memory_order_relaxed);
        meter808.store((float)kit->meter[trap::k808], std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    enum { kMaxEvents = 256 };
    void lock() { while (flag.test_and_set(std::memory_order_acquire)) {} }
    void unlock() { flag.clear(std::memory_order_release); }
    void push(Event e) { lock(); if (count < kMaxEvents) queue[count++] = e; unlock(); }
    void knobs() { knobsOn(*kit); }
    void knobsOn(trap::Kit &k0) {
        trap::Kit *kit = &k0;
        kit->master = Globals()->GetParameter(tpMaster); kit->drive = Globals()->GetParameter(tpDrive);
        kit->setBassPreset((int)Globals()->GetParameter(tp808Sound)); kit->bassLevel = Globals()->GetParameter(tp808Level);
        for (int l = 0; l < kTrapNumDrums; l++) {
            trap::LaneKnobs &k = kit->knobs[l];
            k.tune = Globals()->GetParameter(laneParam(l, tlTune)); k.decay = Globals()->GetParameter(laneParam(l, tlDecay));
            k.level = Globals()->GetParameter(laneParam(l, tlLevel)); k.pan = Globals()->GetParameter(laneParam(l, tlPan)); k.drive = Globals()->GetParameter(laneParam(l, tlDrive));
            k.type = (int)lround(Globals()->GetParameter(tpTypeBase + l));
        }
    }
    // load on this (the window's or the host's) thread; the audio thread only ever swaps a pointer. Loaded samples are
    // kept until the plugin closes, so a voice still playing an old one never reads freed memory.
    bool setSample(int lane, const std::string &path) {
        const trap::Sample *s = nullptr;
        if (!path.empty()) { auto got = loadSample(path.c_str()); if (!got) { std::lock_guard<std::mutex> g(pathLock); paths[lane].clear(); pending[lane].store(nullptr); return false; }
            s = got.get(); std::lock_guard<std::mutex> g(pathLock); keep.push_back(std::move(got)); }
        { std::lock_guard<std::mutex> g(pathLock); paths[lane] = path; }
        pending[lane].store(s, std::memory_order_release);
        return true;
    }

    // SEND TO FL's bounce: a kit set like this one (knobs, sounds, samples, 808), every other instrument at level 0 (so a
    // closed hat still cuts off an open one, as it does in the whole beat), one clean loop, a 24-bit stereo WAV
    OSStatus bounce(const TrapBounce &b) {
        double sr = IsInitialized() ? Output(0).GetStreamFormat().mSampleRate : 48000;
        if (!(b.bpm > 20 && b.bpm < 999)) return kAudioUnitErr_InvalidPropertyValue;
        auto k = std::make_unique<trap::Kit>();
        knobsOn(*k);
        useKit(*k, std::max(0, std::min(kTrapNumPatterns - 1, (int)Globals()->GetParameter(tpPattern))));
        for (int l = 0; l < kTrapNumDrums; l++) if (!(b.laneMask >> l & 1)) k->knobs[l].level = 0;
        if (!(b.laneMask >> trap::k808 & 1)) k->bassLevel = 0;
        int pat = std::max(0, std::min(kTrapNumPatterns - 1, (int)Globals()->GetParameter(tpPattern)));
        std::vector<float> L, R;
        trap::bounceLoop(*k, pat, -1, (int)Globals()->GetParameter(tpKey), Globals()->GetParameter(tpSwing), b.bpm, sr, L, R);
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8 *)b.path, (CFIndex)strnlen(b.path, sizeof b.path), false);
        AudioStreamBasicDescription file{sr, kAudioFormatLinearPCM, kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 6, 1, 6, 2, 24, 0};
        ExtAudioFileRef f = nullptr;
        OSStatus e = ExtAudioFileCreateWithURL(url, kAudioFileWAVEType, &file, nullptr, kAudioFileFlags_EraseFile, &f); CFRelease(url);
        if (e || !f) return e ? e : kAudioUnitErr_InvalidFile;
        AudioStreamBasicDescription client{sr, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, 8, 1, 8, 2, 32, 0};
        ExtAudioFileSetProperty(f, kExtAudioFileProperty_ClientDataFormat, sizeof client, &client);
        std::vector<float> lr(L.size() * 2); for (size_t i = 0; i < L.size(); i++) { lr[2 * i] = std::max(-1.0f, std::min(1.0f, L[i])); lr[2 * i + 1] = std::max(-1.0f, std::min(1.0f, R[i])); }
        AudioBufferList bl; bl.mNumberBuffers = 1; bl.mBuffers[0] = {2, (UInt32)(lr.size() * 4), lr.data()};
        e = ExtAudioFileWrite(f, (UInt32)L.size(), &bl); ExtAudioFileDispose(f);
        return e;
    }

    std::unique_ptr<trap::Kit> kit;
    std::string sendToken;
    trap::Player player;
    Event queue[kMaxEvents]; int count = 0;
    std::atomic_flag flag = ATOMIC_FLAG_INIT;
    std::atomic<const trap::Sample *> pending[kTrapNumDrums];
    std::vector<trap::RecordKit> recKits;                 // loaded once in the constructor, read-only after
    static constexpr double kRecordBassGain = 0.95 * 0.7 / 0.6;   // the record 808 at the default 808 LEVEL sits where the kick does
    // the kit for a rhythm: (a record rhythm) the record's drums and 808 where their "from record" switch is on, else your
    // samples, else the made-in-code drums and the Frost 808 engine
    void useKit(trap::Kit &k, int pat) {
        const trap::Sample *u[kTrapNumDrums]; bool rec[kTrapNumDrums];
        for (int l = 0; l < kTrapNumDrums; l++) { u[l] = pending[l].load(std::memory_order_acquire); rec[l] = Globals()->GetParameter(tpRecordBase + l) > 0.5f; }
        trap::useRecordKit(k, pat, recKits, u, rec, Globals()->GetParameter(tpRecord808) > 0.5f);
    }
    std::vector<std::unique_ptr<trap::Sample>> keep;
    std::string paths[kTrapNumDrums];
    std::mutex pathLock;
    std::atomic<double> beatNow{0}; std::atomic<float> bpmNow{0}; std::atomic<int> playingNow{0};
    std::atomic<float> meters[kTrapNumDrums] = {};
    std::atomic<float> meter808{0};
    double nextBeat = -1e9;                  // where the last buffer ended, to see FL jump
    int auditionOff = 0, auditionNote = 36;
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, TrapAU)
