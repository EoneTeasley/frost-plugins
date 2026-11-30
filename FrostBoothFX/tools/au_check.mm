// au_check: the BUILT bundle, opened the way a host opens it (not installed, no FL): each of the three Audio Units is
// registered in this process only, given the test sound through its input callback in uneven slices (FL hands a
// plugin 2..208 samples at a time), with WET 100 and DRY 0, and its output is written as fxtest's JSON so
// tools/compare.mjs can grade it against the booth's own Web Audio (webaudio-twin.js). Then each window is opened,
// photographed at 2x, and its controls are clicked.
//   au_check <FrostBoothFX.component> <out-dir>       (writes <out-dir>/au.json and <out-dir>/view-*.png)
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../au/fx_params.h"
#include <vector>
#include <string>
#include <cmath>
#include "../../FrostSuite/kit/host_check.h"   // after <vector>: the kit header uses std::initializer_list without including it

static const double SR = 48000; static const size_t N = 3 * 48000;
static std::vector<float> gL, gR; static size_t gAt = 0;

static OSStatus feed(void *, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    for (UInt32 i = 0; i < n; i++) {
        size_t k = gAt + i;
        static_cast<float *>(io->mBuffers[0].mData)[i] = k < N ? gL[k] : 0;
        if (io->mNumberBuffers > 1) static_cast<float *>(io->mBuffers[1].mData)[i] = k < N ? gR[k] : 0;
    }
    return noErr;
}
using frost::hostcheck::shot;   // the window photographed at 2x: the suite's one helper (FrostSuite/kit/host_check.h)

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) return 2;
        [NSApplication sharedApplication];
        NSString *out = @(argv[2]);
        gL.assign(N, 0); gR.assign(N, 0);
        for (size_t i = 0; i < N; i++) {
            double t = i / SR, env = t < 0.3 ? 0.5 * (1 - std::cos(2 * M_PI * t / 0.3)) : 0;
            gL[i] = (float)(0.5 * env * std::sin(2 * M_PI * 220 * t)); gR[i] = (float)(0.5 * env * std::sin(2 * M_PI * 330 * t + 0.3));
        }
        gL[24000] += 0.8f; gR[24000] += -0.6f;
        const char *fac[3] = {"BoothReverbAUFactory", "BoothChorusAUFactory", "BoothEchoAUFactory"};
        const OSType sub[3] = {'FBRv', 'FBCh', 'FBEc'};
        AudioComponent comp[3];
        for (int k = 0; k < 3; k++) {
            AudioComponentDescription d{kAudioUnitType_Effect, sub[k], 'FrML', 0, 0};
            comp[k] = frost::hostcheck::registerBundle(argv[1], (__bridge CFStringRef)@(fac[k]), d,
                (__bridge CFStringRef)[NSString stringWithFormat:@"Frost: %s (test)", kSpecs[k].sub]);
            if (!comp[k]) { printf("cannot load bundle, or no %s\n", fac[k]); return 1; }
        }
        int fails = 0; auto check = [&](const char *what, bool ok) { printf("%s: %s\n", what, ok ? "ok" : "FAIL"); fails += !ok; };

        // ---- sound: (kind, preset or -1, case name in the twin)
        struct Run { int kind, preset; const char *name; };
        const Run runs[] = {{kReverb, -1, "reverb-default"}, {kReverb, 1, "reverb-small"}, {kChorus, -1, "chorus-default"},
                            {kEcho, -1, "echo-default"}, {kEcho, 3, "echo-pingpong"}};
        FILE *js = fopen([[out stringByAppendingPathComponent:@"au.json"] UTF8String], "w"); fprintf(js, "{\n");
        for (size_t r = 0; r < sizeof runs / sizeof runs[0]; r++) {
            const Run &R = runs[r]; const FxSpec &S = kSpecs[R.kind];
            AudioUnit au; if (AudioComponentInstanceNew(comp[R.kind], &au)) { printf("cannot open %s\n", S.sub); return 1; }
            AudioStreamBasicDescription f{SR, kAudioFormatLinearPCM, kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0};
            AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f);
            AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
            UInt32 mx = 512; AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mx, sizeof mx);
            AURenderCallbackStruct cb{feed, nullptr}; AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb);
            if (R.preset >= 0) { AUPreset p{R.preset, CFSTR("x")}; AudioUnitSetProperty(au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof p); }
            for (int i = 0; i < S.nParams; i++) {
                if (!strcmp(S.p[i].key, "wet")) AudioUnitSetParameter(au, i, kAudioUnitScope_Global, 0, 100, 0);
                if (!strcmp(S.p[i].key, "dry")) AudioUnitSetParameter(au, i, kAudioUnitScope_Global, 0, 0, 0);
            }
            if (AudioUnitInitialize(au)) { printf("cannot initialise %s\n", S.sub); return 1; }
            std::vector<float> oL(N), oR(N);
            const UInt32 slices[] = {208, 2, 77, 208, 512, 13, 208, 150};
            AudioTimeStamp ts{}; ts.mFlags = kAudioTimeStampSampleTimeValid;
            gAt = 0;
            for (size_t k = 0; gAt < N; k++) {
                UInt32 n = (UInt32)std::min<size_t>(slices[k % 8], N - gAt);
                struct { AudioBufferList l; AudioBuffer extra; } bl;
                bl.l.mNumberBuffers = 2; bl.l.mBuffers[0] = {1, n * 4, &oL[gAt]}; bl.l.mBuffers[1] = {1, n * 4, &oR[gAt]};
                AudioUnitRenderActionFlags fl = 0; ts.mSampleTime = (Float64)gAt;
                OSStatus e = AudioUnitRender(au, &fl, &ts, 0, n, &bl.l);
                if (e) { printf("render error %d\n", (int)e); return 1; }
                gAt += n;
            }
            fprintf(js, "%s\"%s\":{", r ? ",\n" : "", R.name);
            for (int c = 0; c < 2; c++) {
                std::vector<float> &x = c ? oR : oL;
                fprintf(js, "\"rms%s\":[", c ? "R" : "L");
                for (size_t w = 0; w < N / 960; w++) { double s = 0; for (size_t i = w * 960; i < (w + 1) * 960; i++) s += (double)x[i] * x[i]; fprintf(js, "%s%.7g", w ? "," : "", std::sqrt(s / 960)); }
                fprintf(js, "],\"s%s\":[", c ? "R" : "L");
                for (int j = 0; j < 24; j++) fprintf(js, "%s%.7g", j ? "," : "", x[1000 + j * 5731]);
                fprintf(js, "]%s", c ? "" : ",");
            }
            fprintf(js, "}");
            AudioUnitUninitialize(au); AudioComponentInstanceDispose(au);
        }
        fprintf(js, "\n}\n"); fclose(js);

        // ---- the windows
        for (int k = 0; k < 3; k++) {
            const FxSpec &S = kSpecs[k];
            AudioUnit au; AudioComponentInstanceNew(comp[k], &au);
            AudioUnitCocoaViewInfo info; UInt32 sz = sizeof info;
            if (AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz)) { printf("no CocoaUI\n"); return 1; }
            Class fc = [[NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation] classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
            NSView *v = [[fc new] uiViewForAudioUnit:au withSize:NSZeroSize];
            NSWindow *win = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
            win.contentView = v;
            NSString *pre = [out stringByAppendingPathComponent:[NSString stringWithFormat:@"view-%s", S.sub]];
            pre = [pre stringByReplacingOccurrencesOfString:@" " withString:@"-"];
            shot(v, [pre stringByAppendingString:@"-default.png"]);
            auto P = [&](int id) { AudioUnitParameterValue x; AudioUnitGetParameter(au, id, kAudioUnitScope_Global, 0, &x); return x; };
            auto ev = [&](NSEventType t, CGFloat x, CGFloat y, NSInteger clicks) {
                NSPoint wp = [v convertPoint:NSMakePoint(x, y) toView:nil];
                return [NSEvent mouseEventWithType:t location:wp modifierFlags:0 timestamp:0 windowNumber:win.windowNumber context:nil eventNumber:0 clickCount:clicks pressure:1];
            };
            auto click = [&](CGFloat x, CGFloat y, int n) { [v mouseDown:ev(NSEventTypeLeftMouseDown, x, y, n)]; [v mouseUp:ev(NSEventTypeLeftMouseUp, x, y, n)]; };
            // the layout is computed, so find the first knob by dragging across the window until its value moves
            char what[160];
            int kp = -1; for (int i = 0; i < S.nParams; i++) if (!S.p[i].nOpts) { kp = i; break; }
            // knob centres follow the layout rules in BoothView.mm: find kp's by trying points on its row
            bool moved = false; CGFloat kx = 0, ky = 0;
            for (CGFloat y = 62; y < v.bounds.size.height - 34 && !moved; y += 4) for (CGFloat x = 20; x < v.bounds.size.width - 20 && !moved; x += 4) {
                float before = P(kp);
                [v mouseDown:ev(NSEventTypeLeftMouseDown, x, y, 1)]; [v mouseDragged:ev(NSEventTypeLeftMouseDragged, x, y - 22, 1)]; [v mouseUp:ev(NSEventTypeLeftMouseUp, x, y - 22, 1)];
                if (P(kp) != before) { moved = true; kx = x; ky = y; AudioUnitSetParameter(au, kp, kAudioUnitScope_Global, 0, before, 0); }
                else { for (int i = 0; i < S.nParams; i++) AudioUnitSetParameter(au, i, kAudioUnitScope_Global, 0, (Float32)fxToHost(S.p[i], S.p[i].def), 0); }
            }
            snprintf(what, sizeof what, "%s: dragging the %s knob up turns it", S.sub, S.p[kp].name); check(what, moved);
            if (moved) {
                float v0 = P(kp);
                [v mouseDown:ev(NSEventTypeLeftMouseDown, kx, ky, 1)]; [v mouseDragged:ev(NSEventTypeLeftMouseDragged, kx, ky - 22, 1)]; [v mouseUp:ev(NSEventTypeLeftMouseUp, kx, ky - 22, 1)];
                snprintf(what, sizeof what, "%s: 22 px up is a tenth of the turn (%.1f -> %.1f)", S.sub, v0, P(kp)); check(what, std::fabs(P(kp) - std::fmin(100, v0 + 10)) < 0.6);
                click(kx, ky, 2); snprintf(what, sizeof what, "%s: double-click puts it home", S.sub); check(what, std::fabs(P(kp) - fxToHost(S.p[kp], S.p[kp].def)) < 0.01);
            }
            // a switch: click every spot on the rows until the switch's value changes
            int sp = -1; for (int i = 0; i < S.nParams; i++) if (S.p[i].nOpts) { sp = i; break; }
            if (sp >= 0) {
                bool hit = false; float s0 = P(sp);
                for (CGFloat y = 62; y < v.bounds.size.height - 34 && !hit; y += 3) for (CGFloat x = 20; x < v.bounds.size.width - 20 && !hit; x += 6) {
                    click(x, y, 1); if (P(sp) != s0) hit = true;
                }
                snprintf(what, sizeof what, "%s: clicking a %s choice picks it (now %s)", S.sub, S.p[sp].name, S.p[sp].opts[(int)P(sp)]); check(what, hit);
                shot(v, [pre stringByAppendingString:@"-switched.png"]);
            }
            // the preset arrows: ▶ is at x = 600-120+68+15
            AUPreset p0{}; UInt32 psz = sizeof p0; AudioUnitGetProperty(au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p0, &psz);
            click(v.bounds.size.width - 120 + 68 + 15, 32, 1);
            AUPreset p1{}; psz = sizeof p1; AudioUnitGetProperty(au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p1, &psz);
            snprintf(what, sizeof what, "%s: the preset arrow steps %d -> %d (%s)", S.sub, (int)p0.presetNumber, (int)p1.presetNumber, S.presets[std::max(0, (int)p1.presetNumber)].name);
            check(what, p1.presetNumber == (p0.presetNumber + 1) % S.nPresets);
            [v display]; shot(v, [pre stringByAppendingString:@"-preset.png"]);
            AudioComponentInstanceDispose(au);
        }
        printf(fails ? "%d FAILED\n" : "all window checks ok\n", fails);
        return fails ? 1 : 0;
    }
}
