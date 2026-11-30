// Open the BUILT Frost Trap the way a host does, in this process only (no install, no FL, nothing played aloud):
// (1) lifecycle at 3 rates x mono/stereo; (2) a fake host song position: the rhythm comes out exactly as the offline
// engine makes it, stops when the song stops, and follows a jump; (3) keys play drums; (4) a sample slot and the
// saved state (sample path + rhythm by name); (5) the window: photographs at 2x and real clicks.
//   au_check <bundle> <out-prefix>
// Build (from FrostTrap/): clang++ -std=c++17 -O2 -fobjc-arc -arch arm64 -x objective-c++ tools/au_check.mm -framework AudioToolbox
//        -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -framework CoreMIDI -o au_check
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../src/trap_player.hpp"
#include "../src/record_kits.hpp"
#include "../au/trap_params.h"
#include "../../FrostSuite/kit/host_check.h"   // shot / click / registerBundle: the suite's one copy
#include <cmath>
#include <vector>

static int fails = 0;
static void check(const char *what, bool ok, NSString *detail = @"") { printf("%-74s %s  %s\n", what, ok ? "ok  " : "FAIL", detail.UTF8String); fails += !ok; }
using frost::hostcheck::shot;
// ---- the fake host: a song position that advances with what we render
static double gBeat = 0, gBpm = 140; static Boolean gPlaying = true; static double gTime = 0;
static std::vector<float> gR;   // the right side, for stereo renders whose right side the check does not read
static OSStatus beatAndTempo(void *, Float64 *beat, Float64 *tempo) { if (beat) *beat = gBeat; if (tempo) *tempo = gBpm; return noErr; }
static OSStatus transport(void *, Boolean *playing, Boolean *changed, Float64 *at, Boolean *cyc, Float64 *c0, Float64 *c1) {
    if (playing) *playing = gPlaying; if (changed) *changed = false; if (at) *at = gTime; if (cyc) *cyc = false; if (c0) *c0 = 0; if (c1) *c1 = 0; return noErr; }

static AudioUnit open(AudioComponent c, double fs, int channels) {
    AudioUnit u; if (AudioComponentInstanceNew(c, &u)) return nullptr;
    AudioStreamBasicDescription f{fs, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, (UInt32)channels, 32, 0};
    if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f)) return nullptr;
    UInt32 mf = 4096; AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf);
    HostCallbackInfo hc{}; hc.beatAndTempoProc = beatAndTempo; hc.transportStateProc = transport;
    AudioUnitSetProperty(u, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &hc, sizeof hc);
    if (AudioUnitInitialize(u)) return nullptr;
    return u;
}
static bool render(AudioUnit u, UInt32 n, double sr, std::vector<float> &L, std::vector<float> *R = nullptr) {
    static std::vector<float> a(4096), b(4096);
    struct { AudioBufferList l; AudioBuffer b2; } bl; bl.l.mNumberBuffers = R ? 2 : 1;
    bl.l.mBuffers[0] = {1, n * 4, a.data()}; bl.b2 = {1, n * 4, b.data()};
    AudioTimeStamp ts{}; ts.mSampleTime = gTime; ts.mFlags = kAudioTimeStampSampleTimeValid;
    AudioUnitRenderActionFlags fl = 0;
    if (OSStatus e = AudioUnitRender(u, &fl, &ts, 0, n, &bl.l)) { printf("  render failed %d\n", (int)e); exit(1); }
    L.insert(L.end(), a.begin(), a.begin() + n); if (R) R->insert(R->end(), b.begin(), b.begin() + n);
    gTime += n; if (gPlaying) gBeat += n * gBpm / 60.0 / sr;
    return true;
}
static void setP(AudioUnit u, int id, float v) { AudioUnitSetParameter(u, id, kAudioUnitScope_Global, 0, v, 0); }
static float getP(AudioUnit u, int id) { AudioUnitParameterValue v = 0; AudioUnitGetParameter(u, id, kAudioUnitScope_Global, 0, &v); return v; }

