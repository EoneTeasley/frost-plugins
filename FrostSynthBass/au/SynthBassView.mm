// FROST SYNTH BASS's own window: the front panel of a 1970s one-voice synth, drawn in code. Black panel, white
// lettering, brushed silver cheeks either side (his colours: black, white, silver, ice; no cream, no brown).
//   left    SOUNDS: one card a row of src/sounds.hpp (click one), and STARTING POINTS: knob settings a click away
//           (au/sb_params.h; the one the knobs stand on has a light frame and a filled square)
//   middle  WHAT IT IS MADE OF: the harmonics of the two oscillators as bars on a pitch scale (40 Hz to 10 kHz), with the
//           filter's curve over them. Play a note and the curve is thrown open and falls back, the bars under it rising
//           and sinking with it: that motion is the sound. The note's own oscillator has SOLID bars; the one an octave
//           under has HOLLOW bars (he is colour-blind: the two are told apart by shape, never by hue).
//   under   twelve knobs in three groups (OSCILLATORS, FILTER, OUT): drag up and down, double-click puts one back
//   bottom  the keys, C0 to C6: the sounding key turns white AND carries a dark dot (a black key a dark frame too); click to play
// Every word is 13 pt or more and fits; the lettering helpers and both word sweeps are the suite kit's (kit/view_ink.h).
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "sb_params.h"
#include "../src/sounds.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include "../../FrostSuite/kit/window_size.h"
#include "../../FrostSuite/kit/view_ink.h"
#include <cstring>

#define SB_VIEW FrostSynthBassView_1
#define SB_FACTORY FrostSynthBassViewFactory_1

