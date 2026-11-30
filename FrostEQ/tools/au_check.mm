// Open the BUILT Frost EQ the way a host does, without installing it or opening FL: register its Audio Unit in this
// process only, then (1) lifecycle: rates, mono/stereo, odd buffers, starting points, state save/restore, re-initialize;
// (2) sound: what comes out of the plugin is the offline engine's, sample for sample; the delay it reports is the delay
// it has; (3) the window: photographs at 2x and real mouse events on its controls, including two Frost EQs seeing each
// other. Nothing is played aloud.   Usage: au_check <bundle> <out-prefix>
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../src/eq_params.h"
#include "../au/eq_link.h"
#include "../../FrostSuite/kit/host_check.h"
#include <cmath>
#include <random>
#include <vector>
#include <functional>

using namespace frosteq;
@interface NSView (FrostEQProbe)   // what the window answers (au/EqView.mm)
- (NSRect)rectNamed:(NSString *)n; - (CGFloat)xForHz:(double)f; - (CGFloat)yForDb:(double)d; - (int)chosenBand; - (BOOL)pluginGone; - (BOOL)drawerOpen;
@end
static int fails = 0;
static void check(const char *what, bool ok, NSString *detail = @"") { printf("%-86s %s  %s\n", what, ok ? "ok  " : "FAIL", detail.UTF8String); fails += !ok; }

using frost::hostcheck::shot;   // the window photograph at 2x: the suite's one (FrostSuite/kit/host_check.h)

// what goes in: each instance gets its own signal function
struct Feed { std::function<void(float *, float *, UInt32, double)> fn; double t = 0; int ch = 2; };
static OSStatus feedProc(void *ref, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    Feed *f = (Feed *)ref; static std::vector<float> scratch(8192);
    float *L = (float *)io->mBuffers[0].mData, *R = io->mNumberBuffers > 1 ? (float *)io->mBuffers[1].mData : scratch.data();
    f->fn(L, R, n, f->t); f->t += n; return noErr;
}
// the kit's openEffect (input bus 0, and bus 1 the side chain as FL feeds it), each input fed by its own Feed
static AudioUnit open(AudioComponent c, double fs, int channels, Feed *feed, Feed *side = nullptr) {
    feed->ch = channels; if (side) side->ch = channels;
    AURenderCallbackStruct sc{feedProc, side};
    return frost::hostcheck::openEffect(c, fs, channels, {feedProc, feed}, side ? &sc : nullptr);
}
// the kit's render (one sample clock for the whole tool); true when the plugin rendered
static bool render(AudioUnit u, UInt32 n, std::vector<float> &L, std::vector<float> *R = nullptr) { return frost::hostcheck::render(u, n, L, R) == noErr; }
using frost::hostcheck::pump;

