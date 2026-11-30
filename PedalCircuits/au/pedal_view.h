// THE FROST PEDAL WINDOW KIT: what the Blue Box + Phase 90 window (au/PedalView.mm) and the Bass Maker window
// (au/BassView.mm) share, in one place: the drawing helpers, a base view that talks to the Audio Unit's parameters
// (the host hears every change, automation included), the knob, the stomp switch with its LED, the slide switch, the
// screws and the brushed enclosure, and the whole mouse (drag with Shift = fine, double-click = default, scroll =
// nudge, click a switch / its LED / a slide switch to toggle). A window subclasses PV_BASE and supplies its layout
// (drawRect, knobAt / switchAt, optional sliders) and its words.
// He is colour-blind: on/off reads by lightness, a glow and the words ON/OFF, never by hue alone.
//
// Objective-C class names live in ONE process-wide namespace, and FL loads every plugin into one process: define
// PV_BASE (unique to the plugin AND its window version) before including this file, and kParams / ParamSpec (the
// plugin's frost::Param table) with it. Each bundle compiles its own copy under its own names.
#pragma once
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)
#include "../../FrostSuite/kit/live_view.h"     // keepWithFLSoon: the window stays on FL's desktop (host_window.h)
#include "../../FrostSuite/kit/plain_words.hpp"   // the plain words every window draws (text() below)

#ifndef PV_BASE
#error "define PV_BASE (a class name unique to this plugin and window version) before including pedal_view.h"
#endif

static NSColor *rgb(int hex, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255) / 255.0 green:((hex >> 8) & 255) / 255.0 blue:(hex & 255) / 255.0 alpha:a];
}
static CGPoint polar(CGFloat cx, CGFloat cy, CGFloat r, CGFloat a) {   // a: radians clockwise from 12 o'clock, y down
    return CGPointMake(cx + r * std::sin(a), cy - r * std::cos(a));
}
static void text(NSString *s, CGFloat x, CGFloat y, NSFont *f, NSColor *c, CGFloat kern = 0, int align = 0) {
    // every word a window draws comes through here, so a spec-sheet engine name ("INPUT VOLTS AT 0 DBFS", "MICRO AMP
    // CIRCUIT") is drawn as its plain word (FrostSuite/kit/plain_words.hpp; owner, 2026-11-27: "Plain words on them too")
#ifndef FROST_PLAIN_CONTROL   /* the word check's control build draws the engine names, to prove it can go red */
    { char plain[128]; if (s && frost::plainWord(s.UTF8String, plain, sizeof plain)) s = @(plain); }
#endif
#ifdef FROST_TEXT_LOG
    if (s) fprintf(stderr, "TEXT\t%s\n", s.UTF8String);   // the design-view word check reads every drawn word
#endif
    NSDictionary *at = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c, NSKernAttributeName: @(kern)};
    NSSize sz = [s sizeWithAttributes:at];
    CGFloat ox = align == 0 ? -sz.width / 2 : (align < 0 ? 0 : -sz.width);
    [s drawAtPoint:NSMakePoint(x + ox, y - sz.height / 2) withAttributes:at];
}
static NSFont *font(NSString *name, CGFloat size, BOOL bold = YES) {
    NSFont *f = [NSFont fontWithName:name size:size];
    return f ?: (bold ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size]);
}

// a control on the panel: its parameter, centre (x, y), radius r (a slider: x, top of the track y, length r), label
struct Ctl { int param; CGFloat x, y, r; const char *label; };
// which knob of `ks` is under p (a little past its rim counts), else -1
template <size_t N> static int pvKnobAt(const Ctl (&ks)[N], NSPoint p) {
    for (const Ctl &k : ks) if (std::hypot(p.x - k.x, p.y - k.y) <= k.r + 10) return k.param;
    return -1;
}
// which stomp switch of `ss` is under p, the switch itself or its LED `ledDY` above it, else -1
template <size_t N> static int pvStompAt(const Ctl (&ss)[N], CGFloat ledDY, NSPoint p) {
    for (const Ctl &s : ss)
        if (std::hypot(p.x - s.x, p.y - s.y) <= s.r + 8 || std::hypot(p.x - s.x, p.y - (s.y + ledDY)) <= 16) return s.param;
    return -1;
}
// is p on a slide switch centred at (x, y), `halfW` wide each side
static bool pvOnSlide(NSPoint p, CGFloat x, CGFloat y, CGFloat halfW) { return std::fabs(p.x - x) <= halfW && std::fabs(p.y - y) <= 18; }

// a row (or column) of nameplates for an Indexed parameter: plate i of n is at pvPlate(pk, i); the chosen one is framed
// and bright, the others dim and unframed (shape and lightness, never hue: he is colour-blind)
struct Picker { int param; CGFloat x, y, w, h; int n; bool vertical; };
static NSRect pvPlate(const Picker &pk, int i) {
    return pk.vertical ? NSMakeRect(pk.x, pk.y + i * pk.h, pk.w, pk.h - 6) : NSMakeRect(pk.x + i * pk.w, pk.y, pk.w - 8, pk.h);
}
template <size_t N> static int pvPickerAt(const Picker (&ps)[N], NSPoint p, int *param) {
    for (const Picker &pk : ps)
        for (int i = 0; i < pk.n; i++) if (NSPointInRect(p, pvPlate(pk, i))) { *param = pk.param; return i; }
    return -1;
}

// the enclosure's look: body gradient (top to bottom), the streaks' random seed and count, the sheen's strength, and
// an optional pale stripe under the name (the Bass Maker's, so the two pedals differ by lightness, not only by hue)
struct Shell { int c0, c1, c2; long seed; int streaks; CGFloat sheen; bool stripe; };

@interface PV_BASE : NSView {
@protected
    AudioUnit _au;
    AUEventListenerRef _listener;
    int _drag;            // parameter being dragged, -1 none
    CGFloat _lastY;
    int _pressed;         // switch held down, -1 none
    int _ink;             // the lettering colour (hex): cream on dark enclosures, ink on pale ones
    CGFloat _minPt;       // no word drawn smaller than this (SUITE.md "Readable windows": 13 for new windows)
}
- (instancetype)initWithAU:(AudioUnit)au size:(NSSize)size params:(int)n;
- (instancetype)initSuiteWithAU:(AudioUnit)au size:(NSSize)size;   // every kParams, words 13 pt or more (new windows)
- (void)title:(NSString *)name sub:(NSString *)sub;                 // the pedal's name and the line under it, beside FROST
- (float)get:(int)p;
- (void)set:(int)p to:(float)v;
- (void)gesture:(int)p begin:(BOOL)b;
- (void)led:(int)param x:(CGFloat)lx y:(CGFloat)ly g:(CGContextRef)g;
- (float)norm:(int)p;
- (CGFloat)pt:(CGFloat)size;                     // a font size, never under _minPt
- (BOOL)pale;                                    // a pale enclosure: the lettering (_ink) is dark
// for the subclass to override
- (NSString *)valueText:(int)p;                     // default: "NN%"
- (BOOL)smallKnob:(const Ctl &)k;                   // default NO: a small trim knob, labelled to its left
- (int)knobAt:(NSPoint)p;                           // default -1
- (int)switchAt:(NSPoint)p;                         // default -1
- (int)sliderAt:(NSPoint)p;                         // default -1
- (BOOL)sliderAcross:(int)param;                    // default NO: YES = the slider runs left to right (x = its left end, y = its line, r = its length)
- (int)choiceAt:(NSPoint)p param:(int *)param;      // default -1: which nameplate of which picker is under p
- (const Ctl *)sliderFor:(int)param;                // default nullptr
- (CGFloat)sliderY:(const Ctl &)s;
@end

static void pvListenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {
    [(__bridge PV_BASE *)ref setNeedsDisplay:YES];
}

@implementation PV_BASE

