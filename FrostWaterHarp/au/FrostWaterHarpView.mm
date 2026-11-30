// FROST WATER HARP's window (his picks, 2026-11-21): the painted frozen-shore plate (concept/empty-plate.png) with a live
// 3D waterphone in its opening (au/WaterHarpScene.h) -- "3d you can spin it and you use a bow".
//   DRAG A ROD         the bow goes onto it and saws as you move: faster = louder. Slide onto other rods while dragging.
//   DRAG ANYWHERE ELSE spin the harp (left-right) or tip your view (up-down). Spinning sloshes the water and turns
//                      the stereo (each rod is heard from where it stands). Let go while moving and it keeps turning.
//   KNOBS              the six painted ice knobs along the bottom: drag up/down, double-click = default, scroll = nudge.
//   MOONS              the six down the right are the starting points; the one the knobs match wears a bright ring.
// Keys in FL bow the matching rod (the bow moves to it); the rod lights while it sings, brightness = loudness.
// Colour-blind safe: what is chosen / sounding is told by LIGHTNESS and a ring shape, never by hue.
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <SceneKit/SceneKit.h>
#include "../src/frost_waterharp.hpp"
#include "FrostWaterHarpShared.h"
#include "WaterHarpScene.h"
#include "../../FrostSuite/kit/host_window.h"   // one copy for every Frost plugin: keeps the window and FL's frame on FL's desktop
#include "../../FrostSuite/kit/live_au.hpp"     // the suite's one is-the-plugin-alive guard
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS FrostWaterHarpView_8
#define FACTORY_CLASS FrostWaterHarpViewFactory_8
#define SCENE_CLASS FrostWaterHarpSceneView_8
#define OVERLAY_CLASS FrostWaterHarpOverlay_8

// ---- where things are on the painted plate (1536 x 1024 pixels), drawn at 3/4 size
static const CGFloat kS = 0.75, W = 1536 * kS, H = 1024 * kS;
static const CGFloat kOpenP[4] = {180, 72, 1356, 750};                       // the scene's opening in the frame
// six painted knobs along the bottom, and (2026-11-21, his "there needs to be a way for me to control it") four smaller
// ones down the left panel over the branch: RIM, WOBBLE, PACE, GRIT. Those four wear the BOW knob's painted cap.
enum { kKnobs = 10, kPainted = 6 };
static const CGFloat kKnobXP[kKnobs] = {216, 436, 657, 880, 1101, 1320, 117, 117, 117, 117};
static const CGFloat kKnobYPs[kKnobs] = {831, 831, 831, 831, 831, 831, 322, 414, 506, 598};
static const CGFloat kKnobRPs[kKnobs] = {54, 54, 54, 54, 54, 54, 27, 27, 27, 27};
static const int kKnobParam[kKnobs] = {fwh::kBow, fwh::kPressure, fwh::kWater, fwh::kSlosh, fwh::kSpace, fwh::kVolume,
                                       fwh::kRim, fwh::kWobble, fwh::kStrokes, fwh::kGrit};
static NSString *const kKnobName[kKnobs] = {@"BOW", @"PRESSURE", @"WATER", @"SLOSH", @"SPACE", @"VOLUME", @"RIM", @"WOBBLE", @"PACE", @"GRIT"};
static NSString *const kKnobSays[kKnobs] = {
    @"BOW  ·  HOW FAST THE BOW MOVES", @"PRESSURE  ·  HOW HARD THE BOW PRESSES", @"WATER  ·  HOW MUCH WATER IS IN THE BOWL",
    @"SLOSH  ·  HOW RESTLESS THE WATER IS", @"SPACE  ·  THE ICY ROOM, DRY TO HUGE", @"VOLUME",
    @"RIM  ·  HOW MUCH THE OTHER RODS RING ALONG  ·  DOWN = ONE CLEAN ROD",
    @"WOBBLE  ·  HOW DEEP THE WATER'S RIPPLES BEND THE NOTE  ·  DOWN = ONLY THE SLOW LEAN",
    @"PACE  ·  SLOW TO FAST: HOW QUICK A HELD KEY'S BOW SAWS, ONE SWELL A STROKE (8 S A STROKE UP TO 7 A SECOND)  ·  ALL THE WAY DOWN = ONE STEADY BOW",
    @"GRIT  ·  THE BOW'S SCRAPE  ·  DOWN = GLASSY AND CLEAN"};
