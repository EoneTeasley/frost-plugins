// FROST BOOTH SHEET's own window: a voice-booth session sheet on the booth wall. Drawn in code, no pictures.
// Left, the NOW card: the line you are on, big, with where to play it, how loud, and a box per take. Right, the SCRIPT:
// every line of the session, done lines struck through, the current one framed with an arrow. Top right: LISTEN and the
// mic's level. Bottom: the buttons.
// He is colour-blind: no state is told by hue. A done take is a FILLED box with a tick, the current take a THICK frame,
// a line done is struck through with a tick and dimmed, the current line has an arrow and a frame, a wrong note says so
// in words with a cross, LISTEN is a filled switch and the word LISTENING, a level too loud says TOO LOUD.
// Every word is 13 pt or more and is shrunk to fit, never cut off (FrostSuite SUITE.md "Readable windows"):
// -worstFit returns the smallest size any line needed, for the host test.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "bs_params.h"
#include "../../FrostTuner/src/frost_tuner.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"   // the window clock, keep-with-FL, the live-view list (SUITE.md rule 1)
#include <cmath>
#include <string>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS FrostBoothSheetView_1
#define FACTORY_CLASS FrostBoothSheetViewFactory_1

using namespace boothsheet;

namespace bsv {
constexpr CGFloat kW = 1000, kH = 660;
constexpr CGFloat kMinPt = 13;
static CGRect card() { return CGRectMake(24, 84, 520, 430); }
static CGRect script() { return CGRectMake(564, 84, 412, 516); }
static CGRect listenSwitch() { return CGRectMake(560, 22, 170, 34); }
static CGRect meter() { return CGRectMake(752, 30, 160, 18); }
// the buttons under the card
struct Button { const char *word; CGRect r; };
static Button kButtons[] = {
    {"BACK", CGRectMake(24, 530, 96, 40)},
    {"UNDO TAKE", CGRectMake(128, 530, 128, 40)},
    {"+1 TAKE", CGRectMake(264, 530, 100, 40)},
    {"NEXT", CGRectMake(372, 530, 96, 40)},
    {"START OVER", CGRectMake(24, 580, 140, 34)},
};
enum { bBack, bUndo, bPlus, bNext, bStartOver, bCount };
constexpr CGFloat kRowH = 46, kHeadH = 30;
}

static NSColor *rgb(int hex, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255) / 255.0 green:((hex >> 8) & 255) / 255.0 blue:(hex & 255) / 255.0 alpha:a];
}
// the booth: dark foam wall; the sheet: cream paper and black ink. Lightness carries every state.
static const int kWallTop = 0x1B1F28, kWallBottom = 0x0B0D12, kFoam = 0x2A303C, kIce = 0xD6ECFF, kPaper = 0xF4EEDF,
                 kPaperShade = 0xE2DAC6, kInk = 0x15161A, kPencil = 0x8A8577;

static NSFont *typewriter(CGFloat size, bool bold) {
    NSFont *f = [NSFont fontWithName:bold ? @"CourierNewPS-BoldMT" : @"CourierNewPSMT" size:size];
    return f ?: [NSFont monospacedSystemFontOfSize:size weight:bold ? NSFontWeightBold : NSFontWeightRegular];
}
static NSFont *rounded(CGFloat size, NSFontWeight w) {
    NSFont *f = [NSFont systemFontOfSize:size weight:w];
    NSFontDescriptor *d = [f.fontDescriptor fontDescriptorWithDesign:NSFontDescriptorSystemDesignRounded];
    return d ? ([NSFont fontWithDescriptor:d size:size] ?: f) : f;
}

static CGFloat gWorstFit = 999;   // the smallest size any fitted word was drawn at, since the window opened
static NSString *gWorstText = @"";

