// FROST COMPRESSOR's own window, drawn in code (no image files), in the hand of the Bass Maker and the other Frost
// pedals (brushed charcoal plate, cream lettering, the same knob). His pick 2026-11-20: look B, "live picture":
//   top row     the four MODES (CLEAN VOCAL PUNCH GLUE) and what the chosen one does
//   picture     the sound scrolling right to left, 7 s wide: grey outline = what came in, filled cream = what went out,
//               dashes = the threshold; the squeeze hangs from the top as STRIPED BITES with a white edge, one lane, or
//               three (LOW / MID / HIGH) with BANDS on
//   curve       what goes in against what comes out, with a dot for the sound right now; the squeeze in dB under it
//   HIT         "what is it on" (808, KICK, VOCAL, GUITAR/BASS, DRUMS) and the big HIT knob: turning it moves the knobs
//   knobs       THRESHOLD RATIO ATTACK RELEASE MAKEUP MIX OUTPUT, the SIDECHAIN switch and its LOW CUT
//   bottom      AUTO GAIN, CEILING, LOOKAHEAD; BANDS with its two split points and a SQUEEZE knob per band
// Drag a knob up/down (Shift = fine), double-click for the default, scroll to nudge; click a button or switch.
// He is colour-blind: chosen/on reads by lightness, a mark (▶) and the words ON/OFF, never by hue; the squeeze is
// striped with a white edge, never told by a colour.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#include "comp_params.h"
#include "host_window.h"   // forwards to the suite kit: keeps the window and FL's ✕ bar on FL's full-screen desktop
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"   // the suite's one window clock, keep-with-FL and live-view list (2026-11-22)
#include "../src/frostcomp.hpp"
#include <cmath>
#include <initializer_list>
#include <functional>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS FrostCompressorView_1
#define FACTORY_CLASS FrostCompressorViewFactory_1

static const CGFloat W = 1180, H = 820;
static const NSRect kPic = {{34, 170}, {720, 280}};
static const NSRect kCurve = {{774, 170}, {200, 200}};
static const CGFloat kHitX = 994, kHitW = 152;

struct Ctl { int param; CGFloat x, y, r; const char *label; };
static const Ctl kKnobs[] = {
    {kpThreshold, 95, 560, 34, "THRESHOLD"}, {kpRatio, 220, 560, 34, "RATIO"}, {kpAttack, 345, 560, 34, "ATTACK"},
    {kpRelease, 470, 560, 34, "RELEASE"}, {kpMakeup, 595, 560, 34, "MAKEUP"}, {kpMix, 720, 560, 34, "MIX"},
    {kpOutput, 845, 560, 34, "OUTPUT"}, {kpScLowCut, 1100, 612, 22, "LOW CUT"},
    {kpHit, 1070, 402, 35, "HIT"},
    {kpSplitLow, 706, 734, 22, "SPLIT LOW"}, {kpSplitHigh, 806, 734, 22, "SPLIT HIGH"},
    {kpSqueezeLow, 912, 734, 22, "LOW"}, {kpSqueezeMid, 1004, 734, 22, "MID"}, {kpSqueezeHigh, 1096, 734, 22, "HIGH"},
};
struct Tog { int param; CGFloat x, y; const char *label; const char *note; };
static const Tog kToggles[] = {
    {kpSidechain, 958, 508, "SIDECHAIN", "ANOTHER TRACK PUSHES IT"},
    {kpAutoGain, 44, 712, "AUTO GAIN", "AS LOUD AS IT WENT IN"},
    {kpCeiling, 44, 762, "CEILING", "NEVER PAST -0.1 dB"},
    {kpLookahead, 244, 712, "LOOKAHEAD", "CATCHES A HIT 5 ms EARLY"},
    {kpBands, 474, 712, "BANDS", "LOWS · MIDS · HIGHS"},
};
static const char *const kModeNotes[4] = {"CLEAN · EXACT, ADDS NOTHING", "VOCAL · SMOOTH, LETS GO SLOWER AFTER A LONG SQUEEZE",
                                         "PUNCH · FAST GRAB WITH A LITTLE BITE", "GLUE · GENTLE, HOLDS A BEAT TOGETHER"};

