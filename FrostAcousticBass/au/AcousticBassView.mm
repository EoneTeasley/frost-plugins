// FROST ACOUSTIC BASS's own window. Drawn in code, no pictures.
// Left: the SOUNDS (one card a row of src/sounds.hpp; click one). Right: THE BASS itself, lying on its back: a big
// hollow body with its sound hole and bridge, and a neck of four strings (G on top, as tab reads) over fifteen frets.
// Click a string at a fret to play that note; the open strings are played on the head, right of the nut. A sounding
// note shows where it is played: its string drawn thick and pale, and a round pale marker with a dark ring on its fret.
// The sound hole breathes with the plugin's level (rings). Under the bass the knobs (drag up and down, double-click
// puts one back).
// He is colour-blind: nothing is told by hue. A sounding string is lighter AND thicker AND carries a marker; the sound
// that is playing has a thick light frame AND the word PLAYING.
// Every word is 13 pt or more, fits, and is never printed on another (FrostSuite SUITE.md "Readable windows"; the
// kit's overlap sweep runs every pass, tools/hosttest fails on any pair). Drawing helpers: kit/view_ink.h, by path.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "ab_params.h"
#include "../src/sounds.hpp"
#include "../src/abass.hpp"   // kLowKey / kHighKey only: the window draws no sound itself
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include "../../FrostSuite/kit/window_size.h"
#include "../../FrostSuite/kit/view_ink.h"
#include <cstring>
#include <vector>

#define VIEW_CLASS FrostAcousticBassView_1
#define FACTORY_CLASS FrostAcousticBassViewFactory_1

