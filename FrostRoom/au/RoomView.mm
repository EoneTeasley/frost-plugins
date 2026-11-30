// FROST ROOM's own window: his room (art/room/build_room.py), played like a point-and-click adventure.
// His design, 2026-11-20: the TV in the middle, the game console on the left, the player (vinyl / mixtape / CD) on the
// right. Click a thing to turn it on or off; the arrows under each thing change it (CRT tube, flat screen, ...; NES,
// N64, GameCube, Xbox, ...; vinyl, mixtape, CD). The line at the bottom says what a click will do, the way an adventure
// game's sentence line does; the sliders beside it set how much of each.
// He is colour-blind: on and off are never told by colour. OFF is a darker thing and the word OFF under it; ON is the
// thing lit, moving (the record turns, the TV shows a picture) and the word ON.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <ImageIO/ImageIO.h>
#import <QuartzCore/QuartzCore.h>
#include "fr_params.h"
#include "RoomLayout.h"
#include "host_window.h"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"   // the window clock, the live-view list, the plugin's teardown (SUITE.md rule 1)
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS FrostRoomView_2
#define FACTORY_CLASS FrostRoomViewFactory_2

using namespace froom;

static const CGFloat kBarY = 704;   // the bottom bar (sentence line + sliders) from here down
enum { kSlotConsole = 0, kSlotTV = 1, kSlotPlayer = 2 };
struct Slider { int param; const char *label; };
static const Slider kSliders[5] = {{frTvAmt, "TV SPEAKER"}, {frChipAmt, "CONSOLE CHIP"}, {frWear, "WEAR"}, {frMix, "MIX"}, {frOut, "OUTPUT"}};

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    AUEventListenerRef _listener;
    NSMutableDictionary<NSString *, id> *_art;   // name -> CGImageRef (loaded when first drawn)
    NSTimer *_timer;
    double _t, _last;
    float _level;
    FrScope _scope; bool _haveScope;
    float _bars[16];
    int _drag;               // the slider being dragged (param), -1 none
    CGFloat _dragX0; float _dragV0;
    NSString *_hoverKey;     // what the pointer is over ("tv", "console", "player", "tv<", "tv>", ... "slider3")
    float _vals[frNumParams];
    double _tvOffAt;         // when the TV was last switched off (for the tube's dot)
    bool _tvWasOn;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
@end

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {
    [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES];
}

static CGImageRef loadArt(NSBundle *b, NSString *name, NSString *ext) {
    NSURL *u = [b URLForResource:name withExtension:ext];
    if (!u) return nullptr;
    CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef)u, nullptr);
    if (!src) return nullptr;
    NSDictionary *o = @{(id)kCGImageSourceShouldCacheImmediately: @YES};
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, (__bridge CFDictionaryRef)o);
    CFRelease(src);
    return img;
}
static CGRect rectOf(const CGFloat *r) { return CGRectMake(r[0], r[1], r[2] - r[0], r[3] - r[1]); }

// ---------------------------------------------------------------- lettering (fill over a heavy dark outline)
static NSFont *inkFont(CGFloat size) {
    NSFont *f = [NSFont fontWithName:@"AvenirNextCondensed-Heavy" size:size];
    return f ?: [NSFont boldSystemFontOfSize:size];
}
static NSSize inkSize(NSString *s, CGFloat size) { return [s sizeWithAttributes:@{NSFontAttributeName: inkFont(size)}]; }
// align: 0 left, 1 centre, 2 right; y is the top of the text
static void ink(NSString *s, CGFloat size, CGFloat x, CGFloat y, int align, CGFloat alpha = 1, NSColor *fill = nil, CGFloat outline = 0) {
    NSFont *f = inkFont(size);
    NSSize sz = [s sizeWithAttributes:@{NSFontAttributeName: f}];
    CGFloat px = align == 1 ? x - sz.width / 2 : align == 2 ? x - sz.width : x;
    CGFloat ow = outline > 0 ? outline : std::max<CGFloat>(2.5, size * 0.09);   // the visible outline outside the letter
    NSColor *dark = [NSColor colorWithWhite:0.04 alpha:alpha];
    NSShadow *sh = [NSShadow new]; sh.shadowColor = [NSColor colorWithWhite:0 alpha:0.7 * alpha]; sh.shadowOffset = NSMakeSize(0, -2); sh.shadowBlurRadius = 0;
    [s drawAtPoint:NSMakePoint(px, y) withAttributes:@{NSFontAttributeName: f, NSStrokeColorAttributeName: dark, NSStrokeWidthAttributeName: @(ow / size * 100 * 2), NSShadowAttributeName: sh}];
    [s drawAtPoint:NSMakePoint(px, y) withAttributes:@{NSFontAttributeName: f, NSForegroundColorAttributeName: fill ?: [NSColor colorWithWhite:1 alpha:alpha]}];
}