static NSColor *rgb(int hex, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255) / 255.0 green:((hex >> 8) & 255) / 255.0 blue:(hex & 255) / 255.0 alpha:a];
}
static CGPoint polar(CGFloat cx, CGFloat cy, CGFloat r, CGFloat a) { return CGPointMake(cx + r * std::sin(a), cy - r * std::cos(a)); }
static NSFont *font(NSString *name, CGFloat size) { NSFont *f = [NSFont fontWithName:name size:size]; return f ?: [NSFont boldSystemFontOfSize:size]; }
static NSFont *fBold(CGFloat s) { return font(@"AvenirNextCondensed-Bold", s); }
static NSFont *fMed(CGFloat s) { return font(@"AvenirNextCondensed-Medium", s); }
static void text(NSString *s, CGFloat x, CGFloat y, NSFont *f, NSColor *c, CGFloat kern = 0, int align = 0) {
    NSDictionary *at = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c, NSKernAttributeName: @(kern)};
    NSSize sz = [s sizeWithAttributes:at];
    CGFloat ox = align == 0 ? -sz.width / 2 : (align < 0 ? 0 : -sz.width);
    [s drawAtPoint:NSMakePoint(x + ox, y - sz.height / 2) withAttributes:at];
}
// NSRectFill copies and ignores a colour's alpha (a 5% white came out solid white): blend instead
static void fillR(NSRect r) { NSRectFillUsingOperation(r, NSCompositingOperationSourceOver); }
// lettering laid over the picture: a dark outline round each letter so it reads on stripes and on the sound
static void inkText(NSString *s, CGFloat x, CGFloat y, NSFont *f, NSColor *c, CGFloat kern, int align) {
    NSDictionary *at = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c, NSKernAttributeName: @(kern), NSStrokeColorAttributeName: rgb(0x0b0c0e), NSStrokeWidthAttributeName: @(-7)};
    NSSize sz = [s sizeWithAttributes:at];
    CGFloat ox = align == 0 ? -sz.width / 2 : (align < 0 ? 0 : -sz.width);
    [s drawAtPoint:NSMakePoint(x + ox, y - sz.height / 2) withAttributes:at];
}
static NSString *S(const char *c) { return [NSString stringWithUTF8String:c]; }

// knob travel: log for times and split points, LOW CUT has an OFF at the bottom
static bool isLog(int p) { return p == kpAttack || p == kpRelease || p == kpSplitLow || p == kpSplitHigh; }
static float toNorm(int p, float v) {
    const CompParamSpec &s = kCompParams[p];
    if (p == kpScLowCut) return v < 20 ? 0 : 0.05f + 0.95f * std::log(v / 20) / std::log(500.0f / 20);
    if (isLog(p)) return std::log(v / s.min) / std::log(s.max / s.min);
    return (v - s.min) / (s.max - s.min);
}
static float fromNorm(int p, float n) {
    const CompParamSpec &s = kCompParams[p]; n = std::fmin(1, std::fmax(0, n));
    if (p == kpScLowCut) return n < 0.05f ? 0 : 20 * std::pow(500.0f / 20, (n - 0.05f) / 0.95f);
    if (isLog(p)) return s.min * std::pow(s.max / s.min, n);
    return s.min + n * (s.max - s.min);
}

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    AUEventListenerRef _listener;
    NSTimer *_timer;
    int _drag; CGFloat _lastY; int _pressed;
    CompScope _scope;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(AudioUnit)u;
@end

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) { [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES]; }