namespace sbv {
constexpr CGFloat kWide = 1180, kTall = 562, kCheek = 26;
constexpr int kKeyLo = 12, kKeyHi = 84;
// the panel's pieces
const CGRect kSounds = {{kCheek + 14, 16}, {214, 398}};
const CGRect kScope = {{kCheek + 242, 16}, {kWide - 2 * kCheek - 256, 232}};
const CGRect kBoard = {{kCheek + 6, 436}, {kWide - 2 * kCheek - 12, 112}};
constexpr CGFloat kKnobY = 340, kKnobR = 23, kGroupTop = 262, kGroupTall = 152, kCardTall = 50;   // (three sounds and six starting points must clear the FROST plate under them: a fourth needs a new layout)
// which knob stands where: three groups of four, left to right
struct Group { const char *title; int knobs[4]; };
const Group kGroups[3] = {
    {"OSCILLATORS", {kSbUnder, kSbApart, kSbTune, kSbGlide}},
    {"FILTER", {kSbCutoff, kSbPeak, kSbSweep, kSbFall}},
    {"OUT", {kSbDrive, kSbWeight, kSbRelease, kSbVolume}},
};
constexpr CGFloat kGroupGap = 12;
inline CGFloat groupWide() { return (kScope.size.width - 2 * kGroupGap) / 3; }
inline CGRect groupBox(int g) { return CGRectMake(kScope.origin.x + g * (groupWide() + kGroupGap), kGroupTop, groupWide(), kGroupTall); }
inline CGPoint knobAt(int g, int i) { const CGRect b = groupBox(g); return CGPointMake(b.origin.x + b.size.width * (i + 0.5) / 4, kKnobY + 12); }
inline CGRect cardBox(int i) { return CGRectMake(kSounds.origin.x + 10, kSounds.origin.y + 42 + i * kCardTall, kSounds.size.width - 20, kCardTall - 8); }
// the starting points: a row each under the sounds' cards
constexpr CGFloat kStartTall = 23;
inline CGFloat startsTop() { return kSounds.origin.y + 42 + fsyn::kNumSounds * kCardTall + 24; }
inline CGRect startBox(int i) { return CGRectMake(kSounds.origin.x + 10, startsTop() + i * kStartTall, kSounds.size.width - 20, kStartTall - 4); }
// the top of the FROST plate's ink (FROST is 22 pt, centred 30 px over the panel's foot): the last starting point must end above it
inline CGFloat plateTop() { return CGRectGetMaxY(kSounds) - 42; }
// colours: lightness carries every state
// (his colours are black, white, silver and ice: no cream and no brown, which read to him as yellow)
constexpr int kCheekLight = 0x9AA1AA, kCheekDark = 0x3C4148, kPanelTop = 0x1A1C1F, kPanelFoot = 0x0B0C0E, kWell = 0x050607, kRule = 0x4A4F56,
              kWhite = 0xF5F8FB, kSilver = 0xB7BEC7, kDimInk = 0x747B84, kInk = 0x0A0B0D, kKeyWhite = 0xECEFF3, kKeyBlack = 0x15171A, kCap = 0xDCE0E5, kCapDark = 0x5C6168,
              kChosen = 0x2B3138, kIdle = 0x16181B;

inline bool isBlack(int key) { const int n = key % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
inline int whiteCount() { int n = 0; for (int k = kKeyLo; k <= kKeyHi; k++) if (!isBlack(k)) n++; return n; }
inline CGRect keyRect(int key) {
    const CGFloat each = kBoard.size.width / whiteCount(); int whitesBefore = 0;
    for (int k = kKeyLo; k < key; k++) if (!isBlack(k)) whitesBefore++;
    if (isBlack(key)) return CGRectMake(kBoard.origin.x + whitesBefore * each - each * 0.31, kBoard.origin.y, each * 0.62, kBoard.size.height * 0.6);
    return CGRectMake(kBoard.origin.x + whitesBefore * each, kBoard.origin.y, each, kBoard.size.height);
}
inline int keyAt(CGPoint p) {
    for (int k = kKeyLo; k <= kKeyHi; k++) if (isBlack(k) && CGRectContainsPoint(keyRect(k), p)) return k;   // the black keys lie on top
    for (int k = kKeyLo; k <= kKeyHi; k++) if (!isBlack(k) && CGRectContainsPoint(keyRect(k), p)) return k;
    return -1;
}
// a pitch's place across the picture: 40 Hz at the left, 10 kHz at the right
constexpr double kScaleLo = 25, kScaleHi = 10000;   // from 25 Hz: the low D the PANIC!!! riff opens on sounds at 36.7 Hz (at 40 it was never drawn)
inline CGFloat xAt(double hz) { return kScope.origin.x + 18 + (kScope.size.width - 36) * std::log(std::min(kScaleHi, std::max(kScaleLo, hz)) / kScaleLo) / std::log(kScaleHi / kScaleLo); }
// the filter's gain at hz, dB: a four-pole low-pass at fc with a resonant peak (res 0..1), as the engine's ladder shapes it
inline double filterDb(double hz, double fc, double res) {
    const double r = hz / fc, k = 4 * res;
    // |1 / ((1 + j r)^4 + k)|, with the make-up that keeps the low end at 0 dB
    const double re = 1 - 6 * r * r + r * r * r * r + k, im = 4 * r - 4 * r * r * r;
    return -10 * std::log10((re * re + im * im) / ((1 + k) * (1 + k)));
}
// what a knob's number says under it, on this sound
inline NSString *says(int p, float v, const fsyn::Sound &s) {
    switch (p) {
        case kSbVolume: case kSbUnder: return [NSString stringWithFormat:@"%+.0f dB", v];
        case kSbGlide: { const float ms = s.glideMs + 1000 * v; return ms < 1 ? @"none" : [NSString stringWithFormat:@"%.0f ms", ms]; }
        case kSbApart: return [NSString stringWithFormat:@"%.0f¢", s.apartCents + v];
        case kSbTune: return std::fabs(v) < 0.5f ? @"in tune" : [NSString stringWithFormat:@"%+.0f¢", v];
        case kSbCutoff: return [NSString stringWithFormat:@"%.0f Hz", fsyn::restOf(s, v)];
        case kSbFall: return [NSString stringWithFormat:@"%.0f ms", s.fallMs * fsyn::timesOf(v, -2, 2)];
        case kSbRelease: return [NSString stringWithFormat:@"%.0f ms", s.offMs * fsyn::timesOf(v, -2, 4)];
        case kSbWeight: return v < 0.01f ? @"record" : v > 0.99f ? @"full" : [NSString stringWithFormat:@"%.0f%%", v * 100];
        default: return [NSString stringWithFormat:@"%.0f%%", v * 100];
    }
}
}

@interface SB_VIEW : NSView {
    AudioUnit _au; frost::live::Ticket _ticket; AUEventListenerRef _listener; NSTimer *_timer; double _last;
    float _value[kSbNumParams]; SbLook _look; int _sound, _dragging, _downKey; CGFloat _dragFromY; float _dragFromValue;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
FROST_INK_SWEEP_ASKS   // the word sweeps' counters, for the host test (kit/view_ink.h)
@end

@implementation SB_VIEW
- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, sbv::kWide, sbv::kTall)])) return nil;
    _au = au; _ticket = frost::live::ticket(au); _listener = nullptr; _sound = 0; _dragging = -1; _downKey = -1;
    memset(&_look, 0, sizeof _look); _look.pitchKey = -1;
    for (int p = 0; p < kSbNumParams; p++) _value[p] = kSbParams[p].def;
    frost::liveview::add(self);
    [self readPlugin];
    return self;
}
- (void)auGone:(void *)gone { frost::liveview::auGone(gone, _ticket, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (void)viewWillMoveToWindow:(NSWindow *)next { frost::liveview::willMoveToWindow(next, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
FROST_INK_SWEEP_ANSWERS

// what the plugin says now; YES if anything the window shows has changed
- (BOOL)readPlugin {
    AudioUnit au = _au; if (!au) return NO;
    BOOL changed = NO;
    frost::live::with(_ticket, [&] {
        SbLook fresh; UInt32 size = sizeof fresh;
        if (AudioUnitGetProperty(au, kSbLookProperty, kAudioUnitScope_Global, 0, &fresh, &size) == noErr && memcmp(&fresh, &_look, sizeof fresh) != 0) { _look = fresh; changed = YES; }
        UInt32 place = 0; size = sizeof place;
        if (AudioUnitGetProperty(au, kSbSoundProperty, kAudioUnitScope_Global, 0, &place, &size) == noErr && place < (UInt32)fsyn::kNumSounds && (int)place != _sound) { _sound = (int)place; changed = YES; }
        for (int p = 0; p < kSbNumParams; p++) {
            AudioUnitParameterValue v = 0;
            if (AudioUnitGetParameter(au, p, kAudioUnitScope_Global, 0, &v) == noErr && v != _value[p]) { _value[p] = v; changed = YES; }
        }
    });
    return changed;
}
- (void)tick { if ([self readPlugin]) [self setNeedsDisplay:YES]; }
- (CGFloat)plateClearance { return sbv::plateTop() - CGRectGetMaxY(sbv::startBox(kSbNumStarts - 1)); }   // for tools/hosttest
- (void)setKnob:(int)p to:(float)v {
    const SbParamSpec &spec = kSbParams[p];
    _value[p] = std::min(spec.max, std::max(spec.min, v));
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, _value[p]);
    [self setNeedsDisplay:YES];
}
- (void)playKey:(int)key velocity:(int)vel {
    AudioUnit au = _au; if (!au || key < 0) return;
    frost::live::with(_ticket, [&] { MusicDeviceMIDIEvent(au, vel > 0 ? 0x90 : 0x80, (UInt32)key, (UInt32)vel, 0); });
}
- (void)chooseSound:(int)i {
    AudioUnit au = _au; UInt32 place = (UInt32)i;
    if (au) frost::live::with(_ticket, [&] { AudioUnitSetProperty(au, kSbSoundProperty, kAudioUnitScope_Global, 0, &place, sizeof place); });
    _sound = i; [self setNeedsDisplay:YES];
}

- (void)mouseDown:(NSEvent *)e {
    using namespace sbv;
    const CGPoint at = [self convertPoint:e.locationInWindow fromView:nil];
    for (int g = 0; g < 3; g++) for (int i = 0; i < 4; i++) {
        const CGPoint c = knobAt(g, i); const int p = kGroups[g].knobs[i];
        if (std::hypot(at.x - c.x, at.y - c.y) > kKnobR + 7) continue;
        if (e.clickCount >= 2) { [self setKnob:p to:kSbParams[p].def]; return; }
        _dragging = p; _dragFromY = at.y; _dragFromValue = _value[p];
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, true);
        return;
    }
    for (int i = 0; i < fsyn::kNumSounds; i++) if (CGRectContainsPoint(cardBox(i), at)) { [self chooseSound:i]; return; }
    for (int i = 0; i < kSbNumStarts; i++) if (CGRectContainsPoint(startBox(i), at)) {   // a starting point: every knob to where it says
        for (int p = 0; p < kSbNumParams; p++) {
            frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, true);
            [self setKnob:p to:sbStartValue(kSbStarts[i], p)];
            frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, false);
        }
        return;
    }
    _downKey = keyAt(at);
    if (_downKey >= 0) {   // lower on the key is harder, as on a real one's far end
        const CGRect k = keyRect(_downKey); const double depth = std::min(1.0, std::max(0.0, (at.y - k.origin.y) / k.size.height));
        [self playKey:_downKey velocity:(int)std::lround(45 + 82 * depth)];
    }
}
- (void)mouseDragged:(NSEvent *)e {
    using namespace sbv;
    const CGPoint at = [self convertPoint:e.locationInWindow fromView:nil];
    if (_dragging >= 0) {
        const SbParamSpec &spec = kSbParams[_dragging];
        [self setKnob:_dragging to:_dragFromValue + (float)((_dragFromY - at.y) / 180.0) * (spec.max - spec.min)];
        return;
    }
    if (_downKey < 0) return;
    const int under = keyAt(at);
    if (under == _downKey) return;
    // slid to another key: the new one goes down before the old comes up, so a held slide is a smooth run (Glide)
    if (under >= 0) [self playKey:under velocity:100];
    [self playKey:_downKey velocity:0];
    _downKey = under;
}
- (void)mouseUp:(NSEvent *)e {
    if (_dragging >= 0) frost::liveview::gesture(_au, _listener, (__bridge void *)self, _dragging, false);
    if (_downKey >= 0) [self playKey:_downKey velocity:0];
    _dragging = -1; _downKey = -1;
}