- (instancetype)initWithAU:(AudioUnit)au size:(NSSize)size params:(int)n {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, size.width, size.height)])) return nil;
    _au = au; _drag = -1; _pressed = -1; _ink = 0xf3ead3; _minPt = 0;
    if (AUEventListenerCreate(pvListenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < n; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    return self;
}
- (void)dealloc { if (_listener) AUListenerDispose(_listener); }
- (instancetype)initSuiteWithAU:(AudioUnit)au size:(NSSize)size {
    if ((self = [self initWithAU:au size:size params:(int)std::size(kParams)])) _minPt = 13;   // SUITE.md "Readable windows"
    return self;
}
- (void)title:(NSString *)name sub:(NSString *)sub {
    if (name) text([name uppercaseString], 168, 34, font(@"AvenirNextCondensed-Bold", [self pt:24]), rgb(_ink), 4, -1);
    text(sub, 168, name ? 60 : 46, font(@"AvenirNextCondensed-Bold", [self pt:name ? 13 : 16]), rgb(_ink, 0.8), 1.6, -1);
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
// in a window: keep it, and FL's frame, on FL's desktop (added 2026-11-23: the pedal and amp windows never did)
- (void)viewDidMoveToWindow { [super viewDidMoveToWindow]; if (self.window) frost::liveview::keepWithFLSoon(self); }

- (float)get:(int)p { AudioUnitParameterValue v = 0; AudioUnitGetParameter(_au, p, kAudioUnitScope_Global, 0, &v); return v; }
- (void)set:(int)p to:(float)v {
    // past the pedal's own knobs is the footswitch FROST_PEDAL_AU_WINDOW adds: 0 or 1 (kParams has no row for it)
    if (p < (int)std::size(kParams)) v = std::fmin(kParams[p].max, std::fmax(kParams[p].min, v));
    else v = v >= 0.5f ? 1 : 0;
    AudioUnitParameter ap = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0);   // tells the host too (automation, FL's own knobs)
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b {
    AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    e.mArgument.mParameter = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUEventListenerNotify(_listener, (__bridge void *)self, &e);
}
- (float)norm:(int)p {
    if (p >= (int)std::size(kParams)) return [self get:p];              // the footswitch: 0 or 1 already
    const ParamSpec &s = kParams[p]; return ([self get:p] - s.min) / (s.max - s.min);
}
- (CGFloat)pt:(CGFloat)size { return std::fmax(size, _minPt); }
- (BOOL)pale { return 0.299 * ((_ink >> 16) & 255) + 0.587 * ((_ink >> 8) & 255) + 0.114 * (_ink & 255) < 128; }

- (NSString *)valueText:(int)p { return [NSString stringWithFormat:@"%.0f%%", [self get:p]]; }
- (BOOL)smallKnob:(const Ctl &)k { return NO; }
- (int)knobAt:(NSPoint)p { return -1; }
- (int)switchAt:(NSPoint)p { return -1; }
- (int)sliderAt:(NSPoint)p { return -1; }
- (BOOL)sliderAcross:(int)param { return NO; }
- (int)choiceAt:(NSPoint)p param:(int *)param { return -1; }
- (const Ctl *)sliderFor:(int)param { return nullptr; }
- (CGFloat)sliderY:(const Ctl &)s { return s.y + s.r * (1 - [self norm:s.param]); }

// ---------------------------------------------------------------- drawing
// the background, the enclosure (brushed, bevelled), the four screws and the FROST name
- (void)shell:(const Shell &)sh g:(CGContextRef)g {
    const CGFloat W = self.bounds.size.width, H = self.bounds.size.height;
    [rgb(0x15161a) setFill]; NSRectFill(self.bounds);
    NSRect box = NSInsetRect(self.bounds, 5, 5);
    NSBezierPath *shell = [NSBezierPath bezierPathWithRoundedRect:box xRadius:24 yRadius:24];
    NSGradient *body = [[NSGradient alloc] initWithColors:@[rgb(sh.c0), rgb(sh.c1), rgb(sh.c2)]];
    [body drawInBezierPath:shell angle:90];
    CGContextSaveGState(g); [shell addClip];
    srand48(sh.seed);
    for (int i = 0; i < sh.streaks; i++) {                // brushed-metal streaks
        CGFloat x = box.origin.x + drand48() * box.size.width;
        [rgb(drand48() < 0.5 ? 0xffffff : 0x000000, 0.025 + 0.03 * drand48()) setStroke];
        NSBezierPath *l = [NSBezierPath bezierPath]; [l moveToPoint:NSMakePoint(x, box.origin.y)];
        [l lineToPoint:NSMakePoint(x + 2, NSMaxY(box))]; l.lineWidth = 0.6 + drand48(); [l stroke];
    }
    if (sh.stripe) {
        [rgb(_ink, 0.92) setFill]; NSRectFill(NSMakeRect(box.origin.x, 74, box.size.width, 5));   // the pale stripe
        [rgb(_ink, 0.92) setFill]; NSRectFill(NSMakeRect(box.origin.x, 83, box.size.width, 1.5));
    }
    NSGradient *sheen = [[NSGradient alloc] initWithColors:@[rgb(0xffffff, sh.sheen), rgb(0xffffff, 0.0)]];
    [sheen drawInRect:NSMakeRect(box.origin.x, box.origin.y, box.size.width, 70) angle:90];
    CGContextRestoreGState(g);
    [rgb(0xffffff, 0.30) setStroke]; NSBezierPath *hi = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(box, 1.5, 1.5) xRadius:23 yRadius:23];
    hi.lineWidth = 1.2; [hi stroke];
    [rgb(0x000000, 0.7) setStroke]; shell.lineWidth = 2; [shell stroke];

    for (CGPoint s : {CGPointMake(24, 24), CGPointMake(W - 24, H - 24), CGPointMake(24, H - 24), CGPointMake(W - 24, 24)}) [self screw:s g:g];
    text(@"FROST", 48, 44, font(@"Futura-CondensedExtraBold", [self pt:34]), rgb(_ink), 3, -1);   // cream silkscreen
}

- (void)screw:(CGPoint)c g:(CGContextRef)g {
    NSRect r = NSMakeRect(c.x - 7, c.y - 7, 14, 14);
    NSGradient *m = [[NSGradient alloc] initWithColors:@[rgb(0xe8e8e8), rgb(0x8a8a8a), rgb(0x4a4a4a)]];
    [m drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:r] relativeCenterPosition:NSMakePoint(-0.4, 0.4)];
    [rgb(0x000000, 0.6) setStroke];
    NSBezierPath *slot = [NSBezierPath bezierPath]; [slot moveToPoint:NSMakePoint(c.x - 5, c.y - 2)]; [slot lineToPoint:NSMakePoint(c.x + 5, c.y + 2)];
    slot.lineWidth = 1.6; [slot stroke];
}

// a slide switch for a two-way parameter: the lever sits on the side that is chosen, that word is bright and the
// other dim, and the line under it says what it does (shape, lightness and words; no colour)
- (void)modeSwitch:(int)param x:(CGFloat)cx y:(CGFloat)cy off:(NSString *)offWord on:(NSString *)onWord
           offLine:(NSString *)offLine onLine:(NSString *)onLine g:(CGContextRef)g {
    BOOL mono = [self get:param] >= 0.5f, down = _pressed == param;
    NSRect slot = NSMakeRect(cx - 23, cy - 10, 46, 20);
    [rgb(0x05070c, 0.85) setFill]; [[NSBezierPath bezierPathWithRoundedRect:slot xRadius:10 yRadius:10] fill];
    [rgb(0xffffff, 0.18) setStroke]; NSBezierPath *lip = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(slot, -1, -1) xRadius:11 yRadius:11];
    lip.lineWidth = 1; [lip stroke];
    CGFloat lx = cx + (mono ? 12 : -12), lr = down ? 7 : 8;
    CGContextSaveGState(g);
    CGContextSetShadowWithColor(g, CGSizeMake(0, 3), 4, rgb(0x000000, 0.6).CGColor);
    [rgb(0x777777) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(lx - lr, cy - lr, 2 * lr, 2 * lr)] fill];
    CGContextRestoreGState(g);
    NSGradient *chrome = [[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xb5b5ba), rgb(0x5d5d62)]];
    [chrome drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(lx - lr, cy - lr, 2 * lr, 2 * lr)] relativeCenterPosition:NSMakePoint(-0.3, 0.45)];
    text(offWord, cx - 31, cy, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(_ink, mono ? 0.35 : 1.0), 1.5, 1);
    text(onWord, cx + 31, cy, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(_ink, mono ? 1.0 : 0.35), 1.5, -1);
    text(mono ? onLine : offLine, cx, cy + 24, font(@"AvenirNextCondensed-Medium", [self pt:10]), rgb(_ink, 0.75), 1.2);
}

