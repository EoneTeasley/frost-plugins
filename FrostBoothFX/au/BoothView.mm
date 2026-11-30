// The booth plugins' window, drawn in code like the DJ booth's own plugin windows (ClaudeVoice/booth/plugins.js): a
// pale ice-blue panel with a heavy ink edge, white INK LETTERING (a dark outline under the fill, a hard drop), the title
// and ◀ PRESET ▶ in the bar, the knobs in the booth's rows (white cap, ink pointer, tick ring, the turned part of the
// ring drawn white over ink), each knob's name in ink lettering and its value in the booth's words under it.
// A switch shows its pick as a WHITE button with a ● before the word, the others dark with pale words: he is
// colour-blind, so a pick reads by lightness and a shape, never by hue. WET's name is gold as in the booth, and it
// also says WET. One window for all three plugins: it asks the plugin which one it is (kBoothProperty_Kind).
// Drag a knob up/down (Shift = fine), double-click: home, scroll to nudge; click a switch's word to pick it.
#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#include "fx_params.h"
#include <cmath>
#include <vector>
#include <algorithm>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)
#include "../../FrostSuite/kit/live_view.h"     // keepWithFLSoon: the window stays on FL's desktop (host_window.h)

#define VIEW_CLASS FrostBoothFXView_2
#define FACTORY_CLASS FrostBoothFXViewFactory_2

static const CGFloat W = 690, BAR = 62, KROW = 128, SROW = 72, FOOT = 34, KR = 27;
// FROST REVERB's room (2026-11-24, his ask: "a room look like fl studios reverb 2 ... built around showing the room
// getting bigger, the wetness, decay and everything"): a cut-open iced-out igloo in a column left of the knobs. ONE
// simple picture, each knob changing one thing in it (concept: concepts/room-look-2026-11-24/meshy-words/knob-sheet-1.png):
//   ROOM SIZE  the igloo grows from a hut to an ice cathedral (the speaker and listener stay the same size)
//   DECAY      how many rings fill the dome, and how long live rings last (the knob's own seconds)
//   WET        how bright and thick the rings are          DRY   the speaker's straight beam to the listener
//   PRE-DELAY  empty air between the speaker and the first ring
//   DIFFUSION  scattered sparkles (low) to smooth rings (high)
//   HIGH DAMP  rings go soft and die out sooner            EARLY bright bounce lines off the dome to the listener
//   SEP        the igloo and its rings stretch wide        LOW CUT clears the fog off the floor
//   HIGH CUT   takes the glints off the rings
// Music coming in sends out live rings that bounce between the walls and die away over DECAY.
static const CGFloat ROOMW = 450;
struct Ring { double t0, s; };

static NSColor *rgb(int hex, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255) / 255.0 green:((hex >> 8) & 255) / 255.0 blue:(hex & 255) / 255.0 alpha:a];
}
static const int INK = 0x06101f;

// Fredoka (OFL, the booth's lettering), carried in the bundle's Resources; Arial Rounded if it will not load
// (the file's own font name is FredokaLight-SemiBold, so the name is read off the file, never guessed)
static NSFont *fredoka(CGFloat size) {
    static NSString *name = nil; static BOOL tried = NO;
    if (!tried) {
        tried = YES;
        NSBundle *b = [NSBundle bundleWithIdentifier:@kBoothBundleID];
        NSURL *u = [b URLForResource:@"Fredoka-600-latin" withExtension:@"woff2"];
        if (u && CTFontManagerRegisterFontsForURL((__bridge CFURLRef)u, kCTFontManagerScopeProcess, nullptr)) {
            CFArrayRef ds = CTFontManagerCreateFontDescriptorsFromURL((__bridge CFURLRef)u);
            if (ds && CFArrayGetCount(ds)) name = [(__bridge NSFontDescriptor *)CFArrayGetValueAtIndex(ds, 0) objectForKey:NSFontNameAttribute];
            if (ds) CFRelease(ds);
        }
    }
    NSFont *f = name ? [NSFont fontWithName:name size:size] : nil;
    return f ?: ([NSFont fontWithName:@"ArialRoundedMTBold" size:size] ?: [NSFont boldSystemFontOfSize:size]);
}
static NSSize measure(NSString *s, NSFont *f) { return [s sizeWithAttributes:@{NSFontAttributeName: f}]; }
// the words as one outline (glyph paths), placed with their middle at y, for stroking with ROUND joins: the text
// system's own outline is mitred, and a mitre on a sharp letter (M, W, Z) shoots a spike
static CGPathRef wordPath(NSString *s, NSFont *f, CGFloat x, CGFloat y, int align) {
    CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:s attributes:@{NSFontAttributeName: f}]);
    CGFloat asc = 0, desc = 0, w = CTLineGetTypographicBounds(line, &asc, &desc, nullptr);
    CGFloat ox = x + (align == 0 ? -w / 2 : (align < 0 ? 0 : -w)), base = y + (asc - desc) / 2;
    CGMutablePathRef path = CGPathCreateMutable();
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    for (CFIndex r = 0; r < CFArrayGetCount(runs); r++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, r);
        CTFontRef font = (CTFontRef)CFDictionaryGetValue(CTRunGetAttributes(run), kCTFontAttributeName);
        CFIndex n = CTRunGetGlyphCount(run); std::vector<CGGlyph> gl(n); std::vector<CGPoint> pos(n);
        CTRunGetGlyphs(run, CFRangeMake(0, 0), gl.data()); CTRunGetPositions(run, CFRangeMake(0, 0), pos.data());
        for (CFIndex i = 0; i < n; i++) {
            CGAffineTransform t = CGAffineTransformMake(1, 0, 0, -1, ox + pos[i].x, base - pos[i].y);   // (the view is flipped)
            CGPathRef g = CTFontCreatePathForGlyph(font, gl[i], &t);
            if (g) { CGPathAddPath(path, nullptr, g); CGPathRelease(g); }
        }
    }
    CFRelease(line);
    return path;
}
// ink lettering, as the booth's .ink: a hard ink drop, the ink outline (stroke under the fill), then the fill.
// align: 0 centre, -1 left, 1 right
static void ink(NSString *s, CGFloat x, CGFloat y, CGFloat size, NSColor *fill, CGFloat stroke = 4, int align = 0) {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    NSFont *f = fredoka(size);
    CGPathRef p = wordPath(s, f, x, y, align), d = wordPath(s, f, x + 2, y + 3, align);
    CGContextSaveGState(g);
    CGContextSetLineJoin(g, kCGLineJoinRound); CGContextSetLineCap(g, kCGLineCapRound);
    CGContextSetFillColorWithColor(g, rgb(INK).CGColor); CGContextSetStrokeColorWithColor(g, rgb(INK).CGColor);
    CGContextSetLineWidth(g, stroke);
    CGContextAddPath(g, d); CGContextDrawPath(g, kCGPathFillStroke);                 // the drop
    CGContextAddPath(g, p); CGContextStrokePath(g);                                   // the outline
    CGContextSetFillColorWithColor(g, fill.CGColor); CGContextAddPath(g, p); CGContextFillPath(g);
    CGContextRestoreGState(g);
    CGPathRelease(p); CGPathRelease(d);
}
static void plain(NSString *s, CGFloat x, CGFloat y, CGFloat size, NSColor *c, int align = 0) {
    NSFont *f = fredoka(size); NSSize sz = measure(s, f);
    CGFloat ox = align == 0 ? -sz.width / 2 : (align < 0 ? 0 : -sz.width);
    [s drawAtPoint:NSMakePoint(x + ox, y - sz.height / 2) withAttributes:@{NSFontAttributeName: f, NSForegroundColorAttributeName: c}];
}
static NSString *U(const char *s) { return [[NSString stringWithUTF8String:s] uppercaseString]; }

