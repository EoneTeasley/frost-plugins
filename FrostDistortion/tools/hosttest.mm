// Host test for the BUILT plugin, without installing it or opening FL: load the bundle, register its Audio Unit in
// this process only, and do what a host does — formats, latency, parameters, presets, render, save/restore, the
// window — then photograph the window and drive it like a mouse. Every check has a control that must read differently.
// Usage: hosttest <FrostDistortion.component> <out-dir>
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../au/fd_params.h"
#include "../au/DistScene.h"
#include "../../FrostSuite/kit/host_check.h"
#include <cmath>
#include <vector>

// the suite's host-check pieces (FrostSuite/kit/host_check.h): the ok/FAIL line and its counts, the input source and
// its render callback, the float format FL hands a plugin, the window photograph
using frost::hostcheck::check;
using frost::hostcheck::Src;
using frost::hostcheck::feed;
using frost::hostcheck::floatFormat;
using frost::hostcheck::shot;

// render `total` frames through the AU in blocks of 512; returns out[ch]
static std::vector<std::vector<float>> run(AudioUnit au, Src &src, UInt32 nOut, size_t total) {
    std::vector<std::vector<float>> out(nOut, std::vector<float>(total, 0));
    src.pos = 0;
    AudioTimeStamp ts{}; ts.mFlags = kAudioTimeStampSampleTimeValid;
    std::vector<float> buf[2]; for (auto &b : buf) b.resize(512);
    for (size_t p = 0; p < total; p += 512) {
        UInt32 n = (UInt32)std::min<size_t>(512, total - p);
        AudioBufferList *abl = (AudioBufferList *)alloca(sizeof(AudioBufferList) + sizeof(AudioBuffer));
        abl->mNumberBuffers = nOut;
        for (UInt32 c = 0; c < nOut; c++) { abl->mBuffers[c] = {1, n * 4, buf[c].data()}; }
        AudioUnitRenderActionFlags fl = 0; ts.mSampleTime = p;
        OSStatus r = AudioUnitRender(au, &fl, &ts, 0, n, abl);
        if (r) { printf("render error %d\n", (int)r); frost::hostcheck::fails()++; return out; }
        for (UInt32 c = 0; c < nOut; c++) memcpy(&out[c][p], abl->mBuffers[c].mData, n * 4);
        src.pos += n;
    }
    return out;
}

static AudioUnit open(AudioComponent c) { AudioUnit au = nullptr; AudioComponentInstanceNew(c, &au); return au; }

