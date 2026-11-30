// Host test for the BUILT Frost Room, without installing it or opening FL: load the bundle, register its Audio Unit in
// this process only, and do what a host does (formats, latency, parameters, presets, render, save/restore, the window),
// then photograph the window in several rooms and drive it like a mouse. Every check has a control that reads differently.
// Build: clang++ -std=c++17 -O2 -fobjc-arc -arch arm64 -I src -I au tools/hosttest.mm -framework AudioToolbox
//        -framework AudioUnit -framework AppKit -framework CoreAudio -framework QuartzCore -o tools/hosttest
// Run:   tools/hosttest au/build/FrostRoom.component renders/window
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <QuartzCore/QuartzCore.h>
#include <objc/message.h>
#include "fr_params.h"
#include "RoomLayout.h"
#include "../../FrostSuite/kit/host_check.h"
#include <cmath>
#include <vector>

// the suite's one check line + counters, input source and float format (FrostSuite/kit/host_check.h; the copies this
// file carried before 2026-11-22 are in attic/hosttest.mm)
using frost::hostcheck::check;
using frost::hostcheck::Src;
using frost::hostcheck::feed;
using frost::hostcheck::floatFormat;
static std::vector<std::vector<float>> run(AudioUnit au, Src &src, UInt32 nOut, size_t total, bool rewind = true) {
    std::vector<std::vector<float>> out(nOut, std::vector<float>(total, 0));
    if (rewind) src.pos = 0;
    static double sampleTime = 0;
    AudioTimeStamp ts{}; ts.mFlags = kAudioTimeStampSampleTimeValid;
    std::vector<float> buf[2]; for (auto &b : buf) b.resize(512);
    for (size_t p = 0; p < total; p += 512) {
        UInt32 n = (UInt32)std::min<size_t>(512, total - p);
        AudioBufferList *abl = (AudioBufferList *)alloca(sizeof(AudioBufferList) + sizeof(AudioBuffer));
        abl->mNumberBuffers = nOut;
        for (UInt32 c = 0; c < nOut; c++) abl->mBuffers[c] = {1, n * 4, buf[c].data()};
        AudioUnitRenderActionFlags fl = 0; ts.mSampleTime = sampleTime; sampleTime += n;
        OSStatus r = AudioUnitRender(au, &fl, &ts, 0, n, abl);
        if (r) { printf("render error %d\n", (int)r); frost::hostcheck::fails()++; return out; }
        for (UInt32 c = 0; c < nOut; c++) memcpy(&out[c][p], abl->mBuffers[c].mData, n * 4);
        src.pos += n;
    }
    return out;
}
using frost::hostcheck::shot;   // the suite's one window photograph (2x, PNG)
// a beat-ish test sound: a kick every half second, a chord, a hat
static Src beat(size_t n, double sr) {
    Src s; for (int c = 0; c < 2; c++) s.x[c].resize(n);
    for (size_t i = 0; i < n; i++) {
        double t = i / sr, tb = fmod(t, 0.5), th = fmod(t, 0.125);
        float k = 0.6f * expf(-tb * 18) * sinf(2 * M_PI * (50 + 120 * expf(-tb * 30)) * tb);
        float ch = 0.08f * (sinf(2 * M_PI * 261.6 * t) + sinf(2 * M_PI * 329.6 * t) + sinf(2 * M_PI * 392 * t));
        float h = 0.05f * expf(-th * 60) * ((rand() / (float)RAND_MAX) * 2 - 1);
        s.x[0][i] = k + ch + h; s.x[1][i] = k + ch * 0.9f - h;
    }
    return s;
}
static AudioUnit open(AudioComponent c) { AudioUnit au = nullptr; AudioComponentInstanceNew(c, &au); return au; }
static void setSrc(AudioUnit au, AURenderCallbackStruct &cb) { AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb); }