// a pixel font look for the TV screens: monospaced, heavy
static void screenText(CGContextRef g, NSString *s, CGFloat size, CGFloat cx, CGFloat y, NSColor *c) {
    NSFont *f = [NSFont fontWithName:@"Menlo-Bold" size:size] ?: [NSFont monospacedSystemFontOfSize:size weight:NSFontWeightHeavy];
    NSDictionary *a = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c};
    NSSize sz = [s sizeWithAttributes:a];
    [s drawAtPoint:NSMakePoint(cx - sz.width / 2, y) withAttributes:a];
}

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, kRoomW, kRoomH)])) return nil;
    _au = au; _drag = -1; _art = [NSMutableDictionary new]; _haveScope = false; _tvOffAt = -10; _tvWasOn = true;
    for (int i = 0; i < frNumParams; i++) _vals[i] = kFrParams[i].def;
    memset(_bars, 0, sizeof _bars);
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < frNumParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    frost::liveview::add(self);   // the plugin's destructor reaches this window (-auGone:) through kit/live_view.h
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveInKeyWindow | NSTrackingActiveAlways | NSTrackingInVisibleRect owner:self userInfo:nil]];
    return self;
}
- (void)auGone:(void *)u { frost::liveview::auGone(u, _au, _listener, _timer); }
- (void)dealloc {
    frost::liveview::dropAU(_listener, _timer);
    for (id v in _art.allValues) CGImageRelease((__bridge CGImageRef)v);
}
- (CGImageRef)art:(NSString *)name {
    id v = _art[name];
    if (v) return (__bridge CGImageRef)v;
    CGImageRef img = loadArt([NSBundle bundleForClass:[self class]], name, [name isEqualToString:@"room"] ? @"jpg" : @"png");
    if (!img) return nullptr;
    _art[name] = (__bridge id)img;   // kept until the window goes
    return img;
}
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

// ---------------------------------------------------------------- the clock: ~30 frames a second while something moves
- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
- (void)readParams {
    AudioUnit u = _au; if (!u) return;
    frost::live::with(u, [&] { for (int i = 0; i < frNumParams; i++) { AudioUnitParameterValue v = _vals[i]; if (AudioUnitGetParameter(u, i, kAudioUnitScope_Global, 0, &v) == noErr) _vals[i] = v; } });
}
- (bool)on:(int)slot { return _vals[slot == kSlotTV ? frTvOn : slot == kSlotConsole ? frConOn : frPlOn] >= 0.5f; }
- (int)kind:(int)slot {
    int p = slot == kSlotTV ? frTv : slot == kSlotConsole ? frCon : frPl, n = slot == kSlotTV ? kTVs : slot == kSlotConsole ? kConsoles : kPlayers;
    return std::clamp((int)lroundf(_vals[p]), 0, n - 1);
}
- (void)tick {
    AudioUnit u = _au;
    if (!u) { frost::liveview::stopClock(_timer); return; }
    Float32 lv = 0; UInt32 sz = sizeof lv; UInt32 ssz = sizeof(FrScope); OSStatus se = -1;
    if (!frost::live::with(u, [&] {
            if (AudioUnitGetProperty(u, kFrLevelProperty, kAudioUnitScope_Global, 0, &lv, &sz) != noErr) lv = 0;
            se = AudioUnitGetProperty(u, kFrScopeProperty, kAudioUnitScope_Global, 0, &_scope, &ssz); })) {
        [self auGone:u]; return;
    }
    if (se == noErr) _haveScope = true;
    double now = CACurrentMediaTime(), dt = std::min(0.1, now - _last); _last = now; _t += dt;
    _level += (lv > _level ? 0.6f : 0.2f) * (lv - _level); if (_level < 0.002f) _level = 0;
    // the screen's bars: the loudness of 16 slices of the newest sound, falling slowly
    if (_haveScope) for (int b = 0; b < 16; b++) {
        float e = 0; int per = kFrScopeN / 16; for (int i = 0; i < per; i++) { float v = _scope.s[b * per + i]; e += v * v; }
        float v = std::min(1.f, std::sqrt(e / per) * 5.f);
        _bars[b] = v > _bars[b] ? v : std::max(v, _bars[b] - (float)dt * 1.6f);
    }
    [self readParams];
    bool tvOn = [self on:kSlotTV];
    if (_tvWasOn && !tvOn) _tvOffAt = _t;
    _tvWasOn = tvOn;
    // only what moves is drawn again: the TV (its picture and its glow) and a turning player
    bool tvMoves = tvOn || _t - _tvOffAt < 0.5;
    if (tvMoves) { CGRect r = CGRectInset(rectOf(kTVCrop[[self kind:kSlotTV]]), -170, -120); [self setNeedsDisplayInRect:NSRectFromCGRect(r)]; }
    if ([self on:kSlotPlayer]) [self setNeedsDisplayInRect:NSRectFromCGRect(rectOf(kPlCrop[[self kind:kSlotPlayer]]))];
    if ([self on:kSlotConsole]) { const CGFloat *l = kConLed[[self kind:kSlotConsole]]; [self setNeedsDisplayInRect:NSMakeRect(l[0] - 20, l[1] - 20, 40, 40)]; }
}