- (void)drawScope:(const fsyn::Sound &)s {
    using namespace sbv;
    fillRound(kScope, 8, rgb(kWell)); strokeRound(CGRectInset(kScope, 0.5, 0.5), 8, rgb(kRule), 1);
    const CGFloat floorY = CGRectGetMaxY(kScope) - 30, topY = kScope.origin.y + 62;
    line(@"WHAT IT IS MADE OF", CGPointMake(kScope.origin.x + 16, kScope.origin.y + 20), slab(18, true), rgb(kWhite), 260, -1);
    for (double hz : {100.0, 1000.0, 10000.0}) {
        [rgb(kRule) setFill]; NSRectFill(CGRectMake(xAt(hz), topY, 1, floorY - topY));
        line(hz < 500 ? @"100 Hz" : hz < 5000 ? @"1 kHz" : @"10 kHz", CGPointMake(xAt(hz) + (hz > 5000 ? -6 : 6), floorY + 15), slab(13, false), rgb(kSilver), 70, hz > 5000 ? 1 : -1);
    }
    // where the pitch and the filter are: a sounding note's own, else the sound at rest on the B-flat it was measured on
    const bool playing = _look.level > 0.01f && _look.pitchKey >= 0;
    const double key = playing ? _look.pitchKey : fsyn::kTrackKey, noteHz = 440 * std::pow(2.0, (key - 69 + _value[kSbTune] / 100) / 12);
    const double rest = fsyn::restOf(s, _value[kSbCutoff]), open = fsyn::openOf(s, _value[kSbCutoff], _value[kSbSweep]);
    const double fc = playing && _look.cutoffHz > 1 ? _look.cutoffHz : rest * std::pow(2.0, s.follow * (key - fsyn::kTrackKey) / 12), res = fsyn::peakOf(s, _value[kSbPeak]);
    const double span = floorY - topY - 4;   // the floor is -48 dB, 0 dB sits 70% of the way up, and a whistling peak (+20 dB) still fits under the top
    auto yOf = [&](double db) { return floorY - span * std::min(1.0, std::max(0.0, (db + 48) / 48 * 0.70)); };
    // the bars: the lower oscillator's harmonics (hollow), then the note's own (solid). A sawtooth's harmonic n is 1/n.
    const double underDb = s.underDb + _value[kSbUnder], weightHz = std::max(8.0, (double)s.thinHz * (1 - _value[kSbWeight]));
    auto thin = [&](double hz) { const double r = weightHz / hz; return -10 * std::log10(1 + r * r * r * r * r * r * r * r); };
    for (int pass = 0; pass < 2; pass++) {
        const double base = pass == 0 ? noteHz / 2 : noteHz, level = pass == 0 ? underDb : 0;
        if (pass == 0 && underDb < -40) continue;
        for (int n = 1; n * base < kScaleHi; n++) {
            const double hz = n * base; if (hz < kScaleLo) continue;
            const double db = level - 20 * std::log10((double)n) + filterDb(hz, fc, res) + thin(hz);
            const CGFloat x = xAt(hz), y = yOf(db); if (y > floorY - 1.5) continue;
            const CGRect bar = CGRectMake(x - (pass ? 2.5 : 2), y, pass ? 5 : 4, floorY - y);
            if (pass) { [rgb(kWhite) setFill]; NSRectFill(bar); }
            else { [rgb(kWell) setFill]; NSRectFill(bar); [rgb(kSilver) setStroke]; NSBezierPath *b = [NSBezierPath bezierPathWithRect:CGRectInset(bar, 0.5, 0.5)]; b.lineWidth = 1; [b stroke]; }
        }
    }
    // the filter's curve over them
    NSBezierPath *curve = [NSBezierPath bezierPath]; bool first = true;
    for (CGFloat x = xAt(kScaleLo); x <= xAt(kScaleHi); x += 2) {
        const double hz = kScaleLo * std::pow(kScaleHi / kScaleLo, (x - xAt(kScaleLo)) / (xAt(kScaleHi) - xAt(kScaleLo)));
        const double db = filterDb(hz, fc, res);
        if (db < -48) break;   // the curve ends where it meets the floor
        const NSPoint p = NSMakePoint(x, yOf(db));
        first ? [curve moveToPoint:p] : [curve lineToPoint:p]; first = false;
    }
    [rgb(kWhite, 0.9) setStroke]; curve.lineWidth = 2.5; [curve stroke];
    line([NSString stringWithFormat:@"filter at %.0f Hz", fc], CGPointMake(CGRectGetMaxX(kScope) - 16, kScope.origin.y + 20), slab(16, true), rgb(kWhite), 220, 1);
    // REST and OPEN: a word over a tick, on a row of their own above the picture (never in the row of the scale's numbers)
    const double follow = std::pow(2.0, s.follow * (key - fsyn::kTrackKey) / 12);
    const CGFloat restX = xAt(rest * follow), openX = std::max(restX + 56, std::min(xAt(open * follow), CGRectGetMaxX(kScope) - 34)), marksY = kScope.origin.y + 44;
    [rgb(kSilver) setFill]; NSRectFill(CGRectMake(restX - 1, marksY + 9, 2, topY - marksY - 9)); NSRectFill(CGRectMake(openX - 1, marksY + 9, 2, topY - marksY - 9));
    line(@"REST", CGPointMake(restX, marksY), slab(13, true), rgb(kSilver), 50);
    line(@"OPEN", CGPointMake(openX, marksY), slab(13, true), rgb(kSilver), 50);
    // the key to the bars, under the title's row at the picture's left, clear of both marks
    const CGFloat legendY = floorY + 15, legendX = xAt(180);
    [rgb(kWhite) setFill]; NSRectFill(CGRectMake(legendX, legendY - 6, 5, 12));
    line(@"the note", CGPointMake(legendX + 10, legendY), slab(13, false), rgb(kSilver), 70, -1);
    [rgb(kSilver) setStroke]; NSBezierPath *hollow = [NSBezierPath bezierPathWithRect:CGRectMake(legendX + 88.5, legendY - 5.5, 4, 11)]; hollow.lineWidth = 1; [hollow stroke];
    line(@"an octave under", CGPointMake(legendX + 98, legendY), slab(13, false), rgb(kSilver), 120, -1);
#ifdef SB_TEXT_CONTROL   // the overlap sweep's failing control: a word printed on top of the scale's "1 kHz"
    line(@"OPEN", CGPointMake(xAt(1000) + 24, floorY + 15), slab(13, true), rgb(kSilver), 50);
#endif
}