struct Item { int param; CGFloat x, y, w; bool sw; CGFloat optX[3], optW[3]; };

@interface VIEW_CLASS : NSView {
    AudioUnit _au; AUEventListenerRef _listener; int _kind;
    std::vector<Item> _items; CGFloat _H, _W, _x0;
    int _drag; CGFloat _lastY;
    NSRect _prev, _next; NSTimer *_timer; std::vector<float> _seen;
    NSTimer *_clock; double _lastSpawn; bool _wasLive; std::vector<Ring> _rings;   // the reverb's room
}
- (instancetype)initWithAU:(AudioUnit)au;
@end

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {
    [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES];
}

@implementation VIEW_CLASS

- (const FxSpec &)spec { return kSpecs[_kind]; }

- (instancetype)initWithAU:(AudioUnit)au {
    UInt32 kind = 0, sz = sizeof kind;
    if (AudioUnitGetProperty(au, kBoothProperty_Kind, kAudioUnitScope_Global, 0, &kind, &sz) != noErr || kind >= kNumKinds) kind = 0;
    const FxSpec &S = kSpecs[kind];
    // lay the rows out: a knob is 92 wide, a switch as wide as its words; the gaps share what is left
    // (the reverb's knobs stand right of its room)
    CGFloat x0 = kind == kReverb ? ROOMW : 0, Wv = W + x0;
    std::vector<Item> items; CGFloat y = BAR;
    for (int r = 0; r < S.nRows; r++) {
        std::vector<Item> row; bool knobs = false; CGFloat used = 0;
        for (int j = 0; j < 7 && S.rows[r][j] >= 0; j++) {
            const FxParam &q = S.p[S.rows[r][j]]; Item it{S.rows[r][j]};
            it.sw = q.nOpts > 0;
            if (it.sw) {
                CGFloat ow = 0;
                for (int o = 0; o < q.nOpts; o++) { it.optW[o] = measure([NSString stringWithFormat:@"● %@", U(q.opts[o])], fredoka(14)).width + 18; ow += it.optW[o] + (o ? 6 : 0); }
                it.w = std::max(ow, measure(U(q.name), fredoka(15)).width);
            } else { it.w = 92; knobs = true; }
            used += it.w; row.push_back(it);
        }
        CGFloat gap = (Wv - x0 - 24 - used) / (row.size() + 1), x = x0 + 12 + gap, h = knobs ? KROW : SROW;
        for (auto &it : row) {
            it.x = x + it.w / 2; it.y = y + (it.sw ? (knobs ? 56 : h / 2 - 2) : 44);
            if (it.sw) { CGFloat ox = it.x - it.w / 2; const FxParam &q = S.p[it.param]; CGFloat ow = 0; for (int o = 0; o < q.nOpts; o++) ow += it.optW[o] + (o ? 6 : 0);
                ox = it.x - ow / 2; for (int o = 0; o < q.nOpts; o++) { it.optX[o] = ox; ox += it.optW[o] + 6; } }
            x += it.w + gap; items.push_back(it);
        }
        y += h;
    }
    CGFloat H = y + FOOT;
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, Wv, H)])) return nil;
    _au = au; _kind = (int)kind; _items = items; _H = H; _W = Wv; _x0 = x0; _drag = -1;
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < S.nParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    // a preset picked from FL's own menu changes the knobs without telling anyone: look 5 times a second
    _seen.assign(S.nParams, -1);
    __weak VIEW_CLASS *weak = self;
    _timer = [NSTimer scheduledTimerWithTimeInterval:0.2 repeats:YES block:^(NSTimer *) { [weak poll]; }];
    return self;
}
- (void)poll { bool changed = false; for (int i = 0; i < [self spec].nParams; i++) { float v = [self get:i]; if (v != _seen[i]) { _seen[i] = v; changed = true; } } if (changed) [self setNeedsDisplay:YES]; }
- (void)viewWillMoveToWindow:(NSWindow *)w { if (!w) { [_timer invalidate]; _timer = nil; frost::liveview::stopClock(_clock); } }
// in a window: keep it, and FL's frame, on FL's desktop (added 2026-11-23); the reverb's room ticks 30 times a second
- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    if (!self.window) return;
    frost::liveview::keepWithFLSoon(self);
    if (_kind == kReverb && _au && !_clock) _clock = frost::liveview::startClock(self, 30, @selector(tick));
}
- (void)dealloc { [_timer invalidate]; frost::liveview::stopClock(_clock); if (_listener) AUListenerDispose(_listener); }
- (double)knob:(const char *)key { const FxSpec &S = [self spec]; for (int i = 0; i < S.nParams; i++) if (!strcmp(S.p[i].key, key)) return [self booth:i]; return 0; }
- (double)decaySeconds { return 0.2 * std::pow(100.0, [self knob:"decay"]); }     // the DECAY knob's own words
// the room's clock: music coming in (the plugin's loudest input sample since the last tick) sends out a ring;
// rings that have died away are forgotten
- (void)tick {
    if (!_au) return;
    double now = CACurrentMediaTime();
    Float32 pk = 0; UInt32 sz = sizeof pk;
    if (AudioUnitGetProperty(_au, kBoothProperty_InPeak, kAudioUnitScope_Global, 0, &pk, &sz) == noErr && pk > 0.02f && now - _lastSpawn > 0.11) {
        _rings.push_back({now, std::min(1.0, (double)pk * 1.6)}); _lastSpawn = now;
        if (_rings.size() > 48) _rings.erase(_rings.begin());
    }
    double life = std::min(12.0, [self decaySeconds] * 1.2) + 0.3;
    _rings.erase(std::remove_if(_rings.begin(), _rings.end(), [&](const Ring &r) { return now - r.t0 > life; }), _rings.end());
    bool live = !_rings.empty();
    if (live || _wasLive) [self setNeedsDisplay:YES];
    _wasLive = live;
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

- (float)get:(int)p { AudioUnitParameterValue v = 0; AudioUnitGetParameter(_au, p, kAudioUnitScope_Global, 0, &v); return v; }
- (double)booth:(int)p { return fxFromHost([self spec].p[p], [self get:p]); }
- (void)set:(int)p to:(float)v {
    const FxParam &q = [self spec].p[p];
    v = q.nOpts ? std::fmin(q.nOpts - 1, std::fmax(0, std::round(v))) : std::fmin(100, std::fmax(0, v));
    AudioUnitParameter ap = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0);       // tells the host too (automation, FL's own knobs)
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b {
    AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    e.mArgument.mParameter = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUEventListenerNotify(_listener, (__bridge void *)self, &e);
}
- (int)presetIndex {
    AUPreset p{}; UInt32 sz = sizeof p;
    if (AudioUnitGetProperty(_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, &sz) != noErr) return 0;
    if (p.presetName) CFRelease(p.presetName);
    return p.presetNumber >= 0 && p.presetNumber < [self spec].nPresets ? (int)p.presetNumber : -1;
}
- (void)stepPreset:(int)dir {
    const FxSpec &S = [self spec]; int i = [self presetIndex]; if (i < 0) i = 0;
    i = (i + dir + S.nPresets) % S.nPresets;
    AUPreset p{(SInt32)i, CFStringCreateWithCString(nullptr, S.presets[i].name, kCFStringEncodingUTF8)};
    AudioUnitSetProperty(_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof p);
    CFRelease(p.presetName);
    for (int k = 0; k < S.nParams; k++) {                                  // FL's own knobs follow
        AudioUnitParameter ap = {_au, (AudioUnitParameterID)k, kAudioUnitScope_Global, 0};
        AUParameterListenerNotify(nullptr, nullptr, &ap);
    }
    [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- drawing
- (void)drawRect:(NSRect)dirty {
    const FxSpec &S = [self spec];
    [rgb(INK) setFill]; NSRectFill(self.bounds);
    NSRect box = NSInsetRect(self.bounds, 4, 4);
    NSBezierPath *panel = [NSBezierPath bezierPathWithRoundedRect:box xRadius:14 yRadius:14];
    NSGradient *g = [[NSGradient alloc] initWithColorsAndLocations:rgb(0xcfe9f7), 0.0, rgb(0x9cc8e2), 0.55, rgb(0x86b6d4), 1.0, nil];
    [g drawInBezierPath:panel angle:-80];
    [rgb(0xffffff, 0.8) setStroke]; NSBezierPath *hi = [NSBezierPath bezierPath];
    [hi moveToPoint:NSMakePoint(box.origin.x + 14, box.origin.y + 2)]; [hi lineToPoint:NSMakePoint(NSMaxX(box) - 14, box.origin.y + 2)]; hi.lineWidth = 2; [hi stroke];
    [rgb(INK) setStroke]; panel.lineWidth = 3; [panel stroke];

    // the bar: title, then ◀ PRESET ▶
    ink([NSString stringWithUTF8String:S.title], 22, 32, 26, NSColor.whiteColor, 5, -1);
    int pi = [self presetIndex];
    NSString *pn = pi >= 0 ? U(S.presets[pi].name) : @"CUSTOM";
    CGFloat cx = _W - 120;
    ink(pn, cx, 32, 17, NSColor.whiteColor, 4);
    _prev = NSMakeRect(cx - 98, 14, 30, 36); _next = NSMakeRect(cx + 68, 14, 30, 36);
    ink(@"◀", NSMidX(_prev), 32, 22, NSColor.whiteColor, 4); ink(@"▶", NSMidX(_next), 32, 22, NSColor.whiteColor, 4);

    for (const Item &it : _items) it.sw ? [self drawSwitch:it] : [self drawKnob:it];
    plain([NSString stringWithUTF8String:S.like], _x0 + W / 2, _H - 20, 12, rgb(INK, 0.8));
    if (_kind == kReverb) [self drawRoom:NSMakeRect(16, BAR + 2, ROOMW - 22, _H - BAR - 14)];
}

// ---------------------------------------------------------------- the reverb's room: a cut-open iced-out igloo
static void star4(CGContextRef g, CGFloat x, CGFloat y, CGFloat s) {        // a four-point glint
    CGContextMoveToPoint(g, x, y - s); CGContextAddLineToPoint(g, x + s * 0.22, y - s * 0.22); CGContextAddLineToPoint(g, x + s, y);
    CGContextAddLineToPoint(g, x + s * 0.22, y + s * 0.22); CGContextAddLineToPoint(g, x, y + s); CGContextAddLineToPoint(g, x - s * 0.22, y + s * 0.22);
    CGContextAddLineToPoint(g, x - s, y); CGContextAddLineToPoint(g, x - s * 0.22, y - s * 0.22); CGContextClosePath(g); CGContextFillPath(g);
}
// the top half of an ellipse standing on y = gy: half-width rx, height ry (the view is flipped: up is -y)
static CGMutablePathRef halfDome(CGFloat cx, CGFloat gy, CGFloat rx, CGFloat ry) {
    CGMutablePathRef p = CGPathCreateMutable();
    CGAffineTransform t = CGAffineTransformScale(CGAffineTransformMakeTranslation(cx, gy), rx / ry, 1);
    CGPathMoveToPoint(p, &t, -ry, 0); CGPathAddArc(p, &t, 0, 0, ry, M_PI, 2 * M_PI, false); CGPathCloseSubpath(p);
    return p;
}
static void setRGBA(CGContextRef g, int hex, CGFloat a, bool fill) {
    CGFloat r = ((hex >> 16) & 255) / 255.0, gg = ((hex >> 8) & 255) / 255.0, b = (hex & 255) / 255.0;
    if (fill) CGContextSetRGBFillColor(g, r, gg, b, a); else CGContextSetRGBStrokeColor(g, r, gg, b, a);
}

- (void)drawRoom:(NSRect)r {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    const double size = [self knob:"size"], dec = [self knob:"decay"], wet = [self knob:"wet"], dry = [self knob:"dry"],
                 pre = [self knob:"pre"], diff = [self knob:"diff"], damp = [self knob:"damp"], er = [self knob:"er"],
                 sep = [self knob:"sep"], lo = [self knob:"locut"], hi = [self knob:"hicut"];
    const double now = CACurrentMediaTime(), T = [self decaySeconds];
    CGContextSaveGState(g);
    CGPathRef frame = CGPathCreateWithRoundedRect(r, 14, 14, nullptr);
    CGContextAddPath(g, frame); CGContextClip(g);

    // the night: sky, stars
    {
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGFloat c[] = {0.03, 0.07, 0.15, 1, 0.09, 0.19, 0.34, 1};
        CGGradientRef gr = CGGradientCreateWithColorComponents(cs, c, nullptr, 2);
        CGContextDrawLinearGradient(g, gr, CGPointMake(0, NSMinY(r)), CGPointMake(0, NSMaxY(r)), 0);
        CGGradientRelease(gr); CGColorSpaceRelease(cs);
        uint32_t s = 12345;
        auto rnd = [&] { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.0; };
        for (int i = 0; i < 46; i++) {
            CGFloat x = NSMinX(r) + rnd() * NSWidth(r), y = NSMinY(r) + rnd() * NSHeight(r) * 0.62, d = 0.7 + rnd() * 1.6;
            setRGBA(g, 0xffffff, 0.3 + rnd() * 0.6, true); CGContextFillEllipseInRect(g, CGRectMake(x - d / 2, y - d / 2, d, d));
        }
    }
    // the size of the room: the dome's height R; SEP stretches it wide; the people stay one size
    const CGFloat gy = NSMaxY(r) - 40;
    const CGFloat maxR = std::min(NSHeight(r) - 58, (NSWidth(r) - 20) / 2.6);
    const CGFloat R = maxR * (0.42 + 0.58 * size), xs = 0.82 + 0.43 * sep, RX = R * xs;
    const CGFloat cx = NSMidX(r) - R * 0.2, band = 7 + R * 0.08;
    // the snow
    setRGBA(g, 0xe2f2fb, 1, true);
    CGContextMoveToPoint(g, NSMinX(r), gy + 6); CGContextAddQuadCurveToPoint(g, NSMidX(r), gy - 6, NSMaxX(r), gy + 6);
    CGContextAddLineToPoint(g, NSMaxX(r), NSMaxY(r)); CGContextAddLineToPoint(g, NSMinX(r), NSMaxY(r)); CGContextClosePath(g); CGContextFillPath(g);
    // inside: the dark room, its clip
    CGMutablePathRef inner = halfDome(cx, gy, RX - band * xs, R - band);
    setRGBA(g, 0x0e2a50, 1, true); CGContextAddPath(g, inner); CGContextFillPath(g);
    {   // the far wall's ice blocks, seen through the cut: level rows getting shorter to the top, joints staggered
        CGContextSaveGState(g); CGContextAddPath(g, inner); CGContextClip(g);
        const int rows = 5; const CGFloat ri = R - band, rxi = RX - band * xs;
        CGContextSetLineWidth(g, 1.6); setRGBA(g, 0x2f6292, 1, false);
        for (int k = 1; k <= rows; k++) {
            double p0 = (k - 1) * M_PI_2 / rows, p1 = k * M_PI_2 / rows, pm = (p0 + p1) / 2;
            CGFloat y0 = gy - ri * std::sin(p0), y1 = gy - ri * std::sin(p1), w = rxi * std::cos(pm);
            if (k < rows) { CGContextMoveToPoint(g, cx - rxi, y1); CGContextAddLineToPoint(g, cx + rxi, y1); CGContextStrokePath(g); }
            int nb = std::max(2, (int)std::lround(9 * std::cos(pm)));
            for (int b = 0; b < nb; b++) {
                double th = M_PI * (b + (k % 2 ? 0.5 : 1.0)) / (nb + 0.5);
                CGFloat x = cx - w * std::cos(th);
                CGContextMoveToPoint(g, x, y0); CGContextAddLineToPoint(g, x, y1); CGContextStrokePath(g);
            }
        }
        CGContextRestoreGState(g);
    }
    const CGFloat sx = std::max(cx - RX * 0.55, cx - RX + band * xs + 12), lx = std::min(cx + RX * 0.55, cx + RX - band * xs - 12);
    const CGFloat oy = gy - 11, ly = gy - 15;
    const CGFloat gap = 3 + pre * R * 1.25, step = R * 0.17, ringA = 0.22 + 0.78 * wet, ringW = 1.5 + 2.5 * wet;
    const double fade = 0.6 + 0.4 * damp;            // HIGH DAMP: each ring out is dimmer
    double tail = 0;
    struct LiveR { CGFloat rad; double a; };
    std::vector<LiveR> live;
    for (const Ring &rg : _rings) {           // live rings bounce between the walls, dying away over DECAY (HIGH DAMP sooner)
        double age = now - rg.t0, span = std::max<CGFloat>(10, (lx - sx) + RX * 0.5), x = age * R * 2.2, m = std::fmod(x, 2 * span);
        double a = rg.s * ringA * std::pow(10.0, -3 * age / T) * std::exp(-age * (1 - damp) * 2.5);
        if (a < 0.015) continue;
        tail += a; live.push_back({(CGFloat)(gap + 8 + (m < span ? m : 2 * span - m)), a});
    }
    CGContextSaveGState(g);
    CGContextAddPath(g, inner); CGContextClip(g);
    if (tail > 0) { setRGBA(g, 0xdff4ff, std::min(0.22, tail * 0.1), true); CGContextAddPath(g, inner); CGContextFillPath(g); }
    // LOW CUT: the low fog on the floor clears
    if (lo < 0.98) {
        CGFloat fh = (10 + R * 0.34) * (1 - lo);
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGFloat c[] = {0.85, 0.95, 1, 0, 0.85, 0.95, 1, (CGFloat)(0.55 * (1 - lo) * (0.5 + 0.5 * wet))};
        CGGradientRef gr = CGGradientCreateWithColorComponents(cs, c, nullptr, 2);
        CGContextDrawLinearGradient(g, gr, CGPointMake(0, gy - fh), CGPointMake(0, gy), 0);
        CGGradientRelease(gr); CGColorSpaceRelease(cs);
        const CGFloat x0 = cx - RX + band * xs, x1 = cx + RX - band * xs;
        setRGBA(g, 0xe8f6ff, 0.24 * (1 - lo) * (0.5 + 0.5 * wet), true);
        for (int i = 0; i < 9; i++) {
            CGFloat px = x0 + (x1 - x0) * (i + 0.5) / 9, pr = fh * (0.45 + 0.25 * ((i * 7) % 3) / 2.0);
            CGContextFillEllipseInRect(g, CGRectMake(px - pr * 1.4, gy - fh * 0.55 - pr * 0.5, pr * 2.8, pr * 1.5));
        }
    }
    // the rings: one standing picture of the knobs (DECAY many, WET bright, PRE-DELAY's gap, DIFFUSION's sparkles,
    // HIGH DAMP's soft quick fade), dimmed while live rings play over it
    auto ring = [&](CGFloat rad, double a, CGFloat w, int idx) {
        CGRect e = CGRectMake(sx - rad * xs, oy - rad, 2 * rad * xs, 2 * rad);
        if (damp < 0.97) {           // HIGH DAMP: a soft halo, the ring blurred
            CGContextSetLineDash(g, 0, nullptr, 0); CGContextSetLineWidth(g, w + 12 * (1 - damp));
            setRGBA(g, 0xdff4ff, a * 0.4, false); CGContextStrokeEllipseInRect(g, e);
        }
        if (diff < 0.97) { CGFloat d[] = {(CGFloat)(0.5 + diff * 12), (CGFloat)(3 + (1 - diff) * 9)}; CGContextSetLineDash(g, idx * 3.0, d, 2); }
        else CGContextSetLineDash(g, 0, nullptr, 0);
        CGContextSetLineCap(g, kCGLineCapRound); CGContextSetLineWidth(g, w);
        setRGBA(g, 0xffffff, a, false); CGContextStrokeEllipseInRect(g, e);
        CGContextSetLineDash(g, 0, nullptr, 0);
        // HIGH CUT: the glints along the ring (all of them with HIGH CUT off)
        int ng = (int)std::lround(hi * 4);
        for (int k = 0; k < ng && idx < 9; k++) {
            double th = M_PI * (1.18 + 0.64 * std::fmod(0.37 * (idx + 1) + 0.29 * k, 1.0));
            setRGBA(g, 0xffffff, std::min(1.0, a * 1.3), true);
            star4(g, sx + std::cos(th) * rad * xs, oy + std::sin(th) * rad, 5 + w * 2);
        }
    };
    const int n = 2 + (int)std::lround(dec * 11);
    const double standing = live.empty() ? 1.0 : 0.35;
    for (int k = 0; k < n; k++) ring(gap + 8 + k * step, ringA * std::pow(fade, k) * std::pow(1.0 - 0.8 * k / (double)n, 0.6) * standing, ringW, k);
    for (size_t k = 0; k < live.size(); k++) ring(live[k].rad, std::min(1.0, live[k].a), ringW * 1.25, (int)k + 5);
    // EARLY: bright bounce lines from the speaker off the dome to the listener
    const int ne = (int)std::lround(er * 6);
    for (int i = 0; i < ne; i++) {
        double th = M_PI * (1.15 + 0.7 * (i + 0.5) / ne);
        CGPoint w = CGPointMake(cx + std::cos(th) * (RX - band * xs), gy + std::sin(th) * (R - band));
        for (int pass = 0; pass < 2; pass++) {
            CGContextSetLineWidth(g, pass ? 1.6 : 3.6); setRGBA(g, pass ? 0xffffff : INK, pass ? 0.9 : 0.55, false);
            CGContextMoveToPoint(g, sx, oy - 4); CGContextAddLineToPoint(g, w.x, w.y); CGContextAddLineToPoint(g, lx, ly - 4); CGContextStrokePath(g);
        }
    }
    // DRY: the speaker's own straight beam to the listener
    if (dry > 0.01) {
        const CGFloat bw = 2 + 6 * dry, ah = 5 + 6 * dry;
        CGContextSetLineCap(g, kCGLineCapRound); CGContextSetLineWidth(g, bw); setRGBA(g, 0xffffff, 0.25 + 0.7 * dry, false);
        CGContextMoveToPoint(g, sx + 9, oy); CGContextAddLineToPoint(g, lx - 10 - ah, oy); CGContextStrokePath(g);
        setRGBA(g, 0xffffff, 0.25 + 0.7 * dry, true);
        CGContextMoveToPoint(g, lx - 10, oy); CGContextAddLineToPoint(g, lx - 10 - ah * 1.3, oy - ah); CGContextAddLineToPoint(g, lx - 10 - ah * 1.3, oy + ah);
        CGContextClosePath(g); CGContextFillPath(g);
    }
    CGContextRestoreGState(g);
    CGPathRelease(inner);

    // the ice shell: carved blocks in two courses, glittering
    {
        CGMutablePathRef shell = halfDome(cx, gy, RX, R);
        CGMutablePathRef in2 = halfDome(cx, gy, RX - band * xs, R - band);
        CGContextSaveGState(g);
        CGContextAddPath(g, shell); CGContextAddPath(g, in2); CGContextEOClip(g);
        setRGBA(g, 0xf3fbff, 1, true); CGContextAddPath(g, shell); CGContextFillPath(g);
        setRGBA(g, 0x7fa9c8, 0.9, false); CGContextSetLineWidth(g, 1.2);
        CGFloat mid = R - band / 2;
        CGContextAddEllipseInRect(g, CGRectMake(cx - mid * xs, gy - mid, 2 * mid * xs, 2 * mid)); CGContextStrokePath(g);
        int blocks = 6 + (int)(R / 9);
        for (int c = 0; c < 2; c++) for (int b = 0; b <= blocks; b++) {
            double th = M_PI + M_PI * (b + (c ? 0.5 : 0)) / blocks; if (th > 2 * M_PI) continue;
            CGFloat r0 = c ? R - band : mid, r1 = c ? mid : R;
            CGContextMoveToPoint(g, cx + std::cos(th) * r0 * xs, gy + std::sin(th) * r0);
            CGContextAddLineToPoint(g, cx + std::cos(th) * r1 * xs, gy + std::sin(th) * r1); CGContextStrokePath(g);
        }
        uint32_t s = 777; auto rnd = [&] { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.0; };
        for (int i = 0; i < 18 + (int)(R / 3); i++) {           // iced out: glitter in the ice
            double th = M_PI * (1 + rnd()), rr = R - band * rnd();
            setRGBA(g, 0xffffff, 1, true);
            if (i % 5 == 0) star4(g, cx + std::cos(th) * rr * xs, gy + std::sin(th) * rr, 3.5);
            else { setRGBA(g, 0x9cc8e2, 0.9, true); CGContextFillEllipseInRect(g, CGRectMake(cx + std::cos(th) * rr * xs - 0.9, gy + std::sin(th) * rr - 0.9, 1.8, 1.8)); }
        }
        CGContextRestoreGState(g);
        setRGBA(g, INK, 1, false); CGContextSetLineWidth(g, 3); CGContextAddPath(g, shell); CGContextStrokePath(g);
        CGContextSetLineWidth(g, 2); CGContextAddPath(g, in2); CGContextStrokePath(g);
        CGPathRelease(shell); CGPathRelease(in2);
        // shine on the ice, upper left
        CGFloat sr = R - band * 0.45;
        CGAffineTransform st = CGAffineTransformScale(CGAffineTransformMakeTranslation(cx, gy), xs, 1);
        CGMutablePathRef sp = CGPathCreateMutable(); CGPathAddArc(sp, &st, 0, 0, sr, M_PI * 1.16, M_PI * 1.36, false);
        CGContextSetLineCap(g, kCGLineCapRound); CGContextSetLineWidth(g, 3); setRGBA(g, 0xffffff, 1, false); CGContextAddPath(g, sp); CGContextStrokePath(g);
        CGPathRelease(sp);
    }
    // the entrance tunnel, in front on the right: ice blocks and its dark door
    {
        const CGFloat tr = std::max<CGFloat>(15, R * 0.36), hw = tr * 0.95, tx = cx + RX * 0.8 + hw;
        CGMutablePathRef tp = halfDome(tx, gy, hw, tr);
        setRGBA(g, 0xf3fbff, 1, true); CGContextAddPath(g, tp); CGContextFillPath(g);
        CGContextSaveGState(g); CGContextAddPath(g, tp); CGContextClip(g);
        setRGBA(g, 0x7fa9c8, 0.9, false); CGContextSetLineWidth(g, 1.2);
        CGFloat ym = gy - tr * 0.5;
        CGContextMoveToPoint(g, tx - hw, ym); CGContextAddLineToPoint(g, tx + hw, ym); CGContextStrokePath(g);
        for (int b = 0; b < 4; b++) {
            CGFloat xa = tx - hw + hw * 2 * (b + 0.5) / 4, xb = tx - hw + hw * 2 * (b + 1.0) / 4;
            CGContextMoveToPoint(g, xa, gy); CGContextAddLineToPoint(g, xa, ym); CGContextStrokePath(g);
            if (b < 3) { CGContextMoveToPoint(g, xb, ym); CGContextAddLineToPoint(g, xb, gy - tr); CGContextStrokePath(g); }
        }
        CGContextRestoreGState(g);
        setRGBA(g, INK, 1, false); CGContextSetLineWidth(g, 2.5); CGContextAddPath(g, tp); CGContextStrokePath(g);
        CGPathRelease(tp);
        CGMutablePathRef door = halfDome(tx + hw * 0.22, gy, tr * 0.42, tr * 0.66);
        setRGBA(g, 0x081426, 1, true); CGContextAddPath(g, door); CGContextFillPath(g);
        setRGBA(g, INK, 1, false); CGContextSetLineWidth(g, 2); CGContextAddPath(g, door); CGContextStrokePath(g);
        CGPathRelease(door);
    }
    // the speaker and the listener (in headphones)
    {
        CGRect box = CGRectMake(sx - 7, gy - 21, 14, 20);
        CGPathRef bp = CGPathCreateWithRoundedRect(box, 2.5, 2.5, nullptr);
        setRGBA(g, 0xffffff, 1, true); CGContextAddPath(g, bp); CGContextFillPath(g);
        setRGBA(g, INK, 1, false); CGContextSetLineWidth(g, 2); CGContextAddPath(g, bp); CGContextStrokePath(g); CGPathRelease(bp);
        setRGBA(g, INK, 1, true); CGContextFillEllipseInRect(g, CGRectMake(sx - 4, gy - 18, 8, 8)); CGContextFillEllipseInRect(g, CGRectMake(sx - 2.5, gy - 8.5, 5, 5));
        CGMutablePathRef body = halfDome(lx, gy, 9, 8);
        setRGBA(g, 0xffffff, 1, true); CGContextAddPath(g, body); CGContextFillPath(g);
        setRGBA(g, INK, 1, false); CGContextAddPath(g, body); CGContextStrokePath(g); CGPathRelease(body);
        CGRect head = CGRectMake(lx - 6, gy - 22, 12, 12);
        setRGBA(g, 0xffffff, 1, true); CGContextFillEllipseInRect(g, head); CGContextStrokeEllipseInRect(g, head);
        CGContextSetLineWidth(g, 2.5); CGContextAddArc(g, lx, gy - 16, 7.5, M_PI, 2 * M_PI, false); CGContextStrokePath(g);
        setRGBA(g, INK, 1, true); CGContextFillRect(g, CGRectMake(lx - 9, gy - 18, 3.5, 6)); CGContextFillRect(g, CGRectMake(lx + 5.5, gy - 18, 3.5, 6));
    }
    CGContextRestoreGState(g);
    // the room's name and its decay, in ink lettering
    ink(size < 0.3 ? @"BOOTH" : size < 0.6 ? @"ROOM" : size < 0.85 ? @"HALL" : @"CATHEDRAL", NSMinX(r) + 12, NSMaxY(r) - 18, 15, NSColor.whiteColor, 4, -1);
    char w[32]; snprintf(w, sizeof w, "%.1f s", T);
    ink([NSString stringWithUTF8String:w], NSMaxX(r) - 12, NSMaxY(r) - 18, 15, NSColor.whiteColor, 4, 1);
    setRGBA(g, INK, 1, false); CGContextSetLineWidth(g, 4); CGContextAddPath(g, frame); CGContextStrokePath(g);
    CGPathRelease(frame);
}

- (void)drawKnob:(const Item &)it {
    const FxParam &q = [self spec].p[it.param];
    double v = [self booth:it.param]; CGFloat cx = it.x, cy = it.y, R0 = KR * 0.82, R1 = KR;
    auto ang = [](double x) { return (-135 + 270 * x) * M_PI / 180; };
    auto pt = [&](double a, double r) { return NSMakePoint(cx + std::sin(a) * r, cy - std::cos(a) * r); };
    for (int i = 0; i <= 10; i++) {                         // the tick ring; the home tick long
        bool big = q.mid ? i == 5 : i == 0; double a = ang(i / 10.0);
        NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:pt(a, R0)]; [t lineToPoint:pt(a, big ? R1 + 5 : R1)];
        t.lineWidth = big ? 3 : 2; t.lineCapStyle = NSLineCapStyleRound; [rgb(0xffffff, 0.75) setStroke]; [t stroke];
    }
    double h = q.mid ? 0.5 : 0;
    if (std::fabs(v - h) > 0.004) {                         // the turned part: white over ink
        double a0 = ang(std::min(v, h)), a1 = ang(std::max(v, h)), r = (R0 + R1) / 2;
        NSBezierPath *arc = [NSBezierPath bezierPath];
        [arc appendBezierPathWithArcWithCenter:NSMakePoint(cx, cy) radius:r startAngle:a0 * 180 / M_PI - 90 endAngle:a1 * 180 / M_PI - 90 clockwise:NO];   // (NO: rising angles, which a flipped view turns clockwise on screen)
        arc.lineWidth = 7; [rgb(INK) setStroke]; [arc stroke]; arc.lineWidth = 4; [NSColor.whiteColor setStroke]; [arc stroke];
    }
    NSBezierPath *cap = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 16, cy - 16, 32, 32)];
    [NSColor.whiteColor setFill]; [cap fill]; cap.lineWidth = 3; [rgb(INK) setStroke]; [cap stroke];
    [rgb(0xe6f5fd) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 11, cy - 11, 22, 22)] fill];
    double a = ang(v); NSBezierPath *ptr = [NSBezierPath bezierPath]; [ptr moveToPoint:pt(a, 4)]; [ptr lineToPoint:pt(a, 14.5)];
    ptr.lineWidth = 4.5; ptr.lineCapStyle = NSLineCapStyleRound; [rgb(INK) setStroke]; [ptr stroke];
    bool wet = !strcmp(q.key, "wet");
    ink(U(q.name), cx, cy + KR + 18, 15, wet ? rgb(0xf5c542) : NSColor.whiteColor, 4);
    char w[64]; fxWord(q, v, w, sizeof w);
    plain([NSString stringWithUTF8String:w], cx, cy + KR + 38, 14, rgb(INK, _drag == it.param ? 1.0 : 0.85));
}