// ---------------------------------------------------------------- talking to the plugin
- (void)set:(int)p to:(float)v {
    v = std::fmin(kFrParams[p].max, std::fmax(kFrParams[p].min, v));
    if (kFrParams[p].kind >= 2) v = roundf(v);
    _vals[p] = v;
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, v);   // tells the host too (automation, FL's own knobs)
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b { frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, b); }
- (void)setOnce:(int)p to:(float)v { [self gesture:p begin:YES]; [self set:p to:v]; [self gesture:p begin:NO]; }

// ---------------------------------------------------------------- where things are
- (NSString *)nameOf:(int)slot { int k = [self kind:slot];
    return [NSString stringWithUTF8String:slot == kSlotTV ? kTVNames[k] : slot == kSlotConsole ? kConsoleNames[k] : kPlayerNames[k]].uppercaseString; }
- (CGRect)hitOf:(int)slot { int k = [self kind:slot]; return rectOf(slot == kSlotTV ? kTVHit[k] : slot == kSlotConsole ? kConHit[k] : kPlHit[k]); }
static const CGFloat kNameY = 516, kNameSize = 25;
- (CGRect)arrow:(int)slot dir:(int)dir {
    CGFloat w = std::max<CGFloat>(110, inkSize([self nameOf:slot], kNameSize).width);
    CGFloat cx = kSlotX[slot] + dir * (w / 2 + 30);
    return CGRectMake(cx - 19, kNameY - 2, 38, 38);
}
- (CGRect)sliderRect:(int)i { CGFloat w = 1280.0 / 5; return CGRectMake(i * w + 26, kBarY + 52, w - 52, 30); }
- (NSString *)keyAt:(NSPoint)p {
    for (int s = 0; s < 3; s++) {
        if (CGRectContainsPoint(CGRectInset([self arrow:s dir:-1], -6, -6), p)) return [NSString stringWithFormat:@"%d<", s];
        if (CGRectContainsPoint(CGRectInset([self arrow:s dir:+1], -6, -6), p)) return [NSString stringWithFormat:@"%d>", s];
    }
    for (int i = 0; i < 5; i++) if (CGRectContainsPoint(CGRectInset([self sliderRect:i], -8, -16), p)) return [NSString stringWithFormat:@"s%d", i];
    if (p.y >= kBarY) return nil;
    for (int s : {kSlotPlayer, kSlotConsole, kSlotTV}) if (CGRectContainsPoint([self hitOf:s], p)) return [NSString stringWithFormat:@"%d", s];
    return nil;
}
// the adventure game's sentence line: what a click here will do
- (NSString *)sentenceFor:(NSString *)key {
    static const char *what[3] = {"console", "TV", "player"};
    if (!key) return @"Click a thing to switch it on or off. The arrows under it change it.";
    if ([key hasPrefix:@"s"]) {
        int i = [key substringFromIndex:1].intValue;
        static const char *help[5] = {"How much of the TV's speaker you hear", "How much of the console's chip you hear",
            "How worn the record, tape or CD is: more crackle, hiss, wobble and skips", "The room against your untouched sound", "The level coming out"};
        return [NSString stringWithFormat:@"%s: %s", kSliders[i].label, help[i]];
    }
    int s = [key characterAtIndex:0] - '0';
    if (key.length == 2) {
        int dir = [key characterAtIndex:1] == '>' ? 1 : -1;
        int n = s == kSlotTV ? kTVs : s == kSlotConsole ? kConsoles : kPlayers, k = ([self kind:s] + dir + n) % n;
        const char *nm = s == kSlotTV ? kTVNames[k] : s == kSlotConsole ? kConsoleNames[k] : kPlayerNames[k];
        return [NSString stringWithFormat:@"Swap the %s for the %s", what[s], nm];
    }
    int k = [self kind:s];
    const char *nm = s == kSlotTV ? kTVNames[k] : s == kSlotConsole ? kConsoleNames[k] : kPlayerNames[k];
    return [NSString stringWithFormat:@"Turn %@ the %s", [self on:s] ? @"OFF" : @"ON", nm];
}