@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, W, H)])) return nil;
    _au = au; _drag = -1; _pressed = -1; memset(&_scope, 0, sizeof _scope);
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < kpNumParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    frost::liveview::add(self);   // the plugin tells its windows when it goes (frost::live::onGone -> -auGone: on the main thread)
    [self readScope];
    return self;
}
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (void)auGone:(AudioUnit)u {            // also when FL keeps the window after freeing the plugin
    frost::liveview::auGone(u, _au, _listener, _timer);
}
- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
// the picture moves 30 times a second while the window is open, and not at all after; 0.25 s after it opens, FL in full
// screen can have put this window and its ✕ bar on another desktop: the kit brings both back (frostKeepWithFL)
- (void)viewDidMoveToWindow { double since = 0; frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, since, @selector(tick)); }
- (void)tick { if (![self readScope]) { [self auGone:_au]; return; } [self setNeedsDisplay:YES]; }
- (BOOL)readScope {
    AudioUnit u = _au;
    return frost::live::with(u, [&] { UInt32 sz = sizeof _scope; AudioUnitGetProperty(u, kCompProperty_Scope, kAudioUnitScope_Global, 0, &_scope, &sz); });
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

- (float)get:(int)p {
    AudioUnitParameterValue v = kCompParams[p].def; AudioUnit u = _au;
    frost::live::with(u, [&] { AudioUnitGetParameter(u, p, kAudioUnitScope_Global, 0, &v); });
    return v;
}
- (void)set:(int)p to:(float)v {
    if (!_au) return;
    v = std::fmin(kCompParams[p].max, std::fmax(kCompParams[p].min, v));
    AudioUnitParameter ap = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0);
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b {
    AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    e.mArgument.mParameter = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUEventListenerNotify(_listener, (__bridge void *)self, &e);
}
- (frostcomp::Settings)settings {
    frostcomp::Settings s;
    s.mode = (int)std::lround([self get:kpMode]); s.threshold = [self get:kpThreshold]; s.ratio = [self get:kpRatio];
    s.attack_ms = [self get:kpAttack]; s.release_ms = [self get:kpRelease]; s.makeup_db = [self get:kpMakeup]; s.mix = [self get:kpMix] / 100;
    s.autogain = [self get:kpAutoGain] >= 0.5f;
    return s;
}
// HIT or "what is it on" changed here: move the knobs now (the plugin does the same when FL automates HIT)
- (void)applyHit {
    frostcomp::Settings s = frostcomp::hitSettings((int)std::lround([self get:kpTarget]), [self get:kpHit] / 100.0, [self settings]);
    const std::pair<int, float> set[] = {{kpMode, (float)s.mode}, {kpThreshold, (float)s.threshold}, {kpRatio, (float)s.ratio},
        {kpAttack, (float)s.attack_ms}, {kpRelease, (float)s.release_ms}, {kpMakeup, (float)s.makeup_db}, {kpMix, (float)(s.mix * 100)}};
    for (auto &p : set) if (std::fabs([self get:p.first] - p.second) > 1e-4f) { [self gesture:p.first begin:YES]; [self set:p.first to:p.second]; [self gesture:p.first begin:NO]; }
}

// ---------------------------------------------------------------- drawing
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [rgb(0x15161a) setFill]; fillR(self.bounds);
    NSRect box = NSInsetRect(self.bounds, 5, 5);
    NSBezierPath *shell = [NSBezierPath bezierPathWithRoundedRect:box xRadius:24 yRadius:24];
    [[[NSGradient alloc] initWithColors:@[rgb(0x4a4d55), rgb(0x2c2e34), rgb(0x191a1e)]] drawInBezierPath:shell angle:90];
    CGContextSaveGState(g); [shell addClip];
    srand48(11);
    for (int i = 0; i < 360; i++) {
        CGFloat x = box.origin.x + drand48() * box.size.width;
        [rgb(drand48() < 0.5 ? 0xffffff : 0x000000, 0.025 + 0.03 * drand48()) setStroke];
        NSBezierPath *l = [NSBezierPath bezierPath]; [l moveToPoint:NSMakePoint(x, box.origin.y)];
        [l lineToPoint:NSMakePoint(x + 2, NSMaxY(box))]; l.lineWidth = 0.6 + drand48(); [l stroke];
    }
    [rgb(0xf3ead3, 0.92) setFill]; fillR(NSMakeRect(box.origin.x, 88, box.size.width, 5)); fillR(NSMakeRect(box.origin.x, 97, box.size.width, 1.5));
    [[[NSGradient alloc] initWithColors:@[rgb(0xffffff, 0.14), rgb(0xffffff, 0.0)]] drawInRect:NSMakeRect(box.origin.x, box.origin.y, box.size.width, 84) angle:90];
    CGContextRestoreGState(g);
    [rgb(0xffffff, 0.30) setStroke]; NSBezierPath *hi = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(box, 1.5, 1.5) xRadius:23 yRadius:23]; hi.lineWidth = 1.2; [hi stroke];
    [rgb(0x000000, 0.7) setStroke]; shell.lineWidth = 2; [shell stroke];
    for (CGPoint s : {CGPointMake(24, 24), CGPointMake(W - 24, H - 24), CGPointMake(24, H - 24), CGPointMake(W - 24, 24)}) [self screw:s];

    NSColor *cream = rgb(0xf3ead3);
    text(@"FROST", 48, 50, font(@"Futura-CondensedExtraBold", 40), cream, 3, -1);
    text(@"COMPRESSOR", 196, 40, fBold(26), cream, 5, -1);
    text(@"CLEAN · VOCAL · PUNCH · GLUE   —   SIDECHAIN · BANDS · ONE-KNOB HIT", 196, 66, fMed(11), rgb(0xf3ead3, 0.7), 1.6, -1);

    int mode = (int)std::lround([self get:kpMode]);
    for (int i = 0; i < 4; i++) [self button:NSMakeRect(34 + i * 128, 112, 118, 36) label:S(frostcomp::kModeNames[i]) chosen:i == mode size:15];
    text(S(kModeNotes[std::clamp(mode, 0, 3)]), 560, 130, fMed(12), rgb(0xf3ead3, 0.8), 1.4, -1);

    [self picture:g];
    [self curve:g];
    [self hitPanel];

    for (const Ctl &k : kKnobs) [self knob:k g:g dim:(k.param >= kpSplitLow && k.param <= kpSqueezeHigh && [self get:kpBands] < 0.5f) ||
                                                         (k.param == kpScLowCut && [self get:kpSidechain] < 0.5f && [self get:kpScLowCut] < 20)];
    [self divider:680];
    for (const Tog &t : kToggles) [self toggle:t];
    if ([self get:kpSidechain] >= 0.5f && !_scope.sidechainConnected)
        text(@"NO TRACK ROUTED IN: IT HEARS ITSELF", 958, 548, fBold(10), rgb(0xffffff, 0.95), 1.0, -1);
}
- (void)divider:(CGFloat)y {
    [rgb(0x000000, 0.35) setStroke]; NSBezierPath *d = [NSBezierPath bezierPath]; [d moveToPoint:NSMakePoint(34, y)]; [d lineToPoint:NSMakePoint(W - 34, y)]; d.lineWidth = 2; [d stroke];
    [rgb(0xffffff, 0.10) setStroke]; d = [NSBezierPath bezierPath]; [d moveToPoint:NSMakePoint(34, y + 2)]; [d lineToPoint:NSMakePoint(W - 34, y + 2)]; [d stroke];
}
- (void)screw:(CGPoint)c {
    NSRect r = NSMakeRect(c.x - 7, c.y - 7, 14, 14);
    [[[NSGradient alloc] initWithColors:@[rgb(0xe8e8e8), rgb(0x8a8a8a), rgb(0x4a4a4a)]] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:r] relativeCenterPosition:NSMakePoint(-0.4, 0.4)];
    [rgb(0x000000, 0.6) setStroke]; NSBezierPath *s = [NSBezierPath bezierPath]; [s moveToPoint:NSMakePoint(c.x - 5, c.y - 2)]; [s lineToPoint:NSMakePoint(c.x + 5, c.y + 2)]; s.lineWidth = 1.6; [s stroke];
}
// chosen = light filled block, dark letters and a ▶; not chosen = dark block, cream letters
- (void)button:(NSRect)r label:(NSString *)l chosen:(BOOL)on size:(CGFloat)fs {
    NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:r xRadius:7 yRadius:7];
    [(on ? rgb(0xefe6cf) : rgb(0x16171a)) setFill]; [b fill];
    [(on ? rgb(0xffffff) : rgb(0x55575e)) setStroke]; b.lineWidth = on ? 2 : 1.5; [b stroke];
    text(on ? [@"▶ " stringByAppendingString:l] : l, NSMidX(r), NSMidY(r), fBold(fs), on ? rgb(0x16171a) : rgb(0xcfc8b6), 2.5);
}