- (void)drawRect:(NSRect)dirty {
    using namespace sbv;
    inkBeginPass();
    const fsyn::Sound &s = fsyn::kSounds[_sound];
    // the silver cheeks and the black panel between them
    shade(self.bounds, kPanelTop, kPanelFoot);
    for (CGFloat x : {(CGFloat)0, kWide - kCheek}) {
        [[[NSGradient alloc] initWithStartingColor:rgb(kCheekLight) endingColor:rgb(kCheekDark)] drawInRect:CGRectMake(x, 0, kCheek, kTall) angle:0];
        [rgb(kCheekDark, 0.6) setFill]; for (CGFloat y = 14; y < kTall; y += 37) NSRectFill(CGRectMake(x + 3, y, kCheek - 6, 1));   // the brushing
    }
    // ---- the sounds
    fillRound(kSounds, 8, rgb(kWell)); strokeRound(CGRectInset(kSounds, 0.5, 0.5), 8, rgb(kRule), 1);
    line(@"SOUNDS", CGPointMake(kSounds.origin.x + 14, kSounds.origin.y + 24), slab(20, true), rgb(kWhite), 130, -1);
    for (int i = 0; i < fsyn::kNumSounds; i++) {
        const CGRect c = cardBox(i); const bool chosen = i == _sound; const fsyn::Sound &row = fsyn::kSounds[i];
        fillRound(c, 6, rgb(chosen ? kChosen : kIdle));
        // the chosen sound: a light frame AND a filled square, the others an empty square (the starting points' own marks;
        // a "PLAYING" plate beside the name left a long name, "Maybe Your Baby", 90 px and printed on it)
        if (chosen) strokeRound(CGRectInset(c, 1.5, 1.5), 6, rgb(kWhite), 3);
        { const CGRect box = CGRectMake(CGRectGetMaxX(c) - 22, c.origin.y + 9, 10, 10);
          if (chosen) { [rgb(kWhite) setFill]; NSRectFill(box); } else { [rgb(kDimInk) setStroke]; NSBezierPath *o = [NSBezierPath bezierPathWithRect:CGRectInset(box, 0.5, 0.5)]; o.lineWidth = 1; [o stroke]; } }
        line(@(row.name), CGPointMake(c.origin.x + 10, c.origin.y + 15), slab(16, true), rgb(kWhite), c.size.width - 40, -1);
        line(@(row.about), CGPointMake(c.origin.x + 10, c.origin.y + 32), slab(13, false), rgb(kSilver), c.size.width - 20, -1);
    }
    // the starting points: the one the knobs stand on now has a light frame AND a filled square; the others an empty square
    line(@"STARTING POINTS", CGPointMake(kSounds.origin.x + 14, startsTop() - 14), slab(14, true), rgb(kSilver), kSounds.size.width - 28, -1);
    for (int i = 0; i < kSbNumStarts; i++) {
        const CGRect b = startBox(i); bool on = true;
        for (int p = 0; p < kSbNumParams; p++) on = on && std::fabs(_value[p] - sbStartValue(kSbStarts[i], p)) < 1e-4f * (kSbParams[p].max - kSbParams[p].min);
        fillRound(b, 5, rgb(on ? kChosen : kIdle));
        if (on) strokeRound(CGRectInset(b, 1, 1), 5, rgb(kWhite), 2);
        const CGRect box = CGRectMake(b.origin.x + 9, CGRectGetMidY(b) - 5, 10, 10);
        if (on) { [rgb(kWhite) setFill]; NSRectFill(box); } else { [rgb(kDimInk) setStroke]; NSBezierPath *o = [NSBezierPath bezierPathWithRect:CGRectInset(box, 0.5, 0.5)]; o.lineWidth = 1; [o stroke]; }
        line(@(kSbStarts[i].name), CGPointMake(b.origin.x + 27, CGRectGetMidY(b) + 2), slab(14, on), rgb(on ? kWhite : kSilver), b.size.width - 34, -1);
    }
    line(@"FROST", CGPointMake(CGRectGetMidX(kSounds), CGRectGetMaxY(kSounds) - 30), slab(22, true), rgb(kWhite), 180);
    line(@"SYNTH BASS", CGPointMake(CGRectGetMidX(kSounds), CGRectGetMaxY(kSounds) - 10), slab(13, true), rgb(kSilver), 180);
    // ---- the picture
    [self drawScope:s];
    // ---- the knobs, in their three groups
    for (int g = 0; g < 3; g++) {
        const CGRect box = groupBox(g);
        strokeRound(CGRectInset(box, 0.5, 0.5), 8, rgb(kRule), 1);
        line(@(kGroups[g].title), CGPointMake(box.origin.x + 12, box.origin.y + 18), slab(15, true), rgb(kSilver), box.size.width - 24, -1);
        for (int i = 0; i < 4; i++) {
            const int p = kGroups[g].knobs[i]; const CGPoint c = knobAt(g, i); const SbParamSpec &spec = kSbParams[p]; const CGFloat cell = box.size.width / 4 - 4;
            line([@(spec.name) uppercaseString], CGPointMake(c.x, c.y - 37), slab(13, true), rgb(kWhite), cell);
            const CGRect cap = CGRectMake(c.x - kKnobR, c.y - kKnobR, 2 * kKnobR, 2 * kKnobR);
            [rgb(kInk) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectInset(cap, -3, -3)] fill];
            [[[NSGradient alloc] initWithStartingColor:rgb(kCap) endingColor:rgb(kCapDark)] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:cap] angle:90];
            const double turn = (-135 + 270 * (_value[p] - spec.min) / (spec.max - spec.min)) * M_PI / 180;
            NSBezierPath *mark = [NSBezierPath bezierPath]; mark.lineWidth = 4; mark.lineCapStyle = NSLineCapStyleRound;
            [mark moveToPoint:NSMakePoint(c.x + 6 * std::sin(turn), c.y - 6 * std::cos(turn))];
            [mark lineToPoint:NSMakePoint(c.x + (kKnobR - 4) * std::sin(turn), c.y - (kKnobR - 4) * std::cos(turn))];
            [rgb(kInk) setStroke]; [mark stroke];
            line(says(p, _value[p], s), CGPointMake(c.x, c.y + 38), slab(13, false), rgb(kWhite), cell);
        }
    }
    // ---- the keys
    fillRound(CGRectInset(kBoard, -6, -6), 5, rgb(kInk));
    const int sounding = _look.level > 0.01f ? (int)std::lround(_look.pitchKey) : -1;
    for (int layer = 0; layer < 2; layer++) for (int k = kKeyLo; k <= kKeyHi; k++) {
        if (isBlack(k) != (layer == 1)) continue;
        const CGRect r = keyRect(k); const float lit = std::min(1.0f, _look.key[k] * 3 + (k == sounding ? 0.6f : 0));
        [[rgb(layer ? kKeyBlack : kKeyWhite) blendedColorWithFraction:(layer && lit > 0.05f ? 1.0f : lit) ofColor:rgb(0xFFFFFF)] setFill];
        NSRectFill(layer ? r : CGRectInset(r, 0.75, 0));
        if (lit > 0.05f) {   // a sounding key: a dark dot on its white fill, and on a black key a thick dark frame too, so it never reads as a missing key
            if (layer) strokeRound(CGRectInset(r, 1.5, 1.5), 2, rgb(kInk), 3);
            [rgb(kInk) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(CGRectGetMidX(r) - 5, layer ? CGRectGetMaxY(r) - 20 : CGRectGetMaxY(r) - 36, 10, 10)] fill];
        }
        if (!layer && k % 12 == 0) line([NSString stringWithFormat:@"C%d", k / 12 - 1], CGPointMake(CGRectGetMidX(r), CGRectGetMaxY(r) - 11), slab(13, false), rgb(0x50555C), r.size.width + 8);
    }
    inkEndPass();
}
@end

@interface SB_FACTORY : NSObject <AUCocoaUIBase>
@end
@implementation SB_FACTORY
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Synth Bass"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[SB_VIEW alloc] initWithAU:au]); }
@end