- (void)knob:(const Ctl &)k g:(CGContextRef)g {
    BOOL small = [self smallKnob:k], tight = k.r < 34;
    CGFloat cx = k.x, cy = k.y, r = k.r, a0 = -0.75 * M_PI, a1 = 0.75 * M_PI;
    CGFloat a = a0 + (a1 - a0) * [self norm:k.param];
    NSColor *cream = rgb(_ink);

    // scale: ticks and a lit arc up to the value (lightness, not hue)
    if (!small) {
        for (int i = 0; i <= 10; i++) {
            CGFloat t = a0 + (a1 - a0) * i / 10.0;
            NSBezierPath *tk = [NSBezierPath bezierPath];
            CGPoint p0 = polar(cx, cy, r + 9, t), p1 = polar(cx, cy, r + (i % 5 ? 13 : 16), t);
            [tk moveToPoint:p0]; [tk lineToPoint:p1]; tk.lineWidth = i % 5 ? 1.2 : 2; [rgb(_ink, 0.8) setStroke]; [tk stroke];
        }
        text(@"0", polar(cx, cy, r + 25, a0).x, polar(cx, cy, r + 25, a0).y, font(@"AvenirNextCondensed-DemiBold", [self pt:10]), rgb(_ink, 0.7));
        text(@"10", polar(cx, cy, r + 25, a1).x, polar(cx, cy, r + 25, a1).y, font(@"AvenirNextCondensed-DemiBold", [self pt:10]), rgb(_ink, 0.7));
    }
    CGFloat ar = r + (small ? 5 : 6);
    CGContextSetLineCap(g, kCGLineCapRound);
    CGContextSetLineWidth(g, small ? 2.5 : 3.5);
    // on a pale enclosure (dark lettering) the lit part is the dark ink and the rest pale, so it still reads by lightness
    BOOL pale = [self pale];
    CGContextSetStrokeColorWithColor(g, (pale ? rgb(0xffffff, 0.55) : rgb(0x000000, 0.45)).CGColor);
    CGContextAddArc(g, cx, cy, ar, a0 - M_PI_2, a1 - M_PI_2, 0); CGContextStrokePath(g);
    CGContextSetStrokeColorWithColor(g, (pale ? rgb(_ink, 0.95) : rgb(0xfff6dc, 0.95)).CGColor);
    CGContextAddArc(g, cx, cy, ar, a0 - M_PI_2, a - M_PI_2, 0); CGContextStrokePath(g);

    // drop shadow, knurled skirt, cap
    CGContextSaveGState(g);
    CGContextSetShadowWithColor(g, CGSizeMake(0, 5), 9, rgb(0x000000, 0.65).CGColor);
    [rgb(0x101010) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - r, cy - r, 2 * r, 2 * r)] fill];
    CGContextRestoreGState(g);
    NSGradient *skirt = [[NSGradient alloc] initWithColors:@[rgb(0x4a4a4e), rgb(0x1b1b1d), rgb(0x0c0c0d)]];
    [skirt drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - r, cy - r, 2 * r, 2 * r)] relativeCenterPosition:NSMakePoint(-0.3, 0.5)];
    int ridges = small ? 18 : 40;
    for (int i = 0; i < ridges; i++) {
        CGFloat t = 2 * M_PI * i / ridges + a;
        NSBezierPath *rd = [NSBezierPath bezierPath];
        [rd moveToPoint:polar(cx, cy, r * 0.80, t)]; [rd lineToPoint:polar(cx, cy, r * 0.98, t)];
        rd.lineWidth = small ? 1 : 1.6; [rgb(0x000000, 0.55) setStroke]; [rd stroke];
        NSBezierPath *rh = [NSBezierPath bezierPath];
        [rh moveToPoint:polar(cx, cy, r * 0.80, t + 0.04)]; [rh lineToPoint:polar(cx, cy, r * 0.98, t + 0.04)];
        rh.lineWidth = 0.8; [rgb(0xffffff, 0.10) setStroke]; [rh stroke];
    }
    CGFloat cr = r * 0.70;
    NSGradient *cap = [[NSGradient alloc] initWithColors:@[rgb(0x5a5a60), rgb(0x232326), rgb(0x0e0e10)]];
    [cap drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - cr, cy - cr, 2 * cr, 2 * cr)] relativeCenterPosition:NSMakePoint(-0.35, 0.45)];
    [rgb(0xffffff, 0.18) setStroke];
    NSBezierPath *rim = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - cr, cy - cr, 2 * cr, 2 * cr)]; rim.lineWidth = 1; [rim stroke];
    // pointer
    NSBezierPath *ptr = [NSBezierPath bezierPath];
    [ptr moveToPoint:polar(cx, cy, r * 0.22, a)]; [ptr lineToPoint:polar(cx, cy, r * 0.93, a)];
    ptr.lineCapStyle = NSLineCapStyleRound;
    ptr.lineWidth = small ? 4 : 7; [rgb(0x000000, 0.75) setStroke]; [ptr stroke];     // a dark edge, so it reads on any cap
    ptr.lineWidth = small ? 2.5 : 4.5; [rgb(0xffffff) setStroke]; [ptr stroke];

    // label and value
    if (small) {
        text([[NSString stringWithUTF8String:k.label] uppercaseString], cx - r - 10, cy - 4, font(@"AvenirNextCondensed-Bold", [self pt:10]), cream, 1.5, 1);
        text([self valueText:k.param], cx - r - 10, cy + 9, font(@"AvenirNextCondensed-Medium", [self pt:10]), rgb(_ink, 0.75), 0.5, 1);
    } else {
        text([[NSString stringWithUTF8String:k.label] uppercaseString], cx, cy + r + 30, font(@"AvenirNextCondensed-Bold", [self pt:(tight ? 12 : (k.r > 48 ? 18 : 14))]), cream, 3);
        text([self valueText:k.param], cx, cy + r + 47, font(@"AvenirNextCondensed-Medium", [self pt:12]), rgb(_ink, _drag == k.param ? 1.0 : 0.7), 1);
    }
}

// a pedal's LED: on = a white-hot lens with a glow, off = a dark lens; the word ON / OFF beside it says which
- (void)led:(int)param x:(CGFloat)lx y:(CGFloat)ly g:(CGContextRef)g {
    BOOL on = [self get:param] >= 0.5f;
    NSRect led = NSMakeRect(lx - 7, ly - 7, 14, 14);
    if (on) {                                             // the glow: a blurred fill behind the lens (a gradient casts none)
        CGContextSaveGState(g);
        CGContextSetShadowWithColor(g, CGSizeZero, 18, rgb(0xff5a40, 1.0).CGColor);
        [rgb(0xff5a40) setFill]; [[NSBezierPath bezierPathWithOvalInRect:led] fill];
        [[NSBezierPath bezierPathWithOvalInRect:led] fill];
        CGContextRestoreGState(g);
    }
    CGContextSaveGState(g);
    NSGradient *lens = on ? [[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xffb0a0), rgb(0xff3a2a)]]
                          : [[NSGradient alloc] initWithColors:@[rgb(0x5a2a26), rgb(0x2a0e0c), rgb(0x160605)]];
    [lens drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:led] relativeCenterPosition:NSMakePoint(-0.2, 0.3)];
    CGContextRestoreGState(g);
    [rgb(0x000000, 0.7) setStroke]; NSBezierPath *bez = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(led, -1.5, -1.5)]; bez.lineWidth = 2; [bez stroke];
    text(on ? @"ON" : @"OFF", lx + 22, ly, font(@"AvenirNextCondensed-Bold", [self pt:11]), rgb(_ink, on ? 1.0 : 0.45), 1.5, -1);
}

