// Open the BUILT Frost Compressor the way a host does, without installing it or opening FL: register its Audio Unit
// in this process only, then check (1) lifecycle, (2) its output = the offline engine, sample for sample, with
// controls, (3) the SIDECHAIN input bus, (4) latency, (5) HIT moving the knobs, (6) the live picture's feed,
// (7) the window: photographs at 2x and real mouse events. Nothing is played aloud.
// Usage: au_check <bundle> <out-prefix>
// Build: clang++ -std=c++17 -O1 -fobjc-arc -arch arm64 -x objective-c++ tools/au_check.mm -framework Cocoa -framework AudioToolbox -framework AudioUnit -framework CoreAudio -o au_check
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../src/frostcomp.hpp"
#include "../au/comp_params.h"
#include "../../FrostSuite/kit/host_check.h"
#include <cmath>
#include <random>
#include <vector>

static int fails = 0;
static void check(const char *what, bool ok, NSString *detail = @"") { printf("%-80s %s  %s\n", what, ok ? "ok  " : "FAIL", detail.UTF8String); fails += !ok; }
using frost::hostcheck::shot;   // the suite's one window photograph (2x, PNG)

// the sound the host feeds: main input (bus 0) and sidechain (bus 1), each up to stereo
struct Feed { std::vector<float> ch[2]; size_t pos = 0; int nch = 1; };
static OSStatus feedProc(void *ref, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    Feed *f = (Feed *)ref;
    for (UInt32 b = 0; b < io->mNumberBuffers; b++) {
        float *d = (float *)io->mBuffers[b].mData; const auto &src = f->ch[std::min<int>(b, f->nch - 1)];
        for (UInt32 i = 0; i < n; i++) d[i] = f->pos + i < src.size() ? src[f->pos + i] : 0.f;
    }
    return noErr;
}
struct Host {
    AudioUnit u = nullptr; Feed main, sc; double t = 0; int nch = 1;
    bool open(AudioComponent c, double fs, int ch, bool withSc) {
        nch = ch;
        if (AudioComponentInstanceNew(c, &u)) return false;
        AudioStreamBasicDescription f{fs, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, (UInt32)ch, 32, 0};
        if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f)) return false;
        if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f)) return false;
        AURenderCallbackStruct cb{feedProc, &main};
        if (AudioUnitSetProperty(u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb)) return false;
        if (withSc) {
            AudioStreamBasicDescription f1 = f; f1.mChannelsPerFrame = 1;
            if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 1, &f1, sizeof f1)) return false;
            AURenderCallbackStruct cb1{feedProc, &sc};
            if (AudioUnitSetProperty(u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 1, &cb1, sizeof cb1)) return false;
        }
        UInt32 mf = 1024; AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf);
        return AudioUnitInitialize(u) == noErr;
    }
    bool render(UInt32 n, std::vector<float> *L, std::vector<float> *R = nullptr) {
        static std::vector<float> a(1024), b(1024);
        struct { AudioBufferList l; AudioBuffer b2; } bl; bl.l.mNumberBuffers = nch;
        bl.l.mBuffers[0] = {1, n * 4, a.data()}; bl.b2 = {1, n * 4, b.data()};
        AudioTimeStamp ts{}; ts.mSampleTime = t; ts.mFlags = kAudioTimeStampSampleTimeValid; t += n;
        AudioUnitRenderActionFlags fl = 0;
        if (AudioUnitRender(u, &fl, &ts, 0, n, &bl.l)) return false;
        main.pos += n; sc.pos += n;
        if (L) L->insert(L->end(), a.begin(), a.begin() + n); if (R && nch == 2) R->insert(R->end(), b.begin(), b.begin() + n);
        return true;
    }
    float P(int id) { AudioUnitParameterValue x = 0; AudioUnitGetParameter(u, id, kAudioUnitScope_Global, 0, &x); return x; }
    void S(int id, float x) { AudioUnitSetParameter(u, id, kAudioUnitScope_Global, 0, x, 0); }
    void close() { if (u) { AudioUnitUninitialize(u); AudioComponentInstanceDispose(u); u = nullptr; } }
};