// ---------------------------------------------------------------- drawing
- (void)drawLayer:(CGContextRef)g image:(CGImageRef)img mask:(CGImageRef)mask crop:(const CGFloat *)c dim:(bool)dim lit:(bool)lit {
    if (!img) return;
    CGRect r = rectOf(c);
    r.size = CGSizeMake(CGImageGetWidth(img) / 2.0, CGImageGetHeight(img) / 2.0);
    CGContextSaveGState(g);
    CGContextTranslateCTM(g, r.origin.x, r.origin.y + r.size.height); CGContextScaleCTM(g, 1, -1);
    CGRect local = CGRectMake(0, 0, r.size.width, r.size.height);
    CGContextDrawImage(g, local, img);
    if ((dim || lit) && mask) {   // darker when OFF, a touch brighter under the pointer, through the solid thing only (not its shadow)
        CGContextClipToMask(g, local, mask);
        if (dim) { CGContextSetRGBFillColor(g, 0, 0, 0, 0.45); CGContextFillRect(g, local); }
        if (lit) { CGContextSetBlendMode(g, kCGBlendModeScreen); CGContextSetRGBFillColor(g, 1, 1, 1, 0.14); CGContextFillRect(g, local); }
    }
    CGContextRestoreGState(g);
}
static void glowAt(CGContextRef g, CGPoint c, CGFloat radius, CGFloat r, CGFloat gr, CGFloat b, CGFloat a) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[8] = {r, gr, b, a, r, gr, b, 0};
    CGGradientRef gd = CGGradientCreateWithColorComponents(cs, comps, nullptr, 2);
    CGContextSaveGState(g); CGContextSetBlendMode(g, kCGBlendModeScreen);
    CGContextDrawRadialGradient(g, gd, c, 0, c, radius, 0);
    CGContextRestoreGState(g);
    CGGradientRelease(gd); CGColorSpaceRelease(cs);
}