// a rocker treadle for a slider parameter (a wah, the Uni-Vibe's speed pedal), seen from above on its chrome base: a
// pale bar across the rubber marks where your foot has it, with the value on it; TOE at the far end, HEEL at the near
- (void)treadle:(const Ctl &)s width:(CGFloat)w g:(CGContextRef)g { [self treadle:s width:w strips:NO g:g]; }
// `strips` YES = the Uni-Vibe foot control's top: a chrome plate with two long rubber strips instead of one ridged pad
- (void)treadle:(const Ctl &)s width:(CGFloat)w strips:(BOOL)strips g:(CGContextRef)g {
    CGFloat x0 = s.x - w / 2, top = s.y, my = [self sliderY:s];
    NSRect base = NSMakeRect(x0 - 14, top - 14, w + 28, s.r + 28);
    CGContextSaveGState(g);
    CGContextSetShadowWithColor(g, CGSizeMake(0, 6), 10, rgb(0x000000, 0.6).CGColor);
    [rgb(0x777777) setFill]; [[NSBezierPath bezierPathWithRoundedRect:base xRadius:16 yRadius:16] fill];
    CGContextRestoreGState(g);
    NSGradient *chrome = [[NSGradient alloc] initWithColors:@[rgb(0xf2f2f4), rgb(0xa9a9ae), rgb(0x5d5d62), rgb(0xc9c9cd)]];
    [chrome drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:base xRadius:16 yRadius:16] angle:0];
    NSRect pad = NSMakeRect(x0, top, w, s.r);
    NSGradient *rubber = [[NSGradient alloc] initWithColors:@[rgb(0x3a3a3e), rgb(0x1a1a1c), rgb(0x0c0c0d)]];
    if (strips) {
        for (int i = 0; i < 2; i++) {
            NSRect st = NSMakeRect(x0 + w * (i ? 0.56 : 0.10), top + 8, w * 0.34, s.r - 16);
            [rubber drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:st xRadius:st.size.width / 2 yRadius:st.size.width / 2] angle:-90];
        }
    } else
        [rubber drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:pad xRadius:10 yRadius:10] angle:-90];
    for (CGFloat y = top + 16; !strips && y < top + s.r - 10; y += 16) {   // the moulded ridges
        [rgb(0x000000, 0.6) setFill]; NSRectFillUsingOperation(NSMakeRect(x0 + 14, y, w - 28, 3), NSCompositingOperationSourceOver);
        [rgb(0xffffff, 0.07) setFill]; NSRectFillUsingOperation(NSMakeRect(x0 + 14, y + 3, w - 28, 1), NSCompositingOperationSourceOver);
    }
    [self treadleMark:s width:w toeY:top - 30 heelY:top + s.r + 30 g:g];
}
// where your foot has a treadle: a pale bar across it with the value on it, and the words TOE and HEEL at the given
// heights (a wah that draws its own rocker calls this alone)
- (void)treadleMark:(const Ctl &)s width:(CGFloat)w toeY:(CGFloat)ty heelY:(CGFloat)hy g:(CGContextRef)g {
    CGFloat x0 = s.x - w / 2, top = s.y, my = [self sliderY:s];
    CGContextSaveGState(g);
    CGContextSetShadowWithColor(g, CGSizeMake(0, 3), 6, rgb(0x000000, 0.8).CGColor);
    [rgb(0xfff6dc) setFill]; [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 6, my - 6, w - 12, 12) xRadius:6 yRadius:6] fill];
    CGContextRestoreGState(g);
    CGFloat vy = my - top < 34 ? my + 24 : my - 24;                      // the value: above the bar, below it near the toe
    text([self valueText:s.param], s.x, vy, font(@"AvenirNextCondensed-Bold", [self pt:16]), rgb(0xfff6dc), 1.5);
    text(@"TOE", s.x, ty, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(_ink, 0.85), 2);
    text(@"HEEL", s.x, hy, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(_ink, 0.85), 2);
}

// THE REAL PEDAL, FROST VERSION (his ask 2026-11-23: "stay the color and keep the knobs where they are but clearly be
// frost versions"): the pedal drawn in its real shape and colour with its knobs where the real ones sit, FROST where
// the maker's logo was. The window around it is a dark floor.
- (void)floor:(CGContextRef)g {
    NSGradient *f = [[NSGradient alloc] initWithColors:@[rgb(0x2a2b30), rgb(0x18191c), rgb(0x0e0e10)]];
    [f drawInRect:self.bounds angle:-90];
}
// a box with a sloped top (the Tube Screamer's, the Tycobrahe Octavia's): the top face down to `slope` of the height,
// a thin bright edge where it bends, the front face below; returns the outline for the caller's clipping
- (NSBezierPath *)wedge:(NSRect)r color:(int)hex radius:(CGFloat)rad slope:(CGFloat)f g:(CGContextRef)g {
    NSColor *c = rgb(hex); CGFloat bend = r.origin.y + f * r.size.height, edgeH = 0.014 * r.size.height;
    NSBezierPath *shell = [NSBezierPath bezierPathWithRoundedRect:r xRadius:rad yRadius:rad];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [c setFill]; [shell fill]; CGContextRestoreGState(g);
    CGContextSaveGState(g); [shell addClip];
    [[[NSGradient alloc] initWithColors:@[[c blendedColorWithFraction:0.12 ofColor:NSColor.whiteColor], c]]
        drawInRect:NSMakeRect(r.origin.x, r.origin.y, r.size.width, bend - r.origin.y) angle:-90];
    [[[NSGradient alloc] initWithColors:@[[c blendedColorWithFraction:0.45 ofColor:NSColor.whiteColor],
                                          [c blendedColorWithFraction:0.15 ofColor:NSColor.whiteColor]]]
        drawInRect:NSMakeRect(r.origin.x, bend, r.size.width, edgeH) angle:-90];
    [[[NSGradient alloc] initWithColors:@[[c blendedColorWithFraction:0.08 ofColor:NSColor.blackColor],
                                          [c blendedColorWithFraction:0.24 ofColor:NSColor.blackColor]]]
        drawInRect:NSMakeRect(r.origin.x, bend + edgeH, r.size.width, NSMaxY(r) - bend - edgeH) angle:-90];
    CGContextRestoreGState(g);
    [rgb(0x000000, 0.55) setStroke]; shell.lineWidth = 2; [shell stroke];
    return shell;
}
// hammertone paint inside `clip`: a fixed scatter of fine light and dark flecks over the rect `b`
- (void)hammertone:(NSBezierPath *)clip rect:(NSRect)b g:(CGContextRef)g {
    CGContextSaveGState(g); [clip addClip];
    uint32_t seed = 41; int n = (int)(b.size.width * b.size.height / 70);
    for (int i = 0; i < n; i++) {
        seed = seed * 1664525u + 1013904223u; CGFloat x = b.origin.x + (seed >> 8) / 16777216.0 * b.size.width;
        seed = seed * 1664525u + 1013904223u; CGFloat y = b.origin.y + (seed >> 8) / 16777216.0 * b.size.height;
        seed = seed * 1664525u + 1013904223u; CGFloat sz = 0.8 + (seed >> 28) / 10.0;
        [((seed >> 8) & 1 ? rgb(0xffffff, 0.06) : rgb(0x000000, 0.10)) setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x, y, sz, sz)] fill];
    }
    CGContextRestoreGState(g);
}
// panel hardware: a chrome jack socket, a slotted chrome screw, and a red jewel lamp in a chrome bezel (lit = a
// white-hot centre with a glow, off = dark: it reads by lightness)
- (void)jack:(NSPoint)c g:(CGContextRef)g {
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 15, c.y - 15, 30, 30)] angle:-60];
    [rgb(0x050505) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 7, c.y - 7, 14, 14)] fill];
}
- (void)screw:(NSPoint)c {
    [[[NSGradient alloc] initWithColors:@[rgb(0xe8e8ea), rgb(0x77777c)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 6, c.y - 6, 12, 12)] angle:-60];
    NSBezierPath *sl = [NSBezierPath bezierPath]; [sl moveToPoint:NSMakePoint(c.x - 4, c.y + 3)]; [sl lineToPoint:NSMakePoint(c.x + 4, c.y - 3)];
    sl.lineWidth = 1.5; [rgb(0x333333) setStroke]; [sl stroke];
}
- (void)lamp:(NSPoint)c radius:(CGFloat)r on:(BOOL)on g:(CGContextRef)g {
    CGFloat b = r * 1.46;
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - b, c.y - b, 2 * b, 2 * b)] angle:-60];
    if (on) { CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeZero, r * 1.4, rgb(0xff3020, 0.9).CGColor); }
    [[[NSGradient alloc] initWithColors:on ? @[rgb(0xffffff), rgb(0xff5a40), rgb(0xc01808)] : @[rgb(0x5a1a16), rgb(0x2a0806)]]
        drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - r, c.y - r, 2 * r, 2 * r)]
        relativeCenterPosition:NSMakePoint(-0.2, 0.3)];
    if (on) CGContextRestoreGState(g);
}
// the heading over the controls the real pedal does not have, which sit beside it on the floor
- (void)aside:(CGFloat)x y:(CGFloat)y { [self aside:x y:y thing:@"PEDAL"]; }
- (void)aside:(CGFloat)x y:(CGFloat)y thing:(NSString *)thing {          // "AMP" on the amp heads
    text([@"NOT ON THE REAL " stringByAppendingString:thing], x, y, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(0xf3ead3, 0.6), 1.5);
}
// a word printed sideways, reading top to bottom, centred on (x, y) (the Tube Screamer's OUTPUT and INPUT)
- (void)vtext:(NSString *)s x:(CGFloat)x y:(CGFloat)y font:(NSFont *)f color:(NSColor *)c kern:(CGFloat)kern {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    CGContextSaveGState(g); CGContextTranslateCTM(g, x, y); CGContextRotateCTM(g, M_PI / 2);
    text(s, 0, 0, f, c, kern); CGContextRestoreGState(g);
}