static std::vector<float> beat(double sec, double fs, std::vector<float> *kick = nullptr) {   // kick + 808 + hat, made up
    size_t N = (size_t)(sec * fs); std::vector<float> v(N, 0), k(N, 0); std::mt19937 rng(5); std::uniform_real_distribution<double> u(-1, 1);
    for (double t0 = 0; t0 < sec; t0 += 60.0 / 90) {
        size_t s0 = (size_t)(t0 * fs); double ph = 0, ph2 = 0;
        for (size_t i = 0; i < (size_t)(0.6 * fs) && s0 + i < N; i++) { double tt = i / fs; ph += 2 * M_PI * (50 + 110 * std::exp(-tt * 25)) / fs; ph2 += 2 * M_PI * 45 / fs;
            double kk = 0.8 * std::exp(-tt * 9) * std::sin(ph); k[s0 + i] += (float)kk;
            v[s0 + i] += (float)(kk + 0.4 * std::exp(-tt * 2) * std::sin(ph2) + (tt < 0.05 ? 0.1 * std::exp(-tt * 70) * u(rng) : 0)); }
    }
    if (kick) *kick = k; return v;
}
static frostcomp::Settings fromAU(Host &h) {
    frostcomp::Settings s; s.mode = (int)std::lround(h.P(kpMode)); s.threshold = h.P(kpThreshold); s.ratio = h.P(kpRatio); s.attack_ms = h.P(kpAttack);
    s.release_ms = h.P(kpRelease); s.makeup_db = h.P(kpMakeup); s.mix = h.P(kpMix) / 100.0; s.output_db = h.P(kpOutput); s.autogain = h.P(kpAutoGain) >= .5f;
    s.ceiling = h.P(kpCeiling) >= .5f; s.sidechain = h.P(kpSidechain) >= .5f; s.sc_lowcut_hz = h.P(kpScLowCut); s.lookahead = h.P(kpLookahead) >= .5f;
    s.bands = h.P(kpBands) >= .5f; s.split_lo = h.P(kpSplitLow); s.split_hi = h.P(kpSplitHigh);
    s.amount[0] = h.P(kpSqueezeLow) / 100.0; s.amount[1] = h.P(kpSqueezeMid) / 100.0; s.amount[2] = h.P(kpSqueezeHigh) / 100.0; return s;
}
static double maxDiff(const std::vector<float> &a, const std::vector<float> &b) {
    if (a.size() != b.size()) return 9; double m = 0; for (size_t i = 0; i < a.size(); i++) m = std::max(m, (double)std::fabs(a[i] - b[i])); return m;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { printf("usage: au_check <bundle> <out-prefix>\n"); return 2; }
        [NSApplication sharedApplication];
        AudioComponentDescription d{kAudioUnitType_Effect, 'FrCp', 'FrML', 0, 0};
        AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("CompAUFactory"), d, CFSTR("Frost: Frost Compressor (test)"));
        if (!c) { printf("cannot load bundle or no CompAUFactory\n"); return 1; }
        const double FS = 48000;

        // ---------------- lifecycle
        bool life = true;
        for (double fs : {44100.0, 48000.0, 96000.0}) for (int ch : {1, 2}) for (bool sc : {false, true}) {
            Host h; if (!h.open(c, fs, ch, sc)) { life = false; printf("open failed at %g/%d/%d\n", fs, ch, sc); continue; }
            h.main.ch[0] = beat(1, fs); h.main.ch[1] = h.main.ch[0]; h.main.nch = ch; h.sc.ch[0] = h.main.ch[0];
            std::vector<float> L, R;
            for (int k = 0; k < 60; k++) {
                if (!h.render(16 + (k * 37) % 1000, &L, &R)) life = false;
                if (k % 7 == 3) h.S(kpMode, k % 4);
                if (k % 9 == 4) h.S(kpBands, (k / 9) % 2);
                if (k % 11 == 5) { h.S(kpLookahead, (k / 11) % 2); AudioUnitReset(h.u, kAudioUnitScope_Global, 0); }
                if (k % 13 == 6) h.S(kpSidechain, 1);
                if (k % 8 == 1) h.S(kpHit, (float)(k % 100));
            }
            for (float v : L) if (!std::isfinite(v)) life = false;
            CFPropertyListRef st = nullptr; UInt32 sz = sizeof st;
            if (AudioUnitGetProperty(h.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz)) life = false;
            else { if (AudioUnitSetProperty(h.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st)) life = false; CFRelease(st); }
            if (AudioUnitUninitialize(h.u) || AudioUnitInitialize(h.u)) life = false;
            AudioComponentInstanceDispose(h.u);
        }
        check("lifecycle: 3 rates x mono/stereo x sidechain bus, odd buffers, knobs, reset, state", life);

        // ---------------- the plugin's output is the offline engine's, sample for sample
        auto compare = [&](int ch, bool sc, void (^set)(Host &), bool breakIt) {
            Host h; h.open(c, FS, ch, sc); set(h); AudioUnitReset(h.u, kAudioUnitScope_Global, 0);   // knobs glide 20 ms; a reset starts on them
            std::vector<float> kick; auto x = beat(4, FS, &kick);
            h.main.ch[0] = x; h.main.ch[1] = x; for (auto &v : h.main.ch[1]) v *= 0.5f; h.main.nch = ch; h.sc.ch[0] = kick;
            std::vector<float> L, R; size_t done = 0;
            frostcomp::Settings s = fromAU(h);
            if (breakIt) h.S(kpThreshold, h.P(kpThreshold) + 1);
            while (done < x.size()) { UInt32 n = (UInt32)std::min<size_t>(208, x.size() - done); h.render(n, &L, &R); done += n; }
            frostcomp::Compressor e; e.s = s; e.prepare(FS, ch);
            std::vector<float> oL(x.size()), oR(x.size());
            const float *in[2] = {h.main.ch[0].data(), h.main.ch[1].data()}; float *out[2] = {oL.data(), oR.data()}; const float *sp[1] = {kick.data()};
            e.process(in, out, ch, sc ? sp : nullptr, sc ? 1 : 0, (int)x.size());
            double m = maxDiff(L, oL); if (ch == 2) m = std::max(m, maxDiff(R, oR));
            h.close(); return m;
        };
        double worst = 0;
        worst = std::max(worst, compare(1, false, ^(Host &h) {}, false));
        worst = std::max(worst, compare(2, false, ^(Host &h) { h.S(kpMode, frostcomp::kVocal); h.S(kpBands, 1); h.S(kpAutoGain, 1); h.S(kpThreshold, -30); }, false));
        worst = std::max(worst, compare(2, false, ^(Host &h) { h.S(kpMode, frostcomp::kPunch); h.S(kpLookahead, 1); h.S(kpMix, 60); h.S(kpRatio, 12); }, false));
        check("plugin output = offline engine: 3 settings, mono and stereo, FL's 208-sample buffers", worst < 1e-6, [NSString stringWithFormat:@"largest difference %g", worst]);
        check("  control: a threshold moved 1 dB after the copy is NOT the offline one", compare(1, false, ^(Host &h) {}, true) > 1e-3);

        // ---------------- the sidechain input bus
        {
            Host h; h.open(c, FS, 1, false);
            UInt32 n = 0, sz = sizeof n; AudioUnitGetProperty(h.u, kAudioUnitProperty_ElementCount, kAudioUnitScope_Input, 0, &n, &sz);
            CFStringRef nm = nullptr; sz = sizeof nm; AudioUnitGetProperty(h.u, kAudioUnitProperty_ElementName, kAudioUnitScope_Input, 1, &nm, &sz);
            check("two inputs, the second named Sidechain", n == 2 && nm && CFStringCompare(nm, CFSTR("Sidechain"), 0) == 0,
                  [NSString stringWithFormat:@"%u inputs, second \"%@\"", n, nm ? (__bridge NSString *)nm : @"?"]);
            if (nm) CFRelease(nm); h.close();
        }
        double scm = compare(1, true, ^(Host &h) { h.S(kpSidechain, 1); h.S(kpThreshold, -24); h.S(kpRatio, 10); h.S(kpAttack, 1); }, false);
        check("sidechain bus: the kick fed to input 2 drives it exactly as the offline engine's sidechain", scm < 1e-6, [NSString stringWithFormat:@"largest difference %g", scm]);
        {   // control: the same settings with input 2 NOT connected sound different (it hears itself)
            Host h; h.open(c, FS, 1, false); h.S(kpSidechain, 1); h.S(kpThreshold, -24); h.S(kpRatio, 10); h.S(kpAttack, 1);
            std::vector<float> kick; auto x = beat(4, FS, &kick); h.main.ch[0] = x; std::vector<float> L; size_t done = 0;
            while (done < x.size()) { UInt32 k = (UInt32)std::min<size_t>(208, x.size() - done); h.render(k, &L); done += k; }
            frostcomp::Compressor e; e.s = fromAU(h); e.prepare(FS, 1); std::vector<float> o(x.size()); const float *in[1] = {x.data()}; float *out[1] = {o.data()}; const float *sp[1] = {kick.data()};
            e.process(in, out, 1, sp, 1, (int)x.size());
            CompScope scp; UInt32 sz = sizeof scp; AudioUnitGetProperty(h.u, kCompProperty_Scope, kAudioUnitScope_Global, 0, &scp, &sz);
            check("  control: input 2 left unconnected, it does not sound like the kick-driven one", maxDiff(L, o) > 1e-2 && scp.sidechainConnected == 0,
                  [NSString stringWithFormat:@"difference %.3f, window told 'nothing routed': %s", maxDiff(L, o), scp.sidechainConnected ? "no" : "yes"]);
            h.close();
        }

        // ---------------- latency
        {
            Host h; h.open(c, FS, 2, false); std::vector<float> L; h.main.ch[0] = beat(1, FS); h.main.nch = 1;
            Float64 lat = -1; UInt32 sz = sizeof lat; AudioUnitGetProperty(h.u, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &lat, &sz);
            h.S(kpLookahead, 1); h.render(256, &L);
            Float64 lat2 = -1; AudioUnitGetProperty(h.u, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &lat2, &sz);
            __block int heard = 0;
            AUEventListenerRef lis = nullptr;
            AUEventListenerCreateWithDispatchQueue(&lis, 0, 0, dispatch_get_main_queue(), ^(void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) { heard++; });
            AudioUnitEvent ev{}; ev.mEventType = kAudioUnitEvent_PropertyChange; ev.mArgument.mProperty = {h.u, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(lis, nullptr, &ev);
            h.S(kpLookahead, 0); h.render(256, &L);
            for (int i = 0; i < 20 && !heard; i++) [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
            check("latency: 0 with lookahead off, 5 ms on, and the host is told when it changes", lat == 0 && std::fabs(lat2 - 0.005) < 1e-9 && heard > 0,
                  [NSString stringWithFormat:@"%.4f s / %.4f s, %d change notices", lat, lat2, heard]);
            AUListenerDispose(lis); h.close();
        }

        // ---------------- HIT moves the knobs (FL automating HIT too), and a saved project keeps its own knobs
        {
            Host h; h.open(c, FS, 1, false); h.main.ch[0] = beat(1, FS); std::vector<float> L;
            __block int moved = 0; AUEventListenerRef lis = nullptr;
            AUEventListenerCreateWithDispatchQueue(&lis, 0, 0, dispatch_get_main_queue(), ^(void *, const AudioUnitEvent *e, UInt64, AudioUnitParameterValue) { if (e->mArgument.mParameter.mParameterID == kpThreshold) moved++; });
            AudioUnitEvent ev{}; ev.mEventType = kAudioUnitEvent_ParameterValueChange; ev.mArgument.mParameter = {h.u, kpThreshold, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(lis, nullptr, &ev);
            h.S(kpTarget, frostcomp::kVocalT); h.S(kpHit, 70); h.render(208, &L);
            for (int i = 0; i < 20 && !moved; i++) [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
            frostcomp::Settings want = frostcomp::hitSettings(frostcomp::kVocalT, 0.7, frostcomp::Settings());
            bool same = std::fabs(h.P(kpThreshold) - want.threshold) < 1e-4 && std::fabs(h.P(kpRatio) - want.ratio) < 1e-4 && (int)h.P(kpMode) == want.mode &&
                        std::fabs(h.P(kpAttack) - want.attack_ms) < 1e-4 && std::fabs(h.P(kpRelease) - want.release_ms) < 1e-4 && std::fabs(h.P(kpMakeup) - want.makeup_db) < 1e-4;
            check("HIT 70% on VOCAL: the knobs move to what it sets, and listeners hear it", same && moved > 0,
                  [NSString stringWithFormat:@"threshold %.1f ratio %.2f mode %d makeup %.1f; %d notices", h.P(kpThreshold), h.P(kpRatio), (int)h.P(kpMode), h.P(kpMakeup), moved]);
            h.S(kpThreshold, -5); h.render(208, &L);
            CFPropertyListRef st = nullptr; UInt32 sz = sizeof st; AudioUnitGetProperty(h.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz);
            h.S(kpHit, 10); h.render(208, &L);
            AudioUnitSetProperty(h.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st); CFRelease(st); h.render(208, &L);
            check("a saved project (HIT 70, threshold then turned to -5) reopens at -5, not HIT's value", std::fabs(h.P(kpThreshold) + 5) < 1e-4 && std::fabs(h.P(kpHit) - 70) < 1e-4,
                  [NSString stringWithFormat:@"threshold %.1f, HIT %.0f", h.P(kpThreshold), h.P(kpHit)]);
            h.S(kpHit, 70); h.render(208, &L);
            check("  control: setting HIT to the same 70 again changes nothing", std::fabs(h.P(kpThreshold) + 5) < 1e-4);
            AUListenerDispose(lis);

            // the live picture's feed: 100 columns a second
            CompScope scp; sz = sizeof scp; AudioUnitGetProperty(h.u, kCompProperty_Scope, kAudioUnitScope_Global, 0, &scp, &sz);
            unsigned long long w0 = scp.written; for (int i = 0; i < 48000 / 240; i++) h.render(240, nullptr);
            AudioUnitGetProperty(h.u, kCompProperty_Scope, kAudioUnitScope_Global, 0, &scp, &sz);
            check("live picture: 1 s of sound gives the window 100 columns", scp.written - w0 == 100, [NSString stringWithFormat:@"%llu", scp.written - w0]);
            h.close();
        }

        // ---------------- the window
        Host h; h.open(c, FS, 2, false); h.main.nch = 1;
        AudioUnitCocoaViewInfo info; UInt32 sz = sizeof info;
        if (AudioUnitGetProperty(h.u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz)) { printf("no CocoaUI\n"); return 1; }
        NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation];
        Class fc = [vb classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
        if (!fc) { printf("window class not found\n"); return 1; }
        NSView *v = [[fc new] uiViewForAudioUnit:h.u withSize:NSZeroSize];
        NSWindow *win = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        win.contentView = v;
        NSString *pre = @(argv[2]);
        auto play = [&](double sec) {   // run sound through it and let the window take its columns
            std::vector<float> x = beat(sec, FS); h.main.ch[0] = x; h.main.pos = 0;
            for (size_t done = 0; done < x.size(); done += 480) h.render(480, nullptr);
            [v performSelector:@selector(tick)];
        };
        h.S(kpThreshold, -24); h.S(kpRatio, 6); h.S(kpAttack, 5); h.S(kpRelease, 100);
        play(8); shot(v, [pre stringByAppendingString:@"-clean.png"]);
        auto click = [&](CGFloat x, CGFloat y, int n) { frost::hostcheck::click(v, NSMakePoint(x, y), 0, n); };
        click(34 + 2 * 128 + 50, 130, 1);
        check("click PUNCH: mode = PUNCH", (int)h.P(kpMode) == frostcomp::kPunch, [NSString stringWithFormat:@"%g", h.P(kpMode)]);
        click(500, 712, 1);
        check("click BANDS: bands on", h.P(kpBands) >= 0.5f);
        click(60, 712, 1);
        check("click AUTO GAIN: on", h.P(kpAutoGain) >= 0.5f);
        play(8); shot(v, [pre stringByAppendingString:@"-punch-bands.png"]);
        click(1000 + 60, 196 + 0 * 30 + 13, 1);
        check("click 808 under WHAT IS IT ON: target 808", (int)h.P(kpTarget) == frostcomp::k808);
        float t0 = h.P(kpThreshold);
        frost::hostcheck::clickDrag(v, NSMakePoint(1070, 402), NSMakePoint(1070, 252), 10);   // down, 10 drags of 15 px, up
        frostcomp::Settings want = frostcomp::hitSettings(frostcomp::k808, h.P(kpHit) / 100, frostcomp::Settings());
        check("drag HIT up 150 px: HIT rises and the knobs move to what it sets for an 808", h.P(kpHit) > 60 && std::fabs(h.P(kpThreshold) - want.threshold) < 1e-3 && h.P(kpThreshold) != t0,
              [NSString stringWithFormat:@"HIT %.0f%%, threshold %.1f (wanted %.1f), mode %d", h.P(kpHit), h.P(kpThreshold), want.threshold, (int)h.P(kpMode)]);
        click(95, 560, 2);
        check("double-click THRESHOLD: back to -18 dB", std::fabs(h.P(kpThreshold) + 18) < 1e-4, [NSString stringWithFormat:@"%g", h.P(kpThreshold)]);
        click(1000, 508, 1);
        check("click SIDECHAIN: on (nothing routed: the window says so)", h.P(kpSidechain) >= 0.5f);
        play(8); shot(v, [pre stringByAppendingString:@"-808-hit-sidechain.png"]);
        h.close();
        printf("\n%s\n", fails ? "SOME CHECKS FAILED" : "all checks passed");
        return fails ? 1 : 0;
    }
}