// what the TV shows: the console's own screen (its name and the music as bars in its own colours), or the sound's
// wave when no console is on. The tube TVs add their lines and curve; the black-and-white one takes the colour out.
- (void)drawScreen:(CGContextRef)g tv:(int)tv {
    const CGFloat *q = kTVScreen[tv];
    CGPoint TL = {q[0], q[1]}, TR = {q[2], q[3]}, BR = {q[4], q[5]}, BL = {q[6], q[7]};
    CGContextSaveGState(g);
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathMoveToPoint(path, nullptr, TL.x, TL.y); CGPathAddLineToPoint(path, nullptr, TR.x, TR.y);
    CGPathAddLineToPoint(path, nullptr, BR.x, BR.y); CGPathAddLineToPoint(path, nullptr, BL.x, BL.y); CGPathCloseSubpath(path);
    CGContextAddPath(g, path); CGContextClip(g);
    // a 320 x 240 screen mapped onto the glass
    CGFloat W = 320, H = 240;
    CGAffineTransform m = CGAffineTransformMake((TR.x - TL.x) / W, (TR.y - TL.y) / W, (BL.x - TL.x) / H, (BL.y - TL.y) / H, TL.x, TL.y);
    CGContextConcatCTM(g, m);
    bool bw = tv == 0, tube = tv <= 3;
    bool conOn = [self on:kSlotConsole]; int con = [self kind:kSlotConsole];
    auto col = [&](float r, float gg, float b) -> NSColor * {
        if (bw) { float y = 0.3f * r + 0.59f * gg + 0.11f * b; return [NSColor colorWithRed:y green:y blue:y * 1.03f alpha:1]; }
        return [NSColor colorWithRed:r green:gg blue:b alpha:1];
    };
    struct Pal { float bg[3], a[3], b[3]; int steps; };
    static const Pal pals[kConsoles] = {
        {{0.0f, 0.0f, 0.0f}, {0.98f, 0.24f, 0.13f}, {0.95f, 0.95f, 0.95f}, 4},       // NES
        {{0.61f, 0.74f, 0.06f}, {0.06f, 0.22f, 0.06f}, {0.19f, 0.38f, 0.19f}, 4},    // Game Boy
        {{0.10f, 0.05f, 0.22f}, {0.60f, 0.45f, 0.95f}, {0.95f, 0.85f, 0.30f}, 8},    // SNES
        {{0.02f, 0.02f, 0.06f}, {0.75f, 0.75f, 0.78f}, {0.30f, 0.55f, 0.95f}, 16},   // PS1
        {{0.05f, 0.05f, 0.08f}, {0.95f, 0.20f, 0.20f}, {0.20f, 0.80f, 0.30f}, 16},   // N64
        {{0.12f, 0.08f, 0.30f}, {0.55f, 0.45f, 0.95f}, {0.85f, 0.85f, 0.95f}, 32},   // GameCube
        {{0.02f, 0.06f, 0.02f}, {0.35f, 0.95f, 0.30f}, {0.90f, 1.00f, 0.90f}, 32},   // Xbox
        {{0.01f, 0.01f, 0.01f}, {0.30f, 0.90f, 0.35f}, {1.00f, 1.00f, 1.00f}, 64},   // Xbox Series X
    };
    if (conOn) {
        const Pal &p = pals[con];
        [col(p.bg[0], p.bg[1], p.bg[2]) setFill]; NSRectFill(NSMakeRect(0, 0, W, H));
        screenText(g, [NSString stringWithUTF8String:kConsoleNames[con]].uppercaseString, 26, W / 2, 18, col(p.b[0], p.b[1], p.b[2]));
        screenText(g, [NSString stringWithUTF8String:kConsoleYears[con]], 16, W / 2, 52, col(p.a[0], p.a[1], p.a[2]));
        // the music as bars, stepped as coarsely as the console could draw them
        for (int b = 0; b < 16; b++) {
            float v = std::round(_bars[b] * p.steps) / p.steps;
            CGFloat bw2 = W / 16, h = 6 + v * 130;
            int cells = std::max(1, (int)std::lround(h / (p.steps <= 4 ? 16.0 : p.steps <= 16 ? 8.0 : 4.0)));
            CGFloat ch = h / cells;
            for (int c = 0; c < cells; c++) {
                float f = cells > 1 ? c / float(cells - 1) : 0;
                [col(p.a[0] + (p.b[0] - p.a[0]) * f, p.a[1] + (p.b[1] - p.a[1]) * f, p.a[2] + (p.b[2] - p.a[2]) * f) setFill];
                NSRectFill(NSMakeRect(b * bw2 + 3, H - 14 - (c + 1) * ch + 1, bw2 - 6, ch - 2));
            }
        }
    } else {
        [col(0.05f, 0.08f, 0.35f) setFill]; NSRectFill(NSMakeRect(0, 0, W, H));
        screenText(g, @"AV 1", 18, 40, 12, col(0.95f, 0.95f, 0.95f));
        if (_haveScope) {   // the sound's wave
            CGContextSetLineWidth(g, 3); CGContextSetStrokeColorWithColor(g, col(0.95f, 0.95f, 0.95f).CGColor);
            float mx = 0.02f; for (int i = 0; i < kFrScopeN; i++) mx = std::max(mx, std::fabs(_scope.s[i]));
            for (int i = 0; i < kFrScopeN; i += 2) {
                CGFloat x = i * W / kFrScopeN, y = H * 0.55 - _scope.s[i] / mx * H * 0.3;
                if (i == 0) CGContextMoveToPoint(g, x, y); else CGContextAddLineToPoint(g, x, y);
            }
            CGContextStrokePath(g);
        }
    }
    if (tube) {   // a tube's lines, dark corners and the glass's shine
        CGContextSetRGBFillColor(g, 0, 0, 0, 0.28);
        for (CGFloat y = 0; y < H; y += 4) CGContextFillRect(g, CGRectMake(0, y, W, 1.6));
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGFloat comps[8] = {0, 0, 0, 0, 0, 0, 0, 0.7};
        CGGradientRef gd = CGGradientCreateWithColorComponents(cs, comps, nullptr, 2);
        CGContextSaveGState(g); CGContextScaleCTM(g, 1, H / W);
        CGContextDrawRadialGradient(g, gd, CGPointMake(W / 2, W / 2), W * 0.35, CGPointMake(W / 2, W / 2), W * 0.75, kCGGradientDrawsAfterEndLocation);
        CGContextRestoreGState(g);
        CGGradientRelease(gd); CGColorSpaceRelease(cs);
    }
    CGContextSetRGBFillColor(g, 1, 1, 1, 0.06); CGContextFillEllipseInRect(g, CGRectMake(-W * 0.2, -H * 0.6, W * 0.9, H * 0.9));
    CGContextRestoreGState(g);
    CGPathRelease(path);
}

