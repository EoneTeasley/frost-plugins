// FROST TUNER's own window. Drawn in code, no pictures.
// He is colour-blind: no state is told by hue. IN TUNE is a thick white frame, a tick and the words; flat and sharp are
// arrows pointing the way to turn and the words TUNE UP / TUNE DOWN; the string being tuned is a filled plate with a
// dark letter (the others are dim outlines).
// Mouse: the arrows (or a click on the name) beside the instrument step through them; the arrows beside A = step the
// reference a hertz (double-click it for 440, scroll over it to nudge); click MUTE to flip it.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "ft_params.h"
#include "../src/frost_tuner.hpp"
#include "host_window.h"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"   // the window clock, the live-view list, the plugin's teardown (SUITE.md rule 1)
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS FrostTunerView_1
#define FACTORY_CLASS FrostTunerViewFactory_1

namespace ftv {
constexpr CGFloat kW = 720, kH = 490;
constexpr CGFloat kCx = 360, kCy = 330, kArcR = 250;   // the meter's centre (below the arc) and radius
constexpr CGFloat kSpan = 50 * M_PI / 180;             // +-50 cents = +-50 degrees
static CGRect instPrev() { return CGRectMake(470, 14, 30, 30); }
static CGRect instName() { return CGRectMake(500, 14, 170, 30); }
static CGRect instNext() { return CGRectMake(672, 14, 30, 30); }
static CGRect refPrev() { return CGRectMake(118, 453, 26, 26); }
static CGRect refNext() { return CGRectMake(144, 453, 26, 26); }
static CGRect refText() { return CGRectMake(24, 453, 94, 26); }
static CGRect muteSwitch() { return CGRectMake(560, 453, 140, 26); }
}

static NSColor *rgb(int hex, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255) / 255.0 green:((hex >> 8) & 255) / 255.0 blue:(hex & 255) / 255.0 alpha:a];
}
// the palette: night ice. Lightness carries every state; hue is only mood.
static const int kBgTop = 0x13203A, kBgBottom = 0x060A14, kIce = 0xD6ECFF, kCream = 0xF6EEDC, kDim = 0x56647E, kInk = 0x070B14;