// a Boss-style knob: a black knurled skirt, a chrome cap, a white line on the skirt; its label `labelDY` from the
// centre (negative = above) in the pedal's printing colour `ink`; while it is dragged its value shows past the label
- (void)capKnob:(const Ctl &)k labelDY:(CGFloat)ldy ink:(int)ink g:(CGContextRef)g { [self capKnob:k labelDY:ldy ink:ink chrome:YES g:g]; }
// `chrome` NO = the later all-black Boss knob (PH-3 era): no cap, the white line runs to the middle
- (void)capKnob:(const Ctl &)k labelDY:(CGFloat)ldy ink:(int)ink chrome:(BOOL)chrome g:(CGContextRef)g {
    CGFloat cx = k.x, cy = k.y, r = k.r, a = -0.75 * M_PI + 1.5 * M_PI * [self norm:k.param];
    NSRect o = NSMakeRect(cx - r, cy - r, 2 * r, 2 * r);
    CGContextSaveGState(g);
    CGContextSetShadowWithColor(g, CGSizeMake(0, 4), 6, rgb(0x000000, 0.6).CGColor);
    [rgb(0x111111) setFill]; [[NSBezierPath bezierPathWithOvalInRect:o] fill];
    CGContextRestoreGState(g);
    NSGradient *skirt = [[NSGradient alloc] initWithColors:@[rgb(0x3c3c40), rgb(0x141416), rgb(0x050506)]];
    [skirt drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:o] relativeCenterPosition:NSMakePoint(-0.3, 0.5)];
    for (int i = 0; i < 28; i++) {                                     // the knurl
        NSBezierPath *rd = [NSBezierPath bezierPath]; CGFloat t = 2 * M_PI * i / 28;
        [rd moveToPoint:polar(cx, cy, r * 0.62, t)]; [rd lineToPoint:polar(cx, cy, r * 0.97, t)];
        rd.lineWidth = 1.2; [rgb(0xffffff, 0.08) setStroke]; [rd stroke];
    }
    CGFloat cr = r * 0.55;
    if (chrome) {
        NSGradient *cap = [[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xc2c2c8), rgb(0x6c6c72), rgb(0xe6e6ea)]];
        [cap drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - cr, cy - cr, 2 * cr, 2 * cr)] angle:-55];
    } else {
        NSGradient *top = [[NSGradient alloc] initWithColors:@[rgb(0x2e2e32), rgb(0x0d0d0f)]];
        [top drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - cr, cy - cr, 2 * cr, 2 * cr)] angle:-60];
        NSBezierPath *rim = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(o, 0.75, 0.75)];   // the lit edge that shows it on black
        rim.lineWidth = 1.5; [rgb(0x8a8a90, 0.8) setStroke]; [rim stroke];
    }
    if (chrome && r < 26) {                                            // a small chrome cap: a dark line across it as well
        NSBezierPath *cl = [NSBezierPath bezierPath]; [cl moveToPoint:NSMakePoint(cx, cy)]; [cl lineToPoint:polar(cx, cy, cr, a)];
        cl.lineWidth = 3.5; cl.lineCapStyle = NSLineCapStyleRound; [rgb(0x141414) setStroke]; [cl stroke];
    }
    NSBezierPath *ptr = [NSBezierPath bezierPath];
    [ptr moveToPoint:polar(cx, cy, chrome ? r * 0.6 : r * 0.2, a)]; [ptr lineToPoint:polar(cx, cy, r * 0.97, a)];
    ptr.lineCapStyle = NSLineCapStyleRound;
    ptr.lineWidth = 7; [rgb(0x000000, 0.7) setStroke]; [ptr stroke];  // a dark edge, so it reads on a pale pedal
    ptr.lineWidth = 4.5; [rgb(0xffffff) setStroke]; [ptr stroke];
    text([[NSString stringWithUTF8String:k.label] uppercaseString], cx, cy + ldy, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(ink), 1.2);
    if (_drag == k.param)
        text([self valueText:k.param], cx, cy + ldy + (ldy < 0 ? -17 : 17), font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(ink), 0.5);
}

// a Boss compact pedal in rect r: the upper body (the knobs are the caller's), the CHECK light, the hinge with OUTPUT
// and INPUT, the lower plate (the switch for `onParam`: pressed, it sits 2 px lower) with the pedal's name and number,
// and the rubber pad with FROST on its logo plate where BOSS was
- (void)bossBody:(NSRect)r color:(int)hex ink:(int)ink name:(NSString *)name model:(NSString *)model
         onParam:(int)onParam g:(CGContextRef)g { [self bossBody:r color:hex ink:ink name:name model:model onParam:onParam panel:NO jack:nil g:g]; }