static CGFloat ampY(float peak, CGFloat mid, CGFloat half) {   // a peak on a -48..0 dB scale, so quiet sound still shows
    double d = 20 * std::log10(std::fmax(peak, 1e-6f));
    return half * std::fmin(1.0, std::fmax(0.0, (d + 48) / 48));
}
- (void)picture:(CGContextRef)g {
    NSRect r = kPic;
    NSBezierPath *frame = [NSBezierPath bezierPathWithRoundedRect:r xRadius:10 yRadius:10];
    [rgb(0x0b0c0e) setFill]; [frame fill];
    CGContextSaveGState(g); [frame addClip];
    BOOL bands = [self get:kpBands] >= 0.5f;
    const CGFloat laneTop = r.origin.y + 6, laneH = bands ? 32 : 84, gap = 4;
    const int lanes = bands ? 3 : 1;
    const CGFloat waveTop = laneTop + lanes * laneH + (lanes - 1) * gap + 12, waveBot = NSMaxY(r) - 26;
    const CGFloat mid = (waveTop + waveBot) / 2, half = (waveBot - waveTop) / 2;
    const int N = (int)r.size.width;
    unsigned long long w = _scope.written;
    auto colAt = [&](int x) -> const CompScopeColumn * {   // x = 0 is the oldest on screen, N-1 the newest
        long long idx = (long long)w - N + x;
        if (idx < 0 || idx < (long long)w - kCompScopeColumns) return nullptr;
        return &_scope.cols[idx % kCompScopeColumns];
    };
    // grid: faint lines at -12, -24, -36 dB
    for (int db : {-12, -24, -36}) {
        CGFloat dy = ampY(std::pow(10.f, db / 20.f), mid, half);
        [rgb(0xffffff, 0.06) setFill]; fillR(NSMakeRect(r.origin.x, mid - dy, r.size.width, 1)); fillR(NSMakeRect(r.origin.x, mid + dy, r.size.width, 1));
    }
    // what went out: filled cream
    NSBezierPath *out = [NSBezierPath bezierPath]; BOOL started = NO;
    for (int x = 0; x < N; x++) { const CompScopeColumn *c = colAt(x); CGFloat a = c ? ampY(c->outPeak, mid, half) : 0;
        NSPoint p = NSMakePoint(r.origin.x + x, mid - a); started ? [out lineToPoint:p] : [out moveToPoint:p]; started = YES; }
    for (int x = N - 1; x >= 0; x--) { const CompScopeColumn *c = colAt(x); CGFloat a = c ? ampY(c->outPeak, mid, half) : 0; [out lineToPoint:NSMakePoint(r.origin.x + x, mid + a)]; }
    [out closePath]; [rgb(0xefe6cf, 0.88) setFill]; [out fill];
    // what came in: a grey outline above and below
    for (int sgn : {-1, 1}) {
        NSBezierPath *in = [NSBezierPath bezierPath];
        for (int x = 0; x < N; x++) { const CompScopeColumn *c = colAt(x); CGFloat a = c ? ampY(c->inPeak, mid, half) : 0;
            NSPoint p = NSMakePoint(r.origin.x + x, mid + sgn * a); x ? [in lineToPoint:p] : [in moveToPoint:p]; }
        in.lineWidth = 1.4; [rgb(0x8f8c84) setStroke]; [in stroke];
    }
    // the threshold: white dashes
    float thr = [self get:kpThreshold];
    CGFloat ty = ampY(std::pow(10.f, thr / 20.f), mid, half);
    for (int sgn : {-1, 1}) {
        NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:NSMakePoint(r.origin.x, mid + sgn * ty)]; [t lineToPoint:NSMakePoint(NSMaxX(r), mid + sgn * ty)];
        CGFloat dash[2] = {9, 7}; [t setLineDash:dash count:2 phase:0]; t.lineWidth = 1.6; [rgb(0xffffff, 0.9) setStroke]; [t stroke];
    }
    inkText([NSString stringWithFormat:@"THRESHOLD %.0f dB", thr], NSMaxX(r) - 10, mid - ty - 9, fBold(10), rgb(0xffffff), 1.2, 1);
    // the squeeze: striped bites hanging from the top of each lane, white edge
    const char *names[3] = {"LOW", "MID", "HIGH"};
    for (int L = 0; L < lanes; L++) {
        CGFloat top = laneTop + L * (laneH + gap);
        [rgb(0xffffff, 0.05) setFill]; fillR(NSMakeRect(r.origin.x, top, r.size.width, laneH));
        NSBezierPath *bite = [NSBezierPath bezierPath]; [bite moveToPoint:NSMakePoint(r.origin.x, top)];
        for (int x = 0; x < N; x++) { const CompScopeColumn *c = colAt(x); float gr = c ? (bands ? c->grBand[L] : c->gr) : 0;
            [bite lineToPoint:NSMakePoint(r.origin.x + x, top + laneH * std::fmin(1.f, gr / 24.f))]; }
        [bite lineToPoint:NSMakePoint(NSMaxX(r), top)]; [bite closePath];
        CGContextSaveGState(g); [bite addClip];
        [rgb(0x1d1e22) setFill]; fillR(NSMakeRect(r.origin.x, top, r.size.width, laneH));
        [rgb(0xefe6cf) setStroke];
        for (CGFloat x = r.origin.x - laneH; x < NSMaxX(r); x += 7) {
            NSBezierPath *s = [NSBezierPath bezierPath]; [s moveToPoint:NSMakePoint(x, top + laneH)]; [s lineToPoint:NSMakePoint(x + laneH, top)]; s.lineWidth = 2.2; [s stroke];
        }
        CGContextRestoreGState(g);
        NSBezierPath *edge = [NSBezierPath bezierPath];
        for (int x = 0; x < N; x++) { const CompScopeColumn *c = colAt(x); float gr = c ? (bands ? c->grBand[L] : c->gr) : 0;
            NSPoint p = NSMakePoint(r.origin.x + x, top + laneH * std::fmin(1.f, gr / 24.f)); x ? [edge lineToPoint:p] : [edge moveToPoint:p]; }
        edge.lineWidth = 2; [rgb(0xffffff) setStroke]; [edge stroke];
        inkText(bands ? S(names[L]) : @"▼ SQUEEZE", r.origin.x + 10, top + laneH - 8, fBold(10), rgb(0xffffff), 1.2, -1);
        inkText(@"24 dB", NSMaxX(r) - 8, top + laneH - 7, fBold(9), rgb(0xcfc8b6), 0.5, 1);
    }
    CGContextRestoreGState(g);
    text(@"GREY LINE = IN   ·   FILLED = OUT   ·   STRIPES = HOW MUCH IT PUSHED DOWN", r.origin.x + 12, NSMaxY(r) - 12, fBold(10), rgb(0xcfc8b6), 1.4, -1);
    [rgb(0x55575e) setStroke]; frame.lineWidth = 1.5; [frame stroke];
}
- (void)curve:(CGContextRef)g {
    NSRect r = kCurve;
    NSBezierPath *frame = [NSBezierPath bezierPathWithRoundedRect:r xRadius:10 yRadius:10];
    [rgb(0x0b0c0e) setFill]; [frame fill];
    auto P = [&](double inDb, double outDb) { return NSMakePoint(r.origin.x + 12 + (inDb + 60) / 60 * (r.size.width - 24), NSMaxY(r) - 12 - (outDb + 60) / 60 * (r.size.height - 24)); };
    for (int d = -50; d < 0; d += 10) {
        [rgb(0xffffff, 0.06) setFill]; NSPoint a = P(d, d); fillR(NSMakeRect(a.x, r.origin.y + 8, 1, r.size.height - 16)); fillR(NSMakeRect(r.origin.x + 8, a.y, r.size.width - 16, 1));
    }
    NSBezierPath *one = [NSBezierPath bezierPath]; [one moveToPoint:P(-60, -60)]; [one lineToPoint:P(0, 0)];
    CGFloat dash[2] = {5, 5}; [one setLineDash:dash count:2 phase:0]; [rgb(0x6a6c72) setStroke]; [one stroke];
    double T = [self get:kpThreshold], R = [self get:kpRatio], K = frostcomp::modeSpec((int)std::lround([self get:kpMode])).knee_db;
    NSBezierPath *c = [NSBezierPath bezierPath];
    for (int i = 0; i <= 120; i++) { double x = -60 + i * 0.5; NSPoint p = P(x, x - frostcomp::curveGR(x, T, R, K)); i ? [c lineToPoint:p] : [c moveToPoint:p]; }
    c.lineWidth = 3; [rgb(0xefe6cf) setStroke]; [c stroke];
    // the sound right now: the newest column's peak
    if (_scope.written > 0) {   // the loudest of the last 0.1 s, like the number under it
        float pk = 0; for (int i = 0; i < 10 && i < (int)_scope.written; i++) pk = std::fmax(pk, _scope.cols[(_scope.written - 1 - i) % kCompScopeColumns].inPeak);
        double x = 20 * std::log10(std::fmax(pk, 1e-6f));
        if (x > -60) { x = std::fmin(x, 0.0); NSPoint p = P(x, x - frostcomp::curveGR(x, T, R, K));
            NSBezierPath *dot = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(p.x - 7, p.y - 7, 14, 14)];
            [rgb(0xffffff) setFill]; [dot fill]; [rgb(0x16171a) setStroke]; dot.lineWidth = 3; [dot stroke]; }
    }
    text(@"IN → OUT", r.origin.x + 14, r.origin.y + 16, fBold(10), rgb(0xcfc8b6), 1.4, -1);
    text([NSString stringWithFormat:@"%.1f : 1", R], NSMaxX(r) - 12, r.origin.y + 16, fBold(13), rgb(0xffffff), 1, 1);
    [rgb(0x55575e) setStroke]; frame.lineWidth = 1.5; [frame stroke];
    // the squeeze in dB, and what AUTO GAIN adds
    double grNow = 0;
    if (_scope.written > 0) for (int i = 0; i < 10 && i < (int)_scope.written; i++) grNow = std::fmax(grNow, _scope.cols[(_scope.written - 1 - i) % kCompScopeColumns].gr);
    text([NSString stringWithFormat:@"%s%.1f dB", grNow > 0.05 ? "-" : "", grNow], NSMidX(r), NSMaxY(r) + 30, fBold(26), rgb(0xf3ead3), 1.5);
    text(@"PUSHED DOWN NOW", NSMidX(r), NSMaxY(r) + 54, fMed(10), rgb(0xcfc8b6), 1.6);
    if ([self get:kpAutoGain] >= 0.5f) text([NSString stringWithFormat:@"AUTO GAIN %+.1f dB", _scope.autoGainDb], NSMidX(r), NSMaxY(r) + 72, fBold(11), rgb(0xffffff), 1.4);
}
- (void)hitPanel {
    text(@"WHAT IS IT ON?", kHitX, 182, fBold(12), rgb(0xf3ead3), 2, -1);
    int t = (int)std::lround([self get:kpTarget]);
    for (int i = 0; i < frostcomp::kNumTargets; i++) [self button:NSMakeRect(kHitX, 196 + i * 30, kHitW, 26) label:S(frostcomp::kTargetNames[i]) chosen:i == t size:12];
}
- (NSString *)valueText:(int)p {
    float v = [self get:p];
    switch (p) {
    case kpRatio: return v >= 19.95f ? @"20 : 1 (LIMIT)" : [NSString stringWithFormat:@"%.1f : 1", v];
    case kpAttack: case kpRelease: return v >= 1000 ? [NSString stringWithFormat:@"%.2f s", v / 1000] : (v < 10 ? [NSString stringWithFormat:@"%.1f ms", v] : [NSString stringWithFormat:@"%.0f ms", v]);
    case kpScLowCut: return v < 20 ? @"OFF" : [NSString stringWithFormat:@"%.0f Hz", v];
    case kpSplitLow: case kpSplitHigh: return v >= 1000 ? [NSString stringWithFormat:@"%.1f kHz", v / 1000] : [NSString stringWithFormat:@"%.0f Hz", v];
    case kpMix: case kpHit: case kpSqueezeLow: case kpSqueezeMid: case kpSqueezeHigh: return [NSString stringWithFormat:@"%.0f%%", v];
    default: return [NSString stringWithFormat:@"%+.1f dB", v];
    }
}
- (void)knob:(const Ctl &)k g:(CGContextRef)g dim:(BOOL)dim {
    CGFloat cx = k.x, cy = k.y, r = k.r, a0 = -0.75 * M_PI, a1 = 0.75 * M_PI;
    CGFloat a = a0 + (a1 - a0) * toNorm(k.param, [self get:k.param]);
    CGFloat al = dim ? 0.4 : 1.0;
    CGContextSaveGState(g); CGContextSetAlpha(g, al);
    for (int i = 0; i <= 10; i++) {
        CGFloat t = a0 + (a1 - a0) * i / 10.0;
        NSBezierPath *tk = [NSBezierPath bezierPath]; [tk moveToPoint:polar(cx, cy, r + 8, t)]; [tk lineToPoint:polar(cx, cy, r + (i % 5 ? 11 : 14), t)];
        tk.lineWidth = i % 5 ? 1.1 : 1.8; [rgb(0xf3ead3, 0.8) setStroke]; [tk stroke];
    }
    CGFloat ar = r + 5;
    CGContextSetLineCap(g, kCGLineCapRound); CGContextSetLineWidth(g, r > 30 ? 3.5 : 2.6);
    CGContextSetStrokeColorWithColor(g, rgb(0x000000, 0.45).CGColor); CGContextAddArc(g, cx, cy, ar, a0 - M_PI_2, a1 - M_PI_2, 0); CGContextStrokePath(g);
    CGContextSetStrokeColorWithColor(g, rgb(0xfff6dc, 0.95).CGColor); CGContextAddArc(g, cx, cy, ar, a0 - M_PI_2, a - M_PI_2, 0); CGContextStrokePath(g);
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 5), 9, rgb(0x000000, 0.65).CGColor);
    [rgb(0x101010) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - r, cy - r, 2 * r, 2 * r)] fill]; CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0x4a4a4e), rgb(0x1b1b1d), rgb(0x0c0c0d)]] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - r, cy - r, 2 * r, 2 * r)] relativeCenterPosition:NSMakePoint(-0.3, 0.5)];
    int ridges = r > 30 ? 36 : 24;
    for (int i = 0; i < ridges; i++) {
        CGFloat t = 2 * M_PI * i / ridges + a;
        NSBezierPath *rd = [NSBezierPath bezierPath]; [rd moveToPoint:polar(cx, cy, r * 0.80, t)]; [rd lineToPoint:polar(cx, cy, r * 0.98, t)]; rd.lineWidth = 1.4; [rgb(0x000000, 0.55) setStroke]; [rd stroke];
    }
    CGFloat cr = r * 0.70;
    [[[NSGradient alloc] initWithColors:@[rgb(0x5a5a60), rgb(0x232326), rgb(0x0e0e10)]] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - cr, cy - cr, 2 * cr, 2 * cr)] relativeCenterPosition:NSMakePoint(-0.35, 0.45)];
    NSBezierPath *ptr = [NSBezierPath bezierPath]; [ptr moveToPoint:polar(cx, cy, r * 0.22, a)]; [ptr lineToPoint:polar(cx, cy, r * 0.93, a)];
    ptr.lineWidth = r > 30 ? 3.5 : 2.6; ptr.lineCapStyle = NSLineCapStyleRound; [rgb(0xffffff) setStroke]; [ptr stroke];
    CGFloat ls = k.param == kpHit ? 20 : (r > 30 ? 13 : 11);
    text(S(k.label), cx, cy + r + (r > 30 ? 26 : 22), fBold(ls), rgb(0xf3ead3), k.param == kpHit ? 6 : 2.5);
    text([self valueText:k.param], cx, cy + r + (r > 30 ? 43 : 37), fMed(r > 30 ? 12 : 11), rgb(0xf3ead3, _drag == k.param ? 1.0 : 0.75), 0.8);
    CGContextRestoreGState(g);
}
- (void)toggle:(const Tog &)t {
    BOOL on = [self get:t.param] >= 0.5f;
    text(S(t.label), t.x, t.y, fBold(13), rgb(0xf3ead3), 2.2, -1);
    NSRect pill = NSMakeRect(t.x + (t.param == kpLookahead || t.param == kpSidechain ? 104 : 96), t.y - 13, 52, 26);
    NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:13 yRadius:13];
    [rgb(0x0d0e10) setFill]; [p fill]; [(on ? rgb(0xffffff) : rgb(0x55575e)) setStroke]; p.lineWidth = 1.6; [p stroke];
    CGFloat kx = on ? NSMaxX(pill) - 13 : pill.origin.x + 13;
    [(on ? rgb(0xffffff) : rgb(0x55575e)) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(kx - 9, t.y - 9, 18, 18)] fill];
    text(on ? @"ON" : @"OFF", NSMaxX(pill) + 10, t.y, fBold(13), on ? rgb(0xffffff) : rgb(0x8a877e), 1.5, -1);
    text(S(t.note), t.x, t.y + 20, fMed(10), rgb(0xcfc8b6, 0.85), 1.2, -1);
}