static const CGFloat kKnobYP = 831, kKnobRP = 54;
static const CGFloat kMoonXP = 1425, kMoonYP[6] = {297, 352, 417, 477, 537, 597}, kMoonRP = 25;
static NSRect openRect() { return NSMakeRect(kOpenP[0] * kS, kOpenP[1] * kS, (kOpenP[2] - kOpenP[0]) * kS, (kOpenP[3] - kOpenP[1]) * kS); }
static NSPoint knobC(int k) { return NSMakePoint(kKnobXP[k] * kS, kKnobYPs[k] * kS); }
static CGFloat knobR(int k) { return kKnobRPs[k] * kS; }
static NSPoint moonC(int k) { return NSMakePoint(kMoonXP * kS, kMoonYP[k] * kS); }
static const CGFloat kKnobR = kKnobRP * kS, kMoonR = kMoonRP * kS;
static const CGFloat kArc = 150.0 * M_PI / 180.0;                            // the pointer sweeps -150..+150 degrees

static NSColor *rgb(int c, CGFloat a = 1) { return [NSColor colorWithSRGBRed:((c >> 16) & 255) / 255.0 green:((c >> 8) & 255) / 255.0 blue:(c & 255) / 255.0 alpha:a]; }
static const int cIce = 0xe8f1ff, cInk = 0x05070c;
// comic ink lettering: the fill over a heavy dark outline (no boxes behind words)
static void ink(NSString *s, CGFloat x, CGFloat y, CGFloat size, int align = 0, int fillC = cIce, CGFloat alpha = 1) {
    NSFont *f = [NSFont fontWithName:@"Optima-Bold" size:size] ?: [NSFont systemFontOfSize:size weight:NSFontWeightBold];
    NSDictionary *a = @{NSFontAttributeName: f};
    NSSize sz = [s sizeWithAttributes:a];
    NSPoint p = NSMakePoint(align == 1 ? x - sz.width : align == 2 ? x - sz.width / 2 : x, y);
    NSDictionary *o = @{NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(cInk, 0.92 * alpha), NSStrokeColorAttributeName: rgb(cInk, 0.92 * alpha), NSStrokeWidthAttributeName: @(-28.0 / size * 1.6)};
    [s drawAtPoint:NSMakePoint(p.x + 1.2, p.y + 1.6) withAttributes:o];
    [s drawAtPoint:p withAttributes:o];
    [s drawAtPoint:p withAttributes:@{NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(fillC, alpha)}];
}

@class VIEW_CLASS;
@interface VIEW_CLASS : NSView
- (instancetype)initWithAU:(AudioUnit)au;
- (void)tick;
- (void)auGone:(AudioUnit)u;
- (void)sceneDown:(NSEvent *)e; - (void)sceneDragged:(NSEvent *)e; - (void)sceneUp:(NSEvent *)e; - (void)sceneMoved:(NSEvent *)e; - (void)sceneExited;
- (void)sceneScroll:(NSEvent *)e;
- (NSString *)statusLine;
@end

// the 3D view: passes the mouse to the window
@interface SCENE_CLASS : SCNView
@property(weak) VIEW_CLASS *owner;
@end
@implementation SCENE_CLASS
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (void)mouseDown:(NSEvent *)e { [self.owner sceneDown:e]; }
- (void)mouseDragged:(NSEvent *)e { [self.owner sceneDragged:e]; }
- (void)mouseUp:(NSEvent *)e { [self.owner sceneUp:e]; }
- (void)mouseMoved:(NSEvent *)e { [self.owner sceneMoved:e]; }
- (void)mouseExited:(NSEvent *)e { [self.owner sceneExited]; }
- (void)scrollWheel:(NSEvent *)e { [self.owner sceneScroll:e]; }
- (void)updateTrackingAreas {
    for (NSTrackingArea *t in self.trackingAreas) [self removeTrackingArea:t];
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:self.bounds options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect owner:self userInfo:nil]];
    [super updateTrackingAreas];
}
@end

// the words over the scene (ink lettering; clicks fall through)
@interface OVERLAY_CLASS : NSView
@property(weak) VIEW_CLASS *owner;
@end
@implementation OVERLAY_CLASS
- (BOOL)isFlipped { return YES; }
- (NSView *)hitTest:(NSPoint)p { return nil; }
- (void)drawRect:(NSRect)r { NSString *s = [self.owner statusLine]; if (s.length) ink(s, self.bounds.size.width / 2, self.bounds.size.height - 30, 13.5, 2); }
@end

static NSHashTable *liveViews() { static NSHashTable *t; static dispatch_once_t o; dispatch_once(&o, ^{ t = [NSHashTable weakObjectsHashTable]; }); return t; }
static void fwhViewsAUGone(void *u) {   // the plugin is going: its windows stop their timer and stop calling it (given to frost::live::onGone)
    void (^stop)(void) = ^{ for (VIEW_CLASS *v in liveViews().allObjects) [v auGone:(AudioUnit)u]; };
    if ([NSThread isMainThread]) stop(); else dispatch_async(dispatch_get_main_queue(), stop);
}
static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) { [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES]; }