// draw `s` so it fits `width`: the font shrinks from its size, never under kMinPt (the size it needed is noted).
// align -1 left at p.x, 0 centred on p.x, 1 right at p.x; p.y is the middle of the line. strike: a line through it.
static NSSize words(NSString *s, CGPoint p, NSFont *font, NSColor *c, CGFloat width = 0, int align = -1, CGFloat kern = 0,
                    bool strike = false) {
    NSFont *f = font;
    NSDictionary *at = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c, NSKernAttributeName: @(kern)};
    NSSize sz = [s sizeWithAttributes:at];
    if (width > 0 && sz.width > width) {
        CGFloat need = f.pointSize * width / sz.width;
        if (need < gWorstFit) { gWorstFit = need; gWorstText = s; }
        f = [NSFont fontWithDescriptor:f.fontDescriptor size:std::max(bsv::kMinPt, std::floor(need * 4) / 4)];
        at = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c, NSKernAttributeName: @(kern)};
        sz = [s sizeWithAttributes:at];
    }
    CGFloat x = align < 0 ? p.x : align == 0 ? p.x - sz.width / 2 : p.x - sz.width;
    [s drawAtPoint:NSMakePoint(x, p.y - sz.height / 2) withAttributes:at];
    if (strike) {
        CGContextRef g = NSGraphicsContext.currentContext.CGContext;
        CGContextSetStrokeColorWithColor(g, c.CGColor); CGContextSetLineWidth(g, 2);
        CGContextMoveToPoint(g, x - 2, p.y); CGContextAddLineToPoint(g, x + sz.width + 2, p.y); CGContextStrokePath(g);
    }
    return sz;
}
static void roundRect(CGContextRef g, CGRect r, CGFloat rad, NSColor *fill, NSColor *stroke = nil, CGFloat lw = 0) {
    CGPathRef p = CGPathCreateWithRoundedRect(r, rad, rad, nullptr);
    if (fill) { CGContextAddPath(g, p); CGContextSetFillColorWithColor(g, fill.CGColor); CGContextFillPath(g); }
    if (stroke && lw > 0) { CGContextAddPath(g, p); CGContextSetStrokeColorWithColor(g, stroke.CGColor); CGContextSetLineWidth(g, lw); CGContextStrokePath(g); }
    CGPathRelease(p);
}
static void tick(CGContextRef g, CGRect r, NSColor *c, CGFloat lw) {
    CGContextSetStrokeColorWithColor(g, c.CGColor); CGContextSetLineWidth(g, lw);
    CGContextSetLineCap(g, kCGLineCapRound); CGContextSetLineJoin(g, kCGLineJoinRound);
    CGFloat x = r.origin.x, y = r.origin.y, w = r.size.width, h = r.size.height;
    CGContextMoveToPoint(g, x + w * 0.2, y + h * 0.55); CGContextAddLineToPoint(g, x + w * 0.42, y + h * 0.78);
    CGContextAddLineToPoint(g, x + w * 0.82, y + h * 0.25); CGContextStrokePath(g);
}
static void cross(CGContextRef g, CGRect r, NSColor *c, CGFloat lw) {
    CGContextSetStrokeColorWithColor(g, c.CGColor); CGContextSetLineWidth(g, lw); CGContextSetLineCap(g, kCGLineCapRound);
    CGRect i = CGRectInset(r, r.size.width * 0.22, r.size.height * 0.22);
    CGContextMoveToPoint(g, CGRectGetMinX(i), CGRectGetMinY(i)); CGContextAddLineToPoint(g, CGRectGetMaxX(i), CGRectGetMaxY(i));
    CGContextMoveToPoint(g, CGRectGetMaxX(i), CGRectGetMinY(i)); CGContextAddLineToPoint(g, CGRectGetMinX(i), CGRectGetMaxY(i));
    CGContextStrokePath(g);
}
static void arrow(CGContextRef g, CGFloat x, CGFloat y, CGFloat s, int dir, NSColor *c) {
    CGContextSetFillColorWithColor(g, c.CGColor);
    CGContextMoveToPoint(g, x + dir * s, y); CGContextAddLineToPoint(g, x - dir * s * 0.7, y - s * 0.8);
    CGContextAddLineToPoint(g, x - dir * s * 0.7, y + s * 0.8); CGContextClosePath(g); CGContextFillPath(g);
}

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    AUEventListenerRef _listener;
    NSTimer *_timer;
    double _last;
    BsReading _r;
    uint32_t _hits;          // hits already seen
    bool _synced;            // _hits holds the plugin's count
    bool _pending;           // a hit is waiting to be judged
    double _pendingT; float _pendingPeak;
    int _votes[12];         // the pitch finder's readings since the hit, by note name
    int _voteMidi[12];      // a reading of each name, for its octave in the words
    float _peaks[kMaxTakes]; // each take's peak on the current line (NAN = not heard here)
    int _peaksLine;
    NSString *_heard;        // what the last hit was, in words
    int _heardKind;          // 0 none, 1 counted, 2 counted (no pitch check), 3 wrong note, 4 not counting
    double _heardT;
    float _level;            // the meter, smoothed for drawing
    float _scroll;           // the script's scroll, in rows from the top
    bool _userScrolled; double _userScrollT;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