// a drum-loop-like test signal: pink-ish noise, a 55 Hz tone, a 3 kHz tone, different in each ear
static void beat(float *L, float *R, UInt32 n, double t0) {      // the same samples for the same times, however it is asked for
    static std::vector<float> nl, nr;
    if (nl.empty()) { std::mt19937 rng(7); std::normal_distribution<float> g(0, 1); float p0 = 0, p1 = 0; nl.resize(480000); nr.resize(480000);
        for (size_t i = 0; i < nl.size(); i++) { p0 = 0.97f * p0 + 0.03f * g(rng); p1 = 0.97f * p1 + 0.03f * g(rng); nl[i] = p0; nr[i] = p1; } }
    for (UInt32 i = 0; i < n; i++) {
        size_t k = (size_t)(t0 + i) % nl.size(); double t = (t0 + i) / 48000.0;
        float tone = 0.25f * std::sin(2 * M_PI * 55 * t) + 0.08f * std::sin(2 * M_PI * 3000 * t);
        L[i] = 0.4f * nl[k] * 4 + tone; R[i] = 0.4f * nr[k] * 4 + 0.9f * tone;
    }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { printf("usage: au_check <bundle> <out-prefix>\n"); return 2; }
        [NSApplication sharedApplication];
        AudioComponentDescription d{kAudioUnitType_Effect, 'FrEQ', 'FrML', 0, 0};
        AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("EqAUFactory"), d, CFSTR("Frost: Frost EQ (test)"));
        if (!c) { printf("cannot load bundle, or no EqAUFactory\n"); return 1; }
        NSString *pre = @(argv[2]);

        // ---------------- lifecycle
        bool life = true; int lifeRuns = 0;
        for (double fs : {44100.0, 48000.0, 96000.0}) for (int ch : {1, 2}) {
            Feed f; f.fn = beat;
            AudioUnit u = open(c, fs, ch, &f); if (!u) { life = false; printf("open failed at %g/%d\n", fs, ch); continue; }
            std::vector<float> L, R;
            for (int k = 0; k < 60; k++) {
                UInt32 n = 64 + (k * 37) % 960; if (!render(u, n, L, ch == 2 ? &R : nullptr)) life = false;
                if (k % 5 == 2) { AUPreset pr{(SInt32)(k % kNumStarts), nullptr}; if (AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr)) life = false; }
                if (k % 7 == 3) AudioUnitSetParameter(u, bandId(k % 24, pUsed), kAudioUnitScope_Global, 0, 1, 0), AudioUnitSetParameter(u, bandId(k % 24, pFreq), kAudioUnitScope_Global, 0, 40.0f * (k + 1), 0);
                if (k % 9 == 4) AudioUnitSetParameter(u, gClean, kAudioUnitScope_Global, 0, (float)(k % 2), 0);
                if (k % 8 == 6) AudioUnitSetParameter(u, gColour, kAudioUnitScope_Global, 0, (float)(k % 3) * 40, 0);
                if (k % 11 == 5) AudioUnitReset(u, kAudioUnitScope_Global, 0);
            }
            for (float v : L) if (!std::isfinite(v) || std::fabs(v) > 8) { life = false; break; }
            CFPropertyListRef st = nullptr; UInt32 sz = sizeof st;
            if (AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz)) life = false;
            else { if (AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st)) life = false; CFRelease(st); }
            if (AudioUnitUninitialize(u) || AudioUnitInitialize(u)) life = false;
            { std::vector<float> q; for (int k = 0; k < 4; k++) life &= render(u, 512, q, ch == 2 ? &q : nullptr); }
            AudioComponentInstanceDispose(u); lifeRuns++;
        }
        check("lifecycle: 3 rates x mono/stereo, odd buffers, starting points, clean, colour, reset, state, re-init", life && lifeRuns == 6, [NSString stringWithFormat:@"%d of 6 opened", lifeRuns]);

        // ---------------- starting points and the saved state
        Feed f48; f48.fn = beat;
        AudioUnit u = open(c, 48000, 2, &f48);
        auto P = [&](unsigned id) { AudioUnitParameterValue x; AudioUnitGetParameter(u, id, kAudioUnitScope_Global, 0, &x); return x; };
        auto S = [&](unsigned id, float x) { AudioUnitSetParameter(u, id, kAudioUnitScope_Global, 0, x, 0); };
        CFArrayRef list = nullptr; UInt32 sz = sizeof list;
        OSStatus r = AudioUnitGetProperty(u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &list, &sz);
        check("the host is offered every starting point", r == noErr && list && CFArrayGetCount(list) == kNumStarts, [NSString stringWithFormat:@"%ld of %d", list ? (long)CFArrayGetCount(list) : 0, kNumStarts]);
        int vocal = -1; for (int i = 0; i < kNumStarts; i++) if (!strcmp(kStarts[i].name, "VOCAL CLEAN")) vocal = i;
        AUPreset pr{vocal, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
        bool same = true; const StartingPoint &sp = kStarts[vocal];
        for (int k = 0; k < sp.n; k++) same &= P(bandId(k, pUsed)) == 1 && std::fabs(P(bandId(k, pFreq)) - (float)sp.bands[k].freq) < 1e-3 && P(bandId(k, pType)) == sp.bands[k].type && P(bandId(k, pDyn)) == (sp.bands[k].dyn ? 1 : 0);
        for (int k = sp.n; k < kMaxBands; k++) same &= P(bandId(k, pUsed)) == 0;
        check("choosing VOCAL CLEAN sets its bands (kinds, freqs, the dynamic de-esser) and clears the rest", same, [NSString stringWithFormat:@"%d bands", sp.n]);
        S(bandId(5, pUsed), 1); S(bandId(5, pFreq), 777); S(bandId(5, pGain), 4.5f); S(gColour, 30);
        CFPropertyListRef st = nullptr; sz = sizeof st; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz);
        S(bandId(5, pFreq), 2000); S(bandId(5, pUsed), 0); S(gColour, 0);
        AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st); CFRelease(st);
        check("a saved project gets its own settings back (band 6 at 777 Hz +4.5, colour 30%)", P(bandId(5, pUsed)) == 1 && P(bandId(5, pFreq)) == 777 && P(bandId(5, pGain)) == 4.5f && P(gColour) == 30,
              [NSString stringWithFormat:@"used %g freq %g gain %g colour %g", P(bandId(5, pUsed)), P(bandId(5, pFreq)), P(bandId(5, pGain)), P(gColour)]);
        S(gColour, 0);                 // starting points set the bands only; the colour knob stays where he left it

        // ---------------- sound: the plugin's output is the offline engine's
        auto viaAU = [&](int preset, bool breakIt, Settings *used) {
            AUPreset q{preset, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, sizeof q);
            Settings s = settingsFrom(P);
            if (used) *used = s;
            if (breakIt) S(bandId(0, pUsed), 1), S(bandId(0, pType), Bell), S(bandId(0, pFreq), 300), S(bandId(0, pGain), 2);
            f48.t = 0; AudioUnitReset(u, kAudioUnitScope_Global, 0);
            std::vector<float> L, R; for (int k = 0; k < 230; k++) render(u, 208, L, &R);      // FL's 208-sample buffers, 1 s
            L.insert(L.end(), R.begin(), R.end()); return L;
        };
        auto offline = [&](const Settings &s) {
            Engine e; e.prepare(48000, false); e.set(s); e.reset(); e.snap();
            std::vector<float> iL(48000 * 2), iR(48000 * 2), L(230 * 208), R(230 * 208);
            beat(iL.data(), iR.data(), 230 * 208, 0);
            for (int k = 0; k < 230; k++) e.process(iL.data() + k * 208, iR.data() + k * 208, L.data() + k * 208, R.data() + k * 208, 208);
            L.insert(L.end(), R.begin(), R.end()); return L;
        };
        auto diff = [](const std::vector<float> &a, const std::vector<float> &b) { double m = 0; for (size_t i = 0; i < std::min(a.size(), b.size()); i++) m = std::max(m, (double)std::fabs(a[i] - b[i])); return a.size() == b.size() ? m : 9.0; };
        double worst = 0; int moved = 0;
        for (int i = 0; i < kNumStarts; i++) {
            Settings s; auto a = viaAU(i, false, &s); worst = std::max(worst, diff(a, offline(s)));
            std::vector<float> dry(230 * 208), dryR(230 * 208); beat(dry.data(), dryR.data(), 230 * 208, 0); dry.insert(dry.end(), dryR.begin(), dryR.end());
            moved += diff(a, dry) > 1e-3;
        }
        check("every starting point through the plugin = the offline engine (within a millionth)", worst < 1e-6, [NSString stringWithFormat:@"largest difference %g", worst]);
        check("and every one but FLAT changes the sound", moved == kNumStarts - 1, [NSString stringWithFormat:@"%d of %d", moved, kNumStarts]);
        { Settings s; auto a = viaAU(vocal, true, &s); check("control: with one band added the plugin's output is NOT the offline one", diff(a, offline(s)) > 0.01); }

        // ---------------- the delay it tells FL is the delay it has
        auto latencyNow = [&]() { Float64 l = -1; UInt32 z = sizeof l; AudioUnitGetProperty(u, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &l, &z); return l * 48000; };
        auto measuredDelay = [&]() {           // an impulse in, where does the biggest output land?
            Feed save = f48; f48.fn = [](float *L, float *R, UInt32 n, double t0) { for (UInt32 i = 0; i < n; i++) L[i] = R[i] = (t0 + i == 4800) ? 1.0f : 0.0f; }; f48.t = 0;
            std::vector<float> L, R; for (int k = 0; k < 300; k++) if (!render(u, 512, L, &R)) return -99999.0;
            size_t at = 0; for (size_t i = 0; i < L.size(); i++) if (std::fabs(L[i]) > std::fabs(L[at])) at = i;
            f48 = save; return (double)at - 4800;
        };
        pr.presetNumber = 0; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
        S(bandId(0, pUsed), 1); S(bandId(0, pType), Bell); S(bandId(0, pFreq), 2000); S(bandId(0, pGain), 3); S(bandId(0, pQ), 1);
        AudioUnitReset(u, kAudioUnitScope_Global, 0);
        double d0 = measuredDelay(); check("normal mode: no delay reported, none measured", latencyNow() == 0 && d0 == 0, [NSString stringWithFormat:@"reported %g, measured %g", latencyNow(), d0]);
        S(gClean, 1); { std::vector<float> q; for (int k = 0; k < 40; k++) render(u, 512, q, &q); pump(0.3); for (int k = 0; k < 40; k++) render(u, 512, q, &q); }
        double d1 = measuredDelay(), l1 = latencyNow();
        check("CLEAN MASTER: the delay reported = the delay measured", l1 > 1000 && std::fabs(l1 - d1) <= 1, [NSString stringWithFormat:@"reported %g, measured %g samples (%.0f ms)", l1, d1, l1 / 48]);
        S(gClean, 0); S(gColour, 50); { std::vector<float> q; for (int k = 0; k < 10; k++) render(u, 512, q, &q); }
        double d2 = measuredDelay(), l2 = latencyNow();
        check("COLOUR: the delay reported = the delay measured", l2 > 0 && std::fabs(l2 - d2) <= 1, [NSString stringWithFormat:@"reported %g, measured %g samples", l2, d2]);
        S(gColour, 0); { std::vector<float> q; for (int k = 0; k < 10; k++) render(u, 512, q, &q); }
        check("control: both off again, the delay goes back to none", latencyNow() == 0 && measuredDelay() == 0, [NSString stringWithFormat:@"reported %g", latencyNow()]);


        // ---------------- the outside side chain, through the plugin's second input (bus 1)
        {
            Feed quiet; quiet.fn = [](float *L, float *R, UInt32 n, double t0) { for (UInt32 i = 0; i < n; i++) L[i] = R[i] = 0.003f * std::sin(2 * M_PI * 1000 * (t0 + i) / 48000.0); };
            Feed kick; kick.fn = [](float *L, float *R, UInt32 n, double t0) { for (UInt32 i = 0; i < n; i++) L[i] = R[i] = 0.5f * std::sin(2 * M_PI * 1000 * (t0 + i) / 48000.0); };
            AudioUnit us = open(c, 48000, 2, &quiet, &kick);
            check("the plugin takes a second input, the side chain (FL can route a track into it)", us != nullptr);
            if (us) {
                auto level = [&](float ext) {
                    AUPreset q{0, nullptr}; AudioUnitSetProperty(us, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, sizeof q);
                    for (int k = 0; k < 10; k++) AudioUnitSetParameter(us, bandId(k, pUsed), kAudioUnitScope_Global, 0, 0, 0);
                    auto SP = [&](int p, float x) { AudioUnitSetParameter(us, bandId(0, p), kAudioUnitScope_Global, 0, x, 0); };
                    SP(pUsed, 1); SP(pOn, 1); SP(pType, Bell); SP(pFreq, 1000); SP(pGain, 0); SP(pQ, 1.5f); SP(pDyn, 1); SP(pThr, -30); SP(pRange, -9); SP(pSideExt, ext);
                    AudioUnitReset(us, kAudioUnitScope_Global, 0);
                    std::vector<float> L, R; for (int k = 0; k < 100; k++) render(us, 512, L, &R);
                    double s = 0; size_t n = 9600; for (size_t i = L.size() - n; i < L.size(); i++) s += (double)L[i] * L[i];
                    return 20 * std::log10(std::sqrt(s / n) / (0.003 / std::sqrt(2.0)));
                };
                double ext = level(1), in = level(0);
                check("EXTERNAL: a quiet 1 kHz tone, a loud one on the side chain: the band cuts it about 9 dB", std::fabs(ext + 9) < 0.6, [NSString stringWithFormat:@"%+.2f dB", ext]);
                check("control: INTERNAL with the same side chain: the quiet tone is left alone", std::fabs(in) < 0.3, [NSString stringWithFormat:@"%+.2f dB", in]);
                AudioComponentInstanceDispose(us);
            }
        }

        // ---------------- the window
        EqLink *link = nullptr; sz = sizeof link; AudioUnitGetProperty(u, kEQProperty_Link, kAudioUnitScope_Global, 0, &link, &sz);
        check("the window can reach its plugin (the private link)", link && link->magic == kEQLinkMagic);
        AudioUnitCocoaViewInfo info; sz = sizeof info;
        if (AudioUnitGetProperty(u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz)) { printf("no CocoaUI\n"); return 1; }
        NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation];
        Class fc = [vb classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
        if (!fc) { printf("window class not found\n"); return 1; }
        pr.presetNumber = 0; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
        { bool ready = true; for (int k = 0; k < 6; k++) ready &= P(bandId(k, pUsed)) == 1 && P(bandId(k, pOn)) == 1 && P(bandId(k, pType)) == Bell && P(bandId(k, pGain)) == 0;
          for (int k = 6; k < 10; k++) ready &= P(bandId(k, pUsed)) == 1 && P(bandId(k, pOn)) == 0;
          check("FLAT is the ready row: six bells at 0 dB on, a low cut, a high cut, a notch and AIR waiting off", ready && P(bandId(10, pUsed)) == 0); }
        NSView *v = [[fc new] uiViewForAudioUnit:u withSize:NSZeroSize];
        NSWindow *win = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        win.contentView = v;
        auto run = [&](int blocks) { std::vector<float> q; for (int k = 0; k < blocks; k++) render(u, 512, q, &q); };
        auto settle = [&]() { run(40); pump(0.15); run(20); pump(0.1); [v display]; };
        settle(); shot(v, [pre stringByAppendingString:@"-1-flat-ready.png"]);
        auto ev = [&](NSEventType t, CGFloat x, CGFloat y, NSInteger clicks, NSEventModifierFlags m = 0) {
            NSPoint wp = [v convertPoint:NSMakePoint(x, y) toView:nil];
            return [NSEvent mouseEventWithType:t location:wp modifierFlags:m timestamp:0 windowNumber:win.windowNumber context:nil eventNumber:0 clickCount:clicks pressure:1];
        };
        auto down = [&](CGFloat x, CGFloat y, int n, NSEventModifierFlags m = 0) { [v mouseDown:ev(NSEventTypeLeftMouseDown, x, y, n, m)]; };
        auto drag = [&](CGFloat x, CGFloat y) { [v mouseDragged:ev(NSEventTypeLeftMouseDragged, x, y, 1)]; };
        auto up = [&](CGFloat x, CGFloat y, int n) { [v mouseUp:ev(NSEventTypeLeftMouseUp, x, y, n)]; };
        auto click = [&](CGFloat x, CGFloat y, int n = 1, NSEventModifierFlags m = 0) { down(x, y, n, m); up(x, y, n); };
        auto dbl = [&](CGFloat x, CGFloat y) { click(x, y, 1); click(x, y, 2); };
        // the window says where its controls are; the clicks go there as real mouse events
        id vv = v;
        auto R = [&](NSString *n) { return [vv rectNamed:n]; };
        auto C = [&](NSString *n) { NSRect r = R(n); return NSMakePoint(NSMidX(r), NSMidY(r)); };
        auto press = [&](NSString *n, int clicks = 1) { NSPoint p = C(n); if (clicks == 2) dbl(p.x, p.y); else click(p.x, p.y); };
        auto pull = [&](NSString *n, CGFloat dy) { NSPoint p = C(n); down(p.x, p.y, 1); drag(p.x, p.y - dy); up(p.x, p.y - dy, 1); };
        auto X = [&](double f) { return [vv xForHz:f]; };
        auto Y = [&](double db) { return [vv yForDb:db]; };
        auto chosen = [&]() { return (int)[vv chosenBand]; };
        check("the window opens on a band that is on (band 1)", chosen() == 0, [NSString stringWithFormat:@"band %d", chosen() + 1]);

        dbl(X(1500), Y(6));
        check("double-click the graph at 1.5 kHz, +6: a bell appears there (band 11, after the ready ten)", P(bandId(10, pUsed)) == 1 && P(bandId(10, pType)) == Bell && std::fabs(P(bandId(10, pFreq)) / 1500 - 1) < 0.01 && std::fabs(P(bandId(10, pGain)) - 6) < 0.3,
              [NSString stringWithFormat:@"used %g kind %g %g Hz %+.1f dB", P(bandId(10, pUsed)), P(bandId(10, pType)), P(bandId(10, pFreq)), P(bandId(10, pGain))]);
        dbl(X(28), Y(0)); check("double-click at 28 Hz: a low cut (band 12)", P(bandId(11, pUsed)) == 1 && P(bandId(11, pType)) == LowCut, [NSString stringWithFormat:@"kind %g", P(bandId(11, pType))]);
        dbl(X(9000), Y(-4)); check("double-click at 9 kHz, -4: band 13", P(bandId(12, pUsed)) == 1 && std::fabs(P(bandId(12, pGain)) + 4) < 0.3);
        down(X(1500), Y(6), 1, NSEventModifierFlagCommand); drag(X(400), Y(3)); up(X(400), Y(3), 1);
        check("drag band 11 (Cmd: without hearing) to 400 Hz, +3", std::fabs(P(bandId(10, pFreq)) / 400 - 1) < 0.01 && std::fabs(P(bandId(10, pGain)) - 3) < 0.2,
              [NSString stringWithFormat:@"%g Hz %+.1f dB", P(bandId(10, pFreq)), P(bandId(10, pGain))]);
        // a band that is off: dragging it switches it on
        { bool wasOff = P(bandId(8, pOn)) == 0;
          down(X(850), Y(0), 1, NSEventModifierFlagCommand); drag(X(900), Y(0)); up(X(900), Y(0), 1);
          check("drag the notch (off, waiting at 850 Hz): it switches on and moves", wasOff && P(bandId(8, pOn)) == 1 && std::fabs(P(bandId(8, pFreq)) / 900 - 1) < 0.02, [NSString stringWithFormat:@"was off %d, now on %g at %g Hz", wasOff, P(bandId(8, pOn)), P(bandId(8, pFreq))]); }
        // the band buttons
        press(@"band:10"); check("click band 11's button: it is the chosen band", chosen() == 10);
        press(@"band:3"); check("click band 4's button: band 4 is chosen", chosen() == 3);
        press(@"band:10");
        // the strip
        press(@"shape:3"); check("click the NOTCH shape: band 11 becomes a notch", P(bandId(10, pType)) == Notch, [NSString stringWithFormat:@"kind %g", P(bandId(10, pType))]);
        press(@"shape:2"); check("click the BELL shape: back to a bell", P(bandId(10, pType)) == Bell);
        press(@"solo"); check("click SOLO: band 11's solo stays on", P(bandId(10, pSolo)) == 1);
        { float g0 = P(bandId(10, pGain)); pull(@"gain", 30);
          check("drag the GAIN slider up: more gain", P(bandId(10, pGain)) > g0 + 3, [NSString stringWithFormat:@"%+.1f -> %+.1f", g0, P(bandId(10, pGain))]);
          press(@"gain", 2); check("double-click GAIN: back to 0", P(bandId(10, pGain)) == 0); }
        check("control: a still band (RANGE 0) is not dynamic", P(bandId(10, pRange)) == 0 && P(bandId(10, pDyn)) == 0);
        pull(@"range", -25); check("drag RANGE down: the band cuts when the sound gets loud (dynamic on)", P(bandId(10, pRange)) < -3 && P(bandId(10, pDyn)) == 1, [NSString stringWithFormat:@"range %+.1f dyn %g", P(bandId(10, pRange)), P(bandId(10, pDyn))]);
        { float t0 = P(bandId(10, pThr)); pull(@"thr", 20); check("drag THRESHOLD up", P(bandId(10, pThr)) > t0 + 3, [NSString stringWithFormat:@"%.1f -> %.1f", t0, P(bandId(10, pThr))]); }
        { float a0 = P(bandId(10, pAttack)); pull(@"attack", 40); check("drag ATTACK up: slower", P(bandId(10, pAttack)) > a0 * 1.5f, [NSString stringWithFormat:@"%.1f -> %.1f ms", a0, P(bandId(10, pAttack))]); }
        { float r0 = P(bandId(10, pRelease)); pull(@"release", -40); check("drag RELEASE down: faster", P(bandId(10, pRelease)) < r0 / 1.5f, [NSString stringWithFormat:@"%.0f -> %.0f ms", r0, P(bandId(10, pRelease))]); }
        press(@"side:1"); check("click EXTERNAL: band 11 listens to the side chain", P(bandId(10, pSideExt)) == 1);
        press(@"track"); check("click TRACK: band 11 follows the note", P(bandId(10, pTrack)) == 1);
        press(@"trackmul"); check("click × 1 under it: it follows the octave above (× 2)", (int)P(bandId(10, pTrackMul)) == 2);
        { float q0 = P(bandId(10, pQ)); pull(@"q", 30); check("drag Q up: narrower", P(bandId(10, pQ)) > q0 * 1.3f, [NSString stringWithFormat:@"%.2f -> %.2f", q0, P(bandId(10, pQ))]); }
        { float f0 = P(bandId(10, pFreq)); pull(@"freq", 20); check("drag FREQUENCY up: higher", P(bandId(10, pFreq)) > f0 * 1.5f, [NSString stringWithFormat:@"%.0f -> %.0f Hz", f0, P(bandId(10, pFreq))]); }
        S(bandId(10, pFreq), 400);
        run(20); pump(0.1); [v display]; shot(v, [pre stringByAppendingString:@"-2-strip-dynamic-track-side.png"]);
        press(@"on"); check("click ON: band 11 switches off", P(bandId(10, pOn)) == 0);
        press(@"on"); check("click it again: on", P(bandId(10, pOn)) == 1);
        // put band 11 back to a plain bell for the hold tests
        press(@"track"); press(@"side:0"); press(@"range", 2); press(@"solo");
        check("and TRACK, EXTERNAL, RANGE and SOLO back off", P(bandId(10, pTrack)) == 0 && P(bandId(10, pSideExt)) == 0 && P(bandId(10, pRange)) == 0 && P(bandId(10, pDyn)) == 0 && P(bandId(10, pSolo)) == 0);
        // the side meters' trims, dry / wet, power, the spectrum
        pull(@"intrim", 20); check("drag the INPUT trim up", P(gInTrim) > 3, [NSString stringWithFormat:@"%+.1f dB", P(gInTrim)]);
        pull(@"outtrim", -20); check("drag the OUTPUT trim down", P(gOutput) < -3, [NSString stringWithFormat:@"%+.1f dB", P(gOutput)]);
        press(@"intrim", 2); press(@"outtrim", 2); check("double-click both: back to 0", P(gInTrim) == 0 && P(gOutput) == 0);
        pull(@"mix", -40); check("drag DRY / WET down: more dry", P(gMix) < 80, [NSString stringWithFormat:@"%.0f%%", P(gMix)]);
        press(@"mix", 2); check("double-click it: all wet", P(gMix) == 100);
        press(@"spec:3"); check("SPECTRUM: BOTH", P(gSpectrum) == 3);
        press(@"spec:0"); check("SPECTRUM: OFF", P(gSpectrum) == 0);
        press(@"undo"); check("UNDO: the spectrum is back on BOTH", P(gSpectrum) == 3, [NSString stringWithFormat:@"%g", P(gSpectrum)]);
        press(@"redo"); check("REDO: OFF again", P(gSpectrum) == 0);
        press(@"undo"); press(@"undo"); check("UNDO twice: back where it started (POST)", P(gSpectrum) == 2, [NSString stringWithFormat:@"%g", P(gSpectrum)]);
        press(@"power"); check("POWER: off", P(gPower) == 0);
        settle(); shot(v, [pre stringByAppendingString:@"-3-power-off.png"]);
        press(@"power"); check("POWER: on again", P(gPower) == 1);
        // press and hold a marker: hear only what it touches
        S(bandId(10, pGain), 6); S(bandId(10, pQ), 2); run(20);
        down(X(400), Y(6), 1); run(40);
        Shared &sh = link->engine->shared;
        check("press and hold band 11: the plugin plays only its slice", sh.audMode.load() == 1 && sh.audBand.load() == 10 && sh.soloMix.load() > 0.99f, [NSString stringWithFormat:@"mode %d band %d mix %.2f", sh.audMode.load(), sh.audBand.load(), sh.soloMix.load()]);
        pump(0.15); [v display]; shot(v, [pre stringByAppendingString:@"-4-hold-band-11.png"]);
        up(X(400), Y(6), 1); run(40);
        check("let go: the whole sound comes back", sh.audMode.load() == 0 && sh.soloMix.load() == 0, [NSString stringWithFormat:@"mode %d mix %.2f", sh.audMode.load(), sh.soloMix.load()]);
        // the FROST drawer
        press(@"drawer"); check("FROST opens the drawer", [vv drawerOpen]);
        press(@"listen:1"); check("SOLO PLAYS: WHAT IT CHANGES", P(gListen) == ListenChange);
        press(@"chan:2"); check("band 11 works on the SIDES only", P(bandId(10, pChan)) == Side);
        settle(); shot(v, [pre stringByAppendingString:@"-5-drawer.png"]);
        press(@"chan:0"); press(@"listen:0");
        press(@"hold"); bool holdOff = P(gSoloHold) == 0;
        press(@"close"); check("✕ closes the drawer", ![vv drawerOpen]);
        down(X(400), Y(6), 1); run(20); bool quiet = sh.audMode.load() == 0; up(X(400), Y(6), 1);
        check("control: with HOLD TO HEAR off, pressing a band does not solo it", holdOff && quiet, [NSString stringWithFormat:@"hold %g, mode %d", P(gSoloHold), sh.audMode.load()]);
        press(@"drawer"); press(@"hold"); press(@"close");
        // the searchlight
        down(X(150), Y(-12), 1); run(30);
        check("press empty graph: the searchlight plays a slice around where you press", sh.audMode.load() == 2 && std::fabs(sh.audFreq.load() / 150 - 1) < 0.02 && sh.soloMix.load() > 0.99f, [NSString stringWithFormat:@"mode %d at %.0f Hz", sh.audMode.load(), sh.audFreq.load()]);
        drag(X(90), Y(-12)); run(10);
        check("drag it: it follows (90 Hz)", std::fabs(sh.audFreq.load() / 90 - 1) < 0.02, [NSString stringWithFormat:@"%.0f Hz", sh.audFreq.load()]);
        pump(0.15); [v display]; shot(v, [pre stringByAppendingString:@"-6-searchlight.png"]);
        up(X(90), Y(-12), 1); run(20); check("let go: it stops", sh.audMode.load() == 0);
        // option-click deletes; + adds; the drawer's switches
        click(X(9000), Y(-4), 1, NSEventModifierFlagOption); check("Option-click band 13 deletes it", P(bandId(12, pUsed)) == 0);
        press(@"add"); check("+ under the graph adds a band (13 again)", P(bandId(12, pUsed)) == 1 && chosen() == 12);
        press(@"undo"); check("UNDO takes it away again", P(bandId(12, pUsed)) == 0);
        press(@"drawer"); press(@"auto"); check("AUTO LEVEL: on", P(gAutoLevel) == 1);
        press(@"clean"); check("CLEAN MASTER: on", P(gClean) == 1);
        press(@"clean"); press(@"auto"); press(@"close");
        { float before[3] = {P(bandId(10, pFreq)), P(bandId(10, pGain)), P(gOutput)};
          click(895, 596); click(450, 20); click(30, 585); click(600, 395);
          check("control: clicks on the edges, the title and empty panel change nothing", before[0] == P(bandId(10, pFreq)) && before[1] == P(bandId(10, pGain)) && before[2] == P(gOutput) && P(bandId(12, pUsed)) == 0); }
        // the voice: a type shades its range; LEARN hears the singer's lowest and highest notes
        S(gVoice, 3); S(gVoiceLo, kVoiceLo[3]); S(gVoiceHi, kVoiceHi[3]);
        {   Feed save = f48; Feed noise; noise.fn = [](float *L, float *R, UInt32 n, double) { static std::mt19937 g(5); std::uniform_real_distribution<float> d(-0.2f, 0.2f); for (UInt32 i = 0; i < n; i++) L[i] = R[i] = d(g); };
            f48 = noise; press(@"learn"); for (int k = 0; k < 46; k++) { run(10); pump(0.1); }
            check("control: LEARN on noise hears no note and leaves the voice (TENOR) alone", (int)P(gVoice) == 3, [NSString stringWithFormat:@"voice %g", P(gVoice)]);
            Feed sing; sing.fn = [](float *L, float *R, UInt32 n, double t0) { static double ph = 0; for (UInt32 i = 0; i < n; i++) { double t = (t0 + i) / 48000.0, f = 196 * std::pow(330.0 / 196, 0.5 - 0.5 * std::cos(t * 1.4)); ph += 2 * M_PI * f / 48000; L[i] = R[i] = (float)(0.3 * std::sin(ph) + 0.1 * std::sin(2 * ph)); } };
            f48 = sing; f48.t = 0; press(@"learn"); for (int k = 0; k < 46; k++) { run(10); pump(0.1); }
            check("LEARN while a voice slides 196 - 330 Hz: the shaded range becomes about that", (int)P(gVoice) == 7 && P(gVoiceLo) > 150 && P(gVoiceLo) < 200 && P(gVoiceHi) > 300 && P(gVoiceHi) < 380,
                  [NSString stringWithFormat:@"voice %g, %.0f - %.0f Hz", P(gVoice), P(gVoiceLo), P(gVoiceHi)]);
            settle(); shot(v, [pre stringByAppendingString:@"-7-voice-learned.png"]);
            f48 = save; }
        // starting points from the window: the arrows load straight away
        int master = -1; for (int i = 0; i < kNumStarts; i++) if (!strcmp(kStarts[i].name, "MASTER POLISH")) master = i;
        pr.presetNumber = 0; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
        press(@"startL"); press(@"startR");     // (back on FLAT, as the window sees it)
        for (int i = 0; i < master; i++) press(@"startR");
        { AUPreset q{-1, nullptr}; UInt32 s2 = sizeof q; AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, &s2); if (q.presetName) CFRelease(q.presetName);
          check("step ▶ to MASTER POLISH: it loads", q.presetNumber == master && P(bandId(0, pUsed)) == 1 && P(bandId(kStarts[master].n, pUsed)) == 0, [NSString stringWithFormat:@"preset %d", (int)q.presetNumber]); }
        settle(); [v display]; shot(v, [pre stringByAppendingString:@"-8-master-polish.png"]);
        // FL's Old Telephone and Radio (2026-11-23): stepped to with the window's own arrows, then back to MASTER POLISH
        { int tel = startNamed("OLD TELEPHONE"), rad = startNamed("RADIO");
          check("OLD TELEPHONE and RADIO are starting points, one after the other", tel > master && rad == tel + 1, [NSString stringWithFormat:@"%d, %d", tel, rad]);
          for (int i = master; i < tel; i++) press(@"startR");
          AUPreset q{-1, nullptr}; UInt32 s2 = sizeof q; AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, &s2); if (q.presetName) CFRelease(q.presetName);
          check("step ▶ to OLD TELEPHONE: its six bands load, a -18 dB low shelf at 540 Hz first", q.presetNumber == tel && P(bandId(0, pType)) == LowShelf && std::fabs(P(bandId(0, pFreq)) - 540) < 1 && std::fabs(P(bandId(0, pGain)) + 18) < 0.01 && P(bandId(6, pUsed)) == 0,
                [NSString stringWithFormat:@"preset %d", (int)q.presetNumber]);
          settle(); [v display]; shot(v, [pre stringByAppendingString:@"-8b-old-telephone.png"]);
          press(@"startR");
          q = AUPreset{-1, nullptr}; s2 = sizeof q; AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, &s2); if (q.presetName) CFRelease(q.presetName);
          check("step ▶ to RADIO: its seven bands load, a -18 dB high shelf at 4277 Hz last", q.presetNumber == rad && P(bandId(6, pType)) == HighShelf && std::fabs(P(bandId(6, pFreq)) - 4277) < 1 && P(bandId(7, pUsed)) == 0,
                [NSString stringWithFormat:@"preset %d", (int)q.presetNumber]);
          settle(); [v display]; shot(v, [pre stringByAppendingString:@"-8c-radio.png"]);
          for (int i = rad; i > master; i--) press(@"startL"); }

        // ---------------- two Frost EQs see each other: a kick track and an 808 track
        Feed fk; fk.fn = [](float *L, float *R, UInt32 n, double t0) { for (UInt32 i = 0; i < n; i++) { double t = std::fmod((t0 + i) / 48000.0, 0.5); float x = 0.7f * std::exp(-t * 9) * std::sin(2 * M_PI * (60 + 90 * std::exp(-t * 40)) * t); L[i] = R[i] = x; } };
        Feed f8; f8.fn = [](float *L, float *R, UInt32 n, double t0) { for (UInt32 i = 0; i < n; i++) { double t = (t0 + i) / 48000.0; float x = 0.6f * std::sin(2 * M_PI * 55 * t) + 0.05f * std::sin(2 * M_PI * 110 * t); L[i] = R[i] = x; } };
        AudioUnit k808 = open(c, 48000, 2, &f8);
        AudioUnitSetParameter(k808, gThisIs, kAudioUnitScope_Global, 0, 2, 0);       // 808
        f48 = fk; press(@"startL"); for (int i = 1; i < master; i++) press(@"startL");   // back to FLAT
        S(gThisIs, 1);                                                                 // KICK
        for (int round = 0; round < 12; round++) { std::vector<float> q; for (int k = 0; k < 10; k++) { render(u, 512, q, &q); render(k808, 512, q, &q); } pump(0.08); }
        press(@"drawer"); press(@"cmpR"); run(4); pump(0.1); [v display];
        check("COMPARE WITH ▶ picks the 808 track (the other Frost EQ)", P(gCompare) == 2, [NSString stringWithFormat:@"compare %g", P(gCompare)]);
        for (int round = 0; round < 6; round++) { std::vector<float> q; for (int k = 0; k < 10; k++) { render(u, 512, q, &q); render(k808, 512, q, &q); } pump(0.08); }
        [v display]; shot(v, [pre stringByAppendingString:@"-9-808-helper-drawer.png"]);
        int usedBefore = 0; for (int k = 0; k < kMaxBands; k++) usedBefore += P(bandId(k, pUsed)) == 1;
        press(@"carve");
        int carved = -1, usedAfter = 0; for (int k = 0; k < kMaxBands; k++) if (P(bandId(k, pUsed)) == 1) { carved = k; usedAfter++; }
        check("CARVE ROOM adds a cut where they fight (a bell, below 0 dB, between 25 and 320 Hz)", usedAfter == usedBefore + 1 && P(bandId(carved, pType)) == Bell && P(bandId(carved, pGain)) < -2 && P(bandId(carved, pFreq)) > 25 && P(bandId(carved, pFreq)) < 320,
              carved >= 0 ? [NSString stringWithFormat:@"band %d at %.0f Hz %+.1f dB", carved + 1, P(bandId(carved, pFreq)), P(bandId(carved, pGain))] : @"no band");
        press(@"close");
        settle(); { std::vector<float> q; for (int k = 0; k < 10; k++) render(k808, 512, q, &q); } pump(0.1); [v display]; shot(v, [pre stringByAppendingString:@"-10-carved.png"]);
        AudioComponentInstanceDispose(k808); pump(0.4); run(10); pump(1.4); run(4); pump(0.1); [v display];
        shot(v, [pre stringByAppendingString:@"-11-808-gone.png"]);
        // set up like his second picture: band 4 at 3190.8 Hz, -5.9 dB, an alto voice shaded, the spectrum before the EQ
        f48.fn = beat; press(@"startR"); press(@"startL");
        S(gCompare, 0); S(gThisIs, 0); S(gVoice, 4); S(gVoiceLo, kVoiceLo[4]); S(gVoiceHi, kVoiceHi[4]); S(gSpectrum, 1);
        S(bandId(3, pFreq), 3190.8f); S(bandId(3, pGain), -5.9f); S(bandId(3, pQ), 1.0f); press(@"band:3");
        settle(); settle(); shot(v, [pre stringByAppendingString:@"-12-like-his-picture.png"]);
        printf("\n%d failed\n", fails);
        return fails ? 1 : 0;
    }
}