// the radio's tuning dial lit from behind while it plays (warmer and brighter with the music), its red needle on a station.
// The phone has no light: ON / OFF is its dimming and the word under it, as for everything (never colour alone).
- (void)drawDial:(CGContextRef)g tv:(int)tv {
    const CGFloat *q = kTVScreen[tv];
    CGPoint TL = {q[0], q[1]}, TR = {q[2], q[3]}, BR = {q[4], q[5]}, BL = {q[6], q[7]};
    CGContextSaveGState(g);
    CGContextMoveToPoint(g, TL.x, TL.y); CGContextAddLineToPoint(g, TR.x, TR.y); CGContextAddLineToPoint(g, BR.x, BR.y); CGContextAddLineToPoint(g, BL.x, BL.y);
    CGContextClosePath(g); CGContextClip(g);
    CGContextSetBlendMode(g, kCGBlendModeScreen);
    CGContextSetRGBFillColor(g, 1.0, 0.62, 0.22, 0.30 + 0.35 * _level);
    CGContextFillRect(g, CGRectMake(TL.x, TL.y, TR.x - TL.x, BL.y - TL.y));
    CGContextSetBlendMode(g, kCGBlendModeNormal);
    CGFloat nx = TL.x + (TR.x - TL.x) * 0.62;
    CGContextSetRGBFillColor(g, 0.75, 0.08, 0.05, 1); CGContextFillRect(g, CGRectMake(nx - 1.2, TL.y + 2, 2.4, BL.y - TL.y - 4));
    CGContextRestoreGState(g);
}