- (float)worstFit;
- (NSString *)worstText;
@end

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, bsv::kW, bsv::kH)])) return nil;
    _au = au; _r = {0, -120, -120, 0, 0, 0}; _heard = @""; _level = -120; _peaksLine = -1;
    for (float &p : _peaks) p = NAN;
    // no parameter listener: the window redraws on every tick (30 a second), so a change from FL shows within a tick;
    // its own changes go to FL through kit/live_view.h with no sending listener (_listener stays null)
    frost::liveview::add(self);
    return self;
}
- (void)auGone:(void *)u { frost::liveview::auGone(u, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (float)worstFit { return (float)gWorstFit; }
- (NSString *)worstText { return gWorstText; }
- (NSString *)heard { return _heard; }

- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }

- (float)get:(int)p {
    AudioUnitParameterValue v = kBsParams[p].def; AudioUnit u = _au;
    frost::live::with(u, [&] { AudioUnitGetParameter(u, p, kAudioUnitScope_Global, 0, &v); });
    return v;
}
- (void)set:(int)p to:(float)v {
    v = roundf(std::fmin(kBsParams[p].max, std::fmax(kBsParams[p].min, v)));
    frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, true);
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, v);
    frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, false);
    [self setNeedsDisplay:YES];
}
- (int)line { return std::clamp((int)lroundf([self get:bsLine]), 0, kLineCount); }
- (int)take { int l = [self line]; return l >= kLineCount ? 0 : std::clamp((int)lroundf([self get:bsTake]), 0, kLines[l].takes); }
- (void)goLine:(int)l take:(int)t {
    l = std::clamp(l, 0, kLineCount);
    if (l != _peaksLine) { for (float &p : _peaks) p = NAN; _peaksLine = l; }
    [self set:bsLine to:l]; [self set:bsTake to:t];
    _userScrolled = false;
}
- (void)countTake:(float)peak {
    int l = [self line], t = [self take];
    if (l >= kLineCount) return;
    if (l != _peaksLine) { for (float &p : _peaks) p = NAN; _peaksLine = l; }
    if (t < kMaxTakes) _peaks[t] = peak;
    t++;
    if (t >= kLines[l].takes) { [self goLine:l + 1 take:0]; }
    else [self set:bsTake to:t];
}