@implementation VIEW_CLASS {
    AudioUnit _au;
    AUEventListenerRef _listener;
    NSTimer *_timer;
    NSImage *_plate;
    SCENE_CLASS *_scn; OVERLAY_CLASS *_over;
    whs::Scene _S;
    // spinning and tipping
    double _spin, _spinVel, _tip; BOOL _spinning; NSPoint _last; NSTimeInterval _lastT; double _sentTurn;
    // the window's bow
    int _bowRod; double _bowDist, _bowSpeed, _sawPhase; BOOL _bowing;
    int _hoverRod, _hoverMoon, _hoverKnob, _knobDrag; float _knobFrom; NSPoint _knobAt;
    FwhMeter _m; float _glow[whs::kRods];
    int _shownBow, _shownTone; double _clock;
    // the harp answering the mouse: each rod's lean (and how fast it swings back), the mouse's speed over the scene, and
    // the window bow's offset along its rod as the hand saws
    float _lean[whs::kRods][2], _leanV[whs::kRods][2]; NSPoint _mouseAt; double _mouseVx, _mouseVy, _sawOff; BOOL _mouseIn;
}

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, W, H)])) return nil;
    _au = au; _bowRod = -1; _hoverRod = -1; _hoverMoon = -1; _hoverKnob = -1; _knobDrag = -1; _shownBow = -2; _shownTone = -2; _tip = whs::kCamTip; _sentTurn = -1;
    self.wantsLayer = YES;
    NSBundle *b = [NSBundle bundleForClass:[self class]];
    _plate = [[NSImage alloc] initWithContentsOfFile:[b pathForResource:@"plate" ofType:@"jpg"]];
    NSImage *backdrop = [[NSImage alloc] initWithContentsOfFile:[b pathForResource:@"backdrop" ofType:@"jpg"]];
    NSImage *env = [[NSImage alloc] initWithContentsOfFile:[b pathForResource:@"env" ofType:@"jpg"]];
    _plate.size = NSMakeSize(W, H);
    _S = whs::build(backdrop, env);
    _spin = 2 * M_PI * [self get:fwh::kTurn]; _S.harp.eulerAngles = SCNVector3Make(0, _spin, 0);
    _scn = [[SCENE_CLASS alloc] initWithFrame:openRect() options:@{SCNPreferredRenderingAPIKey: @(SCNRenderingAPIMetal)}];
    _scn.owner = self; _scn.scene = _S.scene; _scn.pointOfView = _S.camera;
    _scn.antialiasingMode = SCNAntialiasingModeMultisampling4X; _scn.preferredFramesPerSecond = 60;
    _scn.backgroundColor = [NSColor blackColor]; _scn.playing = YES; _scn.loops = YES; _scn.rendersContinuously = YES;
    [self addSubview:_scn];
    _over = [[OVERLAY_CLASS alloc] initWithFrame:openRect()]; _over.owner = self; _over.wantsLayer = YES; [self addSubview:_over];
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < fwh::kNumParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    [liveViews() addObject:self];
    [self placeBow:YES];
    return self;
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

// ---- the timer runs only while the view is in a window and its plugin is alive
- (void)startTimer {
    if (_timer || !_au) return;
    __weak VIEW_CLASS *weak = self;
    _timer = [NSTimer timerWithTimeInterval:1.0 / 60 repeats:YES block:^(NSTimer *t) { [weak tick]; }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
}
- (void)stopTimer { [_timer invalidate]; _timer = nil; }
- (void)viewWillMoveToWindow:(NSWindow *)w { if (!w) { [self stopTimer]; [self liftBow]; _scn.playing = NO; } }
- (void)viewDidMoveToWindow {
    if (!self.window) return;
    _scn.playing = YES; [self startTimer];
    __weak VIEW_CLASS *weak = self;           // FL has finished placing its frame by then
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.25 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ if (weak.window) frostKeepWithFL(weak); });
}
- (void)auGone:(AudioUnit)u { if (u == _au) { [self stopTimer]; _au = nullptr; _bowing = NO; _bowRod = -1; [self setNeedsDisplay:YES]; } }
- (BOOL)withAU:(const std::function<void(AudioUnit)> &)f { AudioUnit u = _au; return frost::live::with(u, [&] { f(u); }); }
- (void)dealloc {
    [_timer invalidate];
    if (_bowing) { FwhBow b{-1, 0}; [self withAU:[&](AudioUnit u) { AudioUnitSetProperty(u, kFwhProperty_Bow, kAudioUnitScope_Global, 0, &b, sizeof b); }]; }
    if (_listener) AUListenerDispose(_listener);
    _scn.playing = NO; _scn.scene = nil;
}