// the record rhythms' kits, read from the bundle under test (main fills it)
static std::vector<trap::RecordKit> gKits;
// the offline engine, fed the same way (the player into the kit) with the plugin's default knobs; a record rhythm plays
// with its record kit in its record key, as the plugin does when the rhythm is picked
static std::vector<float> offline(int pat, double startBeat, long n, double sr, int block, double bpm, double bassLevel = trapParamSpec(tp808Level).def) {
    trap::Kit kit; kit.prepare(sr); kit.master = trapParamSpec(tpMaster).def; kit.bassLevel = bassLevel;
    for (int l = 0; l < kTrapNumDrums; l++) { kit.knobs[l].level = kTrapDefaultLevel[l]; kit.knobs[l].pan = kTrapDefaultPan[l]; }
    trap::useRecordKit(kit, pat, gKits, nullptr);
    trap::Player pl; pl.pattern = pat; std::vector<float> out; double beat = startBeat;
    for (long s = 0; s < n; s += block) {
        int m = (int)std::min<long>(block, n - s); struct Hh { int off; bool end; TrapEvent e; }; std::vector<Hh> hs;
        pl.run(beat, beat + m * bpm / 60.0 / sr, m, [&](int off, const TrapEvent &e, bool end) { hs.push_back({off, end, e}); });
        std::stable_sort(hs.begin(), hs.end(), [](const Hh &a, const Hh &b) { return trap::cueBefore(a, b); });
        size_t k = 0;
        for (int i = 0; i < m; i++) { while (k < hs.size() && hs[k].off <= i) { trap::playCue(kit, hs[k].e, hs[k].end, trap::defaultKey(pat), trap::base808(pat)); k++; }
            double a, b; kit.process(a, b); out.push_back((float)a); }
        beat += m * bpm / 60.0 / sr;
    }
    return out;
}
static double peak(const std::vector<float> &v, size_t a = 0, size_t b = SIZE_MAX) { double p = 0; for (size_t i = a; i < std::min(b, v.size()); i++) p = std::max(p, (double)std::fabs(v[i])); return p; }

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    @autoreleasepool {
        if (argc < 3) { printf("usage: au_check <bundle> <out-prefix>\n"); return 2; }
        gKits = trap::loadRecordKits(std::string(argv[1]) + "/Contents/Resources/kits", kTrapDefaultLevel, 0.95 * 0.7 / 0.6);
        [NSApplication sharedApplication];
        AudioComponentDescription d{kAudioUnitType_MusicDevice, 'FrTr', 'FrML', 0, 0};
        AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("TrapAUFactory"), d, CFSTR("Frost: Frost Trap (test)"));
        if (!c) { printf("cannot load bundle or its TrapAUFactory\n"); return 1; }

        // ---------------- (1) lifecycle
        bool life = true;
        for (double fs : {44100.0, 48000.0, 96000.0}) for (int ch : {1, 2}) {
            gBeat = 0; gPlaying = true; AudioUnit u = open(c, fs, ch); if (!u) { life = false; continue; }
            std::vector<float> L, R;
            for (int k = 0; k < 60; k++) {
                UInt32 n = 64 + (k * 37) % 960; if (!render(u, n, fs, L, ch == 2 ? &R : nullptr)) life = false;
                if (k % 7 == 3) setP(u, tpPattern, (float)((k * 13) % kTrapNumPatterns));
                if (k % 6 == 1) MusicDeviceMIDIEvent(u, 0x90, 36 + k % 40, 100, k);
                if (k % 11 == 5) AudioUnitReset(u, kAudioUnitScope_Global, 0);
                if (k == 30) gPlaying = false;
            }
            for (float v : L) if (!std::isfinite(v)) life = false;
            CFPropertyListRef st = nullptr; UInt32 sz = sizeof st;
            if (AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz)) life = false;
            else { if (AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st)) life = false; CFRelease(st); }
            if (AudioUnitUninitialize(u) || AudioUnitInitialize(u)) life = false;
            AudioComponentInstanceDispose(u);
        }
        check("lifecycle: 3 rates x mono/stereo, rhythms, keys, reset, state, re-init", life);

        // ---------------- (2) the rhythm with the song
        const double sr = 48000; gBpm = 140;
        int basic = -1; for (int i = 0; i < kTrapNumPatterns; i++) if (!strcmp(kTrapPatterns[i].name, "Look At Me!")) basic = i;
        AudioUnit u = open(c, sr, 2);
        check("a new Frost Trap opens on its first rhythm in that rhythm's key", basic == 0 && (int)getP(u, tpKey) == trap::defaultKey(0), [NSString stringWithFormat:@"(KEY %d)", (int)getP(u, tpKey)]);
        { int other = -1; for (int i = 1; i < kTrapNumPatterns; i++) if (kTrapPatterns[i].root && trap::defaultKey(i) != 5) { other = i; break; } setP(u, tpPattern, other); }
        setP(u, tpKey, 0); setP(u, tpPattern, basic);
        check("picking a record rhythm sets the 808 KEY to the record's (Look At Me!: F)", (int)getP(u, tpKey) == trap::defaultKey(basic) && trap::defaultKey(basic) == 5, [NSString stringWithFormat:@"(KEY %d)", (int)getP(u, tpKey)]);
        { int hb = -1; for (int i = 0; i < kTrapNumPatterns; i++) if (!kTrapPatterns[i].kit) { hb = i; break; }
          setP(u, tpKey, 2); setP(u, tpPattern, hb); bool kept = (int)getP(u, tpKey) == 2; setP(u, tpPattern, basic);
          check("control: picking a written rhythm leaves KEY alone; picking the record one again sets it back", kept && (int)getP(u, tpKey) == 5, [NSString stringWithFormat:@"(KEY %d)", (int)getP(u, tpKey)]);
          // the "from record" switches: a written rhythm leaves them as they are, a record rhythm turns them all back on
          setP(u, tpRecordBase + trap::kKick, 0); setP(u, tpRecord808, 0); setP(u, tpPattern, hb); bool stayed = getP(u, tpRecordBase + trap::kKick) < 0.5f && getP(u, tpRecord808) < 0.5f;
          setP(u, tpPattern, basic);
          check("picking a record rhythm switches every drum and the 808 back to the record's sounds (control: a written rhythm left them off)",
                stayed && getP(u, tpRecordBase + trap::kKick) > 0.5f && getP(u, tpRecord808) > 0.5f); }
        gBeat = 0; gPlaying = true; std::vector<float> L, R; long n = (long)(8 * 60.0 / gBpm * sr);
        while ((long)L.size() < n) render(u, 512, sr, L, &R);
        auto ref = offline(basic, 0, (long)L.size(), sr, 512, gBpm);
        double diff = 0; for (size_t i = 0; i < L.size(); i++) diff = std::max(diff, (double)std::fabs(L[i] - ref[i]));
        check("the plugin plays the rhythm exactly as the offline engine does", diff < 1e-5 && peak(L) > 0.1, [NSString stringWithFormat:@"(max diff %.1g, peak %.2f)", diff, peak(L)]);
        { auto no808 = offline(basic, 0, (long)L.size(), sr, 512, gBpm, 0.0); double d8 = 0; for (size_t i = 0; i < L.size(); i++) d8 = std::max(d8, (double)std::fabs(L[i] - no808[i]));
          check("control: the same rhythm with no 808 does NOT match (the plugin's 808 plays)", d8 > 0.05, [NSString stringWithFormat:@"(diff %.2f)", d8]); }
        { auto wrong = offline(basic, 0.25, (long)L.size(), sr, 512, gBpm); double d2 = 0; for (size_t i = 0; i < L.size(); i++) d2 = std::max(d2, (double)std::fabs(L[i] - wrong[i]));
          check("control: the same rhythm a sixteenth off does NOT match", d2 > 0.05, [NSString stringWithFormat:@"(diff %.2f)", d2]); }
        // the song stops: the rhythm stops (the last hits ring out)
        gPlaying = false; std::vector<float> S; while (S.size() < (size_t)(5 * sr)) render(u, 512, sr, S, &gR);
        check("song stopped: no new hits (silent once the last ring dies)", peak(S, (size_t)(4.6 * sr)) < 1e-6, [NSString stringWithFormat:@"(%.0f dB at 4.6 s)", 20 * log10(std::max(1e-12, peak(S, (size_t)(4.6 * sr))))]);
        // PLAY WITH SONG off: the song plays, the rhythm does not
        setP(u, tpPlay, 0); gPlaying = true; std::vector<float> O; while (O.size() < (size_t)(2 * sr)) render(u, 512, sr, O, &gR);
        check("PLAY WITH SONG off: silent while the song plays", peak(O) < 1e-6);
        setP(u, tpPlay, 1);
        // a jump in the song: the rhythm picks up at the new place
        AudioUnitReset(u, kAudioUnitScope_Global, 0); gBeat = 6.0; std::vector<float> J; while (J.size() < (size_t)(sr)) render(u, 512, sr, J, &gR);
        auto refJ = offline(basic, 6.0, (long)J.size(), sr, 512, gBpm); double dj = 0; for (size_t i = 0; i < J.size(); i++) dj = std::max(dj, (double)std::fabs(J[i] - refJ[i]));
        check("FL jumps to beat 7: the rhythm picks up from there", dj < 1e-5, [NSString stringWithFormat:@"(max diff %.1g)", dj]);

        // ---------------- (3) keys
        setP(u, tpPlay, 0); AudioUnitReset(u, kAudioUnitScope_Global, 0);
        bool keysOk = true; int which[] = {36, 38, 39, 42, 46, 49, 56, 70, 72};
        for (int key : which) { MusicDeviceMIDIEvent(u, 0x90, key, 110, 0); std::vector<float> K; while (K.size() < 9600) render(u, 512, sr, K, &gR); if (peak(K) < 0.02) { keysOk = false; printf("  key %d silent\n", key); }
            AudioUnitReset(u, kAudioUnitScope_Global, 0); }
        MusicDeviceMIDIEvent(u, 0x90, 100, 110, 0); std::vector<float> K0; while (K0.size() < 9600) render(u, 512, sr, K0, &gR);
        check("keys play their drums (kick, snare, clap, hats, crash, bell, shaker, hat strip)", keysOk);
        check("control: a key with no drum (MIDI 100) is silent", peak(K0) < 1e-6);
        { // the window's 808 pad: one 808 note, held 0.6 s, on the KEY (Look At Me! is picked: its record 808 on F1, 43.7 Hz)
          AudioUnitReset(u, kAudioUnitScope_Global, 0); TrapAudition a{trap::k808, 0.9f};
          OSStatus ae = AudioUnitSetProperty(u, kTrapProperty_Audition, kAudioUnitScope_Global, 0, &a, sizeof a);
          std::vector<float> B; while (B.size() < (size_t)(1.2 * sr)) render(u, 512, sr, B, &gR);
          // pitch by autocorrelation (a record 808's harmonics fool zero crossings)
          std::vector<double> ac; double best = -1; int bl = 0; size_t a0 = (size_t)(0.2 * sr), a1 = (size_t)(0.55 * sr);
          for (int lag = (int)(sr / 200); lag <= (int)(sr / 20); lag++) { double s = 0, n0 = 0, n1 = 0; for (size_t i = a0; i + lag < a1; i++) { s += B[i] * B[i + lag]; n0 += B[i] * B[i]; n1 += B[i + lag] * B[i + lag]; }
              double c = s / std::sqrt(n0 * n1 + 1e-12); ac.push_back(c); if (c > best) { best = c; bl = lag; } }
          for (size_t j = 0; j < ac.size(); j++) if (ac[j] >= 0.9 * best && (j == 0 || ac[j] >= ac[j - 1]) && (j + 1 == ac.size() || ac[j] >= ac[j + 1])) { bl = (int)(sr / 200) + (int)j; break; }   // the first peak near the best: not a multiple of the period
          double hz = bl ? sr / bl : 0, want = 440.0 * std::pow(2.0, (trap::base808(basic) + (int)getP(u, tpKey) - 69) / 12.0);
          check("the 808 pad plays the 808 on the KEY (the record's F1)", ae == noErr && peak(B) > 0.05 && std::fabs(12 * std::log2(hz / want)) < 0.6, [NSString stringWithFormat:@"(%.1f Hz, want %.1f, peak %.2f)", hz, want, peak(B)]);
          check("the pad's 808 lets go after 0.6 s", peak(B, (size_t)(0.9 * sr)) < 1e-3, [NSString stringWithFormat:@"(%.0f dB at 0.9 s)", 20 * log10(std::max(1e-12, peak(B, (size_t)(0.9 * sr))))]);
          check("control: it was still sounding at 0.5 s", peak(B, (size_t)(0.45 * sr), (size_t)(0.55 * sr)) > 0.05); }

        { // MIDI channel 2 plays the 808 at the key's pitch and lets go with the key; channel 1 plays the kick on the same key
          auto hzOf = [&](const std::vector<float> &B, double a, double b) { double first = -1, last = -1; int zc = 0;
              for (size_t i = (size_t)(a * sr); i < (size_t)(b * sr); i++) if (B[i - 1] < 0 && B[i] >= 0) { if (first < 0) first = i; last = i; zc++; }
              return zc > 1 ? (zc - 1) * sr / (last - first) : 0.0; };
          AudioUnitReset(u, kAudioUnitScope_Global, 0); MusicDeviceMIDIEvent(u, 0x91, 36, 110, 0);
          std::vector<float> B; while (B.size() < (size_t)(1.0 * sr)) render(u, 512, sr, B, &gR);
          MusicDeviceMIDIEvent(u, 0x81, 36, 0, 0); while (B.size() < (size_t)(1.6 * sr)) render(u, 512, sr, B, &gR);
          double hz = hzOf(B, 0.2, 0.5);
          check("a channel-2 key (C2) plays the 808 at 65.4 Hz", std::fabs(hz - 65.4) < 1.5 && peak(B, (size_t)(0.8 * sr), (size_t)(0.95 * sr)) > 0.05, [NSString stringWithFormat:@"(%.1f Hz)", hz]);
          check("and lets go when the key is let go", peak(B, (size_t)(1.4 * sr)) < 1e-3, [NSString stringWithFormat:@"(%.0f dB at 1.4 s)", 20 * log10(std::max(1e-12, peak(B, (size_t)(1.4 * sr))))]);
          AudioUnitReset(u, kAudioUnitScope_Global, 0); MusicDeviceMIDIEvent(u, 0x90, 36, 110, 0);
          std::vector<float> C; while (C.size() < (size_t)(0.6 * sr)) render(u, 512, sr, C, &gR);
          double hk = hzOf(C, 0.2, 0.5);
          check("control: the same key on channel 1 is the kick, not the 808", std::fabs(hk - 65.4) > 5, [NSString stringWithFormat:@"(%.1f Hz)", hk]); }
        { // SEND TO FL's bounce: one loop of only the chosen instruments, as a WAV
          setP(u, tpPattern, basic); setP(u, tpSwing, 0);
          auto bounceTo = [&](unsigned mask, NSString *path, double &secs, double &pk) {
              TrapBounce b{}; b.laneMask = mask; b.bpm = 140; snprintf(b.path, sizeof b.path, "%s", path.fileSystemRepresentation);
              OSStatus e = AudioUnitSetProperty(u, kTrapProperty_Bounce, kAudioUnitScope_Global, 0, &b, sizeof b);
              ExtAudioFileRef x = nullptr; secs = 0; pk = 0;
              if (!e && !ExtAudioFileOpenURL((__bridge CFURLRef)[NSURL fileURLWithPath:path], &x)) {
                  AudioStreamBasicDescription in{}; UInt32 z = sizeof in; ExtAudioFileGetProperty(x, kExtAudioFileProperty_FileDataFormat, &z, &in);
                  AudioStreamBasicDescription cl{in.mSampleRate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, 8, 1, 8, 2, 32, 0};
                  ExtAudioFileSetProperty(x, kExtAudioFileProperty_ClientDataFormat, sizeof cl, &cl);
                  std::vector<float> buf(8192); long frames = 0;
                  for (;;) { AudioBufferList bl; bl.mNumberBuffers = 1; bl.mBuffers[0] = {2, (UInt32)(buf.size() * 4), buf.data()}; UInt32 nf = 4096;
                      if (ExtAudioFileRead(x, &nf, &bl) || !nf) break; frames += nf; for (UInt32 i = 0; i < nf * 2; i++) pk = std::max(pk, (double)std::fabs(buf[i])); }
                  ExtAudioFileDispose(x); secs = frames / in.mSampleRate; }
              return e; };
          double secs = 0, pk = 0, secs0 = 0, pk0 = 0;
          OSStatus be = bounceTo(1u << trap::kKick, [NSString stringWithFormat:@"%s-bounce-kick.wav", argv[2]], secs, pk);
          double want = kTrapPatterns[basic].bars * 4 * 60.0 / 140;
          check("SEND's bounce writes one loop of the kick as a WAV", be == noErr && std::fabs(secs - want) < 0.001 && pk > 0.1, [NSString stringWithFormat:@"(%.3f s of %.3f, peak %.2f)", secs, want, pk]);
          bounceTo(0, [NSString stringWithFormat:@"%s-bounce-none.wav", argv[2]], secs0, pk0);
          check("control: a bounce of no instruments is silent", secs0 > 1 && pk0 < 1e-6, [NSString stringWithFormat:@"(peak %.1g)", pk0]); }
        AudioUnitReset(u, kAudioUnitScope_Global, 0);           // nothing rings on into the next check

        // ---------------- (4) a sample, and the saved state
        NSString *wav = [NSString stringWithFormat:@"%s-sample.wav", argv[2]];
        { std::vector<float> s(24000); for (size_t i = 0; i < s.size(); i++) s[i] = (float)(0.6 * sin(2 * M_PI * 220 * i / 48000.0) * exp(-(double)i / 9000.0));
          FILE *f = fopen(wav.UTF8String, "wb"); uint32_t nn = (uint32_t)s.size(), data = nn * 4; auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
          fwrite("RIFF", 1, 4, f); u32(36 + data); fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(3); u16(1); u32(48000); u32(192000); u16(4); u16(32); fwrite("data", 1, 4, f); u32(data); fwrite(s.data(), 4, nn, f); fclose(f); }
        TrapSampleSlot slot{}; slot.lane = trap::kSnare; snprintf(slot.path, sizeof slot.path, "%s", wav.fileSystemRepresentation);
        OSStatus se = AudioUnitSetProperty(u, kTrapProperty_Sample, kAudioUnitScope_Global, 0, &slot, sizeof slot);
        MusicDeviceMIDIEvent(u, 0x90, 38, 127, 0); std::vector<float> Sm; while (Sm.size() < 24000) render(u, 512, sr, Sm, &gR);
        int zc = 0; for (size_t i = 1000; i < 20000; i++) if (Sm[i - 1] < 0 && Sm[i] >= 0) zc++;
        printf("  sample set: %d, peak %.3f\n", (int)se, peak(Sm));
        check("a sample dropped on the snare plays instead of the made snare", se == noErr && std::abs(zc * 48000.0 / 19000 - 220) < 6, [NSString stringWithFormat:@"(%.0f Hz)", zc * 48000.0 / 19000]);
        TrapSampleSlot bad{}; bad.lane = trap::kClap; snprintf(bad.path, sizeof bad.path, "/nonexistent/x.wav");
        check("control: a file that is not there is refused", AudioUnitSetProperty(u, kTrapProperty_Sample, kAudioUnitScope_Global, 0, &bad, sizeof bad) != noErr);
        setP(u, tpPattern, 30); setP(u, laneParam(trap::kKick, tlTune), -5); setP(u, tpTypeBase + trap::kClap, 2);
        CFPropertyListRef st = nullptr; UInt32 sz = sizeof st; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz);
        AudioUnit u2 = open(c, sr, 2); AudioUnitSetProperty(u2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st); CFRelease(st);
        TrapSampleSlot back{}; back.lane = trap::kSnare; sz = sizeof back; AudioUnitGetProperty(u2, kTrapProperty_Sample, kAudioUnitScope_Global, 0, &back, &sz);
        check("a saved project brings back the rhythm, the knobs, the clap's sound (BIG) and the sample", (int)getP(u2, tpPattern) == 30 && getP(u2, laneParam(trap::kKick, tlTune)) == -5 && (int)getP(u2, tpTypeBase + trap::kClap) == 2 && !strcmp(back.path, slot.path));
        { // the marker SEND writes into the saved state, so it can find this Frost Trap in the song FL saves
          auto saved = [&](AudioUnit x) { CFPropertyListRef p = nullptr; UInt32 z = sizeof p; AudioUnitGetProperty(x, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &p, &z);
              NSString *t = [(__bridge NSDictionary *)p objectForKey:@"frosttrap-send"]; NSString *r = t ? [t copy] : nil; if (p) CFRelease(p); return r; };
          NSString *none = saved(u2);
          TrapSendToken tk{}; snprintf(tk.token, sizeof tk.token, "FROSTTRAP-SEND-TEST1234");
          AudioUnitSetProperty(u2, kTrapProperty_SendToken, kAudioUnitScope_Global, 0, &tk, sizeof tk);
          NSString *got = saved(u2);
          check("SEND's marker is in the saved state", [got isEqual:@"FROSTTRAP-SEND-TEST1234"], [NSString stringWithFormat:@"(%@)", got]);
          check("control: before a send there is no marker", none == nil); }

        // ---------------- (5) the window
        AudioUnitCocoaViewInfo vi{}; sz = sizeof vi;
        bool hasView = AudioUnitGetProperty(u2, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &vi, &sz) == noErr;
        check("the plugin names its window", hasView);
        if (hasView) {
            NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)vi.mCocoaAUViewBundleLocation];
            Class fc = [vb classNamed:(__bridge NSString *)vi.mCocoaAUViewClass[0]];
            id<AUCocoaUIBase> fac = [[fc alloc] init];
            NSView *v = [fac uiViewForAudioUnit:u2 withSize:NSZeroSize];
            NSWindow *w = [[NSWindow alloc] initWithContentRect:v.frame styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
            w.releasedWhenClosed = NO; w.contentView = v;
            // the playhead needs a playing song: render a little so the window has a beat to read
            setP(u2, tpPattern, basic); gPlaying = true; gBeat = 5.0; std::vector<float> tmp; render(u2, 512, sr, tmp, &gR);
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.6]];
            shot(v, [NSString stringWithFormat:@"%s-window.png", argv[2]]);
            auto click = [&](NSPoint p, int clicks = 1) { frost::hostcheck::click(v, p, 0, clicks); };   // a real mouse event at a point in the view (flipped)
            int drill = -1; for (int s = 0; s < kTrapNumStyles; s++) if (!strcmp(kTrapStyles[s], "2000s")) drill = s;
            click(NSMakePoint(60, 92 + drill * 33 + 14));                 // the 2000s style
            click(NSMakePoint(220, 92 + 1 * 27.5 + 12));                  // its second rhythm
            int now = (int)getP(u2, tpPattern);
            check("clicking 2000s then its second rhythm picks that rhythm", !strcmp(kTrapPatterns[now].style, "2000s") && now != basic, [NSString stringWithFormat:@"(%s)", kTrapPatterns[now].name]);
            float before = getP(u2, tpPlay); click(NSMakePoint(500, 45));
            check("clicking PLAY WITH SONG switches it", getP(u2, tpPlay) != before); click(NSMakePoint(500, 45));
            float k0 = getP(u2, tpKey); click(NSMakePoint(720, 45)); click(NSMakePoint(720, 45));
            check("808 KEY ▶ twice moves the key up two", (int)getP(u2, tpKey) == ((int)k0 + 2) % 12);
            check("a record rhythm opens on the record's 808", kTrapPatterns[now].kit && getP(u2, tpRecord808) > 0.5f);
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.4]];
            shot(v, [NSString stringWithFormat:@"%s-window-record.png", argv[2]]);
            click(NSMakePoint(1067, 473));
            check("the 808 sound ▶ from the record's 808 picks the library's first", getP(u2, tpRecord808) < 0.5f && (int)getP(u2, tp808Sound) == 0, [NSString stringWithFormat:@"(%s)", f808::kPresets[(int)getP(u2, tp808Sound)].name]);
            click(NSMakePoint(1067, 473)); bool next = (int)getP(u2, tp808Sound) == 1;
            click(NSMakePoint(867, 473)); click(NSMakePoint(867, 473));
            check("▶ steps the library, ◀ ◀ comes back past its first to the record's 808", next && getP(u2, tpRecord808) > 0.5f);
            setP(u2, tp808Level, 0.2f); click(NSMakePoint(1140, 473), 2); check("double-clicking 808 LEVEL (set to 20) resets it", fabsf(getP(u2, tp808Level) - trapParamSpec(tp808Level).def) < 1e-6);
            // the kick's SOUND box: ▶ to the next made sound, ◀ ◀ back past the first to FL's samples, ▶ round to the first again
            auto kickPath = [&]() { TrapSampleSlot s{}; s.lane = trap::kKick; UInt32 z = sizeof s; AudioUnitGetProperty(u2, kTrapProperty_Sample, kAudioUnitScope_Global, 0, &s, &z); return std::string(s.path); };
            bool kRec = getP(u2, tpRecordBase + trap::kKick) > 0.5f;
            setP(u2, tpTypeBase + trap::kKick, 0);
            click(NSMakePoint(86, 748));
            check("the kick starts on the record's kick, and SOUND ▶ takes it off the record to BOOM", kRec && getP(u2, tpRecordBase + trap::kKick) < 0.5f && (int)getP(u2, tpTypeBase + trap::kKick) == 0 && kickPath().empty());
            click(NSMakePoint(86, 748)); int t1 = (int)getP(u2, tpTypeBase + trap::kKick);
            check("kick SOUND ▶ picks PUNCH, the next made-in-code kick", t1 == 1 && kickPath().empty(), [NSString stringWithFormat:@"(%s)", trap::kDrumTypes[0].names[t1]]);
            click(NSMakePoint(24, 748)); click(NSMakePoint(24, 748)); bool backRec = getP(u2, tpRecordBase + trap::kKick) > 0.5f;
            click(NSMakePoint(24, 748)); std::string flKick = kickPath();
            check("◀ ◀ goes back past BOOM to the record's kick", backRec);
            check("and ◀ again to the last of FL Studio's kick samples", flKick.find("/FL Drums/") != std::string::npos && flKick.find("/Kicks/") != std::string::npos, [NSString stringWithFormat:@"(%@)", [@(flKick.c_str()) lastPathComponent]]);
            setP(u2, tpPlay, 0); AudioUnitReset(u2, kAudioUnitScope_Global, 0);
            MusicDeviceMIDIEvent(u2, 0x90, 36, 120, 0); std::vector<float> Kf; while (Kf.size() < 9600) render(u2, 512, sr, Kf, &gR);
            check("and the kick key plays that FL sample", peak(Kf) > 0.05, [NSString stringWithFormat:@"(peak %.2f)", peak(Kf)]);
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.4]];
            shot(v, [NSString stringWithFormat:@"%s-window-flkick.png", argv[2]]);
            click(NSMakePoint(86, 748)); bool roundRec = getP(u2, tpRecordBase + trap::kKick) > 0.5f;
            { AudioUnitReset(u2, kAudioUnitScope_Global, 0); MusicDeviceMIDIEvent(u2, 0x90, 36, 120, 0); std::vector<float> Kr; while (Kr.size() < 9600) render(u2, 512, sr, Kr, &gR);
              double d = 0; for (size_t i = 0; i < 9600; i++) d = std::max(d, (double)std::fabs(Kr[i] - Kf[i]));
              check("▶ from the last sample comes round to the record's kick, and the kick key plays it (control: not the FL kick)", roundRec && peak(Kr) > 0.05 && d > 0.1, [NSString stringWithFormat:@"(peak %.2f, diff %.2f)", peak(Kr), d]); }
            click(NSMakePoint(86, 748));
            check("then ▶ to BOOM, the made kick", kickPath().empty() && (int)getP(u2, tpTypeBase + trap::kKick) == 0 && getP(u2, tpRecordBase + trap::kKick) < 0.5f);
            { AudioUnitReset(u2, kAudioUnitScope_Global, 0); MusicDeviceMIDIEvent(u2, 0x90, 36, 120, 0); std::vector<float> Kb; while (Kb.size() < 9600) render(u2, 512, sr, Kb, &gR);
              double d = 0; for (size_t i = 0; i < 9600; i++) d = std::max(d, (double)std::fabs(Kb[i] - Kf[i]));
              check("control: BOOM and the FL kick are different sounds (so the FL kick really played)", d > 0.1, [NSString stringWithFormat:@"(diff %.2f)", d]); }
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.4]];
            shot(v, [NSString stringWithFormat:@"%s-window-drill.png", argv[2]]);
            // SEND TO FL: the button opens the question, WAVEFORM can be picked, and SEND ALL outside FL fails safely
            setP(u2, tpPattern, basic); setP(u2, tpPlay, 1);
            click(NSMakePoint(593, 473));
            check("SEND TO FL opens its panel", [[v valueForKey:@"sendOpen"] boolValue]);
            check("control: it opens on MIDI", [[v valueForKey:@"sendMode"] intValue] == 0);
            click(NSMakePoint(988, 166));
            check("clicking WAVEFORM picks it", [[v valueForKey:@"sendMode"] intValue] == 1);
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.4]];
            shot(v, [NSString stringWithFormat:@"%s-window-send-wave.png", argv[2]]);
            click(NSMakePoint(600, 166));
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.4]];
            shot(v, [NSString stringWithFormat:@"%s-window-send-midi.png", argv[2]]);
            click(NSMakePoint(620, 409));
            NSString *status = [v valueForKey:@"sendStatus"];
            check("SEND ALL with no FL around says so and changes nothing", [status containsString:@"NOT FOUND"] && getP(u2, tpPlay) >= 0.5f, [NSString stringWithFormat:@"(%@)", status]);
            click(NSMakePoint(1100, 409));
            check("✕ CLOSE shuts the panel", ![[v valueForKey:@"sendOpen"] boolValue]);
            [w close];
        }
        AudioComponentInstanceDispose(u); AudioComponentInstanceDispose(u2);
        printf("\n%s\n", fails ? "SOME CHECKS FAILED" : "all checks ok");
        return fails ? 1 : 0;
    }
}