- (void)judge:(double)now {
    _pending = false;
    int l = [self line], best = 0, n = 0;
    for (int k = 0; k < 12; k++) n += _votes[k];
    _heardT = now;
    if (l >= kLineCount) { _heard = @"The sheet is finished."; _heardKind = 4; return; }
    const Line &ln = kLines[l];
    Verdict v = judgeVotes(ln, _votes, &best);
    NSString *bestName = n ? [NSString stringWithFormat:@"%s%d", noteName(_voteMidi[best]), _voteMidi[best] / 12 - 1] : @"a sound";
    if ([self get:bsListen] < 0.5f) { _heard = [NSString stringWithFormat:@"HEARD %@. Not counting: LISTEN is off.", bestName]; _heardKind = 4; return; }
    int t = [self take];
    if (v == Verdict::WrongNote) { _heard = [NSString stringWithFormat:@"HEARD %@. Wanted %s: not counted.", bestName, ln.cue]; _heardKind = 3; return; }
    _heard = ln.midi < 0 ? [NSString stringWithFormat:@"TAKE %d COUNTED.", t + 1]
           : v == Verdict::Counted ? [NSString stringWithFormat:@"HEARD %s. Take %d counted.", ln.cue, t + 1]
           : [NSString stringWithFormat:@"TAKE %d COUNTED (no clear note to check).", t + 1];
    _heardKind = v == Verdict::Counted ? 1 : 2;
    [self countTake:_pendingPeak];
}