// ---- values
- (float)get:(int)p { AudioUnitParameterValue v = fwh::spec(p).def; [self withAU:[&](AudioUnit u) { AudioUnitGetParameter(u, p, kAudioUnitScope_Global, 0, &v); }]; return v; }
- (void)set:(int)p to:(float)v {
    v = std::fmin(1, std::fmax(0, v));
    [self withAU:[&](AudioUnit u) { AudioUnitParameter ap = {u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
        AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0); }];   // tells the host too (automation, FL's own knobs)
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b {
    AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    [self withAU:[&](AudioUnit u) { e.mArgument.mParameter = {u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
        AUEventListenerNotify(_listener, (__bridge void *)self, &e); }];
}
- (int)matchingMoon { float v[fwh::kNumParams]; for (int i = 0; i < fwh::kNumParams; i++) v[i] = [self get:i]; return fwh::matchingPreset(v); }
- (void)loadMoon:(int)k {
    AUPreset pr{(SInt32)k, nullptr};
    [self withAU:[&](AudioUnit u) {
        AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
        for (int i = 0; i < fwh::kNumParams; i++) {                  // tell the host each control moved
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {u, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerNotify(_listener, (__bridge void *)self, &e);
        }
    }];
    [self setNeedsDisplay:YES];
}
- (NSString *)statusLine {
    if (!_au) return @"THE PLUGIN HAS CLOSED";
    if (_knobDrag >= 0) return kKnobSays[_knobDrag];
    if (_hoverKnob >= 0) return kKnobSays[_hoverKnob];
    // the bow tilted (mod wheel or the Angle setting): its sound leads every line but a knob's
    NSString *tone = _m.angle > 0.04f ? [NSString stringWithFormat:@"BOW TILTED: %s  ·  ", fwh::toneName(fwh::toneAt(_m.angle))] : @"";
    if (_bowing && _bowRod >= 0) return [tone stringByAppendingFormat:@"BOWING ROD %d  ·  %@  ·  KEEP MOVING TO BOW, LET GO FOR ANOTHER", _bowRod + 1, whs::rodNote(_bowRod)];
    if (tone.length) return [tone stringByAppendingString:@"THE MOD WHEEL TILTS THE BOW: SING, FOGHORN, GROAN, GHOST, SQUEAL"];
    if (_hoverRod >= 0) return [NSString stringWithFormat:@"ROD %d  ·  %@  ·  PRESS AND MOVE TO BOW IT", _hoverRod + 1, whs::rodNote(_hoverRod)];
    int m = [self matchingMoon];
    NSString *name = m >= 0 ? @(fwh::preset(m).name) : @"YOUR OWN SETTING";
    return [NSString stringWithFormat:@"%@  ·  DRAG A ROD TO BOW IT  ·  DRAG ANYWHERE ELSE TO SPIN", name];
}

// ---- drawing: the plate, the knobs turned to their values, the moons
- (void)drawRect:(NSRect)dirty {
    [_plate drawInRect:self.bounds fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    for (int k = 0; k < kKnobs; k++) {
        NSPoint c = knobC(k); const float v = [self get:kKnobParam[k]];
        const CGFloat ang = -kArc + 2 * kArc * v, R = knobR(k);
        if (k >= kPainted) {                                     // the new knobs: ticks round them, inked (no box)
            for (int t = 0; t <= 6; t++) {
                const CGFloat a = -kArc + 2 * kArc * t / 6.0 - M_PI / 2, r0 = R + 3, r1 = R + (t % 3 == 0 ? 9 : 6);
                NSBezierPath *tick = [NSBezierPath bezierPath];
                [tick moveToPoint:NSMakePoint(c.x + r0 * std::cos(a), c.y + r0 * std::sin(a))]; [tick lineToPoint:NSMakePoint(c.x + r1 * std::cos(a), c.y + r1 * std::sin(a))];
                tick.lineWidth = 3.2; [rgb(cInk, 0.9) setStroke]; [tick stroke]; tick.lineWidth = 1.4; [rgb(cIce, 0.85) setStroke]; [tick stroke];
            }
        }
        // the painted cap, cut out and turned (its pointer turns with it; the painted ticks round it stay). The new knobs
        // wear the BOW knob's cap, shrunk to their size.
        const NSPoint src = k < kPainted ? c : knobC(0); const CGFloat sR = k < kPainted ? R : knobR(0);
        CGContextSaveGState(g);
        CGContextAddEllipseInRect(g, NSMakeRect(c.x - R, c.y - R, 2 * R, 2 * R)); CGContextClip(g);
        CGContextTranslateCTM(g, c.x, c.y); CGContextRotateCTM(g, ang); CGContextTranslateCTM(g, -c.x, -c.y);
        const NSRect dst = NSMakeRect(c.x - R - 2 * R / sR, c.y - R - 2 * R / sR, 2 * R + 4 * R / sR, 2 * R + 4 * R / sR);
        const NSRect from = NSMakeRect(src.x - sR - 2, src.y - sR - 2, 2 * sR + 4, 2 * sR + 4);
        [_plate drawInRect:dst fromRect:NSMakeRect(from.origin.x, H - NSMaxY(from), from.size.width, from.size.height)    // the image's y runs up
                 operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
        CGContextRestoreGState(g);
        if (k >= kPainted) ink(kKnobName[k], c.x, c.y + R + 7, 10.5, 2, cIce, k == _hoverKnob || k == _knobDrag ? 1.0 : 0.82);
        if (_knobDrag == k) ink([NSString stringWithFormat:@"%d", (int)std::lround(v * 100)], k < kPainted ? c.x : c.x + R + 12, k < kPainted ? c.y - R - 30 : c.y - 9, 15, k < kPainted ? 2 : 0);
    }
    const int on = [self matchingMoon];
    for (int k = 0; k < 6; k++) {
        NSPoint c = moonC(k); const CGFloat R = kMoonR;
        if (k != on) { [rgb(cInk, k == _hoverMoon ? 0.15 : 0.45) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - R - 2, c.y - R - 2, 2 * R + 4, 2 * R + 4)] fill]; }
        if (k == on || k == _hoverMoon) {
            NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - R - 5, c.y - R - 5, 2 * R + 10, 2 * R + 10)];
            ring.lineWidth = k == on ? 3 : 1.5;
            if (k != on) { CGFloat dash[2] = {4, 3}; [ring setLineDash:dash count:2 phase:0]; }
            [rgb(cInk, 0.9) setStroke]; NSBezierPath *shadow = [ring copy]; shadow.lineWidth = ring.lineWidth + 2.5; [shadow stroke];
            [rgb(cIce) setStroke]; [ring stroke];
        }
        if (k == _hoverMoon) ink(@(fwh::preset(k).name), c.x - R - 14, c.y - 9, 12, 1);
    }
}

// ---- the knobs and moons (outside the 3D opening)
- (int)knobAt:(NSPoint)p {
    for (int k = 0; k < kKnobs; k++) {
        NSPoint c = knobC(k); const CGFloat R = knobR(k);
        if (std::hypot(p.x - c.x, p.y - c.y) <= R + 6 || (k >= kPainted && std::fabs(p.x - c.x) < 40 && p.y > c.y && p.y < c.y + R + 22)) return k;   // the knob or its name
    }
    return -1;
}
- (int)moonAt:(NSPoint)p { for (int k = 0; k < 6; k++) { NSPoint c = moonC(k); if (std::hypot(p.x - c.x, p.y - c.y) <= kMoonR + 8) return k; } return -1; }
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int k = [self knobAt:p];
    if (k >= 0) {
        if (e.clickCount >= 2) { int id = kKnobParam[k]; [self gesture:id begin:YES]; [self set:id to:fwh::spec(id).def]; [self gesture:id begin:NO]; return; }
        _knobDrag = k; _knobAt = p; _knobFrom = [self get:kKnobParam[k]]; [self gesture:kKnobParam[k] begin:YES]; [self setNeedsDisplay:YES]; [_over setNeedsDisplay:YES]; return;
    }
    int m = [self moonAt:p]; if (m >= 0) [self loadMoon:m];
}
- (void)mouseDragged:(NSEvent *)e {
    if (_knobDrag < 0) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    float per = (e.modifierFlags & NSEventModifierFlagShift) ? 1200.0f : 220.0f;
    [self set:kKnobParam[_knobDrag] to:_knobFrom + (float)(_knobAt.y - p.y) / per];
}
- (void)mouseUp:(NSEvent *)e { if (_knobDrag >= 0) { [self gesture:kKnobParam[_knobDrag] begin:NO]; _knobDrag = -1; [self setNeedsDisplay:YES]; [_over setNeedsDisplay:YES]; } }
- (void)scrollWheel:(NSEvent *)e {
    int k = [self knobAt:[self convertPoint:e.locationInWindow fromView:nil]]; if (k < 0) return;
    int id = kKnobParam[k]; [self gesture:id begin:YES]; [self set:id to:[self get:id] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002f : 0.02f)]; [self gesture:id begin:NO];
}
- (void)updateTrackingAreas {
    for (NSTrackingArea *t in self.trackingAreas) [self removeTrackingArea:t];
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:self.bounds options:NSTrackingMouseMoved | NSTrackingActiveAlways | NSTrackingInVisibleRect owner:self userInfo:nil]];
    [super updateTrackingAreas];
}
- (void)mouseMoved:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int m = [self moonAt:p];
    if (m != _hoverMoon) { _hoverMoon = m; [self setNeedsDisplay:YES]; }
    int k = [self knobAt:p];                                   // a knob under the mouse says what it does on the status line
    if (k != _hoverKnob) { _hoverKnob = k; [self setNeedsDisplay:YES]; [_over setNeedsDisplay:YES]; }
}