// ---------------------------------------------------------------- mouse
- (int)knobAt:(NSPoint)p { for (const Ctl &k : kKnobs) if (std::hypot(p.x - k.x, p.y - k.y) <= k.r + 9) return k.param; return -1; }
- (int)controlAt:(NSPoint)p {   // 1000+i = mode button i, 2000+i = target i, else a toggle's parameter
    for (int i = 0; i < 4; i++) if (NSPointInRect(p, NSMakeRect(34 + i * 128, 112, 118, 36))) return 1000 + i;
    for (int i = 0; i < frostcomp::kNumTargets; i++) if (NSPointInRect(p, NSMakeRect(kHitX, 196 + i * 30, kHitW, 26))) return 2000 + i;
    for (const Tog &t : kToggles) {   // the label, the switch and its ON/OFF word, no further (toggles sit side by side)
        CGFloat w = (t.param == kpLookahead || t.param == kpSidechain ? 104 : 96) + 52 + 40;
        if (NSPointInRect(p, NSMakeRect(t.x - 4, t.y - 16, w, 32))) return t.param;
    }
    return -1;
}
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int k = [self knobAt:p];
    if (k >= 0) {
        if (e.clickCount == 2) { [self gesture:k begin:YES]; [self set:k to:kCompParams[k].def]; [self gesture:k begin:NO]; if (k == kpHit) [self applyHit]; return; }
        _drag = k; _lastY = p.y; [self gesture:k begin:YES]; [self setNeedsDisplay:YES]; return;
    }
    _pressed = [self controlAt:p];
}
- (void)mouseDragged:(NSEvent *)e {
    if (_drag < 0) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    CGFloat per = (e.modifierFlags & NSEventModifierFlagShift) ? 1200 : 220;
    [self set:_drag to:fromNorm(_drag, toNorm(_drag, [self get:_drag]) + (_lastY - p.y) / per)];
    if (_drag == kpHit) [self applyHit];
    _lastY = p.y;
}
- (void)mouseUp:(NSEvent *)e {
    if (_drag >= 0) { [self gesture:_drag begin:NO]; _drag = -1; [self setNeedsDisplay:YES]; }
    if (_pressed >= 0) {
        NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
        int h = [self controlAt:p];
        if (h == _pressed) {
            int id = h >= 2000 ? kpTarget : (h >= 1000 ? kpMode : h);
            float v = h >= 2000 ? h - 2000 : (h >= 1000 ? h - 1000 : ([self get:h] >= 0.5f ? 0 : 1));
            [self gesture:id begin:YES]; [self set:id to:v]; [self gesture:id begin:NO];
            if (id == kpTarget) [self applyHit];
        }
        _pressed = -1; [self setNeedsDisplay:YES];
    }
}
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int k = [self knobAt:p]; if (k < 0) return;
    [self set:k to:fromNorm(k, toNorm(k, [self get:k]) + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01))];
    if (k == kpHit) [self applyHit];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Compressor"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