namespace abv {
constexpr CGFloat kW = 1180, kH = 600;
const CGRect kShelf = {{18, 18}, {250, 564}}, kStage = {{286, 18}, {876, 380}};
constexpr CGFloat kCardH = 66, kKnobY = 494, kKnobR = 22;
constexpr int kOpen[4] = {43, 38, 33, 28};   // the strings top to bottom: G2, D2, A1, E1
constexpr int kFrets = 15;
// the bass's geometry inside the stage
constexpr CGFloat kNutX = 1066, kJoinX = 700, kHeadX = 1150, kBridgeX = 430, kMidY = 228, kGap = 22;   // kGap: between strings at the nut; kBridgeX: the nut less the scale fretX implies (631.5) less 4 for the saddle, so the 12th fret is halfway
constexpr CGFloat kBodyTail = 308, kBodyEnd = 708, kHoleX = 612;   // the body from its tail to where the neck meets it; the sound hole just in front of the fretboard's end
// colours: dark room, pale spruce, dark rosewood; lightness carries every state
constexpr int kTop = 0x241812, kFoot = 0x0B0806, kPanel = 0x170F0B, kSpruce = 0xD9B98A, kSpruceDark = 0x9C7A4E, kRose = 0x2E1D14, kFret = 0xC9C3B8,
              kString = 0x9A938A, kLit = 0xFFF8EC, kPaper = 0xF6EEE2, kDim = 0xB8A895, kInk = 0x120B07, kHole = 0x0A0604, kMetal = 0xD8D0C4, kMetalDark = 0x6E6354;

inline CGRect cardRect(int i) { return CGRectMake(kShelf.origin.x + 10, kShelf.origin.y + 56 + i * kCardH, kShelf.size.width - 20, kCardH - 10); }
constexpr int kStageKnobs = 10;   // Volume..Pluck under the bass; Late, Life and Bend (the hand) in the shelf under the sounds
constexpr CGFloat kHandY = 372;
inline CGPoint knobAt(int i) {
    if (i < kStageKnobs) return CGPointMake(kStage.origin.x + (kStage.size.width / kStageKnobs) * (i + 0.5), kKnobY);
    return CGPointMake(kShelf.origin.x + (kShelf.size.width / 3) * (i - kStageKnobs + 0.5), kHandY);
}
inline CGFloat knobRoom(int i) { return i < kStageKnobs ? kStage.size.width / kStageKnobs - 4 : kShelf.size.width / 3 - 4; }
// the headstock (2 + 2): each string's tuner post, G and D on the top side, A and E on the bottom
constexpr CGPoint kPost[4] = {{1098, -36}, {1128, -36}, {1128, 36}, {1098, 36}};   // y relative to kMidY
// fret n's place: the nut is fret 0 at kNutX, fret 15 at the body's join, spaced as a real neck is (each 2^(1/12) closer)
inline CGFloat fretX(double n) { const double full = (kNutX - kJoinX) / (1 - std::pow(2.0, -kFrets / 12.0)); return kNutX - full * (1 - std::pow(2.0, -n / 12.0)); }
// string s's height at x: the strings fan out a little from the nut to the bridge
inline CGFloat stringY(int s, CGFloat x) { const CGFloat t = (kNutX - x) / (kNutX - kBridgeX), gap = kGap * (1 + 0.35 * std::min<CGFloat>(1, std::max<CGFloat>(0, t))); return kMidY + (s - 1.5) * gap; }
// where a click lands: which string and fret, -1 if not on the neck or the head
inline bool spotAt(CGPoint p, int &string, int &fret) {
    if (p.x < fretX(kFrets) || p.x > kHeadX) return false;
    string = -1; CGFloat best = 1e9;
    for (int s = 0; s < 4; s++) { const CGFloat d = std::fabs(p.y - stringY(s, p.x)); if (d < best) { best = d; string = s; } }
    if (best > kGap * 0.62) return false;
    if (p.x > kNutX) { fret = 0; return true; }
    for (int n = 1; n <= kFrets; n++) if (p.x >= fretX(n)) { fret = n; return true; }
    return false;
}
// where a sounding key is shown: the string that plays it lowest on the neck
inline bool spotOf(int key, int &string, int &fret) {
    string = -1; fret = 99;
    for (int s = 0; s < 4; s++) { const int f = key - kOpen[s]; if (f >= 0 && f <= kFrets && f < fret) { fret = f; string = s; } }
    return string >= 0;
}
inline CGFloat markX(int fret) { return fret == 0 ? kNutX + 13 : (fretX(fret) + fretX(fret - 1)) / 2; }   // an open string: just past the nut, before it turns to its post
inline NSString *reads(int p, float v) {
    switch (p) {
        case kAbVolume: case kAbBoom: return [NSString stringWithFormat:@"%+.0f dB", v];
        case kAbBright: case kAbPluck: return std::fabs(v) < 0.02f ? @"as it is" : [NSString stringWithFormat:@"%+.0f", v * 100];
        case kAbRelease: return [NSString stringWithFormat:@"%.2f s", v];
        case kAbBody: case kAbBuzz: case kAbFinger: return v < 0.01f ? @"off" : [NSString stringWithFormat:@"%.0f%%", v * 100];
        case kAbSqueeze: return v < 0.01f ? @"as it is" : [NSString stringWithFormat:@"+%.0f%%", v * 100];
        case kAbLate: return v < 0.5f ? @"off" : [NSString stringWithFormat:@"%.0f ms", v];
        case kAbLife: return v < 0.01f ? @"alike" : [NSString stringWithFormat:@"%.0f%%", v * 100];
        case kAbBendRange: return v < 0.5f ? @"off" : [NSString stringWithFormat:@"\u00B1%.0f semi", v];
        default: return [NSString stringWithFormat:@"%.0f%%", v * 100];
    }
}
inline NSString *noteName(int key) { static NSString *const n[12] = {@"C", @"C#", @"D", @"D#", @"E", @"F", @"F#", @"G", @"G#", @"A", @"A#", @"B"}; return [NSString stringWithFormat:@"%@%d", n[key % 12], key / 12 - 1]; }
}