// ---- the 3D opening: bow a rod, or spin
// the rod the mouse would grab: the nearest rod ON SCREEN within kGrab pixels of it (front rods first), so a press near a
// thin rod still catches it. Owner, 2026-11-21: "its also really hard to handle the bow with mouse i keep hitting the other
// things and losing it" -- a press had to land on a 6-pixel rod (else it spun the harp), and a drag hopped to every rod it
// crossed. Now the press reaches kGrab pixels, and once caught the bow stays on that rod until you let go (sceneDragged).
static const CGFloat kGrab = 30;
static CGFloat segDist(NSPoint p, SCNVector3 a, SCNVector3 b) {
    const CGFloat dx = b.x - a.x, dy = b.y - a.y, L2 = dx * dx + dy * dy;
    CGFloat t = L2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / L2 : 0; t = std::fmax(0, std::fmin(1, t));
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}
- (int)rodAtPoint:(NSPoint)p {
    // the nearest rod on screen wins; where a nearer rod actually covers the point (within 5 px of it), that one wins, as
    // the eye sees it. (It used to prefer ANY front rod within 30 px over a back rod right under the mouse: from the old
    // level view the rods stood 2 px apart and that was the only way to reach the front ones.)
    int best = -1, cover = -1; CGFloat bestD = kGrab, coverZ = 2;
    for (int r = 0; r < whs::kRods; r++) {
        const SCNVector3 a = [_scn projectPoint:[_S.rod[r] convertPosition:SCNVector3Make(0, 0, 0) toNode:nil]];
        const SCNVector3 b = [_scn projectPoint:[_S.rod[r] convertPosition:SCNVector3Make(0, whs::rodLen(r), 0) toNode:nil]];
        const CGFloat d = segDist(p, a, b), z = 0.5 * (a.z + b.z);
        if (d < bestD) { bestD = d; best = r; }
        if (d < 5 && z < coverZ) { coverZ = z; cover = r; }
    }
    return cover >= 0 ? cover : best;
}
- (int)rodAt:(NSEvent *)e { return [self rodAtPoint:[_scn convertPoint:e.locationInWindow fromView:nil]]; }
- (void)sendBow {
    FwhBow b{_bowing ? _bowRod : -1, _bowing ? (float)_bowSpeed : 0.0f};
    [self withAU:[&](AudioUnit u) { AudioUnitSetProperty(u, kFwhProperty_Bow, kAudioUnitScope_Global, 0, &b, sizeof b); }];
}
- (void)liftBow { if (_bowing) { _bowing = NO; _bowSpeed = 0; [self sendBow]; } _bowRod = -1; }
- (void)sceneDown:(NSEvent *)e {
    _last = [_scn convertPoint:e.locationInWindow fromView:nil]; _lastT = e.timestamp;
    int r = [self rodAt:e];
    if (r >= 0) { _bowing = YES; _bowRod = r; _bowDist = 0; _bowSpeed = 0; [self sendBow]; }
    else { _spinning = YES; _spinVel = 0; }
    [_over setNeedsDisplay:YES];
}
- (void)sceneDragged:(NSEvent *)e {
    [self noteMouse:e];
    NSPoint p = [_scn convertPoint:e.locationInWindow fromView:nil];
    const double dx = p.x - _last.x, dy = p.y - _last.y, dt = std::max(0.001, e.timestamp - _lastT);
    if (_bowing) {
        _bowDist += std::hypot(dx, dy);                      // the bow stays on the rod it caught, wherever the mouse goes
        _sawOff = std::fmax(-0.5, std::fmin(0.5, _sawOff + (std::fabs(dx) >= std::fabs(dy) ? dx : -dy) * 0.006));   // the 3D bow saws with the hand
    } else if (_spinning) {
        _spin += dx * 0.009; _spinVel = 0.6 * _spinVel + 0.4 * (dx * 0.009 / dt / 60.0);
        _tip = std::fmax(-1.15, std::fmin(-0.05, _tip - dy * 0.004));
        [self pushTurn];
    }
    _last = p; _lastT = e.timestamp;
}
- (void)sceneUp:(NSEvent *)e {
    if (_bowing) [self liftBow];
    if (_spinning && e.timestamp - _lastT > 0.08) _spinVel = 0;      // held still before letting go: no throw
    _spinning = NO; [_over setNeedsDisplay:YES];
}
- (void)noteMouse:(NSEvent *)e {                       // how fast the mouse crosses the harp (the rods sway with it)
    NSPoint p = [_scn convertPoint:e.locationInWindow fromView:nil];
    if (_mouseIn) { _mouseVx += p.x - _mouseAt.x; _mouseVy += p.y - _mouseAt.y; }
    _mouseAt = p; _mouseIn = YES;
}
- (void)sceneMoved:(NSEvent *)e { [self noteMouse:e]; int r = [self rodAt:e]; if (r != _hoverRod) { _hoverRod = r; [_over setNeedsDisplay:YES]; } }
- (void)sceneExited { _mouseIn = NO; if (_hoverRod != -1) { _hoverRod = -1; [_over setNeedsDisplay:YES]; } }
- (void)sceneScroll:(NSEvent *)e { _spinVel += e.scrollingDeltaX * (e.hasPreciseScrollingDeltas ? 0.0006 : 0.006); }
- (void)pushTurn {
    double t = std::fmod(_spin / (2 * M_PI), 1.0); if (t < 0) t += 1;
    if (std::fabs(t - _sentTurn) > 0.0015) { _sentTurn = t; [self set:fwh::kTurn to:(float)t]; }
}