static Src sine(float amp, size_t n, double sr) {
    Src s; for (int c = 0; c < 2; c++) { s.x[c].resize(n); for (size_t i = 0; i < n; i++) s.x[c][i] = amp * sinf(2 * M_PI * (110 + 55 * c) * i / sr); }
    return s;
}
static void setSrc(AudioUnit au, AURenderCallbackStruct &cb) { AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb); }
static FdScope readScope(AudioUnit au) { FdScope s{}; UInt32 sz = sizeof s; AudioUnitGetProperty(au, kFdScopeProperty, kAudioUnitScope_Global, 0, &s, &sz); return s; }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) return 2;
        [NSApplication sharedApplication];
        NSString *dir = @(argv[2]);
        AudioComponentDescription d{kAudioUnitType_Effect, 'FDst', 'FrML', 0, 0};
        AudioComponent comp = frost::hostcheck::registerBundle(argv[1], CFSTR("DistortionAUFactory"), d, CFSTR("Frost: Frost Distortion (test)"));
        if (!comp) { printf("cannot load bundle or no DistortionAUFactory\n"); return 1; }
        const double sr = 48000; const int L = 39;

        // ---- parameters
        AudioUnit au = open(comp);
        check(au != nullptr, "opens");
        UInt32 sz = 0; Boolean w;
        AudioUnitGetPropertyInfo(au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, &w);
        check(sz / 4 == fdNumParams, "parameter count", sz / 4.0, fdNumParams);
        CFArrayRef names = nullptr; sz = sizeof names;
        AudioUnitGetProperty(au, kAudioUnitProperty_ParameterValueStrings, kAudioUnitScope_Global, fdMode, &names, &sz);
        check(names && CFArrayGetCount(names) == kFdModes, "MODE lists 12 names", names ? CFArrayGetCount(names) : 0);
        if (names) { char s[32]; CFStringGetCString((CFStringRef)CFArrayGetValueAtIndex(names, kFdModes - 1), s, 32, kCFStringEncodingUTF8);
            printf("      mode 11 is \"%s\"\n", s); CFRelease(names); }

        // ---- STARTING POINTS = factory presets
        CFArrayRef presets = nullptr; sz = sizeof presets;
        AudioUnitGetProperty(au, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &presets, &sz);
        check(presets && CFArrayGetCount(presets) == kFdPresetCount, "factory presets listed", presets ? CFArrayGetCount(presets) : 0, kFdPresetCount);
        if (presets) {
            const AUPreset *p1 = (const AUPreset *)CFArrayGetValueAtIndex(presets, 3);
            char nm[64] = ""; CFStringGetCString(p1->presetName, nm, 64, kCFStringEncodingUTF8);
            AudioUnitParameterValue before; AudioUnitGetParameter(au, fdMode, kAudioUnitScope_Global, 0, &before);
            AUPreset pick = *p1;
            AudioUnitSetProperty(au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pick, sizeof pick);
            bool same = true;
            for (int k = 0; k < fdNumParams; k++) { AudioUnitParameterValue v; AudioUnitGetParameter(au, k, kAudioUnitScope_Global, 0, &v); same &= std::fabs(v - kFdPresets[3].v[k]) < 1e-4; }
            char what[96]; snprintf(what, sizeof what, "picking preset \"%s\" sets every control (its MODE before)", nm);
            check(same && before != kFdPresets[3].v[fdMode] && !strcmp(nm, kFdPresets[3].name), what, before);
            CFRelease(presets);
        }
        for (int i = 0; i < fdNumParams; i++) AudioUnitSetParameter(au, i, kAudioUnitScope_Global, 0, kFdParams[i].def, 0);

        // ---- stereo render at 48 kHz
        AudioStreamBasicDescription f2 = floatFormat(sr, 2);
        AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f2, sizeof f2);
        AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f2, sizeof f2);
        Src src; size_t N = 48000;
        for (int c = 0; c < 2; c++) { src.x[c].resize(N); for (size_t i = 0; i < N; i++) src.x[c][i] = 0.5f * sinf(2 * M_PI * (220 + 110 * c) * i / sr); }
        AURenderCallbackStruct cb{feed, &src};
        setSrc(au, cb);
        check(AudioUnitInitialize(au) == noErr, "initializes stereo 48 kHz");
        Float64 lat = 0; sz = sizeof lat;
        AudioUnitGetProperty(au, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &lat, &sz);
        check(std::fabs(lat * sr - L) < 1e-6, "latency in samples", lat * sr, L);

        // CLEAN only: the output is the input 39 samples late, in both channels (control: not delayed)
        AudioUnitSetParameter(au, fdWet, kAudioUnitScope_Global, 0, 0, 0);
        AudioUnitSetParameter(au, fdDry, kAudioUnitScope_Global, 0, 100, 0);
        AudioUnitReset(au, kAudioUnitScope_Global, 0);
        auto o = run(au, src, 2, N);
        double e = 0, e0 = 0;
        for (int c = 0; c < 2; c++) for (size_t i = 2000; i < N; i++) {
            e = std::max(e, (double)std::fabs(o[c][i] - src.x[c][i - L])); e0 = std::max(e0, (double)std::fabs(o[c][i] - src.x[c][i])); }
        check(e < 1e-6 && e0 > 0.05, "CLEAN only = input 39 samples late, both channels (max error)", e, e0);

        // the waveform property: its BEFORE line is the input as heard (39 late), its AFTER line is what came out
        { FdScope sc = readScope(au);
          double eb = 0, ea = 0, eb0 = 0;
          for (int i = 0; i < kFdScopeN; i++) { size_t j = N - kFdScopeN + i;
              eb = std::max(eb, (double)std::fabs(sc.clean[i] - src.x[0][j - L])); eb0 = std::max(eb0, (double)std::fabs(sc.clean[i] - src.x[0][j]));
              ea = std::max(ea, (double)std::fabs(sc.out[i] - o[0][j])); }
          check(eb < 1e-6 && ea < 1e-6 && eb0 > 0.05, "waveform: BEFORE = input as heard, AFTER = the output, exact (max error; control not delayed)", std::max(eb, ea), eb0); }

        // full drive, every mode: finite, not silent, peak sane, level property moves
        AudioUnitSetParameter(au, fdWet, kAudioUnitScope_Global, 0, 100, 0);
        AudioUnitSetParameter(au, fdDry, kAudioUnitScope_Global, 0, 0, 0);
        AudioUnitSetParameter(au, fdDrive, kAudioUnitScope_Global, 0, 100, 0);
        for (int m = 0; m < kFdModes; m++) {
            AudioUnitSetParameter(au, fdMode, kAudioUnitScope_Global, 0, m, 0);
            AudioUnitReset(au, kAudioUnitScope_Global, 0);
            o = run(au, src, 2, 24000);
            double pk = 0, rms = 0; bool fin = true;
            for (int c = 0; c < 2; c++) for (size_t i = 4800; i < 24000; i++) { fin &= std::isfinite(o[c][i]); pk = std::max(pk, (double)std::fabs(o[c][i])); rms += o[c][i] * o[c][i]; }
            rms = std::sqrt(rms / (2 * 19200));
            Float32 lv = 0; sz = sizeof lv;
            AudioUnitGetProperty(au, kFdLevelProperty, kAudioUnitScope_Global, 0, &lv, &sz);
            char what[96]; snprintf(what, sizeof what, "%s full drive: finite, rms %.3f, level %.2f, peak", kFdModeNames[m], rms, lv);
            check(fin && rms > 0.05 && pk < 2.0 && lv > 0.05, what, pk);
        }
        // the shape knobs at full: still finite and sounding, in a lo-fi and an oversampled mode
        for (int m : {3, 11}) {
            AudioUnitSetParameter(au, fdMode, kAudioUnitScope_Global, 0, m, 0);
            AudioUnitSetParameter(au, fdBias, kAudioUnitScope_Global, 0, 100, 0);
            AudioUnitSetParameter(au, fdLows, kAudioUnitScope_Global, 0, 100, 0);
            AudioUnitSetParameter(au, fdHighCut, kAudioUnitScope_Global, 0, 100, 0);
            AudioUnitReset(au, kAudioUnitScope_Global, 0);
            o = run(au, src, 2, 24000);
            double rms = 0; bool fin = true;
            for (int c = 0; c < 2; c++) for (size_t i = 4800; i < 24000; i++) { fin &= std::isfinite(o[c][i]); rms += o[c][i] * o[c][i]; }
            rms = std::sqrt(rms / (2 * 19200));
            char what[96]; snprintf(what, sizeof what, "%s with BIAS, CLEAN LOWS and HIGH CUT at full: finite, rms", kFdModeNames[m]);
            check(fin && rms > 0.05, what, rms);
        }
        AudioUnitSetParameter(au, fdBias, kAudioUnitScope_Global, 0, 0, 0);
        AudioUnitSetParameter(au, fdLows, kAudioUnitScope_Global, 0, 0, 0);
        AudioUnitSetParameter(au, fdHighCut, kAudioUnitScope_Global, 0, 0, 0);

        // the CLIP count: a loud CLIP at +12 dB out with AUTO LEVEL off reaches full scale; a quiet default does not
        auto clipsDuring = [&](float amp, float drive, int mode, float outDb, bool autoLv, float *peakOut) {
            Src s = sine(amp, 24000, sr); AURenderCallbackStruct c2{feed, &s}; setSrc(au, c2);
            AudioUnitSetParameter(au, fdDrive, kAudioUnitScope_Global, 0, drive, 0);
            AudioUnitSetParameter(au, fdMode, kAudioUnitScope_Global, 0, mode, 0);
            AudioUnitSetParameter(au, fdOut, kAudioUnitScope_Global, 0, outDb, 0);
            AudioUnitSetParameter(au, fdAuto, kAudioUnitScope_Global, 0, autoLv ? 1 : 0, 0);
            AudioUnitReset(au, kAudioUnitScope_Global, 0);
            uint32_t c0 = readScope(au).clips;
            run(au, s, 2, 24000);
            FdScope sc = readScope(au); *peakOut = sc.peak;
            setSrc(au, cb);
            return (double)(sc.clips - c0);
        };
        float pkLoud = 0, pkQuiet = 0;
        double loud = clipsDuring(1.0f, 100, 3, 12, false, &pkLoud), quiet = clipsDuring(0.05f, 40, 0, 0, true, &pkQuiet);
        check(loud > 10 && quiet == 0 && pkLoud >= 1 && pkQuiet < 0.5f, "CLIP count: blocks at full scale, loud +12 dB (quiet default)", loud, quiet);
        { FdScope sc = readScope(au); check(sc.peak == 0, "the peak resets when the window reads it", sc.peak); }
        AudioUnitSetParameter(au, fdOut, kAudioUnitScope_Global, 0, 0, 0);
        AudioUnitSetParameter(au, fdAuto, kAudioUnitScope_Global, 0, 1, 0);

        // the level reads 0 after silence (control: it read > 0.05 above)
        { Src quiet0; quiet0.x[0].assign(48000, 0); quiet0.x[1].assign(48000, 0);
          AURenderCallbackStruct qcb{feed, &quiet0};
          setSrc(au, qcb);
          run(au, quiet0, 2, 48000);
          Float32 lv = 1; sz = sizeof lv; AudioUnitGetProperty(au, kFdLevelProperty, kAudioUnitScope_Global, 0, &lv, &sz);
          check(lv < 0.002f, "level after 1 s of silence is under the window's 0.002 still-gate (the picture stops shaking)", lv);
          setSrc(au, cb); }

        // save and restore: a fresh instance takes every control back
        AudioUnitSetParameter(au, fdDrive, kAudioUnitScope_Global, 0, 73, 0);
        AudioUnitSetParameter(au, fdTone, kAudioUnitScope_Global, 0, 21, 0);
        AudioUnitSetParameter(au, fdWet, kAudioUnitScope_Global, 0, 100, 0);
        AudioUnitSetParameter(au, fdDry, kAudioUnitScope_Global, 0, 0, 0);
        AudioUnitSetParameter(au, fdOut, kAudioUnitScope_Global, 0, -4.5f, 0);
        AudioUnitSetParameter(au, fdMode, kAudioUnitScope_Global, 0, 10, 0);
        AudioUnitSetParameter(au, fdAuto, kAudioUnitScope_Global, 0, 0, 0);
        AudioUnitSetParameter(au, fdBias, kAudioUnitScope_Global, 0, 33, 0);
        AudioUnitSetParameter(au, fdLows, kAudioUnitScope_Global, 0, 12, 0);
        AudioUnitSetParameter(au, fdHighCut, kAudioUnitScope_Global, 0, 44, 0);
        CFPropertyListRef pl = nullptr; sz = sizeof pl;
        AudioUnitGetProperty(au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &pl, &sz);
        AudioUnit au2 = open(comp);
        AudioUnitParameterValue v0; AudioUnitGetParameter(au2, fdDrive, kAudioUnitScope_Global, 0, &v0);
        AudioUnitSetProperty(au2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &pl, sizeof pl);
        float want[fdNumParams] = {73, 21, 100, 0, -4.5f, 10, 0, 33, 12, 44}; bool same = true;
        for (int i = 0; i < fdNumParams; i++) { AudioUnitParameterValue v; AudioUnitGetParameter(au2, i, kAudioUnitScope_Global, 0, &v); same &= std::fabs(v - want[i]) < 1e-4; }
        check(same && v0 == 40, "saved state restores all 10 controls into a new instance (its drive before restore)", v0);
        if (pl) CFRelease(pl);
        AudioComponentInstanceDispose(au2);

        // ---- mono in, stereo out: both outputs carry the one input (CLEAN only, so it must be exact)
        AudioUnit am = open(comp);
        AudioStreamBasicDescription f1 = floatFormat(sr, 1);
        AudioUnitSetProperty(am, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f1, sizeof f1);
        AudioUnitSetProperty(am, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f2, sizeof f2);
        setSrc(am, cb);
        check(AudioUnitInitialize(am) == noErr, "initializes mono in, stereo out");
        AudioUnitSetParameter(am, fdWet, kAudioUnitScope_Global, 0, 0, 0);
        AudioUnitSetParameter(am, fdDry, kAudioUnitScope_Global, 0, 100, 0);
        AudioUnitReset(am, kAudioUnitScope_Global, 0);
        o = run(am, src, 2, N);
        e = 0; e0 = 0;
        for (size_t i = 2000; i < N; i++) { e = std::max(e, (double)std::fabs(o[1][i] - src.x[0][i - L])); e0 = std::max(e0, (double)std::fabs(o[1][i] - src.x[1][i - L])); }
        check(e < 1e-6 && e0 > 0.05, "mono in: the right output is the one input (control: the unused 2nd source)", e, e0);
        AudioComponentInstanceDispose(am);

        // ---- the window, opened the way a host opens it
        AudioUnitCocoaViewInfo info; sz = sizeof info;
        check(AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz) == noErr, "has a window (CocoaUI)");
        NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation];
        Class fc = [vb classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
        check(fc != nil, "view factory class found");
        NSView *v = [[fc new] uiViewForAudioUnit:au withSize:NSZeroSize];
        check(v.bounds.size.width == fdscene::kW && v.bounds.size.height == fdscene::kH, "window size", v.bounds.size.width, v.bounds.size.height);
        NSWindow *win = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        win.contentView = v;
        auto S = [&](int id, float x) { AudioUnitSetParameter(au, id, kAudioUnitScope_Global, 0, x, 0); };
        auto P = [&](int id) { AudioUnitParameterValue x; AudioUnitGetParameter(au, id, kAudioUnitScope_Global, 0, &x); return x; };
        auto tick = [&]() { usleep(33000); [v performSelector:@selector(tick)]; };   // ~30 a second, as live
        for (int i = 0; i < fdNumParams; i++) S(i, kFdParams[i].def);
        shot(v, [dir stringByAppendingPathComponent:@"window-default.png"]);   // silent: no wave yet
        // playing: a 110 Hz note through TUBE at 60 %, the window reads it the way it does live
        { Src s = sine(0.4f, 24000, sr); AURenderCallbackStruct c2{feed, &s}; setSrc(au, c2);
          S(fdDrive, 60); S(fdMode, 1); AudioUnitReset(au, kAudioUnitScope_Global, 0);
          for (int k = 0; k < 6; k++) { run(au, s, 2, 4096); tick(); }
          shot(v, [dir stringByAppendingPathComponent:@"window-playing-tube.png"]);
          // a loud CLIP at +12 dB, AUTO LEVEL off: the CLIP light lights
          Src s2 = sine(1.0f, 24000, sr); AURenderCallbackStruct c3{feed, &s2}; setSrc(au, c3);
          S(fdDrive, 90); S(fdMode, 3); S(fdOut, 12); S(fdAuto, 0);
          run(au, s2, 2, 4096); tick(); run(au, s2, 2, 4096); tick();
          shot(v, [dir stringByAppendingPathComponent:@"window-clipping.png"]);
          // a STARTING POINT with every shape knob in use
          for (int k = 0; k < fdNumParams; k++) S(k, kFdPresets[7].v[k]);   // BROKEN SPEAKER
          Src s3 = sine(0.4f, 24000, sr); AURenderCallbackStruct c4{feed, &s3}; setSrc(au, c4);
          for (int k = 0; k < 40; k++) { run(au, s3, 2, 2048); tick(); }   // let the CLIP light fade
          shot(v, [dir stringByAppendingPathComponent:@"window-broken-speaker.png"]);
          for (int k = 0; k < fdNumParams; k++) S(k, kFdPresets[10].v[k]);   // LO-FI SAMPLER (CRUSH)
          for (int k = 0; k < 4; k++) { run(au, s3, 2, 2048); tick(); }
          shot(v, [dir stringByAppendingPathComponent:@"window-lofi-crush.png"]);
          for (int k = 0; k < fdNumParams; k++) S(k, kFdPresets[8].v[k]);   // SYNTH FOLD
          for (int k = 0; k < 4; k++) { run(au, s3, 2, 2048); tick(); }
          shot(v, [dir stringByAppendingPathComponent:@"window-synth-fold.png"]);
          setSrc(au, cb); }
        // drawing cost per mode at full drive, with the shape knobs on
        S(fdDrive, 100); S(fdBias, 50); S(fdLows, 50); S(fdHighCut, 50);
        double worst = 0;
        for (int m = 0; m < kFdModes; m++) {
            S(fdMode, m);
            double t0 = CACurrentMediaTime();
            for (int k = 0; k < 10; k++) { [v setNeedsDisplayInRect:NSMakeRect(0, 0, fdscene::kW, fdscene::kPanelY)]; [v displayIfNeeded]; }
            double ms = (CACurrentMediaTime() - t0) * 100; worst = std::max(worst, ms);
            printf("      draw %s (a live frame: picture + waveform): %.1f ms\n", kFdModeNames[m], ms);
        }
        printf("      worst %.1f ms\n", worst);
        S(fdBias, 0); S(fdLows, 0); S(fdHighCut, 0); S(fdMode, 0);
        { double t0 = CACurrentMediaTime(); for (int k = 0; k < 10; k++) { [v setNeedsDisplay:YES]; [v displayIfNeeded]; }
          printf("      draw Soft, shape knobs off: %.1f ms a frame\n", (CACurrentMediaTime() - t0) * 100); }
        { fdscene::State st; st.drive = 1; double t0 = CACurrentMediaTime(); NSBitmapImageRep *rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
          NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep]; CGContextRef cg = gc.CGContext;
          CGContextTranslateCTM(cg, 0, v.bounds.size.height); CGContextScaleCTM(cg, 1, -1);
          for (int k = 0; k < 10; k++) fdscene::drawScope(cg, st);
          double t1 = CACurrentMediaTime(); for (int k = 0; k < 10; k++) fdscene::drawPanel(cg, st);
          double t2 = CACurrentMediaTime(); fdscene::Pictures pics; fdscene::Buf bb; bb.make(520, 400); for (int k = 0; k < 10; k++) fdscene::wreck(bb, pics, st, 1);
          double t3 = CACurrentMediaTime();
          printf("      alone: waveform strip %.1f ms, panel %.1f ms, picture effects (no art) %.1f ms (backing %.0fx)\n", (t1 - t0) * 100, (t2 - t1) * 100, (t3 - t2) * 100, rep.pixelsWide / v.bounds.size.width); }

        // mouse
        auto ev = [&](NSEventType t, CGFloat x, CGFloat y, NSInteger clicks, NSEventModifierFlags mods = 0) {
            NSPoint wp = [v convertPoint:NSMakePoint(x, y) toView:nil];
            return [NSEvent mouseEventWithType:t location:wp modifierFlags:mods timestamp:0 windowNumber:win.windowNumber
                                       context:nil eventNumber:0 clickCount:clicks pressure:1];
        };
        auto click = [&](CGFloat x, CGFloat y, int n) { frost::hostcheck::click(v, NSMakePoint(x, y), 0, n); };
        for (int i = 0; i < fdNumParams; i++) S(i, kFdParams[i].def);
        bool modesOk = true; int seen = 0;
        for (int slot = fdscene::kModeCount - 1; slot >= 0; slot--) { CGRect r = fdscene::Layout::modeButton(slot); click(CGRectGetMidX(r), CGRectGetMidY(r), 1);
            modesOk &= (int)P(fdMode) == fdscene::kSlot[slot]; seen |= 1 << (int)P(fdMode); }
        check(modesOk && seen == (1 << kFdModes) - 1, "clicking each of the 12 pads picks its mode, every mode reachable");
        CGRect sw = fdscene::Layout::autoSwitch();
        click(CGRectGetMidX(sw), CGRectGetMidY(sw), 1);
        check(P(fdAuto) == 0, "click AUTO LEVEL: on -> off", P(fdAuto));
        click(CGRectGetMidX(sw), CGRectGetMidY(sw), 1);
        check(P(fdAuto) == 1, "click AUTO LEVEL again: -> on", P(fdAuto));
        auto dragUp = [&](CGPoint c, int k, const char *name) {
            float before = P(k);
            [v mouseDown:ev(NSEventTypeLeftMouseDown, c.x, c.y, 1)];
            [v mouseDragged:ev(NSEventTypeLeftMouseDragged, c.x, c.y - 22, 1)];
            [v mouseUp:ev(NSEventTypeLeftMouseUp, c.x, c.y - 22, 1)];
            float span = kFdParams[k].max - kFdParams[k].min, want = std::fmin(kFdParams[k].max, before + span * 0.1f);
            char what[80]; snprintf(what, sizeof what, "drag %s up 22 px: %g ->", name, before);
            check(std::fabs(P(k) - want) < 0.01f * span, what, P(k));
        };
        for (int k = 0; k < fdscene::kKnobCount; k++) dragUp(fdscene::Layout::knob(k), k, fdscene::kKnobName[k]);
        for (int j = 0; j < fdscene::kSmallCount; j++) dragUp(fdscene::Layout::smallKnob(j), fdBias + j, fdscene::kSmallName[j]);
        click(fdscene::Layout::knob(0).x, fdscene::Layout::knob(0).y, 2);
        check(P(fdDrive) == 40, "double-click DRIVE: back to its default 40", P(fdDrive));
        // STARTING POINT arrows: from the defaults, NEXT goes to the second preset, PREV back
        for (int i = 0; i < fdNumParams; i++) S(i, kFdParams[i].def);
        CGRect nx = fdscene::Layout::presetNext(), pv = fdscene::Layout::presetPrev();
        click(CGRectGetMidX(nx), CGRectGetMidY(nx), 1);
        bool at1 = true; for (int k = 0; k < fdNumParams; k++) at1 &= std::fabs(P(k) - kFdPresets[1].v[k]) < 1e-4;
        check(at1, "STARTING POINT next: FROST DEFAULT -> 808 GRIT (its CLEAN LOWS)", P(fdLows));
        click(CGRectGetMidX(pv), CGRectGetMidY(pv), 1); click(CGRectGetMidX(pv), CGRectGetMidY(pv), 1);
        bool atLast = true; for (int k = 0; k < fdNumParams; k++) atLast &= std::fabs(P(k) - kFdPresets[kFdPresetCount - 1].v[k]) < 1e-4;
        check(atLast, "STARTING POINT prev twice: wraps round to the last (8-BIT, its MODE)", P(fdMode));
        float before[fdNumParams]; for (int k = 0; k < fdNumParams; k++) before[k] = P(k);
        click(130, 260, 1); click(500, 200, 1); click(300, fdscene::kScopeY + 44, 1); click(390, fdscene::kPanelY + 30, 1); click(760, fdscene::kH - 10, 1);
        bool still = true; for (int k = 0; k < fdNumParams; k++) still &= before[k] == P(k);
        check(still, "control: clicks on the pictures, the waveform and empty panel change nothing");
        AudioComponentInstanceDispose(au);
        printf("\n%d ok, %d failed\n", frost::hostcheck::oks(), frost::hostcheck::fails());
    }
    return frost::hostcheck::fails() ? 1 : 0;
}
