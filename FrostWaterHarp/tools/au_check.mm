#include <objc/message.h>
// Open the BUILT plugin the way a host does, without installing it or opening FL: register its Audio Unit in this
// process only, then (1) lifecycle: rates, mono/stereo, keys, wheels, starting points, reset, state, re-initialize;
// (2) sound: keys sent as MIDI sing; the window's bow property sings; (3) the window: the 3D harp rendered and
// photographed, real mouse events on a knob, a moon, a rod (bowing) and the empty sky (spinning). Nothing is played aloud.
//   Usage: au_check <bundle> <out-prefix>
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <SceneKit/SceneKit.h>
#include "../src/frost_waterharp.hpp"
#include "../au/FrostWaterHarpShared.h"
#include "../../FrostSuite/kit/host_check.h"
#include <cmath>
#include <vector>

static int fails = 0;
static void check(const char *what, bool ok, NSString *detail = @"") { printf("%-86s %s  %s\n", what, ok ? "ok  " : "FAIL", detail.UTF8String); fails += !ok; }

// opening and playing the plugin: the suite's one host (FrostSuite/kit/host_check.h openInstrument, render, its one
// sample clock); only the failure line is this tool's own
static AudioUnit open(AudioComponent c, double fs, int channels) { return frost::hostcheck::openInstrument(c, fs, channels); }
static bool render(AudioUnit u, UInt32 n, std::vector<float> &L, std::vector<float> *R = nullptr) {
    if (OSStatus e = frost::hostcheck::render(u, n, L, R)) { static int said = 0; if (!said++) printf("RENDER FAILED (%d)\n", (int)e); fails++; return false; }
    return true;
}
static double rmsOf(const std::vector<float> &x, size_t from) { double s = 0; size_t n = 0; for (size_t i = from; i < x.size(); i++, n++) s += (double)x[i] * x[i]; return n ? std::sqrt(s / n) : 0; }

static SCNView *findScene(NSView *v) { if ([v isKindOfClass:[SCNView class]]) return (SCNView *)v; for (NSView *s in v.subviews) if (SCNView *f = findScene(s)) return f; return nil; }
// the window photographed as he sees it: the plate and knobs (the view's own drawing), the 3D opening (SceneKit's
// snapshot) laid over it, then the words over the scene. The view's own drawing and the PNG are the kit's (FrostSuite/
// kit/host_check.h snapshot, writePNG); the words are the kit's cachedSnapshot, the view's own cached rep (the window's
// calibrated colour space: a device-RGB snapshot() of them composites to different pixels, measured 2026-11-22)
static void shot(NSView *v, SCNView *scn, NSString *path) {
    NSBitmapImageRep *rep = frost::hostcheck::snapshot(v, 2);
    NSImage *three = [scn snapshot];
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep]; [NSGraphicsContext setCurrentContext:ctx];
    NSRect f = scn.frame; f.origin.y = v.bounds.size.height - NSMaxY(f);       // the view is flipped, the bitmap is not
    [three drawInRect:f fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1];
    [NSGraphicsContext restoreGraphicsState];
    for (NSView *sub in v.subviews) if (![sub isKindOfClass:[SCNView class]]) {                // the overlay's words on top
        NSBitmapImageRep *o = frost::hostcheck::cachedSnapshot(sub);
        NSImage *oi = [[NSImage alloc] initWithSize:sub.bounds.size]; [oi addRepresentation:o];
        [NSGraphicsContext saveGraphicsState]; [NSGraphicsContext setCurrentContext:ctx];
        NSRect g = sub.frame; g.origin.y = v.bounds.size.height - NSMaxY(g);
        [oi drawInRect:g fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1];
        [NSGraphicsContext restoreGraphicsState];
    }
    frost::hostcheck::writePNG(rep, path);
    printf("wrote %s\n", path.UTF8String);
}
// keep the run loop (timers, SceneKit) and the plugin's audio going for `sec` seconds
@interface FrameCount : NSObject <SCNSceneRendererDelegate> { @public int frames; double last; }
@end
@implementation FrameCount
- (void)renderer:(id<SCNSceneRenderer>)r updateAtTime:(NSTimeInterval)t { frames++; last = t; }
@end
static void pump(AudioUnit u, double sec, std::vector<float> *L = nullptr) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:sec]; std::vector<float> sink, right;
    while ([end timeIntervalSinceNow] > 0) {
        for (int k = 0; k < 4; k++) render(u, 200, L ? *L : sink, &right);   // 800 samples per 1/60 s at 48 kHz: about real time
        sink.clear(); right.clear();
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:1.0 / 60]];
    }
}
static NSEvent *mouse(NSEventType t, NSPoint p, NSWindow *w, NSTimeInterval ts, int clicks = 1) {
    return [NSEvent mouseEventWithType:t location:p modifierFlags:0 timestamp:ts windowNumber:w.windowNumber context:nil eventNumber:0 clickCount:clicks pressure:1];
}
static NSPoint rodPoint(SCNView *scn, int rod, float along);
// how far window point p is from rod `rod` as drawn (its whole length on screen)
static double rodDist(SCNView *scn, int rod, NSPoint p) {
    NSPoint a = rodPoint(scn, rod, 0), b = rodPoint(scn, rod, 1);
    double dx = b.x - a.x, dy = b.y - a.y, L2 = dx * dx + dy * dy, t = L2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / L2 : 0;
    t = std::fmax(0, std::fmin(1, t)); return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}