// the rods sway as the mouse passes them (owner 2026-11-22: "the harp should react to mouse movements more"): each rod
// within 70 px of the pointer gets a push the way the pointer is going, more the nearer and faster, and springs back
// over about a second. Screen right is the camera's right; turned into the harp's own frame (it spins).
- (void)swayRods {
    const double vx = _mouseVx, vy = _mouseVy; _mouseVx = _mouseVy = 0;
    const double sp = std::hypot(vx, vy);
    const double c = std::cos(_spin), s = std::sin(_spin);
    for (int i = 0; i < whs::kRods; i++) {
        if (_mouseIn && sp > 0.5) {
            const SCNVector3 a = [_scn projectPoint:[_S.rod[i] convertPosition:SCNVector3Make(0, 0, 0) toNode:nil]];
            const SCNVector3 b = [_scn projectPoint:[_S.rod[i] convertPosition:SCNVector3Make(0, whs::rodLen(i), 0) toNode:nil]];
            const double d = segDist(_mouseAt, a, b);
            if (d < 70) {
                const double k = 0.0009 * (1 - d / 70) * std::fmin(sp, 60) / sp;
                const double wx = vx * k, wz = -vy * k;                      // screen right = world +x, screen up = away (-z)
                const double lx = c * wx - s * wz, lz = s * wx + c * wz;      // into the harp's turned frame
                _leanV[i][0] += (float)(lz * 1.0); _leanV[i][1] += (float)(-lx * 1.0);
            }
        }
        for (int j = 0; j < 2; j++) {                                        // a damped spring: about 1.3 swings a second
            _leanV[i][j] += -_lean[i][j] * 0.07f - _leanV[i][j] * 0.09f;
            _lean[i][j] = std::fmax(-0.12f, std::fmin(0.12f, _lean[i][j] + _leanV[i][j]));
        }
    }
}