int main(int argc, char **argv) {
    @autoreleasepool {
        setvbuf(stdout, nullptr, _IONBF, 0);
        if (argc < 3) return 2;
        [NSApplication sharedApplication];
        NSString *dir = @(argv[2]);
        [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
        AudioComponentDescription d{kAudioUnitType_Effect, 'FRom', 'FrML', 0, 0};
        AudioComponent comp = frost::hostcheck::registerBundle(argv[1], CFSTR("RoomAUFactory"), d, CFSTR("Frost: Frost Room (test)"));
        if (!comp) { printf("cannot load bundle or its RoomAUFactory\n"); return 1; }
        const double sr = 48000; const int L = froom::Engine::latencyFor(sr);

        AudioUnit au = open(comp);
        check(au != nullptr, "opens");
        UInt32 sz = 0; Boolean w;
        AudioUnitGetPropertyInfo(au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, &w);
        check(sz / 4 == frNumParams, "control count", sz / 4.0, frNumParams);
        int lists[3][2] = {{frTv, froom::kTVs}, {frCon, froom::kConsoles}, {frPl, froom::kPlayers}};
        for (auto &l : lists) {
            CFArrayRef names = nullptr; sz = sizeof names;
            AudioUnitGetProperty(au, kAudioUnitProperty_ParameterValueStrings, kAudioUnitScope_Global, l[0], &names, &sz);
            char last[40] = ""; if (names) CFStringGetCString((CFStringRef)CFArrayGetValueAtIndex(names, CFArrayGetCount(names) - 1), last, 40, kCFStringEncodingUTF8);
            char what[96]; snprintf(what, sizeof what, "%s lists its names (last \"%s\")", kFrParams[l[0]].name, last);
            check(names && CFArrayGetCount(names) == l[1], what, names ? CFArrayGetCount(names) : 0, l[1]);
            if (names) CFRelease(names);
        }
        CFArrayRef presets = nullptr; sz = sizeof presets;
        AudioUnitGetProperty(au, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &presets, &sz);
        check(presets && CFArrayGetCount(presets) == kFrPresetCount, "starting points listed", presets ? CFArrayGetCount(presets) : 0, kFrPresetCount);
        if (presets) {
            AUPreset pick = *(const AUPreset *)CFArrayGetValueAtIndex(presets, 6);
            AudioUnitParameterValue before; AudioUnitGetParameter(au, frPlOn, kAudioUnitScope_Global, 0, &before);
            AudioUnitSetProperty(au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pick, sizeof pick);
            bool same = true;
            for (int k = 0; k < frNumParams; k++) { AudioUnitParameterValue v; AudioUnitGetParameter(au, k, kAudioUnitScope_Global, 0, &v); same &= std::fabs(v - kFrPresets[6].v[k]) < 1e-4; }
            check(same && before == 0, "picking OLD RECORD sets every control (the player was off before)", before);
            CFRelease(presets);
        }
        for (int i = 0; i < frNumParams; i++) AudioUnitSetParameter(au, i, kAudioUnitScope_Global, 0, kFrParams[i].def, 0);

        AudioStreamBasicDescription f2 = floatFormat(sr, 2);
        AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f2, sizeof f2);
        AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f2, sizeof f2);
        size_t N = 96000; Src src = beat(N, sr);
        AURenderCallbackStruct cb{feed, &src}; setSrc(au, cb);
        check(AudioUnitInitialize(au) == noErr, "initializes stereo 48 kHz");
        Float64 lat = 0; sz = sizeof lat;
        AudioUnitGetProperty(au, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &lat, &sz);
        check(std::fabs(lat * sr - L) < 1e-6 && L > 0, "latency told to the host, in samples", lat * sr, L);
        auto S = [&](int id, float x) { AudioUnitSetParameter(au, id, kAudioUnitScope_Global, 0, x, 0); };
        auto P = [&](int id) { AudioUnitParameterValue x; AudioUnitGetParameter(au, id, kAudioUnitScope_Global, 0, &x); return x; };

        // MIX 0: the untouched sound, exactly, late by the latency (control: not delayed)
        S(frMix, 0); AudioUnitReset(au, kAudioUnitScope_Global, 0);
        auto o = run(au, src, 2, N);
        double e = 0, e0 = 0;
        for (int c = 0; c < 2; c++) for (size_t i = 4000; i < N; i++) {
            e = std::max(e, (double)std::fabs(o[c][i] - src.x[c][i - L])); e0 = std::max(e0, (double)std::fabs(o[c][i] - src.x[c][i])); }
        check(e < 1e-6 && e0 > 0.05, "MIX 0 = the input, late by the latency, both channels (max error)", e, e0);
        S(frMix, 100);

        // every TV with every console, the player on: finite, sounding, under +6 dB, the level and the TV picture move
        S(frPlOn, 1);
        bool allOk = true; double worstPk = 0, minRms = 1;
        for (int tv = 0; tv < froom::kTVs; tv++) for (int con = 0; con < froom::kConsoles; con++) {
            S(frTv, tv); S(frCon, con); S(frPl, (tv + con) % 3); AudioUnitReset(au, kAudioUnitScope_Global, 0);
            o = run(au, src, 2, 24000);
            double pk = 0, rms = 0; bool fin = true;
            for (int c = 0; c < 2; c++) for (size_t i = 4800; i < 24000; i++) { fin &= std::isfinite(o[c][i]); pk = std::max(pk, (double)std::fabs(o[c][i])); rms += o[c][i] * o[c][i]; }
            rms = std::sqrt(rms / (2 * 19200));
            Float32 lv = 0; sz = sizeof lv; AudioUnitGetProperty(au, kFrLevelProperty, kAudioUnitScope_Global, 0, &lv, &sz);
            FrScope sc{}; sz = sizeof sc; AudioUnitGetProperty(au, kFrScopeProperty, kAudioUnitScope_Global, 0, &sc, &sz);
            double se = 0; for (float x : sc.s) se += x * x;
            // the Old Telephone is FL's phone-line curve: this beat is mostly a kick and a chord under 400 Hz, which that
            // curve takes down 22 - 41 dB, so through the phone it is quiet but still plays (silence reads under 0.0001)
            double floor = tv == 6 ? 0.004 : 0.01;
            bool ok = fin && rms > floor && pk < 2.0 && lv > floor && se > floor;
            if (!ok) printf("      %s + %s: rms %.3f peak %.3f level %.3f scope %.3f\n", froom::kTVNames[tv], froom::kConsoleNames[con], rms, pk, lv, se);
            allOk &= ok; worstPk = std::max(worstPk, pk); minRms = std::min(minRms, rms);
        }
        check(allOk, ("all " + std::to_string(froom::kTVs * froom::kConsoles) + " TV x console rooms (player on): finite, sounding, level + TV picture fed; worst peak").c_str(), worstPk);
        printf("      quietest rms %.3f\n", minRms);
        { Src q; q.x[0].assign(48000 * 3, 0); q.x[1].assign(48000 * 3, 0); AURenderCallbackStruct qcb{feed, &q}; setSrc(au, qcb);
          run(au, q, 2, 48000 * 3);
          Float32 lv = 1; sz = sizeof lv; AudioUnitGetProperty(au, kFrLevelProperty, kAudioUnitScope_Global, 0, &lv, &sz);
          check(lv < 0.002f, "level after 3 s of silence is under the window's still-gate", lv);
          setSrc(au, cb); }

        // save and restore
        float want[frNumParams] = {0, 2, 37, 1, 6, 81, 1, 1, 66, 72, -3.5f};
        for (int i = 0; i < frNumParams; i++) S(i, want[i]);
        CFPropertyListRef pl = nullptr; sz = sizeof pl;
        AudioUnitGetProperty(au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &pl, &sz);
        AudioUnit au2 = open(comp);
        AudioUnitParameterValue v0; AudioUnitGetParameter(au2, frWear, kAudioUnitScope_Global, 0, &v0);
        AudioUnitSetProperty(au2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &pl, sizeof pl);
        bool same = true;
        for (int i = 0; i < frNumParams; i++) { AudioUnitParameterValue v; AudioUnitGetParameter(au2, i, kAudioUnitScope_Global, 0, &v); same &= std::fabs(v - want[i]) < 1e-4; }
        check(same && v0 == 40, "saved state restores all 11 controls into a new instance (its WEAR before restore)", v0);
        if (pl) CFRelease(pl);
        AudioComponentInstanceDispose(au2);

        // mono in, stereo out
        { AudioUnit am = open(comp);
          AudioStreamBasicDescription f1 = floatFormat(sr, 1);
          AudioUnitSetProperty(am, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f1, sizeof f1);
          AudioUnitSetProperty(am, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f2, sizeof f2);
          setSrc(am, cb);
          check(AudioUnitInitialize(am) == noErr, "initializes mono in, stereo out");
          AudioUnitSetParameter(am, frMix, kAudioUnitScope_Global, 0, 0, 0); AudioUnitReset(am, kAudioUnitScope_Global, 0);
          o = run(am, src, 2, N);
          e = 0; e0 = 0;
          for (size_t i = 4000; i < N; i++) { e = std::max(e, (double)std::fabs(o[1][i] - src.x[0][i - L])); e0 = std::max(e0, (double)std::fabs(o[1][i] - src.x[1][i - L])); }
          check(e < 1e-6 && e0 > 0.01, "mono in: the right output is the one input (control: the unused 2nd source)", e, e0);
          AudioComponentInstanceDispose(am); }

        // ---- the window
        AudioUnitCocoaViewInfo info; sz = sizeof info;
        check(AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz) == noErr, "has a window (CocoaUI)");
        NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation];
        Class fc = [vb classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
        check(fc != nil, "view factory class found");
        NSView *v = [[fc new] uiViewForAudioUnit:au withSize:NSZeroSize];
        check(v.bounds.size.width == kRoomW && v.bounds.size.height == kRoomH, "window size", v.bounds.size.width, v.bounds.size.height);
        NSWindow *win = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        win.contentView = v;
        auto tick = [&]() { usleep(33000); [v performSelector:@selector(tick)]; };
        auto play = [&](int ticks) { for (int k = 0; k < ticks; k++) { run(au, src, 2, 1600, false); if (src.pos > N - 2000) src.pos = 0; tick(); } };
        auto room = [&](int tvOn, int tv, int conOn, int con, int plOn, int pl) {
            for (int i = 0; i < frNumParams; i++) S(i, kFrParams[i].def);
            S(frTvOn, tvOn); S(frTv, tv); S(frConOn, conOn); S(frCon, con); S(frPlOn, plOn); S(frPl, pl);
        };
        room(1, 3, 1, 5, 0, 0);
        shot(v, [dir stringByAppendingPathComponent:@"window-default-silent.png"]);
        src.pos = 0; play(20); shot(v, [dir stringByAppendingPathComponent:@"window-crt-gamecube-playing.png"]);
        room(1, 2, 1, 0, 0, 0); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-arcade-nes.png"]);
        room(1, 0, 1, 1, 1, 1); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-bw-gameboy-mixtape.png"]);
        room(1, 1, 1, 2, 1, 0); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-wood-snes-vinyl.png"]);
        room(1, 4, 1, 7, 1, 2); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-flat-seriesx-cd.png"]);
        room(1, 5, 0, 3, 1, 0); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-laptop-noconsole-vinyl.png"]);
        room(1, 6, 0, 5, 0, 0); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-old-telephone.png"]);
        room(1, 7, 0, 5, 0, 0); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-radio-playing.png"]);
        room(0, 7, 0, 5, 0, 0); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-radio-off.png"]);
        room(0, 3, 0, 4, 0, 1); play(15); shot(v, [dir stringByAppendingPathComponent:@"window-all-off.png"]);

        // draw cost of a live frame (TV area + turning record), and of a whole window
        room(1, 3, 1, 5, 1, 0); play(3);
        { double t0 = CACurrentMediaTime();
          for (int k = 0; k < 20; k++) { [v performSelector:@selector(tick)]; [v displayIfNeeded]; }
          printf("      draw a live frame (TV + record turning): %.1f ms\n", (CACurrentMediaTime() - t0) * 50);
          t0 = CACurrentMediaTime();
          for (int k = 0; k < 10; k++) { [v setNeedsDisplay:YES]; [v displayIfNeeded]; }
          printf("      draw the whole window: %.1f ms\n", (CACurrentMediaTime() - t0) * 100); }

        // ---- mouse
        auto ev = [&](NSEventType t, CGFloat x, CGFloat y, NSInteger clicks) {
            NSPoint wp = [v convertPoint:NSMakePoint(x, y) toView:nil];
            return [NSEvent mouseEventWithType:t location:wp modifierFlags:0 timestamp:0 windowNumber:win.windowNumber context:nil eventNumber:0 clickCount:clicks pressure:1];
        };
        auto click = [&](CGFloat x, CGFloat y, int n = 1) { frost::hostcheck::click(v, NSMakePoint(x, y), 0, n); };
        auto arrow = [&](int slot, int dir) { return ((CGRect(*)(id, SEL, int, int))objc_msgSend)(v, @selector(arrow:dir:), slot, dir); };
        auto slider = [&](int i) { return ((CGRect(*)(id, SEL, int))objc_msgSend)(v, @selector(sliderRect:), i); };
        room(1, 3, 1, 5, 0, 0);
        const CGFloat *q = kTVScreen[3];
        click((q[0] + q[4]) / 2, (q[1] + q[5]) / 2);
        check(P(frTvOn) == 0, "click the TV's screen: on -> off", P(frTvOn));
        click((q[0] + q[4]) / 2, (q[1] + q[5]) / 2);
        check(P(frTvOn) == 1, "click it again: -> on", P(frTvOn));
        click(kConLed[5][0], kConLed[5][1]);
        check(P(frConOn) == 0, "click the GameCube: on -> off", P(frConOn));
        { const CGFloat *h = kPlHit[0]; click((h[0] + h[2]) / 2, (h[1] + h[3]) / 2); }
        check(P(frPlOn) == 1, "click the record player: off -> on", P(frPlOn));
        bool seen[froom::kTVs] = {}; bool stepOk = true;
        for (int k = 0; k < froom::kTVs; k++) { float b4 = P(frTv); CGRect r = arrow(1, 1); click(CGRectGetMidX(r), CGRectGetMidY(r));
            stepOk &= (int)P(frTv) == ((int)b4 + 1) % froom::kTVs; seen[(int)P(frTv)] = true; }
        bool all = true; for (bool s : seen) all &= s;
        check(stepOk && all && P(frTv) == 3, ("the TV's right arrow steps through all " + std::to_string(froom::kTVs) + " TVs and wraps back to the CRT").c_str(), P(frTv));
        { CGRect r = arrow(1, -1); click(CGRectGetMidX(r), CGRectGetMidY(r)); }
        check(P(frTv) == 2, "the TV's left arrow: CRT -> arcade cabinet", P(frTv));
        { CGRect r = arrow(0, -1); click(CGRectGetMidX(r), CGRectGetMidY(r)); click(CGRectGetMidX(r), CGRectGetMidY(r)); }
        check(P(frCon) == 3, "the console's left arrow twice: GameCube -> N64 -> PS1", P(frCon));
        { CGRect r = arrow(2, 1); click(CGRectGetMidX(r), CGRectGetMidY(r)); }
        check(P(frPl) == 1, "the player's right arrow: vinyl -> mixtape", P(frPl));
        { CGRect r = arrow(2, -1); click(CGRectGetMidX(r), CGRectGetMidY(r)); click(CGRectGetMidX(r), CGRectGetMidY(r)); }
        check(P(frPl) == 2, "the player's left arrow twice: mixtape -> vinyl -> CD (wraps)", P(frPl));
        for (int i = 0; i < 5; i++) {
            static const int prm[5] = {frTvAmt, frChipAmt, frWear, frMix, frOut};
            CGRect r = slider(i); const FrParamSpec &sp = kFrParams[prm[i]];
            CGFloat x = r.origin.x + r.size.width * 0.25, y = CGRectGetMidY(r);
            [v mouseDown:ev(NSEventTypeLeftMouseDown, x, y, 1)];
            [v mouseDragged:ev(NSEventTypeLeftMouseDragged, x + r.size.width * 0.5, y, 1)];
            [v mouseUp:ev(NSEventTypeLeftMouseUp, x + r.size.width * 0.5, y, 1)];
            float wantV = sp.min + 0.75f * (sp.max - sp.min);
            char what[80]; snprintf(what, sizeof what, "drag the %s slider to three quarters", sp.name);
            check(std::fabs(P(prm[i]) - wantV) < 0.01f * (sp.max - sp.min), what, P(prm[i]), wantV);
            click(x, y, 2);
            snprintf(what, sizeof what, "double-click it: back to its default %g", sp.def);
            check(P(prm[i]) == sp.def, what, P(prm[i]));
        }
        // hover writes the sentence line
        { [v mouseMoved:ev(NSEventTypeMouseMoved, (q[0] + q[4]) / 2, (q[1] + q[5]) / 2, 0)];
          NSString *key = [v valueForKey:@"hoverKey"];
          NSString *line = ((NSString *(*)(id, SEL, NSString *))objc_msgSend)(v, @selector(sentenceFor:), key);
          printf("      hover the TV: \"%s\"\n", line.UTF8String);
          check([line containsString:@"Turn OFF the Arcade Cabinet"], "hovering the TV says what a click does");
          shot(v, [dir stringByAppendingPathComponent:@"window-hover-tv.png"]); }
        float before[frNumParams]; for (int k = 0; k < frNumParams; k++) before[k] = P(k);
        click(640, 60); click(120, 650); click(1200, 300); click(640, 700); click(1270, 790);
        bool still = true; for (int k = 0; k < frNumParams; k++) still &= before[k] == P(k);
        check(still, "control: clicks on the curtain, the rug, the wall and the bar's gaps change nothing");
        AudioComponentInstanceDispose(au);
        printf("\n%d ok, %d failed\n", frost::hostcheck::oks(), frost::hostcheck::fails());
    }
    return frost::hostcheck::fails() ? 1 : 0;
}