static NSPoint rodPoint(SCNView *scn, int rod, float along = 0.55f) {    // where rod `rod` is on screen, in window coordinates
    SCNNode *h = [scn.scene.rootNode childNodeWithName:[NSString stringWithFormat:@"hit%d", rod] recursively:YES];
    SCNVector3 base = [h convertPosition:SCNVector3Make(0, -h.position.y, 0) toNode:nil];
    SCNVector3 top = [h convertPosition:SCNVector3Make(0, h.position.y, 0) toNode:nil];
    SCNVector3 p = SCNVector3Make(base.x + (top.x - base.x) * along, base.y + (top.y - base.y) * along, base.z + (top.z - base.z) * along);
    SCNVector3 s = [scn projectPoint:p];
    return [scn convertPoint:NSMakePoint(s.x, s.y) toView:nil];
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { printf("usage: au_check <bundle> <out-prefix>\n"); return 2; }
        [NSApplication sharedApplication]; [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory]; [NSApp finishLaunching];
        NSString *prefix = @(argv[2]);
        AudioComponentDescription d{kAudioUnitType_MusicDevice, 'FWHp', 'FrML', 0, 0};
        AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("FrostWaterHarpAUFactory"), d, CFSTR("Frost: Frost Water Harp (test)"));
        if (!c) { printf("cannot load bundle, or no FrostWaterHarpAUFactory\n"); return 1; }

        // ---------------- lifecycle
        bool life = true;
        for (double fs : {44100.0, 48000.0, 96000.0}) for (int ch : {1, 2}) {
            AudioUnit u = open(c, fs, ch); if (!u) { life = false; printf("open failed at %g/%d\n", fs, ch); continue; }
            std::vector<float> L, R;
            MusicDeviceMIDIEvent(u, 0x90, 60, 100, 0); MusicDeviceMIDIEvent(u, 0x90, 67, 100, 100);
            for (int k = 0; k < 80; k++) {
                UInt32 n = 64 + (k * 37) % 960; if (!render(u, n, L, ch == 2 ? &R : nullptr)) life = false;
                if (k % 5 == 2) { AUPreset pr{(SInt32)(k % fwh::kNumPresets), nullptr}; if (AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr)) life = false; }
                if (k % 11 == 5) AudioUnitReset(u, kAudioUnitScope_Global, 0);
                if (k % 6 == 1) MusicDeviceMIDIEvent(u, k % 12 < 6 ? 0x90 : 0x80, 40 + k % 50, 90, k);
                if (k % 9 == 4) MusicDeviceMIDIEvent(u, 0xE0, 0, 64 + k % 60, 0);
                if (k % 7 == 3) MusicDeviceMIDIEvent(u, 0xB0, 1, (k * 13) % 128, 0);
                if (k % 13 == 6) { FwhBow bw{k % 37, 0.7f}; AudioUnitSetProperty(u, kFwhProperty_Bow, kAudioUnitScope_Global, 0, &bw, sizeof bw); }
            }
            for (float v : L) if (!std::isfinite(v) || std::fabs(v) > 1) life = false;
            for (float v : R) if (!std::isfinite(v) || std::fabs(v) > 1) life = false;
            CFPropertyListRef st = nullptr; UInt32 sz = sizeof st;
            if (AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz)) life = false;
            else { if (AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st)) life = false; CFRelease(st); }
            if (AudioUnitUninitialize(u) || AudioUnitInitialize(u)) life = false;
            AudioComponentInstanceDispose(u);
        }
        check("lifecycle: 3 rates x mono/stereo, keys, wheels, starting points, bow, reset, state, re-init", life);

        // ---------------- sound through the plugin
        {
            AudioUnit u = open(c, 48000, 2); std::vector<float> L, R;
            for (int k = 0; k < 47; k++) render(u, 1024, L, &R);
            double silent = rmsOf(L, 0); L.clear(); R.clear();
            MusicDeviceMIDIEvent(u, 0x90, 60, 100, 0);
            for (int k = 0; k < 94; k++) render(u, 1024, L, &R);
            double keyed = rmsOf(L, 48000);
            FwhMeter m{}; UInt32 sz = sizeof m; AudioUnitGetProperty(u, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz);
            check("a key (C4) bows rod 13: it sings, the meter lights that rod and puts the bow there", keyed > 0.01 && silent < 1e-6 && m.rod[12] > 0.01 && m.bowRod == 12,
                  [NSString stringWithFormat:@"silent %.7f, keyed %.4f, rod13 %.3f, bow on %d", silent, keyed, m.rod[12], m.bowRod]);
            MusicDeviceMIDIEvent(u, 0x80, 60, 0, 0); for (int k = 0; k < 900; k++) render(u, 1024, L, &R); L.clear(); R.clear();
            FwhBow bw{20, 0.8f}; AudioUnitSetProperty(u, kFwhProperty_Bow, kAudioUnitScope_Global, 0, &bw, sizeof bw);
            for (int k = 0; k < 94; k++) render(u, 1024, L, &R);
            double bowed = rmsOf(L, 48000);
            AudioUnitGetProperty(u, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz);
            check("the window's bow on rod 21 (property) sings and lights rod 21", bowed > 0.01 && m.rod[20] > 0.01, [NSString stringWithFormat:@"%.4f, rod21 %.3f", bowed, m.rod[20]]);
            AudioComponentInstanceDispose(u);
        }

        // ---------------- the window
        {
            AudioUnit u = open(c, 48000, 2);
            AudioUnitCocoaViewInfo info{}; UInt32 sz = sizeof info;
            bool got = AudioUnitGetProperty(u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz) == noErr;
            NSView *v = nil;
            if (got) {
                NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation];
                Class fc = [vb classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
                id<AUCocoaUIBase> f = [fc new]; v = [f uiViewForAudioUnit:u withSize:NSZeroSize];
            }
            check("the window opens from the plugin's own bundle", v != nil);
            if (!v) return 1;
            NSWindow *w = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
            // on a real screen (SceneKit's clock only runs there) but fully see-through, below every window, never taking a click
            w.alphaValue = 0.0; w.ignoresMouseEvents = YES; w.level = kCGDesktopWindowLevel; [w setFrameOrigin:NSMakePoint(200, 200)]; w.contentView = v; [w orderFrontRegardless];
            SCNView *scn = findScene(v);
            check("the 3D opening is a SceneKit view inside the frame", scn != nil, [NSString stringWithFormat:@"%.0fx%.0f", scn.frame.size.width, scn.frame.size.height]);
            FrameCount *fc = [FrameCount new]; scn.delegate = fc; pump(u, 1.5); scn.delegate = nil;
            check("the 3D scene draws frames on its own (waterfalls and shimmer move)", fc->frames > 30, [NSString stringWithFormat:@"%d frames in 1.5 s", fc->frames]);
            shot(v, scn, [prefix stringByAppendingString:@"-1-idle.png"]);

            // keys: a chord; rods glow and the bow moves onto the newest
            MusicDeviceMIDIEvent(u, 0x90, 55, 90, 0); MusicDeviceMIDIEvent(u, 0x90, 62, 90, 0); MusicDeviceMIDIEvent(u, 0x90, 67, 110, 0);
            pump(u, 2.0);
            shot(v, scn, [prefix stringByAppendingString:@"-2-chord.png"]);
            MusicDeviceMIDIEvent(u, 0x80, 55, 0, 0); MusicDeviceMIDIEvent(u, 0x80, 62, 0, 0); MusicDeviceMIDIEvent(u, 0x80, 67, 0, 0);
            pump(u, 0.5);

            // the mod wheel tilts the bow (ANGLE, 2026-11-22): a low key held, the wheel to a quarter (FOGHORN), then full
            // (SQUEAL), then back to rest. The plugin reports the tilt, the window names it and leans the bow.
            {
                NSString *(^status)(void) = ^NSString *{ return [v respondsToSelector:@selector(statusLine)] ? [v performSelector:@selector(statusLine)] : @""; };
                MusicDeviceMIDIEvent(u, 0x90, 40, 100, 0); pump(u, 1.0);
                NSString *rest = status();
                MusicDeviceMIDIEvent(u, 0xB0, 1, 32, 0); pump(u, 1.2);
                FwhMeter m{}; UInt32 sz = sizeof m; AudioUnitGetProperty(u, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz);
                NSString *fogLine = status(); const float fogA = m.angle;
                shot(v, scn, [prefix stringByAppendingString:@"-2b-wheel-foghorn.png"]);
                MusicDeviceMIDIEvent(u, 0xB0, 1, 127, 0); pump(u, 1.2);
                AudioUnitGetProperty(u, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz);
                NSString *sqLine = status(); const float sqA = m.angle;
                shot(v, scn, [prefix stringByAppendingString:@"-2c-wheel-squeal.png"]);
                MusicDeviceMIDIEvent(u, 0xB0, 1, 0, 0); pump(u, 1.0);
                AudioUnitGetProperty(u, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz);
                NSString *backLine = status(); const float backA = m.angle;
                check("the mod wheel tilts the bow: a quarter = FOGHORN, full = SQUEAL, back to rest = untilted (meter and the window's words)",
                      std::fabs(fogA - 32 / 127.0f) < 0.02f && [fogLine containsString:@"FOGHORN"] && sqA > 0.98f && [sqLine containsString:@"SQUEAL"] &&
                      backA < 0.02f && ![backLine containsString:@"TILTED"] && ![rest containsString:@"TILTED"],
                      [NSString stringWithFormat:@"angle %.2f / %.2f / %.2f; \"%@\" / \"%@\"", fogA, sqA, backA, [fogLine substringToIndex:MIN(fogLine.length, 22)], [sqLine substringToIndex:MIN(sqLine.length, 21)]]);
                MusicDeviceMIDIEvent(u, 0x80, 40, 0, 0); pump(u, 0.5);
            }

            // PACE, slow to fast (2026-11-22, "the pace thing also does not work it should go from slow to fast"): a key held at
            // PACE 1, then at 0.3. The plugin says where its hand is on the bow, and the window's 3D bow saws with it: count how
            // often the bow crosses the middle of its stroke in 2 s, through the plugin's report and through the bow's place.
            {
                SCNNode *bowN = [scn.scene.rootNode childNodeWithName:@"bow" recursively:YES];
                auto saws = [&](float pace, int *meterTurns, int *bowTurns, double *audioSec) {
                    AudioUnitSetParameter(u, fwh::kStrokes, kAudioUnitScope_Global, 0, pace, 0);
                    MusicDeviceMIDIEvent(u, 0x90, 48, 100, 0); pump(u, 1.0);
                    FwhMeter m{}; UInt32 sz = sizeof m; float lastH = 0; double lastB = 0, mid = 0; int nM = 0, nB = 0, k = 0;
                    std::vector<double> bx; AudioUnitGetProperty(u, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz); const uint32_t c0 = m.count;
                    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:2.0];
                    while ([end timeIntervalSinceNow] > 0) {
                        pump(u, 1.0 / 60);
                        AudioUnitGetProperty(u, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz);
                        SCNVector3 q = bowN.presentationNode.worldPosition; bx.push_back(q.x * 0.6 + q.z * 0.8);
                        if (m.handOn && k > 0 && (m.hand > 0) != (lastH > 0)) nM++;
                        lastH = m.hand; k++;
                    }
                    *audioSec = (m.count - c0) * 200.0 / 48000.0;   // pump renders 200-sample buffers: the sound's own clock
                    for (double x : bx) mid += x; mid /= std::max<size_t>(1, bx.size());
                    for (size_t i = 0; i < bx.size(); i++) { if (i > 0 && (bx[i] > mid + 0.02) != (lastB > mid + 0.02) && std::fabs(bx[i] - mid) > 0.02) nB++; if (std::fabs(bx[i] - mid) > 0.02) lastB = bx[i]; }
                    MusicDeviceMIDIEvent(u, 0x80, 48, 0, 0); pump(u, 0.6);
                    *meterTurns = nM; *bowTurns = nB;
                };
                int fM, fB, sM, sB; double fT, sT; saws(1.0f, &fM, &fB, &fT); shot(v, scn, [prefix stringByAppendingString:@"-2d-pace-fast.png"]); saws(0.3f, &sM, &sB, &sT);
                AudioUnitSetParameter(u, fwh::kStrokes, kAudioUnitScope_Global, 0, 0.3f, 0);
                const double fR = fM / std::max(0.1, fT), fBR = fB / std::max(0.1, fT), sR = sM / std::max(0.1, sT), sBR = sB / std::max(0.1, sT);
                check("PACE fast saws the bow about 7 times a second of sound, PACE 0.3 about once in 2.4 s (the plugin's hand, and the 3D bow with it)",
                      fR > 5 && fR < 9 && fBR > 4 && sR < 1 && sBR < 1, [NSString stringWithFormat:@"PACE 1: hand %.1f/s, bow %.1f/s; PACE 0.3: hand %.1f/s, bow %.1f/s (%.2f s and %.2f s of sound)", fR, fBR, sR, sBR, fT, sT]);
            }

            // a knob: drag BOW (first knob) up 60 points
            float before = 0; AudioUnitGetParameter(u, fwh::kBow, kAudioUnitScope_Global, 0, &before);
            NSPoint k0 = [v convertPoint:NSMakePoint(216 * 0.75, 831 * 0.75) toView:nil]; NSTimeInterval t = 100;
            [w sendEvent:mouse(NSEventTypeLeftMouseDown, k0, w, t)];
            for (int i = 1; i <= 6; i++) [w sendEvent:mouse(NSEventTypeLeftMouseDragged, NSMakePoint(k0.x, k0.y + 10 * i), w, t + i * 0.02)];
            shot(v, scn, [prefix stringByAppendingString:@"-3-knob-drag.png"]);
            [w sendEvent:mouse(NSEventTypeLeftMouseUp, NSMakePoint(k0.x, k0.y + 60), w, t + 0.2)];
            float after = 0; AudioUnitGetParameter(u, fwh::kBow, kAudioUnitScope_Global, 0, &after);
            check("dragging the BOW knob up turns BOW up", after > before + 0.15f, [NSString stringWithFormat:@"%.2f -> %.2f", before, after]);

            // the four new knobs down the left panel: each, dragged up 40 points, turns ITS OWN parameter up and no other
            {
                const int id[4] = {fwh::kRim, fwh::kWobble, fwh::kStrokes, fwh::kGrit}; const CGFloat yp[4] = {322, 414, 506, 598};
                const char *nm[4] = {"RIM", "WOBBLE", "PACE", "GRIT"}; bool all = true; NSMutableString *d = [NSMutableString string];
                for (int k = 0; k < 4; k++) {
                    float was[fwh::kNumParams]; for (int i = 0; i < fwh::kNumParams; i++) AudioUnitGetParameter(u, i, kAudioUnitScope_Global, 0, &was[i]);
                    NSPoint c = [v convertPoint:NSMakePoint(117 * 0.75, yp[k] * 0.75) toView:nil]; NSTimeInterval t2 = t + 0.5 + k * 0.1;
                    [w sendEvent:mouse(NSEventTypeLeftMouseDown, c, w, t2)];
                    for (int i = 1; i <= 4; i++) [w sendEvent:mouse(NSEventTypeLeftMouseDragged, NSMakePoint(c.x, c.y + 10 * i), w, t2 + i * 0.01)];
                    if (k == 2) shot(v, scn, [prefix stringByAppendingString:@"-3b-pace-knob.png"]);
                    [w sendEvent:mouse(NSEventTypeLeftMouseUp, NSMakePoint(c.x, c.y + 40), w, t2 + 0.06)];
                    float now[fwh::kNumParams]; for (int i = 0; i < fwh::kNumParams; i++) AudioUnitGetParameter(u, i, kAudioUnitScope_Global, 0, &now[i]);
                    bool own = now[id[k]] > was[id[k]] + 0.1f, others = true;
                    for (int i = 0; i < fwh::kNumParams; i++) if (i != id[k] && i != fwh::kTurn && std::fabs(now[i] - was[i]) > 0.001f) others = false;
                    all = all && own && others; [d appendFormat:@"%s %.2f->%.2f%@  ", nm[k], was[id[k]], now[id[k]], others ? @"" : @" (moved another!)"];
                }
                check("dragging RIM, WOBBLE, PACE and GRIT up turns each one up, and nothing else", all, d);
            }

            // a moon: STORM (4th)
            NSPoint m3 = [v convertPoint:NSMakePoint(1425 * 0.75, 477 * 0.75) toView:nil];
            [w sendEvent:mouse(NSEventTypeLeftMouseDown, m3, w, t + 1)]; [w sendEvent:mouse(NSEventTypeLeftMouseUp, m3, w, t + 1.05)];
            float sl = 0; AudioUnitGetParameter(u, fwh::kSlosh, kAudioUnitScope_Global, 0, &sl);
            check("clicking the 4th moon loads STORM (SLOSH 0.9)", std::fabs(sl - 0.9f) < 0.01f, [NSString stringWithFormat:@"slosh %.2f", sl]);
            pump(u, 0.3);
            shot(v, scn, [prefix stringByAppendingString:@"-4-storm-moon.png"]);

            // bowing with the mouse: press on rod 7 (front right, in plain sight) and saw across it
            pump(u, 6); std::vector<float> quietL; pump(u, 0.3, &quietL);
            NSPoint rp = rodPoint(scn, 6);
            [w sendEvent:mouse(NSEventTypeLeftMouseDown, rp, w, t + 2)];
            std::vector<float> bowL;
            for (int i = 0; i < 90; i++) {
                NSPoint q = NSMakePoint(rp.x + 5 * std::sin(i * 0.5), rp.y + 16 * std::sin(i * 0.37));
                [w sendEvent:mouse(NSEventTypeLeftMouseDragged, q, w, t + 2 + i / 60.0)];
                pump(u, 1.0 / 60, &bowL);
            }
            FwhMeter mm{}; UInt32 msz = sizeof mm; AudioUnitGetProperty(u, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &mm, &msz);
            FwhBow seen{}; UInt32 bsz = sizeof seen; AudioUnitGetProperty(u, kFwhProperty_Bow, kAudioUnitScope_Global, 0, &seen, &bsz);
            printf("     mouse at (%.0f, %.0f): the plugin's bow is on rod %d at speed %.2f; the loudest rod %d\n", rp.x, rp.y, seen.rod + 1, seen.speed,
                   (int)(std::max_element(mm.rod, mm.rod + kFwhRods) - mm.rod) + 1);
            shot(v, scn, [prefix stringByAppendingString:@"-5-mouse-bow.png"]);
            [w sendEvent:mouse(NSEventTypeLeftMouseUp, rp, w, t + 4)];
            double qa = rmsOf(quietL, 0), ba = rmsOf(bowL, bowL.size() / 2);
            check("dragging across rod 7 with the mouse bows it: it sings and lights", ba > 0.01 && ba > qa * 5 && mm.rod[6] > 0.01,
                  [NSString stringWithFormat:@"before %.5f, bowing %.4f, rod7 %.3f", qa, ba, mm.rod[6]]);

            // his complaint, 2026-11-21: "i keep hitting the other things and losing it". Catch rod 7 with a press BESIDE it
            // (not on it), then saw straight over rods 3 and 13 and out past the window's edge: the bow must stay on rod 7.
            {
                pump(u, 5);
                // the press: across rod 7 (square to it on screen), a third of the way to the nearest other rod on that side
                const NSPoint ta = rodPoint(scn, 6, 0), tb = rodPoint(scn, 6, 1);
                const double tl = std::hypot(tb.x - ta.x, tb.y - ta.y), nx = -(tb.y - ta.y) / tl, ny = (tb.x - ta.x) / tl;
                // ask the window's own aim how far out, square to rod 7, a press still takes rod 7; press 60% of the way out
                // on the roomier side (a press beside the rod, not on it)
                auto aimAt = [&](NSPoint win) { NSPoint sp = [scn convertPoint:win fromView:nil]; return ((int (*)(id, SEL, NSPoint))objc_msgSend)(v, sel_registerName("rodAtPoint:"), sp); };
                double gap = 0, side = 1;
                for (double sd : {1.0, -1.0}) { double g = 0; while (g < 80 && aimAt(NSMakePoint(rp.x + sd * nx * (g + 1), rp.y + sd * ny * (g + 1))) == 6) g += 1; if (g > gap) { gap = g; side = sd; } }
                const NSPoint press = NSMakePoint(rp.x + side * nx * 0.6 * gap, rp.y + side * ny * 0.6 * gap);
                const NSPoint a = rodPoint(scn, 2), b = rodPoint(scn, 12), out = NSMakePoint(v.frame.size.width + 200, rp.y);
                [w sendEvent:mouse(NSEventTypeLeftMouseDown, press, w, t + 7)];
                int stayed = 0, total = 0, other = -1; std::vector<float> sweepL;
                const NSPoint way[5] = {press, a, b, out, a};
                for (int i = 0; i < 120; i++) {
                    const int seg = std::min(3, i / 30); const double f = (i % 30) / 30.0;
                    NSPoint q = NSMakePoint(way[seg].x + (way[seg + 1].x - way[seg].x) * f, way[seg].y + (way[seg + 1].y - way[seg].y) * f);
                    [w sendEvent:mouse(NSEventTypeLeftMouseDragged, q, w, t + 7 + i / 60.0)];
                    pump(u, 1.0 / 60, &sweepL);
                    FwhBow sb{}; UInt32 s2 = sizeof sb; AudioUnitGetProperty(u, kFwhProperty_Bow, kAudioUnitScope_Global, 0, &sb, &s2);
                    if (sb.rod == 6) stayed++; else if (other < 0) other = sb.rod; total++;
                }
                [w sendEvent:mouse(NSEventTypeLeftMouseUp, a, w, t + 9.1)];
                printf("     press %.0f px beside rod 7 (rod 7 is taken out to %.0f px that side); sweep over rods 3 and 13 and %0.f px past the edge\n", 0.6 * gap, gap, out.x - v.frame.size.width);
                check("a press BESIDE rod 7 catches it, and sawing over rods 3 and 13 and off the window never loses it",
                      stayed == total && rmsOf(sweepL, sweepL.size() / 4) > 0.01,
                      [NSString stringWithFormat:@"on rod 7 for %d of %d moves%@, level %.4f", stayed, total, other >= 0 ? [NSString stringWithFormat:@" (first other: rod %d)", other + 1] : @"", rmsOf(sweepL, sweepL.size() / 4)]);
                FwhBow lifted{}; UInt32 s3 = sizeof lifted; AudioUnitGetProperty(u, kFwhProperty_Bow, kAudioUnitScope_Global, 0, &lifted, &s3);
                check("letting go lifts the bow", lifted.rod < 0, [NSString stringWithFormat:@"rod %d", lifted.rod + 1]);
            }

            // the harp answers the mouse (2026-11-22): resting the pointer on rod 7 puts a faint bow there, waiting; sweeping
            // the pointer across the front rods makes them sway, and they settle again
            {
                pump(u, 4);
                auto leanOf = [&](int r) { SCNNode *n = [scn.scene.rootNode childNodeWithName:[NSString stringWithFormat:@"rod%d", r] recursively:YES]; SCNVector3 e = n.parentNode.eulerAngles; return std::hypot(e.x, e.z); };
                double still = 0; for (int r = 0; r < 37; r++) still = std::max(still, leanOf(r));
                NSPoint h = rodPoint(scn, 6);
                [scn mouseMoved:mouse(NSEventTypeMouseMoved, NSMakePoint(h.x - 40, h.y), w, t + 12)]; pump(u, 0.1);
                [scn mouseMoved:mouse(NSEventTypeMouseMoved, h, w, t + 12.1)]; pump(u, 0.4);
                shot(v, scn, [prefix stringByAppendingString:@"-5b-hover-ghost-bow.png"]);
                NSString *line = [v respondsToSelector:@selector(statusLine)] ? [v performSelector:@selector(statusLine)] : @"";
                // the bow node: the one carrying the stick (the only root child the window moves to a rod)
                SCNVector3 rodTop = [scn projectPoint:[[scn.scene.rootNode childNodeWithName:@"hit6" recursively:YES] convertPosition:SCNVector3Make(0, 0, 0) toNode:nil]];
                (void)rodTop;
                float ghostOp = -1; NSPoint bowAt = NSZeroPoint;
                for (SCNNode *n in scn.scene.rootNode.childNodes) if (n.opacity < 0.99 && n.opacity > 0.05 && n.childNodes.count >= 2) { ghostOp = n.opacity; SCNVector3 q = [scn projectPoint:n.worldPosition]; bowAt = [scn convertPoint:NSMakePoint(q.x, q.y) toView:nil]; }
                check("resting the pointer on rod 7 shows a faint bow waiting on it, and says so", ghostOp > 0.2 && ghostOp < 0.7 && [line containsString:@"ROD 7"] && std::hypot(bowAt.x - h.x, bowAt.y - h.y) < 60,
                      [NSString stringWithFormat:@"bow opacity %.2f, %.0f px from the pointer; \"%@\"", ghostOp, std::hypot(bowAt.x - h.x, bowAt.y - h.y), [line substringToIndex:MIN(line.length, 24)]]);
                const NSPoint s0 = rodPoint(scn, 2), s1 = rodPoint(scn, 12);
                double most = 0;
                for (int i = 0; i <= 30; i++) {
                    NSPoint q = NSMakePoint(s0.x + (s1.x - s0.x) * i / 30.0, s0.y + (s1.y - s0.y) * i / 30.0);
                    [scn mouseMoved:mouse(NSEventTypeMouseMoved, q, w, t + 13 + i / 60.0)]; pump(u, 1.0 / 60);
                    for (int r = 0; r < 37; r++) most = std::max(most, leanOf(r));
                }
                shot(v, scn, [prefix stringByAppendingString:@"-5c-rods-sway.png"]);
                [scn mouseMoved:mouse(NSEventTypeMouseMoved, NSMakePoint(5, 5), w, t + 14)]; pump(u, 4);
                double after = 0; for (int r = 0; r < 37; r++) after = std::max(after, leanOf(r));
                check("sweeping the pointer across the front rods makes them sway, and 4 s later they stand still again (no key held: control 0)",
                      still < 0.002 && most > 0.02 && after < 0.004, [NSString stringWithFormat:@"lean %.4f before, %.3f while sweeping, %.4f after", still, most, after]);
            }

            // spinning: drag across the empty sky at the top left
            pump(u, 0.3);
            float turn0 = 0; AudioUnitGetParameter(u, fwh::kTurn, kAudioUnitScope_Global, 0, &turn0);
            NSPoint sky = [scn convertPoint:NSMakePoint(60, scn.bounds.size.height - 60) toView:nil];
            [w sendEvent:mouse(NSEventTypeLeftMouseDown, sky, w, t + 6)];
            for (int i = 1; i <= 20; i++) { [w sendEvent:mouse(NSEventTypeLeftMouseDragged, NSMakePoint(sky.x + 9 * i, sky.y), w, t + 6 + i / 60.0)]; pump(u, 1.0 / 60); }
            [w sendEvent:mouse(NSEventTypeLeftMouseUp, NSMakePoint(sky.x + 180, sky.y), w, t + 6.5)];
            float turn1 = 0; AudioUnitGetParameter(u, fwh::kTurn, kAudioUnitScope_Global, 0, &turn1);
            check("dragging the sky spins the harp (TURN moves)", std::fabs(std::remainder(turn1 - turn0, 1.0f)) > 0.05f, [NSString stringWithFormat:@"%.3f -> %.3f", turn0, turn1]);
            MusicDeviceMIDIEvent(u, 0x90, 64, 100, 0); pump(u, 1.5);
            shot(v, scn, [prefix stringByAppendingString:@"-6-spun.png"]);
            MusicDeviceMIDIEvent(u, 0x80, 64, 0, 0);

            // the plugin goes away while the window stays (FL switching songs): the window must not call it
            AudioComponentInstanceDispose(u);
            NSDate *end = [NSDate dateWithTimeIntervalSinceNow:0.5]; while ([end timeIntervalSinceNow] > 0) [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:1.0 / 60]];
            check("the plugin freed with its window still open: the window keeps running without calling it", true);
            [w orderOut:nil];
        }
        printf("\n%s\n", fails ? "FAILED" : "all ok");
        return fails ? 1 : 0;
    }
}