// `panel` YES = the later Boss top (PH-3): the knobs stand on a black panel with white printing, a rim of the body's
// colour round it; `jack` = a second socket printed under INPUT (the PH-3's EXP/CTL)
- (void)bossBody:(NSRect)r color:(int)hex ink:(int)ink name:(NSString *)name model:(NSString *)model
         onParam:(int)onParam panel:(BOOL)panel jack:(NSString *)jack g:(CGContextRef)g {
    CGFloat W = r.size.width, H = r.size.height, hinge = r.origin.y + 0.335 * H;
    NSColor *body = rgb(hex);
    NSGradient *shade = [[NSGradient alloc] initWithColors:@[[body blendedColorWithFraction:0.18 ofColor:NSColor.whiteColor], body,
                                                             [body blendedColorWithFraction:0.30 ofColor:NSColor.blackColor]]];
    NSBezierPath *shell = [NSBezierPath bezierPathWithRoundedRect:r xRadius:16 yRadius:16];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [body setFill]; [shell fill]; CGContextRestoreGState(g);
    [shade drawInBezierPath:shell angle:-90];
    [rgb(0x000000, 0.55) setStroke]; shell.lineWidth = 2; [shell stroke];
    int topInk = ink;
    if (panel) {
        NSRect pn = NSMakeRect(r.origin.x + 9, r.origin.y + 3, W - 18, hinge - r.origin.y - 9);
        NSGradient *black = [[NSGradient alloc] initWithColors:@[rgb(0x1c1c1f), rgb(0x0b0b0c)]];
        [black drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:pn xRadius:10 yRadius:10] angle:-90];
        topInk = 0xf2f2f2;
    }
    int saved = _ink; _ink = topInk;
    text(@"CHECK", NSMidX(r), r.origin.y + 13, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(topInk, 0.9), 1);
    [self led:onParam x:NSMidX(r) y:r.origin.y + 32 g:g];
    _ink = saved;
    // the plate, hinged at its top edge
    BOOL down = _pressed == onParam;
    NSRect pl = NSMakeRect(r.origin.x + 5, hinge + (down ? 2 : 0), W - 10, NSMaxY(r) - hinge - 6);
    NSBezierPath *plate = [NSBezierPath bezierPathWithRoundedRect:pl xRadius:12 yRadius:12];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, down ? 1 : 4), down ? 2 : 6, rgb(0x000000, 0.7).CGColor);
    [body setFill]; [plate fill]; CGContextRestoreGState(g);
    [shade drawInBezierPath:plate angle:-90];
    [rgb(0x000000, 0.5) setStroke]; plate.lineWidth = 1.5; [plate stroke];
    text(@"← OUTPUT", r.origin.x + 18, pl.origin.y + 20, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(ink), 0.8, -1);
    text(@"INPUT ←", NSMaxX(r) - 18, pl.origin.y + 20, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(ink), 0.8, 1);
    if (jack) text([jack stringByAppendingString:@" ←"], NSMaxX(r) - 18, pl.origin.y + 42, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(ink), 0.8, 1);
    text(name, NSMidX(r), pl.origin.y + 0.115 * H + (jack ? 10 : 0), font(@"Futura-Medium", 0.125 * W), rgb(ink), 0);
    text(model, NSMaxX(r) - 0.15 * W, pl.origin.y + 0.175 * H + (jack ? 8 : 0), font(@"Futura-Medium", [self pt:0.06 * W]), rgb(ink), 0, 1);
    // the rubber pad and its logo plate
    NSRect pad = NSMakeRect(r.origin.x + 0.09 * W, pl.origin.y + 0.235 * H, 0.82 * W, NSMaxY(pl) - pl.origin.y - 0.235 * H - 0.035 * H);
    NSGradient *rubber = [[NSGradient alloc] initWithColors:@[rgb(0x2c2c2f), rgb(0x161618), rgb(0x0a0a0b)]];
    [rubber drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:pad xRadius:8 yRadius:8] angle:-90];
    NSRect logo = NSMakeRect(NSMidX(pad) - 0.27 * W, pad.origin.y + 12, 0.54 * W, 0.075 * H);
    for (CGFloat y = NSMaxY(logo) + 12; y < NSMaxY(pad) - 6; y += 11) {
        [rgb(0x000000, 0.7) setFill]; NSRectFillUsingOperation(NSMakeRect(pad.origin.x + 10, y, pad.size.width - 20, 3), NSCompositingOperationSourceOver);
        [rgb(0xffffff, 0.06) setFill]; NSRectFillUsingOperation(NSMakeRect(pad.origin.x + 10, y + 3, pad.size.width - 20, 1), NSCompositingOperationSourceOver);
    }
    [rgb(0x0c0c0d) setFill]; [[NSBezierPath bezierPathWithRoundedRect:logo xRadius:4 yRadius:4] fill];
    [rgb(0xffffff, 0.22) setStroke]; NSBezierPath *lb = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(logo, 3, 3) xRadius:3 yRadius:3];
    lb.lineWidth = 1.5; [lb stroke];
    text(@"❄ FROST", NSMidX(logo), NSMidY(logo), font(@"Futura-CondensedExtraBold", 0.065 * H), rgb(0xd8d8dc), 3);
}
- (BOOL)onBossPlate:(NSPoint)p body:(NSRect)r { return NSPointInRect(p, NSMakeRect(r.origin.x, r.origin.y + 0.335 * r.size.height, r.size.width, 0.665 * r.size.height)) || std::hypot(p.x - NSMidX(r), p.y - (r.origin.y + 32)) <= 16; }

// a stomp switch with its LED dy above it: on = a white-hot lens with a glow, off = a dark lens; the word beside it
// says which
- (void)stomp:(const Ctl &)s ledDY:(CGFloat)ledDY g:(CGContextRef)g {
    [self led:s.param x:s.x y:s.y + ledDY g:g];
    [self stompSwitch:s g:g];
}
// the switch alone, for a pedal whose real one has no light (its light then sits beside the pedal)
- (void)stompSwitch:(const Ctl &)s g:(CGContextRef)g {
    BOOL down = _pressed == s.param;
    CGFloat cx = s.x, cy = s.y;

    // the stomp switch: a hex nut and a chrome button
    CGContextSaveGState(g);
    CGContextSetShadowWithColor(g, CGSizeMake(0, 4), 7, rgb(0x000000, 0.6).CGColor);
    NSBezierPath *hex = [NSBezierPath bezierPath];
    for (int k = 0; k < 6; k++) {
        CGPoint p = polar(cx, cy, s.r + 6, M_PI / 6 + k * M_PI / 3);
        k ? [hex lineToPoint:p] : [hex moveToPoint:p];
    }
    [hex closePath];
    NSGradient *nut = [[NSGradient alloc] initWithColors:@[rgb(0xd9d9dc), rgb(0x8c8c92), rgb(0x55555a)]];
    [rgb(0x777777) setFill]; [hex fill];
    CGContextRestoreGState(g);
    [nut drawInBezierPath:hex angle:-70];
    [rgb(0x000000, 0.5) setStroke]; hex.lineWidth = 1; [hex stroke];
    CGFloat br = s.r * (down ? 0.62 : 0.68);
    NSGradient *chrome = [[NSGradient alloc] initWithColors:down ? @[rgb(0xb8b8bc), rgb(0x6a6a70), rgb(0x3a3a3e)]
                                                                 : @[rgb(0xffffff), rgb(0xb5b5ba), rgb(0x5d5d62)]];
    [chrome drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - br, cy - br, 2 * br, 2 * br)] relativeCenterPosition:NSMakePoint(-0.3, 0.45)];
    [rgb(0x000000, 0.45) setStroke];
    NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - br, cy - br, 2 * br, 2 * br)]; ring.lineWidth = 1.2; [ring stroke];
}

// the nameplates of a picker: each name on its own plate, the chosen plate framed in the lettering colour with a
// dot before its name, the rest dim
- (void)picker:(const Picker &)pk names:(const char *const *)names g:(CGContextRef)g {
    [self picker:pk names:names chosen:(int)std::lround([self get:pk.param] - kParams[pk.param].min) g:g];
}
// the same, with the framed plate given (a picker whose plates are groups of the parameter's values)
- (void)picker:(const Picker &)pk names:(const char *const *)names chosen:(int)chosen g:(CGContextRef)g {
    for (int i = 0; i < pk.n; i++) {
        NSRect r = pvPlate(pk, i); BOOL on = i == chosen;
        [(self.pale ? rgb(0xffffff, on ? 0.75 : 0.45) : rgb(0x000000, on ? 0.40 : 0.22)) setFill];
        [[NSBezierPath bezierPathWithRoundedRect:r xRadius:7 yRadius:7] fill];
        if (on) {
            [rgb(_ink) setStroke]; NSBezierPath *fr = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 1.5, 1.5) xRadius:6 yRadius:6];
            fr.lineWidth = 3; [fr stroke];
            [rgb(_ink) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(r.origin.x + 12, NSMidY(r) - 4, 8, 8)] fill];
        }
        NSString *w = [[NSString stringWithUTF8String:names[i]] uppercaseString];
        CGFloat size = [self pt:15];                                   // shrink to fit the plate, never under _minPt
        while (size > [self pt:1] && [w sizeWithAttributes:@{NSFontAttributeName: font(@"AvenirNextCondensed-Bold", size),
                                                             NSKernAttributeName: @1.2}].width > r.size.width - 44) size -= 0.5;
        text(w, NSMidX(r) + (on ? 8 : 0), NSMidY(r), font(@"AvenirNextCondensed-Bold", size), rgb(_ink, on ? 1.0 : (self.pale ? 0.6 : 0.45)), 1.2);
    }
}