// ---------------------------------------------------------------- the clock
- (void)tick {
    double now = CACurrentMediaTime();
    BsReading r{}; UInt32 sz = sizeof r; AudioUnit u = _au;
    if (!frost::live::with(u, [&] { if (AudioUnitGetProperty(u, kBsReadingProperty, kAudioUnitScope_Global, 0, &r, &sz) != noErr) r = {0, -120, -120, 0, 0, 0}; })) return;
    _r = r;
    _level = r.levelDb > _level ? r.levelDb : _level + (r.levelDb - _level) * 0.25f;
    if (!_synced) { _hits = r.hits; _synced = true; }
    if (r.hits != _hits) {
        if (_pending) [self judge:now];   // a new hit before the last was judged: judge it on what was heard so far
        _hits = r.hits; _pending = true; _pendingT = now; _pendingPeak = r.lastPeakDb;
        for (int k = 0; k < 12; k++) _votes[k] = 0;
    }
    if (_pending && r.state == 1 && r.hz > 0 && now - _pendingT > 0.05) {
        int m = frosttune::nearest(r.hz, 440).midi;
        _votes[((m % 12) + 12) % 12]++; _voteMidi[((m % 12) + 12) % 12] = m;
    }
    if (_pending && now - _pendingT >= kListen) [self judge:now];
    if (_userScrolled && now - _userScrollT > 6) _userScrolled = false;
    [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- drawing
- (void)drawRect:(NSRect)dirty {
    using namespace bsv;
    CGContextRef g = NSGraphicsContext.currentContext.CGContext;
    // the booth wall: dark, with foam wedges along the top
    NSGradient *wall = [[NSGradient alloc] initWithStartingColor:rgb(kWallTop) endingColor:rgb(kWallBottom)];
    [wall drawInRect:self.bounds angle:90];
    CGContextSetFillColorWithColor(g, rgb(kFoam).CGColor);
    for (CGFloat x = 0; x < kW; x += 40) {
        CGContextMoveToPoint(g, x, 0); CGContextAddLineToPoint(g, x + 20, 14); CGContextAddLineToPoint(g, x + 40, 0); CGContextFillPath(g);
    }
    words(@"FROST BOOTH SHEET", CGPointMake(24, 38), rounded(24, NSFontWeightHeavy), rgb(kIce), 0, -1, 3);
    words(@"acoustic guitar sample session", CGPointMake(24, 64), rounded(15, NSFontWeightMedium), rgb(kIce, 0.7), 0, -1, 1);

    int line = [self line], take = [self take];
    bool listen = [self get:bsListen] >= 0.5f;
    [self drawListen:g on:listen];
    [self drawMeter:g];
    [self drawCard:g line:line take:take];
    [self drawScript:g line:line take:take];
    for (int i = 0; i < bCount; i++) {
        bool enabled = !(i == bBack && line == 0 && take == 0) && !(i == bUndo && take == 0 && line == 0)
                       && !((i == bPlus || i == bNext) && line >= kLineCount);
        CGRect r = kButtons[i].r;
        roundRect(g, r, 8, nil, rgb(kIce, enabled ? 0.85 : 0.3), 2);
        CGFloat cx = CGRectGetMidX(r), cy = CGRectGetMidY(r);
        if (i == bBack) { arrow(g, r.origin.x + 18, cy, 7, -1, rgb(kIce, enabled ? 1 : 0.35)); cx += 8; }
        if (i == bNext) { arrow(g, CGRectGetMaxX(r) - 18, cy, 7, +1, rgb(kIce, enabled ? 1 : 0.35)); cx -= 8; }
        words(@(kButtons[i].word), CGPointMake(cx, cy), rounded(15, NSFontWeightBold), rgb(kIce, enabled ? 1 : 0.35),
              r.size.width - (i == bBack || i == bNext ? 36 : 14), 0, 1);
    }
    words(@"double-click", CGPointMake(CGRectGetMaxX(kButtons[bStartOver].r) + 10, CGRectGetMidY(kButtons[bStartOver].r)),
          rounded(13, NSFontWeightMedium), rgb(kIce, 0.6), 0, -1);
    words(@"Let each one ring until it's quiet. Wrong one? UNDO TAKE, then play it again.", CGPointMake(24, 638),
          rounded(14, NSFontWeightMedium), rgb(kIce, 0.75), 530, -1);
}

- (void)drawListen:(CGContextRef)g on:(bool)on {
    using namespace bsv;
    CGRect sw = listenSwitch(), track = CGRectMake(sw.origin.x, sw.origin.y + 5, 48, 24);
    if (on) roundRect(g, track, 12, rgb(kIce)); else roundRect(g, track, 12, nil, rgb(kIce, 0.6), 1.5);
    CGFloat kx = on ? CGRectGetMaxX(track) - 21 : track.origin.x + 3;
    CGContextSetFillColorWithColor(g, (on ? rgb(kInk) : rgb(kIce, 0.8)).CGColor);
    CGContextFillEllipseInRect(g, CGRectMake(kx, track.origin.y + 3, 18, 18));
    words(on ? @"LISTENING" : @"LISTEN OFF", CGPointMake(CGRectGetMaxX(track) + 10, CGRectGetMidY(sw)),
          rounded(16, on ? NSFontWeightHeavy : NSFontWeightBold), rgb(kIce, on ? 1 : 0.6), sw.size.width - 58, -1, 1.5);
}
- (void)drawMeter:(CGContextRef)g {
    using namespace bsv;
    CGRect m = meter();
    roundRect(g, m, 4, rgb(kInk), rgb(kIce, 0.5), 1);
    float db = std::clamp(_level, -60.f, 0.f), f = (db + 60) / 60;
    CGRect bar = CGRectInset(m, 2, 2); bar.size.width *= f;
    if (f > 0.01f) roundRect(g, bar, 3, rgb(kIce, 0.9));
    // tick at -12 dB: a good peak for a hard take is around here
    CGFloat tx = m.origin.x + 2 + (m.size.width - 4) * 48 / 60;
    CGContextSetStrokeColorWithColor(g, rgb(kPaper).CGColor); CGContextSetLineWidth(g, 2);
    CGContextMoveToPoint(g, tx, m.origin.y - 4); CGContextAddLineToPoint(g, tx, CGRectGetMaxY(m) + 4); CGContextStrokePath(g);
    bool hot = _level > -3;
    NSString *t = hot ? @"TOO LOUD" : _level < -59 ? @"MIC: SILENT" : [NSString stringWithFormat:@"MIC %d dB", (int)lroundf(_level)];
    words(t, CGPointMake(CGRectGetMaxX(m) + 0, CGRectGetMaxY(m) + 16), rounded(13, hot ? NSFontWeightHeavy : NSFontWeightMedium),
          rgb(kIce, hot ? 1 : 0.75), 0, 1);
    if (hot) cross(g, CGRectMake(m.origin.x - 24, m.origin.y - 1, 20, 20), rgb(kIce), 3);
}

- (void)paper:(CGContextRef)g rect:(CGRect)r {
    roundRect(g, CGRectOffset(r, 0, 4), 6, rgb(0x000000, 0.45));
    roundRect(g, r, 6, rgb(kPaper));
    // pencil rules
    CGContextSetStrokeColorWithColor(g, rgb(kPaperShade).CGColor); CGContextSetLineWidth(g, 1);
    for (CGFloat y = r.origin.y + 54; y < CGRectGetMaxY(r) - 8; y += 23) {
        CGContextMoveToPoint(g, r.origin.x + 10, y); CGContextAddLineToPoint(g, CGRectGetMaxX(r) - 10, y);
    }
    CGContextStrokePath(g);
}

- (void)drawCard:(CGContextRef)g line:(int)line take:(int)take {
    using namespace bsv;
    CGRect c = card();
    [self paper:g rect:c];
    CGFloat x = c.origin.x + 26, w = c.size.width - 52, y = c.origin.y;
    NSColor *ink = rgb(kInk), *pencil = rgb(kPencil);
    if (line >= kLineCount) {
        words(@"THAT'S A WRAP", CGPointMake(CGRectGetMidX(c), y + 150), typewriter(54, true), ink, w, 0);
        words([NSString stringWithFormat:@"All %d lines, %d takes.", kLineCount, totalTakes()], CGPointMake(CGRectGetMidX(c), y + 220),
              typewriter(22, false), ink, w, 0);
        words(@"Stop recording, save, and tell Claude where the take is.", CGPointMake(CGRectGetMidX(c), y + 270),
              typewriter(17, false), ink, w, 0);
        tick(g, CGRectMake(CGRectGetMidX(c) - 40, y + 300, 80, 80), ink, 10);
        return;
    }
    const Line &ln = kLines[line];
    words([NSString stringWithFormat:@"LINE %d OF %d  ·  %s", line + 1, kLineCount, ln.section], CGPointMake(x, y + 28),
          typewriter(16, true), pencil, w, -1, 1);
    words(@(ln.cue), CGPointMake(x, y + 96), typewriter(ln.midi >= 0 && strlen(ln.cue) <= 4 ? 92 : 50, true), ink, w, -1);
    words(@(ln.where), CGPointMake(x, y + 158), typewriter(20, false), ink, w, -1);

    Loud loud = loudFor(ln, std::min(take, ln.takes - 1));
    NSString *dir = loud == Loud::Any ? @"PLAY IT ANY WAY" : [NSString stringWithFormat:@"PLAY %s", loudWord(loud)];
    NSSize ds = words(dir, CGPointMake(x, y + 210), typewriter(36, true), ink, w * 0.62, -1);
    words([NSString stringWithFormat:@"take %d of %d", take + 1, ln.takes], CGPointMake(x + ds.width + 18, y + 214),
          typewriter(20, false), ink, w - ds.width - 18, -1);

    // a box per take: filled with a tick = done, thick frame = the next one
    CGFloat bs = ln.takes <= 5 ? 64 : 42, gap = ln.takes <= 5 ? 16 : 9, bx = x, by = y + 252 - (bs - 42) / 2;
    for (int t = 0; t < ln.takes; t++) {
        CGRect b = CGRectMake(bx + t * (bs + gap), by, bs, bs);
        if (t < take) { roundRect(g, b, 5, ink); tick(g, CGRectInset(b, 4, 4), rgb(kPaper), 4.5); }
        else if (t == take) roundRect(g, b, 5, nil, ink, 4);
        else roundRect(g, b, 5, nil, pencil, 1.5);
        if (line == _peaksLine && t < kMaxTakes && !std::isnan(_peaks[t]))
            words([NSString stringWithFormat:@"%d", (int)lroundf(_peaks[t])], CGPointMake(CGRectGetMidX(b), CGRectGetMaxY(b) + 14),
                  typewriter(13, false), ink, bs + gap, 0);
    }
    // the loudness groups under the boxes
    if (ln.dynamics) {
        int gsz = std::max(1, ln.takes / 3);
        const char *names[3] = {"SOFT", "MEDIUM", "HARD"};
        for (int k = 0; k < 3; k++) {
            CGFloat a = bx + k * gsz * (bs + gap), b = a + gsz * (bs + gap) - gap;
            CGFloat ly = by + bs + 34;
            CGContextSetStrokeColorWithColor(g, pencil.CGColor); CGContextSetLineWidth(g, 1.5);
            CGContextMoveToPoint(g, a, ly - 10); CGContextAddLineToPoint(g, a, ly - 4); CGContextAddLineToPoint(g, b, ly - 4);
            CGContextAddLineToPoint(g, b, ly - 10); CGContextStrokePath(g);
            words(@(names[k]), CGPointMake((a + b) / 2, ly + 10), typewriter(14, true), pencil, b - a + gap, 0);
        }
    }
    // what was heard
    double age = CACurrentMediaTime() - _heardT;
    CGFloat hy = c.origin.y + c.size.height - 40;
    if (_heard.length && age < 8) {
        CGRect mark = CGRectMake(x, hy - 14, 28, 28);
        if (_heardKind == 1 || _heardKind == 2) tick(g, mark, ink, 4);
        else if (_heardKind == 3) cross(g, mark, ink, 4);
        words(_heard, CGPointMake(x + 38, hy), typewriter(_heardKind == 3 ? 19 : 17, _heardKind == 3), ink, w - 38, -1);
    } else {
        bool listen = [self get:bsListen] >= 0.5f;
        words(listen ? [NSString stringWithFormat:@"Listening for take %d...", take + 1] : @"LISTEN is off: count takes with +1 TAKE.",
              CGPointMake(x, hy), typewriter(17, false), pencil, w, -1);
    }
}

// the script: section headings and one two-line row per line
- (CGFloat)scriptContentHeight {
    CGFloat h = 0; const char *sec = "";
    for (int i = 0; i < kLineCount; i++) { if (strcmp(sec, kLines[i].section)) { h += bsv::kHeadH; sec = kLines[i].section; } h += bsv::kRowH; }
    return h;
}
- (CGFloat)rowTop:(int)line {
    CGFloat h = 0; const char *sec = "";
    for (int i = 0; i <= line && i < kLineCount; i++) {
        if (strcmp(sec, kLines[i].section)) { h += bsv::kHeadH; sec = kLines[i].section; }
        if (i < line) h += bsv::kRowH;
    }
    return h;
}
- (CGRect)scriptBody { CGRect s = bsv::script(); return CGRectMake(s.origin.x, s.origin.y + 56, s.size.width, s.size.height - 64); }

- (void)drawScript:(CGContextRef)g line:(int)line take:(int)take {
    using namespace bsv;
    CGRect s = script();
    [self paper:g rect:s];
    NSColor *ink = rgb(kInk), *pencil = rgb(kPencil);
    words(@"SCRIPT", CGPointMake(s.origin.x + 20, s.origin.y + 28), typewriter(20, true), ink, 0, -1, 2);
    words([NSString stringWithFormat:@"%d of %d takes", takesDone(line, take), totalTakes()],
          CGPointMake(CGRectGetMaxX(s) - 20, s.origin.y + 28), typewriter(15, false), ink, 200, 1);
    CGRect body = [self scriptBody];
    CGFloat content = [self scriptContentHeight], maxScroll = std::max<CGFloat>(0, content - body.size.height);
    if (!_userScrolled) {   // keep the current line about a third of the way down
        CGFloat want = [self rowTop:std::min(line, kLineCount - 1)] - body.size.height / 3;
        _scroll += (std::clamp<CGFloat>(want, 0, maxScroll) - _scroll) * 0.35f;
    }
    _scroll = std::clamp<CGFloat>(_scroll, 0, maxScroll);
    CGContextSaveGState(g);
    CGContextClipToRect(g, body);
    CGFloat y = body.origin.y - _scroll, lx = s.origin.x + 20, rw = s.size.width - 40;
    const char *sec = "";
    for (int i = 0; i < kLineCount; i++) {
        const Line &ln = kLines[i];
        if (strcmp(sec, ln.section)) {
            sec = ln.section;
            words(@(sec), CGPointMake(lx, y + kHeadH / 2 + 2), typewriter(14, true), pencil, rw, -1, 3);
            y += kHeadH;
        }
        bool done = i < line, cur = i == line;
        CGRect row = CGRectMake(s.origin.x + 8, y + 2, s.size.width - 16, kRowH - 4);
        if (cur) { roundRect(g, row, 5, rgb(kPaperShade), ink, 2.5); arrow(g, row.origin.x + 12, CGRectGetMidY(row), 7, +1, ink); }
        NSColor *c = done ? rgb(kInk, 0.45) : ink;
        CGFloat tx = lx + 14;
        words([NSString stringWithFormat:@"%02d", i + 1], CGPointMake(tx, y + 15), typewriter(15, cur), c, 30, -1);
        words(@(ln.cue), CGPointMake(tx + 34, y + 15), typewriter(16, true), c, rw - 140, -1, 0, done);
        NSString *count = done ? [NSString stringWithFormat:@"%d/%d", ln.takes, ln.takes]
                        : cur ? [NSString stringWithFormat:@"%d/%d", take, ln.takes] : [NSString stringWithFormat:@"%d", ln.takes];
        words(count, CGPointMake(row.origin.x + row.size.width - (done ? 34 : 12), y + 15), typewriter(15, cur), c, 70, 1);
        if (done) tick(g, CGRectMake(row.origin.x + row.size.width - 30, y + 4, 22, 22), c, 3);
        words(@(ln.where), CGPointMake(tx + 34, y + 33), rounded(13, NSFontWeightMedium), c, rw - 52, -1);
        y += kRowH;
    }
    CGContextRestoreGState(g);
    if (maxScroll > 0) {   // a thin scroll bar
        CGFloat bh = body.size.height * body.size.height / content, by = body.origin.y + (body.size.height - bh) * _scroll / maxScroll;
        roundRect(g, CGRectMake(CGRectGetMaxX(s) - 7, by, 4, bh), 2, rgb(kInk, 0.35));
    }
}

// ---------------------------------------------------------------- mouse
static bool hit(CGRect r, NSPoint p) { return CGRectContainsPoint(CGRectInset(r, -3, -3), p); }
- (void)mouseDown:(NSEvent *)e {
    using namespace bsv;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int line = [self line], take = [self take];
    if (hit(listenSwitch(), p)) { [self set:bsListen to:[self get:bsListen] >= 0.5f ? 0 : 1]; return; }
    if (hit(kButtons[bBack].r, p)) {
        if (take > 0) [self goLine:line take:0];
        else if (line > 0) [self goLine:line - 1 take:0];
        return;
    }
    if (hit(kButtons[bUndo].r, p)) {
        if (take > 0) { if (line == _peaksLine) _peaks[take - 1] = NAN; [self set:bsTake to:take - 1]; }
        else if (line > 0) [self goLine:line - 1 take:kLines[line - 1].takes - 1];
        return;
    }
    if (hit(kButtons[bPlus].r, p)) { [self countTake:NAN]; return; }
    if (hit(kButtons[bNext].r, p)) { if (line < kLineCount) [self goLine:line + 1 take:0]; return; }
    if (hit(kButtons[bStartOver].r, p)) { if (e.clickCount >= 2) [self goLine:0 take:0]; return; }
    // a line in the script: go to it
    CGRect body = [self scriptBody];
    if (CGRectContainsPoint(body, p)) {
        CGFloat yy = p.y - body.origin.y + _scroll;
        for (int i = 0; i < kLineCount; i++) {
            CGFloat top = [self rowTop:i];
            if (yy >= top && yy < top + kRowH) { if (i != line) [self goLine:i take:0]; return; }
        }
    }
}
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (!CGRectContainsPoint(bsv::script(), p)) return;
    _scroll -= e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 1 : 12);
    _userScrolled = true; _userScrollT = CACurrentMediaTime();
    [self setNeedsDisplay:YES];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Booth Sheet"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