- (void)drawSwitch:(const Item &)it {
    const FxParam &q = [self spec].p[it.param];
    int pick = fxPick(q, [self booth:it.param]);
    ink(U(q.name), it.x, it.y - 22, 15, NSColor.whiteColor, 4);
    for (int o = 0; o < q.nOpts; o++) {
        bool on = o == pick;
        NSRect r = NSMakeRect(it.optX[o], it.y - 2, it.optW[o], 28);
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:r xRadius:7 yRadius:7];
        if (on) { [NSColor.whiteColor setFill]; [b fill]; NSBezierPath *ring = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, -2, -2) xRadius:9 yRadius:9]; ring.lineWidth = 2; [NSColor.whiteColor setStroke]; [ring stroke]; }
        else { [rgb(INK, 0.35) setFill]; [b fill]; }
        b.lineWidth = 3; [rgb(INK) setStroke]; [b stroke];
        NSString *s = on ? [NSString stringWithFormat:@"● %@", U(q.opts[o])] : U(q.opts[o]);
        plain(s, NSMidX(r), NSMidY(r) + 1, 14, on ? rgb(INK) : rgb(0xdcecf7));
    }
}

// ---------------------------------------------------------------- mouse
- (int)knobAt:(NSPoint)p {
    for (const Item &it : _items) if (!it.sw && std::hypot(p.x - it.x, p.y - it.y) <= KR + 10) return it.param;
    return -1;
}
- (bool)switchAt:(NSPoint)p param:(int *)param opt:(int *)opt {
    for (const Item &it : _items) if (it.sw) for (int o = 0; o < [self spec].p[it.param].nOpts; o++)
        if (NSPointInRect(p, NSMakeRect(it.optX[o] - 2, it.y - 4, it.optW[o] + 4, 32))) { *param = it.param; *opt = o; return true; }
    return false;
}
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (NSPointInRect(p, _prev)) { [self stepPreset:-1]; return; }
    if (NSPointInRect(p, _next)) { [self stepPreset:1]; return; }
    int k = [self knobAt:p];
    if (k >= 0) {
        if (e.clickCount == 2) { const FxParam &q = [self spec].p[k]; [self gesture:k begin:YES]; [self set:k to:fxToHost(q, q.def)]; [self gesture:k begin:NO]; return; }
        _drag = k; _lastY = p.y; [self gesture:k begin:YES]; [self setNeedsDisplay:YES]; return;
    }
    int sp, so;
    if ([self switchAt:p param:&sp opt:&so]) { [self gesture:sp begin:YES]; [self set:sp to:so]; [self gesture:sp begin:NO]; }
}
- (void)mouseDragged:(NSEvent *)e {
    if (_drag < 0) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    CGFloat per = (e.modifierFlags & NSEventModifierFlagShift) ? 1200 : 220;     // pixels for the whole turn
    [self set:_drag to:[self get:_drag] + (_lastY - p.y) / per * 100];
    _lastY = p.y;
}
- (void)mouseUp:(NSEvent *)e { if (_drag >= 0) { [self gesture:_drag begin:NO]; _drag = -1; [self setNeedsDisplay:YES]; } }
- (void)scrollWheel:(NSEvent *)e {
    int k = [self knobAt:[self convertPoint:e.locationInWindow fromView:nil]];
    if (k >= 0) [self set:k to:[self get:k] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.2 : 1.0)];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Booth FX"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