// where the bow goes: on the rod being bowed (sawing along it), else leaning on the pedestal
- (void)placeBow:(BOOL)now {
    int rod = -1; double speed = 0; BOOL ghost = NO;
    if (_bowing && _bowRod >= 0) { rod = _bowRod; speed = _bowSpeed; }
    else if (_m.bowRod >= 0 && _m.bowRod < whs::kRods && _m.bowSpeed > 0.02f) { rod = _m.bowRod; speed = _m.bowSpeed; }
    else if (_hoverRod >= 0 && !_spinning) { rod = _hoverRod; ghost = YES; }   // the bow waits, faint, on the rod a press would take
    _sawPhase += speed * 0.22;
    if (!_bowing) _sawOff *= 0.9;
    _S.bow.opacity = ghost ? 0.4 : 1.0;
    [SCNTransaction begin];
    SCNTransaction.animationDuration = (rod != _shownBow && !now) ? 0.18 : 0;
    if (rod >= 0) {
        const double a = whs::rodAngle(rod) + _spin, Rr = whs::kRimR + whs::kRodR + 0.03, y = whs::kRimY - 0.1 + whs::rodLen(rod) * 0.55;
        // the mouse's bow goes where the hand goes; a held key's bow saws at PACE, stroke for stroke with the sound
        const double saw = _bowing ? _sawOff : ghost ? 0.0 : _m.handOn ? 0.45 * _m.hand : 0.4 * std::sin(_sawPhase);
        const double tx = std::cos(a), tz = -std::sin(a);
        _S.bow.position = SCNVector3Make(Rr * std::sin(a) + tx * saw, y, Rr * std::cos(a) + tz * saw);
        _S.bow.eulerAngles = SCNVector3Make(0, a, -1.1 * _m.angle);   // ANGLE: the bow tilts on the rod as the wheel goes up
    } else {
        _S.bow.position = SCNVector3Make(-2.05, 1.18, 0.75);
        _S.bow.eulerAngles = SCNVector3Make(0.0, 0.35, -1.28);
    }
    [SCNTransaction commit];
    _shownBow = rod;
}