// ---------------------------------------------------------------- mouse
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int pp = -1, ch = [self choiceAt:p param:&pp];
    if (ch >= 0) { [self gesture:pp begin:YES]; [self set:pp to:kParams[pp].min + ch]; [self gesture:pp begin:NO]; return; }
    int k = [self knobAt:p];
    if (k >= 0) {
        if (e.clickCount == 2) { [self gesture:k begin:YES]; [self set:k to:kParams[k].def]; [self gesture:k begin:NO]; return; }
        _drag = k; _lastY = p.y; [self gesture:k begin:YES]; [self setNeedsDisplay:YES]; return;
    }
    int sl = [self sliderAt:p];
    if (sl >= 0) {
        if (e.clickCount == 2) { [self gesture:sl begin:YES]; [self set:sl to:kParams[sl].def]; [self gesture:sl begin:NO]; return; }
        const Ctl *c = [self sliderFor:sl]; const ParamSpec &ps = kParams[sl];
        BOOL across = [self sliderAcross:sl];
        _drag = sl; _lastY = across ? -p.x : p.y; [self gesture:sl begin:YES];   // across: _lastY holds -x
        if (across) {
            if (std::fabs(p.x - (c->x + c->r * [self norm:sl])) > 12)
                [self set:sl to:ps.min + (ps.max - ps.min) * (p.x - c->x) / c->r];
        } else if (std::fabs(p.y - [self sliderY:*c]) > 12)       // a click on the track (not the cap) jumps there
            [self set:sl to:ps.min + (ps.max - ps.min) * (c->y + c->r - p.y) / c->r];
        [self setNeedsDisplay:YES]; return;
    }
    int s = [self switchAt:p];
    if (s >= 0) { _pressed = s; [self setNeedsDisplay:YES]; }
}
- (void)mouseDragged:(NSEvent *)e {
    if (_drag < 0) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    const ParamSpec &s = kParams[_drag];
    const Ctl *sl = [self sliderFor:_drag];
    CGFloat per = (e.modifierFlags & NSEventModifierFlagShift) ? 1200 : sl ? sl->r : 220;   // pixels for the full range
    CGFloat q = sl && [self sliderAcross:_drag] ? -p.x : p.y;
    [self set:_drag to:[self get:_drag] + (_lastY - q) / per * (s.max - s.min)];
    _lastY = q;
}
- (void)mouseUp:(NSEvent *)e {
    if (_drag >= 0) { [self gesture:_drag begin:NO]; _drag = -1; [self setNeedsDisplay:YES]; }
    if (_pressed >= 0) {
        NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
        if ([self switchAt:p] == _pressed) {
            int s = _pressed; [self gesture:s begin:YES]; [self set:s to:[self get:s] >= 0.5f ? 0 : 1]; [self gesture:s begin:NO];
        }
        _pressed = -1; [self setNeedsDisplay:YES];
    }
}
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int k = [self knobAt:p]; if (k < 0) k = [self sliderAt:p];
    if (k < 0) return;
    const ParamSpec &s = kParams[k];
    [self set:k to:[self get:k] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01) * (s.max - s.min)];
}
// ---- Fender pieces (the Spring Reverb's 6G15 and blackface amp, FrostAmps' Blackface)
// a Fender knob. Brown and ribbed with 1-10 round it on the panel (the 6G15); or the blackface's skirted knob as on the
// 1964 Vibroverb photo: black, 1-10 printed in white round its skirt and turning with it, a silver cap -- the setting is
// the number at the top, under a white index on the panel. `live` NO = a knob this engine does not have: dim, it does
// not turn, and it has no index
- (void)fender:(const Ctl &)k black:(BOOL)bf live:(BOOL)live ink:(int)ink g:(CGContextRef)g { [self fender:k black:bf live:live ink:ink ring:12 g:g]; }
// `ring`: how far past the rim the brown knob's numbers sit
- (void)fender:(const Ctl &)k black:(BOOL)bf live:(BOOL)live ink:(int)ink ring:(CGFloat)ring g:(CGContextRef)g {
    CGFloat cx = k.x, cy = k.y, r = k.r, a = -0.75 * M_PI + 1.5 * M_PI * [self norm:k.param];
    CGContextSaveGState(g); if (!live) CGContextSetAlpha(g, 0.5);
    for (int i = 1; i <= 10 && live && !bf; i++) {                   // the dim ones go without, so the live ones' read
        CGPoint p = polar(cx, cy, r + ring, -0.75 * M_PI + 1.5 * M_PI * (i - 1) / 9.0);
        text([NSString stringWithFormat:@"%d", i], p.x, p.y, font(@"AvenirNextCondensed-DemiBold", [self pt:13]), rgb(ink, 0.9));
    }
    NSRect o = NSMakeRect(cx - r, cy - r, 2 * r, 2 * r);
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 3), 5, rgb(0x000000, 0.7).CGColor);
    [rgb(bf ? 0x0c0c0d : 0x24150c) setFill]; [[NSBezierPath bezierPathWithOvalInRect:o] fill];
    CGContextRestoreGState(g);
    if (bf) {
        [[[NSGradient alloc] initWithColors:@[rgb(0x34343a), rgb(0x111113), rgb(0x050506)]] drawInBezierPath:
            [NSBezierPath bezierPathWithOvalInRect:o] relativeCenterPosition:NSMakePoint(-0.3, 0.45)];
        NSBezierPath *rim = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(o, 0.75, 0.75)];   // the lit edge on a black panel
        rim.lineWidth = 1.5; [rgb(0x9a9aa0, 0.85) setStroke]; [rim stroke];
        NSFont *num = font(@"AvenirNextCondensed-Bold", [self pt:13]);
        for (int i = 1; i <= 10; i++) {                                // number i is at the top when the knob is set to i
            CGFloat t = a + 0.75 * M_PI - 1.5 * M_PI * (i - 1) / 9.0 - (i == 10 ? 0.13 : 0);   // 10 is wider: a step into the gap
            CGPoint p = polar(cx, cy, r * 0.79, t);
            text([NSString stringWithFormat:@"%d", i], p.x, p.y, num, rgb(0xffffff, 0.95));
        }
        CGFloat cr = r * 0.40;                                         // the silver cap
        CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 1.5), 2, rgb(0x000000, 0.8).CGColor);
        [[[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xc4c4ca), rgb(0x7a7a80), rgb(0xe8e8ec)]] drawInBezierPath:
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - cr, cy - cr, 2 * cr, 2 * cr)] angle:-55];
        CGContextRestoreGState(g);
        if (live) {                                                    // the index the setting is read at
            NSBezierPath *tri = [NSBezierPath bezierPath]; CGFloat ty = cy - r - 2;
            [tri moveToPoint:NSMakePoint(cx - 6, ty - 8)]; [tri lineToPoint:NSMakePoint(cx + 6, ty - 8)]; [tri lineToPoint:NSMakePoint(cx, ty)]; [tri closePath];
            [rgb(0xffffff) setFill]; [tri fill];
        }
    } else {
        [[[NSGradient alloc] initWithColors:@[rgb(0x7a5238), rgb(0x3e2617), rgb(0x1c100a)]] drawInBezierPath:
            [NSBezierPath bezierPathWithOvalInRect:o] relativeCenterPosition:NSMakePoint(-0.3, 0.45)];
        for (int i = 0; i < 24; i++) {                                 // the ribs round its side
            NSBezierPath *rd = [NSBezierPath bezierPath]; CGFloat t = 2 * M_PI * i / 24;
            [rd moveToPoint:polar(cx, cy, r * 0.78, t)]; [rd lineToPoint:polar(cx, cy, r * 0.98, t)];
            rd.lineWidth = 1.2; [rgb(0x000000, 0.35) setStroke]; [rd stroke];
        }
        NSBezierPath *ptr = [NSBezierPath bezierPath]; [ptr moveToPoint:polar(cx, cy, r * 0.2, a)]; [ptr lineToPoint:polar(cx, cy, r * 0.98, a)];
        ptr.lineCapStyle = NSLineCapStyleRound;
        ptr.lineWidth = 7; [rgb(0x000000, 0.6) setStroke]; [ptr stroke];
        ptr.lineWidth = 4.5; [rgb(0xffffff) setStroke]; [ptr stroke];
    }
    text([[NSString stringWithUTF8String:k.label] uppercaseString], cx, cy + r + (bf ? 15 : 30), font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(ink), 1);
    CGContextRestoreGState(g);
    if (live && _drag == k.param) text([self valueText:k.param], cx, cy - r - (bf ? 20 : 26), font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(ink));
}
// the case: tolex with its grain, the leather handle on top
- (void)tolex:(NSRect)b color:(int)hex g:(CGContextRef)g { [self tolex:b color:hex strap:0x4a3526 g:g]; }
// `strap`: the handle's leather (brown on the Fenders, black on the Marshall)
- (void)tolex:(NSRect)b color:(int)hex strap:(int)strap g:(CGContextRef)g {
    NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:b xRadius:16 yRadius:16];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [rgb(hex) setFill]; [box fill]; CGContextRestoreGState(g);
    NSColor *c = rgb(hex);
    [[[NSGradient alloc] initWithColors:@[[c blendedColorWithFraction:0.14 ofColor:NSColor.whiteColor], c,
                                          [c blendedColorWithFraction:0.3 ofColor:NSColor.blackColor]]] drawInBezierPath:box angle:-90];
    [self hammertone:box rect:b g:g];
    [rgb(0x000000, 0.5) setStroke]; box.lineWidth = 1.5; [box stroke];
    NSRect h = NSMakeRect(NSMidX(b) - 90, b.origin.y - 30, 180, 22);
    for (CGFloat x : {h.origin.x - 6, NSMaxX(h) - 18}) {               // the chrome end caps
        [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x, b.origin.y - 14, 24, 16) xRadius:3 yRadius:3] angle:-90];
    }
    NSBezierPath *band = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(h, 10, 0) xRadius:10 yRadius:10];
    [[[NSGradient alloc] initWithColors:@[rgb(strap), [rgb(strap) blendedColorWithFraction:0.6 ofColor:NSColor.blackColor]]] drawInBezierPath:band angle:-90];
    NSBezierPath *stitch = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(h, 16, 5) xRadius:6 yRadius:6];
    CGFloat dash[] = {4, 3}; [stitch setLineDash:dash count:2 phase:0]; stitch.lineWidth = 1; [rgb(0xd8c8a8, 0.6) setStroke]; [stitch stroke];
}
// grille cloth: a woven field; wheat (the 6G15) or silver (the blackface)
- (void)grille:(NSRect)r wheat:(BOOL)wheat g:(CGContextRef)g {
    NSBezierPath *gp = [NSBezierPath bezierPathWithRoundedRect:r xRadius:8 yRadius:8];
    CGContextSaveGState(g); [gp addClip];
    [rgb(wheat ? 0xd6c28c : 0xa4a5aa) setFill]; NSRectFill(r);              // silver: as light as the photos
    for (CGFloat x = r.origin.x + 3; x < NSMaxX(r); x += 6) {
        [rgb(wheat ? 0x6b5a30 : 0x2a2a2e, wheat ? 0.35 : 0.55) setFill]; NSRectFillUsingOperation(NSMakeRect(x, r.origin.y, 2, r.size.height), NSCompositingOperationSourceOver);
        if (!wheat) { [rgb(0xe2e2e6, 0.5) setFill]; NSRectFillUsingOperation(NSMakeRect(x + 2, r.origin.y, 1, r.size.height), NSCompositingOperationSourceOver); }
    }
    for (CGFloat y = r.origin.y + 3; y < NSMaxY(r); y += 6) {
        [rgb(wheat ? 0x6b5a30 : 0x2a2a2e, wheat ? 0.25 : 0.4) setFill]; NSRectFillUsingOperation(NSMakeRect(r.origin.x, y, r.size.width, 2), NSCompositingOperationSourceOver);
    }
    [[[NSGradient alloc] initWithColors:@[rgb(0x000000, 0.0), rgb(0x000000, 0.25)]] drawInRect:r angle:-90];
    CGContextRestoreGState(g);
    [rgb(0x000000, 0.55) setStroke]; gp.lineWidth = 2; [gp stroke];
}
// the chrome script logo, FROST where Fender's was
- (void)logo:(NSPoint)p size:(CGFloat)s tilt:(CGFloat)t g:(CGContextRef)g {
    CGContextSaveGState(g); CGContextTranslateCTM(g, p.x, p.y); CGContextRotateCTM(g, t);
    NSFont *f = font(@"BrushScriptMT", s);
    text(@"❄ Frost", 2, 3, f, rgb(0x000000, 0.6));
    text(@"❄ Frost", 0, 0, f, rgb(0xeeeef2));
    CGContextRestoreGState(g);
}