@interface VIEW_CLASS : NSView {
    AudioUnit _au; frost::live::Ticket _ticket; AUEventListenerRef _listener; NSTimer *_timer; double _last;
    float _knob[kAbNumParams]; AbLook _look; int _sound, _turning, _held; CGFloat _grabY; float _grabValue;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
FROST_INK_SWEEP_ASKS   // the word sweeps' counters, for tools/hosttest (kit/view_ink.h)
@end

@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au {
    self = [super initWithFrame:NSMakeRect(0, 0, abv::kW, abv::kH)];
    if (!self) return nil;
    _au = au; _ticket = frost::live::ticket(au); _listener = nullptr; _turning = _held = -1; _sound = 0;
    memset(&_look, 0, sizeof _look);
    for (int p = 0; p < kAbNumParams; p++) _knob[p] = kAbParams[p].def;
    frost::liveview::add(self);
    [self listen];
    return self;
}
- (void)auGone:(void *)gone { frost::liveview::auGone(gone, _ticket, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (void)viewWillMoveToWindow:(NSWindow *)to { frost::liveview::willMoveToWindow(to, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
FROST_INK_SWEEP_ANSWERS

// what the plugin says now; YES when something drawn has moved
- (BOOL)listen {
    AudioUnit au = _au; if (!au) return NO;
    BOOL moved = NO;
    frost::live::with(_ticket, [&] {
        AbLook look; UInt32 size = sizeof look;
        if (!AudioUnitGetProperty(au, kAbLookProperty, kAudioUnitScope_Global, 0, &look, &size) && memcmp(&look, &_look, sizeof look)) { _look = look; moved = YES; }
        UInt32 at = 0, atSize = sizeof at;
        if (!AudioUnitGetProperty(au, kAbSoundProperty, kAudioUnitScope_Global, 0, &at, &atSize) && (int)at != _sound && (int)at < abass::kNumSounds) { _sound = (int)at; moved = YES; }
        for (int p = 0; p < kAbNumParams; p++) { AudioUnitParameterValue v; if (!AudioUnitGetParameter(au, p, kAudioUnitScope_Global, 0, &v) && v != _knob[p]) { _knob[p] = v; moved = YES; } }
    });
    return moved;
}
- (void)tick { if ([self listen]) self.needsDisplay = YES; }
- (void)setKnob:(int)p to:(float)v {
    _knob[p] = std::min(kAbParams[p].max, std::max(kAbParams[p].min, v));
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, _knob[p]);
    self.needsDisplay = YES;
}
- (void)play:(int)key velocity:(int)vel {
    AudioUnit au = _au; if (!au || key < 0) return;
    frost::live::with(_ticket, [&] { MusicDeviceMIDIEvent(au, vel ? 0x90 : 0x80, (UInt32)key, (UInt32)vel, 0); });
}

- (void)mouseDown:(NSEvent *)e {
    const CGPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    for (int i = 0; i < kAbNumParams; i++) {
        const CGPoint c = abv::knobAt(i);
        if (std::hypot(p.x - c.x, p.y - c.y) > abv::kKnobR + 6) continue;
        if (e.clickCount > 1) { [self setKnob:i to:kAbParams[i].def]; return; }
        _turning = i; _grabY = p.y; _grabValue = _knob[i];
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, i, true);
        return;
    }
    for (int i = 0; i < abass::kNumSounds; i++) if (CGRectContainsPoint(abv::cardRect(i), p)) {
        AudioUnit au = _au; UInt32 at = (UInt32)i;
        if (au) frost::live::with(_ticket, [&] { AudioUnitSetProperty(au, kAbSoundProperty, kAudioUnitScope_Global, 0, &at, sizeof at); });
        _sound = i; self.needsDisplay = YES; return;
    }
    int s, f; if (abv::spotAt(p, s, f)) { _held = abv::kOpen[s] + f; [self play:_held velocity:104]; }
}
- (void)mouseDragged:(NSEvent *)e {
    const CGPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_turning >= 0) { [self setKnob:_turning to:_grabValue + (float)((_grabY - p.y) / 170.0) * (kAbParams[_turning].max - kAbParams[_turning].min)]; return; }
    if (_held < 0) return;
    int s, f; const int now = abv::spotAt(p, s, f) ? abv::kOpen[s] + f : -1;
    if (now != _held) { [self play:_held velocity:0]; _held = now; if (now >= 0) [self play:now velocity:96]; }
}
- (void)mouseUp:(NSEvent *)e {
    if (_turning >= 0) frost::liveview::gesture(_au, _listener, (__bridge void *)self, _turning, false);
    if (_held >= 0) [self play:_held velocity:0];
    _turning = _held = -1;
}

- (void)drawRect:(NSRect)dirty {
    using namespace abv;
    inkBeginPass();
    shade(self.bounds, kTop, kFoot);
    // ---- the sounds
    fillRound(kShelf, 10, rgb(kPanel));
    line(@"SOUNDS", CGPointMake(kShelf.origin.x + 16, kShelf.origin.y + 28), slab(22, true), rgb(kPaper), 200, -1);
    for (int i = 0; i < abass::kNumSounds; i++) {
        const CGRect c = cardRect(i); const bool on = i == _sound; const abass::Sound &s = abass::kSounds[i];
        fillRound(c, 8, rgb(on ? 0x4A3324 : 0x241812));
        if (on) { strokeRound(CGRectInset(c, 1.5, 1.5), 8, rgb(kPaper), 3); fillRound(CGRectMake(CGRectGetMaxX(c) - 88, c.origin.y + 7, 78, 20), 5, rgb(kPaper)); line(@"PLAYING", CGPointMake(CGRectGetMaxX(c) - 49, c.origin.y + 17), slab(13, true), rgb(kInk), 72); }
        line(@(s.name), CGPointMake(c.origin.x + 12, c.origin.y + 17), slab(17, true), rgb(kPaper), c.size.width - (on ? 108 : 24), -1);
        wrapped(@(s.about), CGRectMake(c.origin.x + 12, c.origin.y + 29, c.size.width - 24, c.size.height - 31), slab(13, false), rgb(kDim));
    }
    // what the Femmes sound was matched to (README "The record")
    { const CGFloat y = CGRectGetMaxY(kShelf) - 128;
      line(@"MATCHED TO", CGPointMake(kShelf.origin.x + 16, y), slab(15, true), rgb(kPaper), 200, -1);
      wrapped(@"Brian Ritchie's acoustic bass solo in \u201CPlease Do Not Go\u201D, Violent Femmes, 1983", CGRectMake(kShelf.origin.x + 16, y + 14, kShelf.size.width - 32, 110), slab(14, false), rgb(kDim)); }
    // ---- the bass
    fillRound(kStage, 10, rgb(kPanel));
    line(@"FROST ACOUSTIC BASS", CGPointMake(kStage.origin.x + 18, kStage.origin.y + 26), slab(20, true), rgb(kPaper), 330, -1);
    line(@"click a string at a fret to play it", CGPointMake(CGRectGetMaxX(kStage) - 18, kStage.origin.y + 26), slab(14, false), rgb(kDim), 330, 1);
    // the body: ONE outline (a lower bout, a waist, an upper bout, shoulders meeting the neck at the 15th fret), traced as a
    // smooth curve through its half-heights and mirrored, filled with the spruce and edged with a darker binding
    NSBezierPath *body = [NSBezierPath bezierPath];
    { const CGFloat x0 = kBodyTail, len = kBodyEnd - kBodyTail;
      const CGFloat u[] = {0, 0.012, 0.06, 0.16, 0.29, 0.42, 0.53, 0.63, 0.75, 0.87, 0.96, 1.0}, hh[] = {0, 62, 116, 145, 150, 136, 104, 110, 120, 110, 84, 58};
      const int n = (int)(sizeof u / sizeof *u);
      auto at = [&](int i) { i = std::min(n - 1, std::max(0, i)); return CGPointMake(x0 + u[i] * len, hh[i]); };
      std::vector<CGPoint> top;   // Catmull-Rom through the half-heights, 12 steps a span
      for (int i = 0; i < n - 1; i++) for (int k = 0; k < 12; k++) {
          const CGFloat t = k / 12.0, t2 = t * t, t3 = t2 * t; const CGPoint p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
          auto cr = [&](CGFloat a0, CGFloat a1, CGFloat a2, CGFloat a3) { return 0.5 * (2 * a1 + (-a0 + a2) * t + (2 * a0 - 5 * a1 + 4 * a2 - a3) * t2 + (-a0 + 3 * a1 - 3 * a2 + a3) * t3); };
          top.push_back(CGPointMake(cr(p0.x, p1.x, p2.x, p3.x), std::max<CGFloat>(0, cr(p0.y, p1.y, p2.y, p3.y))));
      }
      top.push_back(at(n - 1));
      [body moveToPoint:NSMakePoint(top[0].x, kMidY)];
      for (const CGPoint &q : top) [body lineToPoint:NSMakePoint(q.x, kMidY - q.y)];
      for (auto q = top.rbegin(); q != top.rend(); ++q) [body lineToPoint:NSMakePoint(q->x, kMidY + q->y)];
      [body closePath]; }
    [[[NSGradient alloc] initWithStartingColor:rgb(kSpruce) endingColor:rgb(kSpruceDark)] drawInBezierPath:body angle:90];
    [rgb(0x5A3E26) setStroke]; body.lineWidth = 3; body.lineJoinStyle = NSLineJoinStyleRound; [body stroke];
    const CGPoint hole = CGPointMake(kHoleX, kMidY);
    [rgb(0x6A4A2C) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(hole.x - 54, hole.y - 54, 108, 108)] fill];   // the rosette
    [rgb(0xE8D8C0, 0.5) setStroke]; { NSBezierPath *r = [NSBezierPath bezierPathWithOvalInRect:CGRectMake(hole.x - 49, hole.y - 49, 98, 98)]; r.lineWidth = 1.5; [r stroke]; }
    [rgb(kHole) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(hole.x - 44, hole.y - 44, 88, 88)] fill];
    { const float lv = std::min(1.0f, _look.level * 4); const int rings = (int)std::lround(lv * 4);   // the hole breathes: a ring a step of level
      for (int r = 0; r < rings; r++) { NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:CGRectInset(CGRectMake(hole.x - 44, hole.y - 44, 88, 88), 8 + r * 8, 8 + r * 8)]; ring.lineWidth = 2; [rgb(0xE8D8C0, 0.85 - 0.15 * r) setStroke]; [ring stroke]; } }
    fillRound(CGRectMake(kBridgeX - 9, kMidY - 58, 18, 116), 4, rgb(0x2A1A10));   // the bridge
    // the neck and the head
    NSBezierPath *neck = [NSBezierPath bezierPath];
    [neck moveToPoint:NSMakePoint(fretX(kFrets) - 6, stringY(0, fretX(kFrets)) - 16)]; [neck lineToPoint:NSMakePoint(kNutX, stringY(0, kNutX) - 14)];
    [neck lineToPoint:NSMakePoint(kNutX, stringY(3, kNutX) + 14)]; [neck lineToPoint:NSMakePoint(fretX(kFrets) - 6, stringY(3, fretX(kFrets)) + 16)]; [neck closePath];
    [rgb(kRose) setFill]; [neck fill];
    { NSBezierPath *head = [NSBezierPath bezierPath];   // a 2 + 2 headstock, a little wider at its end
      [head moveToPoint:NSMakePoint(kNutX + 2, kMidY - 46)]; [head lineToPoint:NSMakePoint(kHeadX - 4, kMidY - 54)];
      [head curveToPoint:NSMakePoint(kHeadX, kMidY - 46) controlPoint1:NSMakePoint(kHeadX, kMidY - 54) controlPoint2:NSMakePoint(kHeadX, kMidY - 50)];
      [head lineToPoint:NSMakePoint(kHeadX, kMidY + 46)];
      [head curveToPoint:NSMakePoint(kHeadX - 4, kMidY + 54) controlPoint1:NSMakePoint(kHeadX, kMidY + 50) controlPoint2:NSMakePoint(kHeadX, kMidY + 54)];
      [head lineToPoint:NSMakePoint(kNutX + 2, kMidY + 46)]; [head closePath];
      [rgb(0x3A2618) setFill]; [head fill]; [rgb(0x5A3E26) setStroke]; head.lineWidth = 2; [head stroke];
      for (int s = 0; s < 4; s++) {   // each tuner: its shaft out past the edge, its key, and the post on the face
          const CGFloat x = kPost[s].x, side = kPost[s].y < 0 ? -1 : 1, edge = kMidY + side * 52;
          [rgb(kMetalDark) setFill]; NSRectFill(CGRectMake(x - 2, std::min(edge, edge + side * 10), 4, 10));
          [[[NSGradient alloc] initWithStartingColor:rgb(kMetal) endingColor:rgb(kMetalDark)] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:CGRectMake(x - 7, edge + side * 10 - (side < 0 ? 12 : 0), 14, 12) xRadius:4 yRadius:4] angle:90];
          [rgb(kMetal) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(x - 5, kMidY + kPost[s].y - 5, 10, 10)] fill];
          [rgb(kMetalDark) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(x - 2, kMidY + kPost[s].y - 2, 4, 4)] fill];
      } }
    [rgb(0xEDE6D8) setFill]; NSRectFill(CGRectMake(kNutX - 2, stringY(0, kNutX) - 14, 5, stringY(3, kNutX) - stringY(0, kNutX) + 28));   // the nut
    for (int n = 1; n <= kFrets; n++) {
        const CGFloat x = fretX(n); [rgb(kFret) setFill]; NSRectFill(CGRectMake(x - 1, stringY(0, x) - 14, 2.5, stringY(3, x) - stringY(0, x) + 28));
        if (n == 3 || n == 5 || n == 7 || n == 9 || n == 15) { [rgb(0xE9E2D4) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(markX(n) - 4, kMidY - 4, 8, 8)] fill]; }
        if (n == 12) for (CGFloat dy : {-kGap, kGap}) { [rgb(0xE9E2D4) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(markX(n) - 4, kMidY + dy - 4, 8, 8)] fill]; }
    }
    for (int n : {3, 5, 7, 9, 12, 15}) line([NSString stringWithFormat:@"%d", n], CGPointMake(markX(n), stringY(3, markX(n)) + 32), slab(13, false), rgb([body containsPoint:NSMakePoint(markX(n), stringY(3, markX(n)) + 32)] ? kInk : kDim), 30);
    // the strings, and on each the note it sounds, if any
    // a note the drawn neck cannot play (B0..D#1 under the open E, A3..G4 past the G string's 15th fret) lights its string
    // and a pointed marker at that end of it: kBelow at the nut, kAbove at the body
    enum { kBelow = 100, kAbove = 101 };
    bool stringOn[4] = {false, false, false, false}; std::vector<std::pair<int, int>> marks;   // (string, fret) of every note sounding
    for (int k = abass::kLowKey; k <= abass::kHighKey; k++) {
        if (_look.key[k] <= 0.03f) continue;
        const int s = std::min(3, std::max(0, (int)_look.string[k])); int f = k - kOpen[s];   // the string the engine is playing it on
        if (f < 0) f = kBelow; else if (f > kFrets) f = kAbove;
        stringOn[s] = true; marks.push_back({s, f});
    }
    for (int s = 0; s < 4; s++) {
        const bool on = stringOn[s]; NSBezierPath *str = [NSBezierPath bezierPath];
        [str moveToPoint:NSMakePoint(kBridgeX, stringY(s, kBridgeX))]; [str lineToPoint:NSMakePoint(kNutX, stringY(s, kNutX))];
        [str lineToPoint:NSMakePoint(kPost[s].x, kMidY + kPost[s].y)];
        str.lineWidth = on ? 4.5 : 1.1 + 0.55 * s; [rgb(on ? kLit : kString) setStroke]; [str stroke];   // gauges: the G thinnest, the E thickest
        line(noteName(kOpen[s]), CGPointMake(kHeadX + 4, stringY(s, kNutX)), slab(13, true), rgb(on ? kLit : kDim), 36, -1);
    }
    for (auto [s, f] : marks) {
        if (f >= kBelow) {   // off the drawn neck: a pale arrowhead in a dark outline, pointing the way the note lies
            const bool below = f == kBelow; const CGFloat x = below ? kNutX - 16 : fretX(kFrets) + 16, y = stringY(s, x), d = below ? 1 : -1;
            NSBezierPath *tip = [NSBezierPath bezierPath];
            [tip moveToPoint:NSMakePoint(x + d * 11, y)]; [tip lineToPoint:NSMakePoint(x - d * 8, y - 10)]; [tip lineToPoint:NSMakePoint(x - d * 8, y + 10)]; [tip closePath];
            tip.lineWidth = 3; tip.lineJoinStyle = NSLineJoinStyleRound; [rgb(kInk) setStroke]; [tip stroke]; [rgb(kLit) setFill]; [tip fill];
        } else {
            const CGFloat x = markX(f), y = stringY(s, x);
            [rgb(kInk) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(x - 10, y - 10, 20, 20)] fill];
            [rgb(kLit) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(x - 7, y - 7, 14, 14)] fill];
        }
    }
    // the notes sounding now, by name (what is played off the neck too: MIDI reaches B0 and G4)
    { NSMutableArray *names = [NSMutableArray array]; for (int k = abass::kLowKey; k <= abass::kHighKey; k++) if (_look.key[k] > 0.03f) [names addObject:noteName(k)];
      line(names.count ? [@"sounding: " stringByAppendingString:[names componentsJoinedByString:@"  "]] : @"sounding: nothing", CGPointMake(CGRectGetMaxX(kStage) - 18, CGRectGetMaxY(kStage) - 22), slab(15, true), rgb(names.count ? kPaper : kDim), 340, 1); }
    // ---- the knobs (the hand's three in the shelf, under their own heading)
    line(@"THE HAND", CGPointMake(kShelf.origin.x + 16, kHandY - 66), slab(15, true), rgb(kPaper), 200, -1);
    for (int i = 0; i < kAbNumParams; i++) {
        const CGPoint c = knobAt(i); const AbParamSpec &s = kAbParams[i]; const CGFloat room = knobRoom(i);
        line([@(s.name) uppercaseString], CGPointMake(c.x, c.y - 38), slab(13, true), rgb(kPaper), room);
        const CGRect disc = CGRectMake(c.x - kKnobR, c.y - kKnobR, 2 * kKnobR, 2 * kKnobR);
        [[[NSGradient alloc] initWithStartingColor:rgb(kMetal) endingColor:rgb(kMetalDark)] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:disc] angle:90];
        const double a = (-135 + 270 * (_knob[i] - s.min) / (s.max - s.min)) * M_PI / 180;
        NSBezierPath *hand = [NSBezierPath bezierPath]; hand.lineWidth = 4; hand.lineCapStyle = NSLineCapStyleRound;
        [hand moveToPoint:NSMakePoint(c.x + 5 * std::sin(a), c.y - 5 * std::cos(a))]; [hand lineToPoint:NSMakePoint(c.x + (kKnobR - 4) * std::sin(a), c.y - (kKnobR - 4) * std::cos(a))];
        [rgb(kInk) setStroke]; [hand stroke];
        line(reads(i, _knob[i]), CGPointMake(c.x, c.y + 37), slab(13, false), rgb(kPaper), room);
    }
#ifdef AB_TEXT_CONTROL   // tools/hosttest's failing control for "no word printed on another": a word over the BUZZ knob's name
    line(@"LOUD", CGPointMake(knobAt(kAbBuzz).x + 14, kKnobY - 38), slab(13, true), rgb(kPaper), 60);
#endif
    inkEndPass();
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Acoustic Bass"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