- (void)drawNameplate:(int)slot {
    NSString *nm = [self nameOf:slot]; bool on = [self on:slot]; int k = [self kind:slot];
    ink(nm, kNameSize, kSlotX[slot], kNameY, 1, on ? 1 : 0.8);
    const char *era = slot == kSlotTV ? kTVEras[k] : slot == kSlotConsole ? kConsoleYears[k] : kPlayerEras[k];
    NSString *state = on ? @"ON" : @"OFF  ·  click it";
    ink([NSString stringWithFormat:@"%s  ·  %@", era, state], 15, kSlotX[slot], kNameY + 34, 1, on ? 1 : 0.75, on ? nil : [NSColor colorWithWhite:0.72 alpha:1]);
    for (int dir : {-1, 1}) {   // the arrows: a white triangle in a heavy dark outline; brighter under the pointer
        CGRect r = [self arrow:slot dir:dir];
        bool hot = [_hoverKey isEqualToString:[NSString stringWithFormat:@"%d%c", slot, dir > 0 ? '>' : '<']];
        CGContextRef g = [NSGraphicsContext currentContext].CGContext;
        CGFloat cx = CGRectGetMidX(r), cy = CGRectGetMidY(r), s = hot ? 15 : 13;
        CGMutablePathRef t = CGPathCreateMutable();
        CGPathMoveToPoint(t, nullptr, cx + dir * s, cy); CGPathAddLineToPoint(t, nullptr, cx - dir * s * 0.8, cy - s); CGPathAddLineToPoint(t, nullptr, cx - dir * s * 0.8, cy + s); CGPathCloseSubpath(t);
        CGContextSaveGState(g);
        CGContextSetShadowWithColor(g, CGSizeMake(0, 2), 0, [NSColor colorWithWhite:0 alpha:0.7].CGColor);
        CGContextAddPath(g, t); CGContextSetLineWidth(g, 7); CGContextSetLineJoin(g, kCGLineJoinRound); CGContextSetRGBStrokeColor(g, 0.04, 0.04, 0.04, 1); CGContextStrokePath(g);
        CGContextRestoreGState(g);
        CGContextAddPath(g, t); CGContextSetRGBFillColor(g, 1, 1, 1, 1); CGContextFillPath(g);
        CGPathRelease(t);
    }
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    if (_au) [self readParams];
    CGImageRef room = [self art:@"room"];
    if (room) {
        CGContextSaveGState(g); CGContextTranslateCTM(g, 0, kRoomH); CGContextScaleCTM(g, 1, -1);
        CGContextDrawImage(g, CGRectMake(0, 0, kRoomW, kRoomH), room);
        CGContextRestoreGState(g);
    } else { CGContextSetRGBFillColor(g, 0.1, 0.08, 0.09, 1); CGContextFillRect(g, NSRectToCGRect(self.bounds)); }

    int tv = [self kind:kSlotTV], con = [self kind:kSlotConsole], pl = [self kind:kSlotPlayer];
    bool tvOn = [self on:kSlotTV], conOn = [self on:kSlotConsole], plOn = [self on:kSlotPlayer];
    NSString *hover = _hoverKey;

    // the lava lamp's glow breathes; the TV lights the curtain and the stand when it is on
    glowAt(g, CGPointMake(kLava[0], kLava[1]), 150, 0.55, 0.25, 0.9, 0.16 + 0.04 * std::sin(_t * 0.7));
    if (tvOn && kTVHasScreen[tv]) {
        const CGFloat *q = kTVScreen[tv];
        CGPoint c = {(q[0] + q[2] + q[4] + q[6]) / 4, (q[1] + q[3] + q[5] + q[7]) / 4};
        float b = 0.22f + 0.35f * _level;
        if (tv == 0) glowAt(g, c, 330, 0.8, 0.85, 0.9, b); else glowAt(g, c, 330, 0.45, 0.6, 1.0, b);
    } else if (tvOn && tv == 7) {   // the radio's dial lamp lights the curtain behind it a little, warm
        const CGFloat *q = kTVScreen[tv];
        glowAt(g, CGPointMake((q[0] + q[4]) / 2, (q[1] + q[5]) / 2), 260, 1.0, 0.6, 0.25, 0.10 + 0.22 * _level);
    }
    [self drawLayer:g image:[self art:[NSString stringWithFormat:@"tv-%d", tv]] mask:[self art:[NSString stringWithFormat:@"tv-%d-mask", tv]] crop:kTVCrop[tv] dim:!tvOn lit:[hover isEqualToString:@"1"]];
    if (tvOn && kTVHasScreen[tv]) [self drawScreen:g tv:tv];
    else if (tvOn && tv == 7) [self drawDial:g tv:tv];
    else if (tv <= 3 && _t - _tvOffAt < 0.45) {   // a tube switching off: the picture shrinks to a line, then a dot
        const CGFloat *q = kTVScreen[tv]; double a = (_t - _tvOffAt) / 0.45;
        CGPoint c = {(q[0] + q[4]) / 2, (q[1] + q[5]) / 2}; CGFloat w = (q[2] - q[0]) * (a < 0.5 ? 1 - a * 1.6 : 0.2 * (1 - a)), h = a < 0.5 ? 3 * (1 - a) : 3;
        CGContextSetRGBFillColor(g, 1, 1, 1, 1 - a * 0.6); CGContextFillEllipseInRect(g, CGRectMake(c.x - w / 2, c.y - h / 2, w, h));
    }
    [self drawLayer:g image:[self art:[NSString stringWithFormat:@"console-%d", con]] mask:[self art:[NSString stringWithFormat:@"console-%d-mask", con]] crop:kConCrop[con] dim:!conOn lit:[hover isEqualToString:@"0"]];
    if (conOn) glowAt(g, CGPointMake(kConLed[con][0], kConLed[con][1]), 14, 1, 1, 1, 0.55);
    int frame = 0;
    if (plOn) frame = pl == 0 ? (int)(_t * 0.555 * 12) % 12 : pl == 1 ? (int)(_t * 30) % 8 : (int)(_t * 30 * 5) % 12;
    [self drawLayer:g image:[self art:[NSString stringWithFormat:@"player-%d-%d", pl, frame]] mask:[self art:[NSString stringWithFormat:@"player-%d-mask", pl]] crop:kPlCrop[pl] dim:!plOn lit:[hover isEqualToString:@"2"]];
    if (plOn) glowAt(g, CGPointMake(kPlLed[pl][0], kPlLed[pl][1]), 14, 1, 1, 1, 0.55);

    // the title on the curtain, the names under the things
    if (NSIntersectsRect(dirty, NSMakeRect(300, 0, 680, 110))) {
        ink(@"FROST ROOM", 54, 640, 18, 1);
        ink(@"play your sound out of an old room", 17, 640, 82, 1, 0.9);
    }
    if (NSIntersectsRect(dirty, NSMakeRect(0, kNameY - 10, kRoomW, 80))) for (int s = 0; s < 3; s++) [self drawNameplate:s];

    // the bottom bar: the sentence line and the sliders
    if (NSIntersectsRect(dirty, NSMakeRect(0, kBarY, kRoomW, kRoomH - kBarY))) {
        CGContextSetRGBFillColor(g, 0.03, 0.025, 0.035, 0.9); CGContextFillRect(g, CGRectMake(0, kBarY, kRoomW, kRoomH - kBarY));
        CGContextSetRGBFillColor(g, 1, 1, 1, 0.25); CGContextFillRect(g, CGRectMake(0, kBarY, kRoomW, 1));
        ink([self sentenceFor:hover], 18, 640, kBarY + 9, 1, 1, [NSColor colorWithRed:1 green:0.93 blue:0.75 alpha:1], 3);
        for (int i = 0; i < 5; i++) {
            CGRect r = [self sliderRect:i]; int p = kSliders[i].param; const FrParamSpec &s = kFrParams[p];
            bool off = (p == frTvAmt && !tvOn) || (p == frChipAmt && !conOn) || (p == frWear && !plOn);
            float v = _vals[p], f = (v - s.min) / (s.max - s.min);
            NSString *val = s.kind == 1 ? [NSString stringWithFormat:@"%+.1f dB", v] : [NSString stringWithFormat:@"%d%%", (int)lroundf(v)];
            ink([NSString stringWithFormat:@"%s%@", kSliders[i].label, off ? @"  (off)" : @""], 14, r.origin.x, r.origin.y - 20, 0, off ? 0.55 : 1);
            ink(val, 14, CGRectGetMaxX(r), r.origin.y - 20, 2, off ? 0.55 : 1);
            CGFloat cy = CGRectGetMidY(r), x = r.origin.x + f * r.size.width;
            CGContextSetRGBFillColor(g, 1, 1, 1, 0.25); CGContextFillRect(g, CGRectMake(r.origin.x, cy - 1.5, r.size.width, 3));
            CGContextSetRGBFillColor(g, 1, 1, 1, off ? 0.4 : 0.95); CGContextFillRect(g, CGRectMake(r.origin.x, cy - 3, x - r.origin.x, 6));
            bool hot = [hover isEqualToString:[NSString stringWithFormat:@"s%d", i]] || _drag == p;
            CGRect k = CGRectMake(x - 8, cy - (hot ? 13 : 11), 16, hot ? 26 : 22);
            CGContextSetRGBFillColor(g, 0.04, 0.04, 0.04, 1); CGContextFillRect(g, CGRectInset(k, -3, -3));
            CGContextSetRGBFillColor(g, 1, 1, 1, off ? 0.6 : 1); CGContextFillRect(g, k);
        }
    }
}