// a guitar lead in a jack at c: the chrome sleeve, then the cable falling away to `end`
- (void)plug:(NSPoint)c to:(NSPoint)end g:(CGContextRef)g { [self plug:c to:end drop:60 g:g]; }
// `drop`: how far the cable falls straight before it turns (a longer drop keeps it off the words beside the jack)
- (void)plug:(NSPoint)c to:(NSPoint)end drop:(CGFloat)drop g:(CGContextRef)g {
    [self plug:c to:end c1:NSMakePoint(c.x, c.y + drop) c2:NSMakePoint(end.x, end.y - drop) g:g];
}
// the cable's own curve: it leaves the jack towards c1 and reaches `end` from c2 (to keep it off a word under the jack)
- (void)plug:(NSPoint)c to:(NSPoint)end c1:(NSPoint)c1 c2:(NSPoint)c2 g:(CGContextRef)g {
    NSBezierPath *cable = [NSBezierPath bezierPath]; [cable moveToPoint:c];
    [cable curveToPoint:end controlPoint1:c1 controlPoint2:c2];
    cable.lineWidth = 9; cable.lineCapStyle = NSLineCapStyleRound; [rgb(0x0a0a0b) setStroke]; [cable stroke];
    cable.lineWidth = 2; [rgb(0xffffff, 0.12) setStroke]; [cable stroke];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 3), 4, rgb(0x000000, 0.7).CGColor);
    [[[NSGradient alloc] initWithColors:@[rgb(0xf4f4f6), rgb(0x9a9aa0), rgb(0xd8d8dc)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 13, c.y - 13, 26, 26)] angle:0];
    CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0xb8b8bc), rgb(0x6a6a70)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 7, c.y - 7, 14, 14)] angle:-60];
}
// a small bat-handle toggle at c: the lever points up when `up` (the state reads by where it points, not a colour)
- (void)toggle:(NSPoint)c up:(BOOL)up g:(CGContextRef)g {
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 10, c.y - 10, 20, 20)] angle:-60];
    NSBezierPath *lv = [NSBezierPath bezierPath]; [lv moveToPoint:c]; [lv lineToPoint:NSMakePoint(c.x, c.y + (up ? -22 : 22))];
    lv.lineWidth = 6; lv.lineCapStyle = NSLineCapStyleRound; [rgb(0xd8d8dc) setStroke]; [lv stroke];
    [rgb(0x000000, 0.45) setStroke]; lv.lineWidth = 1; [lv stroke];
}
@end

// The window's factory, the class a host asks for by name (kAudioUnitProperty_CocoaUI): PV_FACTORY(Factory, View, @"words")
#define PV_FACTORY(FACTORY, VIEW, DESC)                                                                          \
    @interface FACTORY : NSObject <AUCocoaUIBase>                                                               \
    @end                                                                                                        \
    @implementation FACTORY                                                                                     \
    - (unsigned)interfaceVersion { return 0; }                                                                  \
    - (NSString *)description { return DESC; }                                                                  \
    - (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW alloc] initWithAU:au]); } \
    @end