- (void)tick {
    if (!_au) return;
    FwhMeter m{}; UInt32 sz = sizeof m; OSStatus r = -1; AudioUnit was = _au;
    if (!frost::live::with(was, [&] { r = AudioUnitGetProperty(was, kFwhProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz); })) { [self auGone:was]; return; }
    if (r == noErr) _m = m;
    _clock += 1.0 / 60;
    // the window's bow: speed from how far the mouse moved since the last tick
    if (_bowing) {
        const double target = std::fmin(1.0, _bowDist * 60.0 / 900.0);
        _bowSpeed += (target - _bowSpeed) * (target > _bowSpeed ? 0.5 : 0.15); _bowDist = 0;
        [self sendBow];
    }
    // the harp turns on after a throw, slowing
    if (!_spinning && std::fabs(_spinVel) > 1e-4) { _spin += _spinVel; _spinVel *= 0.955; [self pushTurn]; }
    else if (!_spinning) {                                  // otherwise it faces wherever TURN says (automation, a saved song)
        double want = 2 * M_PI * [self get:fwh::kTurn], d = std::remainder(want - _spin, 2 * M_PI);
        if (std::fabs(d) > 0.01) _spin += d * 0.2;
    }
    [self swayRods];
    [SCNTransaction begin]; SCNTransaction.animationDuration = 0;
    _S.harp.eulerAngles = SCNVector3Make(0, _spin, 0);
    _S.cameraPivot.eulerAngles = SCNVector3Make(_tip, 0, 0);
    float total = 0;
    for (int i = 0; i < whs::kRods; i++) {
        float target = std::fmin(1.0f, _m.rod[i] * 6.0f);
        _glow[i] += (target - _glow[i]) * (target > _glow[i] ? 0.5f : 0.08f); total += _glow[i];
        // the rod a press would catch shows lighter, and the one the mouse is bowing more so (lightness, never a colour)
        const double aim = (!_bowing && i == _hoverRod) ? 0.9 : (_bowing && i == _bowRod) ? 0.7 : 0.0;
        _S.rodMat[i].emission.intensity = 0.12 + 2.4 * _glow[i] + aim;
        // a singing rod trembles (seen as a shiver at its tip)
        const float sh = 0.012f * _glow[i];
        _S.rod[i].eulerAngles = SCNVector3Make(sh * std::sin(_clock * 37 + i) + _lean[i][0], 0, sh * std::cos(_clock * 41 + i * 1.7) + _lean[i][1]);
    }
    _S.bowlLight.light.intensity = 300 + 2600 * std::fmin(1.5f, total * 0.5f);
    _S.waterMat.emission.intensity = 0.06 + 0.3 * std::fmin(1.0f, total * 0.4f);
    // the water leans where the sound's water leans (sloshX toward the front, sloshY toward the right, in the room)
    _S.water.eulerAngles = SCNVector3Make(-0.2 * _m.sloshX, 0, 0.2 * _m.sloshY);
    [SCNTransaction commit];
    const int tone = _m.angle > 0.04f ? fwh::toneAt(_m.angle) : -1;
    if (tone != _shownTone) { _shownTone = tone; [_over setNeedsDisplay:YES]; }
    [self placeBow:NO];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Water Harp"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { frost::live::onGone(fwhViewsAUGone); return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