// ---------------------------------------------------------------- mouse
- (void)mouseMoved:(NSEvent *)e {
    [self readParams];
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    NSString *k = [self keyAt:p];
    if ((k || _hoverKey) && ![k isEqualToString:_hoverKey]) { _hoverKey = k; [self setNeedsDisplay:YES]; }
    if (k) [[NSCursor pointingHandCursor] set]; else [[NSCursor arrowCursor] set];
}
- (void)mouseExited:(NSEvent *)e { if (_hoverKey) { _hoverKey = nil; [self setNeedsDisplay:YES]; } [[NSCursor arrowCursor] set]; }
- (void)mouseDown:(NSEvent *)e {
    [self readParams];   // the host or an automation clip may have changed things since the last frame
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    NSString *k = [self keyAt:p];
    if (!k) return;
    if ([k hasPrefix:@"s"]) {
        int i = [k substringFromIndex:1].intValue, prm = kSliders[i].param;
        if (e.clickCount == 2) { [self setOnce:prm to:kFrParams[prm].def]; return; }
        CGRect r = [self sliderRect:i]; const FrParamSpec &s = kFrParams[prm];
        _drag = prm; [self gesture:prm begin:YES];
        [self set:prm to:s.min + std::clamp((p.x - r.origin.x) / r.size.width, 0.0, 1.0) * (s.max - s.min)];
        return;
    }
    int s = [k characterAtIndex:0] - '0';
    if (k.length == 2) {   // an arrow: the next (or last) one of that kind
        int dir = [k characterAtIndex:1] == '>' ? 1 : -1;
        int prm = s == kSlotTV ? frTv : s == kSlotConsole ? frCon : frPl, n = s == kSlotTV ? kTVs : s == kSlotConsole ? kConsoles : kPlayers;
        [self setOnce:prm to:([self kind:s] + dir + n) % n];
        return;
    }
    int prm = s == kSlotTV ? frTvOn : s == kSlotConsole ? frConOn : frPlOn;   // the thing itself: on / off
    [self setOnce:prm to:[self on:s] ? 0 : 1];
}
- (void)mouseDragged:(NSEvent *)e {
    if (_drag < 0) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int i = 0; for (; i < 5; i++) if (kSliders[i].param == _drag) break;
    CGRect r = [self sliderRect:i]; const FrParamSpec &s = kFrParams[_drag];
    double f = std::clamp((p.x - r.origin.x) / r.size.width, 0.0, 1.0);
    if (e.modifierFlags & NSEventModifierFlagShift) f = std::round(f * 100) / 100;
    [self set:_drag to:s.min + f * (s.max - s.min)];
}
- (void)mouseUp:(NSEvent *)e { if (_drag >= 0) { [self gesture:_drag begin:NO]; _drag = -1; [self setNeedsDisplay:YES]; } }
- (void)scrollWheel:(NSEvent *)e {   // over a thing: change it; over a slider: nudge it
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    NSString *k = [self keyAt:p]; if (!k) return;
    if ([k hasPrefix:@"s"]) {
        int prm = kSliders[[k substringFromIndex:1].intValue].param; const FrParamSpec &s = kFrParams[prm];
        [self set:prm to:_vals[prm] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01) * (s.max - s.min)];
    }
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Room"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