static NSFont *rounded(CGFloat size, NSFontWeight w) {
    NSFont *f = [NSFont systemFontOfSize:size weight:w];
    NSFontDescriptor *d = [f.fontDescriptor fontDescriptorWithDesign:NSFontDescriptorSystemDesignRounded];
    return d ? ([NSFont fontWithDescriptor:d size:size] ?: f) : f;
}
// lettering: centred on a point, with an ink outline under it so it reads on anything
static NSSize letter(NSString *s, CGPoint c, NSFont *font, NSColor *fill, CGFloat kern = 0, CGFloat outline = 0, int align = 0) {
    NSMutableDictionary *at = [@{NSFontAttributeName: font, NSForegroundColorAttributeName: fill, NSKernAttributeName: @(kern)} mutableCopy];
    NSSize sz = [s sizeWithAttributes:at];
    CGFloat x = align == 0 ? c.x - sz.width / 2 : align < 0 ? c.x : c.x - sz.width;
    NSPoint p = NSMakePoint(x, c.y - sz.height / 2);
    if (outline > 0) {
        NSMutableDictionary *o = [at mutableCopy];
        o[NSForegroundColorAttributeName] = rgb(kInk); o[NSStrokeColorAttributeName] = rgb(kInk); o[NSStrokeWidthAttributeName] = @(outline);
        [s drawAtPoint:p withAttributes:o];
    }
    [s drawAtPoint:p withAttributes:at];
    return sz;
}
static void flake(CGContextRef g, CGFloat x, CGFloat y, CGFloat r, CGFloat a) {
    CGContextSaveGState(g);
    CGContextSetStrokeColorWithColor(g, rgb(kIce, a).CGColor); CGContextSetLineWidth(g, 1.4); CGContextSetLineCap(g, kCGLineCapRound);
    for (int i = 0; i < 6; i++) {
        double t = i * M_PI / 3; CGFloat dx = cos(t), dy = sin(t);
        CGContextMoveToPoint(g, x, y); CGContextAddLineToPoint(g, x + dx * r, y + dy * r);
        for (CGFloat k : {0.55, 0.8}) {
            CGFloat bx = x + dx * r * k, by = y + dy * r * k, br = r * 0.22;
            for (int s : {-1, 1}) { double u = t + s * M_PI / 4;
                CGContextMoveToPoint(g, bx, by); CGContextAddLineToPoint(g, bx + cos(u) * br, by + sin(u) * br); }
        }
    }
    CGContextStrokePath(g);
    CGContextRestoreGState(g);
}
static void chevron(CGContextRef g, CGFloat x, CGFloat y, CGFloat h, int dir, NSColor *c, CGFloat w = 4) {
    CGContextSetStrokeColorWithColor(g, c.CGColor); CGContextSetLineWidth(g, w);
    CGContextSetLineCap(g, kCGLineCapRound); CGContextSetLineJoin(g, kCGLineJoinRound);
    CGContextMoveToPoint(g, x - dir * h * 0.35, y - h / 2); CGContextAddLineToPoint(g, x + dir * h * 0.35, y); CGContextAddLineToPoint(g, x - dir * h * 0.35, y + h / 2);
    CGContextStrokePath(g);
}
static void triangle(CGContextRef g, CGRect r, int dir, NSColor *c) {
    CGFloat cx = CGRectGetMidX(r), cy = CGRectGetMidY(r), s = r.size.height * 0.28;
    CGContextSetFillColorWithColor(g, c.CGColor);
    CGContextMoveToPoint(g, cx + dir * s, cy); CGContextAddLineToPoint(g, cx - dir * s * 0.8, cy - s); CGContextAddLineToPoint(g, cx - dir * s * 0.8, cy + s);
    CGContextClosePath(g); CGContextFillPath(g);
}

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    AUEventListenerRef _listener;
    NSTimer *_timer;
    double _t, _last, _strobe;
    FtReading _r;
    float _needle;       // smoothed cents shown by the needle
    bool _needleOn;
    bool _inTune;        // with a little stickiness so it does not flicker at the edge
    float _inTuneFor;    // seconds held in tune (the frame fades in)
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
@end

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {
    [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES];
}

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, ftv::kW, ftv::kH)])) return nil;
    _au = au; _r = {0, 0, -120, 0};
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < ftNumParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    frost::liveview::add(self);   // the plugin's destructor reaches this window (-auGone:) through kit/live_view.h
    return self;
}
- (void)auGone:(void *)u { frost::liveview::auGone(u, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }

- (float)get:(int)p {
    AudioUnitParameterValue v = kFtParams[p].def; AudioUnit u = _au;
    frost::live::with(u, [&] { AudioUnitGetParameter(u, p, kAudioUnitScope_Global, 0, &v); });
    return v;
}
- (void)set:(int)p to:(float)v {
    v = std::fmin(kFtParams[p].max, std::fmax(kFtParams[p].min, v));
    if (kFtParams[p].kind >= 2) v = roundf(v);
    AudioUnit u = _au; AudioUnitParameter ap = {u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    frost::live::with(u, [&] {
        AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_BeginParameterChangeGesture; e.mArgument.mParameter = ap;
        AUEventListenerNotify(_listener, (__bridge void *)self, &e);
        AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0);   // tells the host too (automation, FL's own list)
        e.mEventType = kAudioUnitEvent_EndParameterChangeGesture;
        AUEventListenerNotify(_listener, (__bridge void *)self, &e);
    });
    [self setNeedsDisplay:YES];
}

- (const frosttune::Instrument &)instrument {
    int i = std::clamp((int)lroundf([self get:ftInstrument]), 0, frosttune::kInstrumentCount - 1);
    return frosttune::kInstruments[i];
}
// the cents the needle should show: against the nearest string for an instrument, the nearest note for CHROMATIC
- (float)targetCents:(int *)pcOut {
    float refA = [self get:ftRefA];
    const frosttune::Instrument &ins = [self instrument];
    if (ins.count > 0) { auto m = frosttune::matchString(ins, _r.hz, refA); if (pcOut) *pcOut = m.pc; return m.cents; }
    auto n = frosttune::nearest(_r.hz, refA); if (pcOut) *pcOut = ((n.midi % 12) + 12) % 12; return n.cents;
}

- (void)tick {
    AudioUnit u = _au;
    if (!u) { frost::liveview::stopClock(_timer); return; }
    FtReading r{0, 0, -120, 0}; UInt32 sz = sizeof r;
    if (!frost::live::with(u, [&] { if (AudioUnitGetProperty(u, kFtReadingProperty, kAudioUnitScope_Global, 0, &r, &sz) != noErr) r = {0, 0, -120, 0}; })) {
        [self auGone:u]; return;
    }
    double now = CACurrentMediaTime(), dt = std::min(0.1, now - _last); _last = now;
    bool was = _r.state != 0 || _needleOn;
    _r = r;
    if (r.state != 0) {
        float c = [self targetCents:nullptr];
        if (!_needleOn) _needle = c;
        _needle += (c - _needle) * 0.35f;
        _needleOn = true;
        float a = fabsf(_needle);
        _inTune = _inTune ? a <= 4.f : a <= 2.f;
        _inTuneFor = _inTune ? _inTuneFor + (float)dt : 0;
        if (!_inTune) _strobe += dt * std::clamp(_needle, -60.f, 60.f) * 1.6;   // the chevrons run faster the further off
    } else { _needleOn = false; _inTune = false; _inTuneFor = 0; }
    _t += dt;
    if (was || r.state != 0) [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- drawing
- (void)drawRect:(NSRect)dirty {
    using namespace ftv;
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    // night sky
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGFloat comps[8] = {((kBgTop >> 16) & 255) / 255.0, ((kBgTop >> 8) & 255) / 255.0, (kBgTop & 255) / 255.0, 1,
                        ((kBgBottom >> 16) & 255) / 255.0, ((kBgBottom >> 8) & 255) / 255.0, (kBgBottom & 255) / 255.0, 1};
    CGGradientRef gr = CGGradientCreateWithColorComponents(cs, comps, nullptr, 2);
    CGContextDrawLinearGradient(g, gr, CGPointMake(0, 0), CGPointMake(0, kH), 0);
    CGGradientRelease(gr); CGColorSpaceRelease(cs);
    flake(g, 40, 92, 16, 0.10); flake(g, 690, 120, 22, 0.08); flake(g, 610, 300, 12, 0.10); flake(g, 90, 290, 26, 0.07); flake(g, 300, 60, 10, 0.09);

    const frosttune::Instrument &ins = [self instrument];
    float refA = [self get:ftRefA];
    bool mute = [self get:ftMute] >= 0.5f;
    bool live = _r.state == 1, held = _r.state == 2;
    CGFloat alpha = live ? 1.0 : held ? 0.45 : 0.0;
    int pc = -1; float cents = (live || held) ? [self targetCents:&pc] : 0;

    // title and instrument
    letter(@"FROST TUNER", CGPointMake(24, 29), rounded(22, NSFontWeightHeavy), rgb(kCream), 3, 0, -1);
    triangle(g, instPrev(), -1, rgb(kIce)); triangle(g, instNext(), +1, rgb(kIce));
    letter([NSString stringWithUTF8String:ins.name], CGPointMake(CGRectGetMidX(instName()), CGRectGetMidY(instName())), rounded(17, NSFontWeightBold), rgb(kIce), 1.5);

    // the meter: ticks every 5 cents, longer every 10, numbers at 0, 25, 50
    CGContextSetLineCap(g, kCGLineCapRound);
    for (int c = -50; c <= 50; c += 5) {
        double a = c / 50.0 * kSpan; CGFloat sx = sin(a), cy = -cos(a);
        bool major = c % 10 == 0, zero = c == 0;
        CGFloat r0 = kArcR - (zero ? 34 : major ? 22 : 12);
        CGContextSetStrokeColorWithColor(g, rgb(zero ? kCream : kIce, zero ? 1 : major ? 0.75 : 0.4).CGColor);
        CGContextSetLineWidth(g, zero ? 5 : major ? 3 : 2);
        CGContextMoveToPoint(g, kCx + sx * r0, kCy + cy * r0); CGContextAddLineToPoint(g, kCx + sx * kArcR, kCy + cy * kArcR);
        CGContextStrokePath(g);
        if (c % 25 == 0) {
            NSString *t = c == 0 ? @"0" : [NSString stringWithFormat:@"%@%d", c > 0 ? @"+" : @"−", abs(c)];
            letter(t, CGPointMake(kCx + sx * (kArcR + 18), kCy + cy * (kArcR + 18)), rounded(13, NSFontWeightSemibold), rgb(kIce, 0.7));
        }
    }
    letter(@"FLAT", CGPointMake(kCx - sin(kSpan) * (kArcR + 18) - 30, kCy - cos(kSpan) * (kArcR + 18) + 26), rounded(11, NSFontWeightBold), rgb(kDim), 2);
    letter(@"SHARP", CGPointMake(kCx + sin(kSpan) * (kArcR + 18) + 34, kCy - cos(kSpan) * (kArcR + 18) + 26), rounded(11, NSFontWeightBold), rgb(kDim), 2);

    // IN TUNE: a thick white frame round the centre of the meter
    if (_inTune && live) {
        CGFloat f = std::min(1.f, _inTuneFor / 0.15f);
        double a0 = -M_PI / 2 - 5.0 / 50 * kSpan, a1 = -M_PI / 2 + 5.0 / 50 * kSpan;
        CGMutablePathRef p = CGPathCreateMutable();
        CGPathAddArc(p, nullptr, kCx, kCy, kArcR + 6, a0, a1, false);
        CGPathAddArc(p, nullptr, kCx, kCy, kArcR - 44, a1, a0, true);
        CGPathCloseSubpath(p);
        CGContextAddPath(g, p); CGContextSetFillColorWithColor(g, rgb(0xFFFFFF, 0.16 * f).CGColor); CGContextFillPath(g);
        CGContextAddPath(g, p); CGContextSetStrokeColorWithColor(g, rgb(0xFFFFFF, f).CGColor); CGContextSetLineWidth(g, 4); CGContextStrokePath(g);
        CGPathRelease(p);
    }

    // the needle: a pointer from inside the arc to its edge, pinned at the end with a notch when far off
    if (_needleOn || held) {
        float c = std::clamp(_needle, -50.f, 50.f);
        double a = c / 50.0 * kSpan; CGFloat sx = sin(a), cy = -cos(a);
        CGFloat r0 = 150, r1 = kArcR + 4;
        CGContextSetStrokeColorWithColor(g, rgb(kInk, 0.8 * alpha).CGColor); CGContextSetLineWidth(g, 10);
        CGContextMoveToPoint(g, kCx + sx * r0, kCy + cy * r0); CGContextAddLineToPoint(g, kCx + sx * r1, kCy + cy * r1); CGContextStrokePath(g);
        CGContextSetStrokeColorWithColor(g, rgb(_inTune ? 0xFFFFFF : kIce, alpha).CGColor); CGContextSetLineWidth(g, 5);
        CGContextMoveToPoint(g, kCx + sx * r0, kCy + cy * r0); CGContextAddLineToPoint(g, kCx + sx * r1, kCy + cy * r1); CGContextStrokePath(g);
        CGContextSetFillColorWithColor(g, rgb(_inTune ? 0xFFFFFF : kIce, alpha).CGColor);
        CGContextFillEllipseInRect(g, CGRectMake(kCx + sx * r0 - 7, kCy + cy * r0 - 7, 14, 14));
    }

    // the note
    if (live || held) {
        NSString *name = [NSString stringWithUTF8String:frosttune::kNoteNames[pc < 0 ? 0 : pc]];
        if (ins.count > 0 && pc >= 0) for (int i = 0; i < ins.count; i++) if (ins.pc[i] == pc) { name = [[NSString stringWithUTF8String:ins.label[i]] substringFromIndex:2]; break; }
        name = name.uppercaseString;
        NSString *base = [name substringToIndex:1], *acc = name.length > 1 ? @"♯" : @"";
        NSFont *big = rounded(104, NSFontWeightHeavy);
        NSColor *fill = rgb(_inTune && live ? 0xFFFFFF : kCream, alpha);
        NSSize bs = [base sizeWithAttributes:@{NSFontAttributeName: big}];
        CGFloat x = kCx - (bs.width + (acc.length ? 30 : 0)) / 2;
        letter(base, CGPointMake(x, 254), big, fill, 0, 6, -1);
        if (acc.length) letter(acc, CGPointMake(x + bs.width + 2, 226), rounded(44, NSFontWeightHeavy), fill, 0, 4, -1);
        // what was heard, in small
        auto heard = frosttune::nearest(_r.hz, refA);
        int oct = (int)floor(heard.midi / 12.0) - 1;
        NSString *small = [NSString stringWithFormat:@"%s%d  ·  %.2f Hz", frosttune::kNoteNames[((heard.midi % 12) + 12) % 12], oct, _r.hz];
        letter(small, CGPointMake(kCx, 312), rounded(14, NSFontWeightMedium), rgb(kIce, 0.75 * alpha), 0.5);
        // cents, as a number
        NSString *cs2 = [NSString stringWithFormat:@"%@%.1f", cents >= 0 ? @"+" : @"−", fabsf(cents)];
        letter(cs2, CGPointMake(kCx + 158, 246), rounded(28, NSFontWeightHeavy), rgb(kIce, 0.95 * alpha), 0.5, 3);
        letter(@"CENTS", CGPointMake(kCx + 158, 274), rounded(11, NSFontWeightBold), rgb(kIce, 0.6 * alpha), 2.5);
    } else {
        letter(@"—", CGPointMake(kCx, 250), rounded(80, NSFontWeightHeavy), rgb(kDim), 0);
        letter(ins.count > 0 ? @"PLAY A STRING" : @"PLAY A NOTE", CGPointMake(kCx, 312), rounded(15, NSFontWeightBold), rgb(kDim), 3);
    }

    // the band: chevrons running the way to turn the peg, or IN TUNE
    CGRect band = CGRectMake(40, 328, 640, 40);
    if (live && _inTune) {
        CGContextSetStrokeColorWithColor(g, rgb(0xFFFFFF).CGColor); CGContextSetLineWidth(g, 3);
        CGContextStrokeRect(g, CGRectInset(band, 150, 2));
        // a tick
        CGContextSetStrokeColorWithColor(g, rgb(0xFFFFFF).CGColor); CGContextSetLineWidth(g, 4);
        CGContextMoveToPoint(g, 258, 348); CGContextAddLineToPoint(g, 266, 356); CGContextAddLineToPoint(g, 282, 338); CGContextStrokePath(g);
        letter(@"IN TUNE", CGPointMake(375, 348), rounded(22, NSFontWeightHeavy), rgb(0xFFFFFF), 4);
    } else if (live || held) {
        int dir = cents < 0 ? +1 : -1;   // flat: turn it UP (chevrons point and run right); sharp: DOWN (left)
        CGContextSaveGState(g);
        CGContextClipToRect(g, band);
        CGFloat step = 34, off = fmod(_strobe, step); if (off < 0) off += step;
        for (CGFloat x = band.origin.x - step; x < CGRectGetMaxX(band) + step; x += step) {
            CGFloat px = x + off;
            if (px > 232 && px < 488) continue;   // the words go in the middle
            CGFloat edge = std::min({px - band.origin.x, CGRectGetMaxX(band) - px, fabs(px - 232), fabs(px - 488)}) - 10;
            if (edge <= 0) continue;              // whole chevrons only, fading in and out at the ends
            chevron(g, px, CGRectGetMidY(band), 22, dir, rgb(kIce, 0.6 * alpha * std::min<CGFloat>(1, edge / 40)));
        }
        CGContextRestoreGState(g);
        letter(dir > 0 ? @"TUNE UP" : @"TUNE DOWN", CGPointMake(360, 348), rounded(21, NSFontWeightHeavy), rgb(kCream, alpha), 4);
    }

    // the strings, low to high: the one being tuned is a filled plate with a dark letter
    if (ins.count > 0) {
        CGFloat gap = std::min<CGFloat>(86, 560.0 / ins.count), x0 = kCx - gap * (ins.count - 1) / 2;
        for (int i = 0; i < ins.count; i++) {
            NSString *lab = [NSString stringWithUTF8String:ins.label[i]];
            NSString *num = [lab substringToIndex:1], *nm = [lab substringFromIndex:2];
            CGFloat x = x0 + i * gap, y = 406;
            bool on = (live || held) && ins.pc[i] == pc;
            CGRect c = CGRectMake(x - 19, y - 19, 38, 38);
            if (on) {
                CGContextSetFillColorWithColor(g, rgb(kCream, live ? 1 : 0.5).CGColor); CGContextFillEllipseInRect(g, c);
                if (_inTune && live) { CGContextSetStrokeColorWithColor(g, rgb(0xFFFFFF).CGColor); CGContextSetLineWidth(g, 3);
                    CGContextStrokeEllipseInRect(g, CGRectInset(c, -6, -6)); }
                letter(nm, CGPointMake(x, y), rounded(20, NSFontWeightHeavy), rgb(kInk));
            } else {
                CGContextSetStrokeColorWithColor(g, rgb(kIce, 0.35).CGColor); CGContextSetLineWidth(g, 1.5); CGContextStrokeEllipseInRect(g, c);
                letter(nm, CGPointMake(x, y), rounded(19, NSFontWeightBold), rgb(kIce, 0.55));
            }
            letter(num, CGPointMake(x, y + 36), rounded(10, NSFontWeightBold), rgb(kIce, 0.5));
        }
    } else {
        letter(@"ANY NOTE", CGPointMake(kCx, 406), rounded(14, NSFontWeightBold), rgb(kDim), 3);
    }

    // the reference A and MUTE
    letter([NSString stringWithFormat:@"A = %.0f Hz", refA], CGPointMake(24, CGRectGetMidY(refText())), rounded(14, NSFontWeightBold),
           rgb(fabsf(refA - 440) < 0.5f ? kIce : kCream, fabsf(refA - 440) < 0.5f ? 0.7 : 1), 1, 0, -1);
    triangle(g, refPrev(), -1, rgb(kIce, 0.8)); triangle(g, refNext(), +1, rgb(kIce, 0.8));
    CGRect sw = muteSwitch(), track = CGRectMake(CGRectGetMaxX(sw) - 46, sw.origin.y + 3, 44, 20);
    CGPathRef tp = CGPathCreateWithRoundedRect(track, 10, 10, nullptr);
    CGContextAddPath(g, tp);
    if (mute) { CGContextSetFillColorWithColor(g, rgb(kCream).CGColor); CGContextFillPath(g); }
    else { CGContextSetStrokeColorWithColor(g, rgb(kIce, 0.6).CGColor); CGContextSetLineWidth(g, 1.5); CGContextStrokePath(g); }
    CGPathRelease(tp);
    CGFloat kx = mute ? CGRectGetMaxX(track) - 18 : track.origin.x + 2;
    CGContextSetFillColorWithColor(g, (mute ? rgb(kInk) : rgb(kIce, 0.8)).CGColor);
    CGContextFillEllipseInRect(g, CGRectMake(kx, track.origin.y + 2, 16, 16));
    letter(mute ? @"MUTED" : @"MUTE", CGPointMake(track.origin.x - 10, CGRectGetMidY(sw)), rounded(14, mute ? NSFontWeightHeavy : NSFontWeightBold),
           rgb(mute ? kCream : kIce, mute ? 1 : 0.7), 2, 0, 1);
}

// ---------------------------------------------------------------- mouse
static bool hit(CGRect r, NSPoint p) { return CGRectContainsPoint(CGRectInset(r, -4, -4), p); }
- (void)mouseDown:(NSEvent *)e {
    using namespace ftv;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int n = frosttune::kInstrumentCount, cur = (int)lroundf([self get:ftInstrument]);
    if (hit(instPrev(), p)) { [self set:ftInstrument to:(cur + n - 1) % n]; return; }
    if (hit(instNext(), p) || hit(instName(), p)) { [self set:ftInstrument to:(cur + 1) % n]; return; }
    if (hit(refPrev(), p)) { [self set:ftRefA to:[self get:ftRefA] - 1]; return; }
    if (hit(refNext(), p)) { [self set:ftRefA to:[self get:ftRefA] + 1]; return; }
    if (hit(refText(), p) && e.clickCount == 2) { [self set:ftRefA to:440]; return; }
    if (hit(muteSwitch(), p)) { [self set:ftMute to:[self get:ftMute] >= 0.5f ? 0 : 1]; return; }
}
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (!CGRectContainsPoint(CGRectUnion(ftv::refText(), ftv::refNext()), p)) return;
    float d = e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.05f : 0.5f);
    [self set:ftRefA to:roundf([self get:ftRefA] + d)];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Tuner"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
