// FROST STRINGS's own window, drawn in code: carved stone slabs standing in the grey stone world of Creed's "One Last
// Breath" video, his pick on 2026-11-25 ("Yes, rebuild it" to concepts/4, a picture made from words). The stone is baked
// once (au/stone.h); the world between the slabs is that concept's own middle, cut free of its slabs (au/res/vista.png).
// Grey stone, never sepia or brown (he reads those as yellow). He is colour-blind, so every state is told by lightness AND
// shape, never by hue. Words on bare stone are cut into it: dark ink with a light lip under them.
//   left    SOUNDS (one card a row of src/sounds.hpp) and STARTING POINTS (au/fs_params.h): the chosen one is a pale plate
//           raised, with an ink frame, a filled ink square and dark words; the rest are bare stone with an empty square
//   middle  the stone world
//   right   THE SECTION, seen from above, in a well sunk into its slab: one seat a player, where the Width knob puts them. A player
//           bowing is a FILLED seat with its bow drawn across it; a silent one is a ring. The desk an octave up (the Octave
//           knob) sits in a row behind as SQUARES, so the two desks are told apart by shape; with that row empty, its key is
//           dimmed. Under it, thirteen knobs on three slabs: drag up and down, double-click puts one back. Each reading
//           sits in a light inset beside its knob ("cents", never the cent sign)
//   bottom  the keys C2 to C8 (the engine's range) in a stone frame: a sounding key turns white AND carries a dark dot;
//           click to play, lower on a key plays harder, slide across them for a legato run
// Every word is 13 pt or more and fits; the lettering and both word sweeps are the suite kit's (kit/view_ink.h).
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "fs_params.h"
#include "stone.h"
#include "../src/strings.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include "../../FrostSuite/kit/window_size.h"
#include "../../FrostSuite/kit/view_ink.h"
#include <cstring>

#define FS_VIEW FrostStringsView_1
#define FS_FACTORY FrostStringsViewFactory_1

namespace fsv {
constexpr CGFloat kW = 1200, kH = 588, kM = 16;
const CGRect kLeft = {{kM, kM}, {220, 424}};                 // the sounds' slab
const CGRect kVista = {{230, 0}, {376, 458}};                // the stone world, under the slabs' edges
constexpr CGFloat kRightX = 600, kRightW = kW - kM - kRightX;  // 584
const CGRect kStage = {{kRightX, kM}, {kRightW, 160}};       // THE SECTION's slab
const CGRect kWell = {{kRightX + 10, kM + 34}, {kRightW - 20, 116}};   // ... and the well sunk into it
constexpr CGFloat kGroupsTop = 188, kGroupsTall = 252, kGroupGap = 10, kGroupPad = 8, kColW = 127.5, kColGap = 6, kKnobR = 17;
const CGRect kKeysSlab = {{kM, 452}, {kW - 2 * kM, 128}};
const CGRect kKeys = {{kM + 12, 462}, {kW - 2 * kM - 24, 108}};
// the knobs' three slabs, left to right: PLAYERS and THE BOW one column of four, BODY, ROOM AND OUT two columns
struct Group { const char *title; int n, cols; CGFloat rowStep; int knob[5]; };
const Group kGroups[3] = {
    {"PLAYERS", 4, 1, 50, {kFsSection, kFsSpread, kFsVibrato, kFsOctave}},
    {"THE BOW", 4, 1, 50, {kFsAttack, kFsRelease, kFsBow, kFsBright}},
    {"BODY, ROOM AND OUT", 5, 2, 50, {kFsBody, kFsWidth, kFsRoom, kFsTune, kFsVolume}},   // (on the same row lines as the slabs beside it; Volume under Room on the last line, as in the concept)
};
inline CGRect groupRect(int g) {
    CGFloat x = kRightX; for (int i = 0; i < g; i++) x += 2 * kGroupPad + kGroups[i].cols * kColW + (kGroups[i].cols - 1) * kColGap + kGroupGap;
    return CGRectMake(x, kGroupsTop, 2 * kGroupPad + kGroups[g].cols * kColW + (kGroups[g].cols - 1) * kColGap, kGroupsTall);
}
inline CGFloat colX(int g, int i) { return groupRect(g).origin.x + kGroupPad + (i % kGroups[g].cols) * (kColW + kColGap); }
// every slab's rows on the same lines, 50 apart; OUT's Volume under Room on the fourth, the third left empty
inline CGPoint knobCentre(int g, int i) {
    return CGPointMake(colX(g, i) + 6 + kKnobR, kGroupsTop + 61 + (g == 2 && i == 4 ? 3 : i / kGroups[g].cols) * kGroups[g].rowStep);
}
constexpr CGFloat kWordsIn = 6 + 2 * kKnobR + 8, kWordsWide = kColW - kWordsIn - 2;   // a knob's name and reading, right of it
inline CGRect readingBox(CGPoint c, bool twoLines) { return CGRectMake(c.x - kKnobR - 6 + kWordsIn, c.y + 1, kWordsWide, twoLines ? 35 : 19); }
constexpr CGFloat kCardTall = 52, kRowTall = 36;
inline CGRect soundCard(int i) { return CGRectMake(kLeft.origin.x + 10, kLeft.origin.y + 42 + i * kCardTall, kLeft.size.width - 20, kCardTall - 8); }
inline CGFloat startsY() { return kLeft.origin.y + 42 + fstr::kNumSounds * kCardTall + 26; }
inline CGRect startRow(int i) { return CGRectMake(kLeft.origin.x + 10, startsY() + i * kRowTall, kLeft.size.width - 20, kRowTall - 4); }
// colours: lightness carries every state (no cream, no brown: they read to him as yellow)
constexpr int kWhite = 0xF6F9FC, kSilver = 0xB4BCC6, kDim = 0x6E757E, kInk = 0x090A0C, kCarve = 0x18191B, kIce = 0xCFE6F3,
              kCapHi = 0xC9CDD1, kCapLo = 0x6E7277, kInset = 0xE6E9EC, kPlate = 0x1C1F23, kKeyW = 0xDDE0E3, kKeyWLow = 0xC9CCD0, kKeyB = 0x26272A;
// the keyboard: the engine's own range
constexpr int kLo = fstr::kLowKey, kHi = fstr::kHighKey;
inline bool black(int k) { switch (k % 12) { case 1: case 3: case 6: case 8: case 10: return true; default: return false; } }
inline int whitesUpTo(int k) { int n = 0; for (int j = kLo; j < k; j++) n += black(j) ? 0 : 1; return n; }
inline CGFloat whiteWide() { return kKeys.size.width / whitesUpTo(kHi + 1); }
inline CGRect keyBox(int k) {
    const CGFloat w = whiteWide(), x = kKeys.origin.x + whitesUpTo(k) * w;
    return black(k) ? CGRectMake(x - 0.3 * w, kKeys.origin.y, 0.6 * w, 0.62 * kKeys.size.height) : CGRectMake(x, kKeys.origin.y, w, kKeys.size.height);
}
inline int keyUnder(CGPoint p) {
    int found = -1;
    for (int pass = 0; pass < 2 && found < 0; pass++)   // black keys first: they lie over the white ones
        for (int k = kLo; k <= kHi; k++) if (black(k) == (pass == 0) && CGRectContainsPoint(keyBox(k), p)) { found = k; break; }
    return found;
}
// the number beside a knob, on this sound
inline NSString *reading(int p, float v, const fstr::Sound &s) {
    if (p == kFsSection) { const int n = fstr::playersOf(s.players, v); return n == 1 ? @"1 player" : [NSString stringWithFormat:@"%d players", n]; }
    if (p == kFsSpread) return [NSString stringWithFormat:@"%.0f cents", s.spreadCents * v];
    if (p == kFsVibrato) return v < 0.01f ? @"none" : [NSString stringWithFormat:@"%.0f cents", s.vibCents * v];
    if (p == kFsOctave) return v <= fstr::kOctaveOff + 0.5f ? @"none" : v >= -0.5f ? @"full" : [NSString stringWithFormat:@"%.0f dB", v];
    if (p == kFsAttack) return [NSString stringWithFormat:@"%.0f ms", s.onSoftMs * fstr::timesOf(v, -3, 3)];
    if (p == kFsRelease) return [NSString stringWithFormat:@"%.0f ms", s.offMs * fstr::timesOf(v, -2, 4)];
    if (p == kFsBright) return [NSString stringWithFormat:@"%.1f kHz", fstr::toneHz(s, v, 1, fstr::kTrackKey) / 1000];
    if (p == kFsTune) return std::fabs(v) < 0.5f ? @"in tune" : [NSString stringWithFormat:@"%+.0f cents", v];
    if (p == kFsVolume) return [NSString stringWithFormat:@"%+.0f dB", v];
    return [NSString stringWithFormat:@"%.0f%%", v * 100];
}
// words cut into bare stone: dark, with a light lip under them (a shadow, never a second copy of the words, which the
// overlap sweep would rightly count as words on words)
inline void carved(NSString *s, CGPoint p, NSFont *f, CGFloat width, int align = 0) {
    [NSGraphicsContext saveGraphicsState];
    NSShadow *lip = [NSShadow new]; lip.shadowColor = [NSColor colorWithWhite:1 alpha:0.42]; lip.shadowOffset = NSMakeSize(0, -1); lip.shadowBlurRadius = 0.5;
    [lip set]; line(s, p, f, rgb(kCarve), width, align);
    [NSGraphicsContext restoreGraphicsState];
}
// a sunk box cut into the stone (a knob's reading: light stone, as the concept has them), shadowed along its top and left
// edges inside, its bottom lip lit
inline void sunk(CGRect r, CGFloat radius, NSColor *fill) {
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
    [fill setFill]; [path fill];
    [NSGraphicsContext saveGraphicsState]; [path addClip];
    NSBezierPath *edge = [NSBezierPath bezierPathWithRoundedRect:CGRectOffset(r, 1.5, 1.5) xRadius:radius yRadius:radius]; edge.lineWidth = 3;
    [[NSColor colorWithWhite:0 alpha:0.55] setStroke]; [edge stroke];
    [NSGraphicsContext restoreGraphicsState];
    NSBezierPath *lip = [NSBezierPath bezierPath]; lip.lineWidth = 1;   // the stone's lit lip along the bottom
    [lip moveToPoint:NSMakePoint(r.origin.x + radius, CGRectGetMaxY(r) + 0.5)]; [lip lineToPoint:NSMakePoint(CGRectGetMaxX(r) - radius, CGRectGetMaxY(r) + 0.5)];
    [[NSColor colorWithWhite:1 alpha:0.35] setStroke]; [lip stroke];
}
// the chosen sound or starting point, as in the concept: a pale stone plate raised off the slab (a soft shadow under it),
// framed in thick ink, its square filled and its words in dark ink; an unchosen one is bare stone. Told apart by
// lightness, a frame and a filled square, never by hue
inline void raisedPlate(CGRect r, CGFloat radius, CGFloat frame) {
    [NSGraphicsContext saveGraphicsState];
    NSShadow *sh = [NSShadow new]; sh.shadowColor = [NSColor colorWithWhite:0 alpha:0.5]; sh.shadowOffset = NSMakeSize(2, -3); sh.shadowBlurRadius = 4; [sh set];
    fillRound(r, radius, rgb(kInset, 0.94));
    [NSGraphicsContext restoreGraphicsState];
    strokeRound(CGRectInset(r, frame / 2, frame / 2), radius, rgb(kCarve), frame);
}
// an unchosen sound or starting point: an empty square cut in ink (the chosen one's is filled ink); NSFrameRect would
// have drawn it in the fill colour, which once left it invisible
inline void emptySquare(CGRect box) {
    NSBezierPath *q = [NSBezierPath bezierPathWithRect:CGRectInset(box, 0.75, 0.75)]; q.lineWidth = 1.5;
    [rgb(kCarve) setStroke]; [q stroke];
}
// everything drawn over the stone that a crack must not run through: every word, square, plate, knob and box, the well
// and the keys (the plates and boxes are see-through, so a crack under them would show)
inline std::vector<CGRect> keepClear() {
    std::vector<CGRect> k;
    k.push_back(CGRectMake(CGRectGetMidX(kLeft) - 65, kLeft.origin.y + 10, 130, 28));                       // SOUNDS
    for (int i = 0; i < fstr::kNumSounds; i++) k.push_back(soundCard(i));
    k.push_back(CGRectMake(kLeft.origin.x + 12, startsY() - 22, kLeft.size.width - 24, 20));                // STARTING POINTS
    for (int i = 0; i < kFsNumStarts; i++) k.push_back(startRow(i));
    k.push_back(CGRectMake(CGRectGetMidX(kLeft) - 80, CGRectGetMaxY(kLeft) - 64, 160, 56));                 // FROST STRINGS
    k.push_back(CGRectMake(CGRectGetMidX(kStage) - 110, kStage.origin.y + 5, 220, 27));                     // THE SECTION
    k.push_back(kWell);
    for (int g = 0; g < 3; g++) {
        const CGRect r = groupRect(g);
        k.push_back(CGRectMake(r.origin.x + 8, r.origin.y + 8, r.size.width - 16, 24));                     // its title
        for (int i = 0; i < kGroups[g].n; i++) {
            const CGPoint c = knobCentre(g, i);
            k.push_back(CGRectMake(c.x - kKnobR - 4, c.y - kKnobR - 4, 2 * kKnobR + 10, 2 * kKnobR + 10));  // the knob, its shadow
            const CGRect box = readingBox(c, true);
            k.push_back(CGRectMake(box.origin.x, c.y - 20, box.size.width, CGRectGetMaxY(box) - (c.y - 20)));  // its name and reading
        }
    }
    k.push_back(CGRectInset(kKeys, -4, -4));
    return k;
}
inline std::vector<fstone::Slab> slabs() {
    std::vector<fstone::Slab> s = {{kLeft, 3, 1}, {kStage, 3, 2}, {kKeysSlab, 3, 6}};   // few cracks, as in the concept
    for (int g = 0; g < 3; g++) s.push_back({groupRect(g), 2 + (g == 2), (uint32_t)(3 + g)});
    return s;
}
const std::vector<fstone::Well> kWells = {{kWell, 0.12f}};   // a shallow sink in the same light stone, as in the concept: never a dark screen
// the stone behind everything, baked once (the same for every window: it is seeded)
inline NSImage *stoneOf(NSBundle *bundle, int &vistaWide) {
    static NSImage *baked = nil; static int wide = 0;
    if (!baked) {
        NSImage *pic = [bundle imageForResource:@"vista"];
        CGImageRef vista = pic ? [pic CGImageForProposedRect:nullptr context:nil hints:nil] : nullptr;
        wide = vista ? (int)CGImageGetWidth(vista) : 0;
#ifdef FS_CRACK_CONTROL   // the crack check's failing control: cracks free to run through everything
        baked = fstone::bake(CGSizeMake(kW, kH), 2, slabs(), kWells, {}, vista, kVista);
#else
        baked = fstone::bake(CGSizeMake(kW, kH), 2, slabs(), kWells, keepClear(), vista, kVista);
#endif
    }
    vistaWide = wide;
    return baked;
}
// the crack check (for the host test): the stone baked with and without its cracks, and the pixels that differ inside
// anything kept clear. 0 = no crack runs through a word, box, plate or knob
inline long crackInkInWords() {
#ifdef FS_CRACK_CONTROL
    const std::vector<CGRect> clear;
#else
    const std::vector<CGRect> clear = keepClear();
#endif
    CGImageRef with = fstone::bakeImage(CGSizeMake(kW, kH), 2, slabs(), kWells, clear, nullptr, CGRectZero, true);
    CGImageRef without = fstone::bakeImage(CGSizeMake(kW, kH), 2, slabs(), kWells, clear, nullptr, CGRectZero, false);
    const long n = fstone::differIn(with, without, 2, keepClear());
    CGImageRelease(with); CGImageRelease(without);
    return n;
}
}

@interface FS_VIEW : NSView {
    AudioUnit _au; frost::live::Ticket _ticket; AUEventListenerRef _listener; NSTimer *_timer; double _last;
    float _knob[kFsNumParams]; FsLook _look; int _sound, _held, _key, _bowingSeats, _vistaWide; CGRect _seatInk; CGFloat _fromY; float _fromValue;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
-(int)bowingSeats;   // how many seats the last picture drew bowing (for the host test)
-(long)crackInkInWords;   // pixels of crack inside a word, box, plate or knob: 0 (for the host test)
-(NSRect)seatInk;     // the box the last picture's seats and bows were drawn in (for the host test)
-(int)vistaWide;     // the stone world's picture, in pixels across: 0 when the bundle lost it (for the host test)
FROST_INK_SWEEP_ASKS   // the word sweeps' counters, for the host test (kit/view_ink.h)
@end

@implementation FS_VIEW
- (instancetype)initWithAU:(AudioUnit)au {
    self = [super initWithFrame:NSMakeRect(0, 0, fsv::kW, fsv::kH)];
    if (!self) return nil;
    _au = au; _ticket = frost::live::ticket(au); _listener = nullptr; _sound = 0; _held = -1; _key = -1; _vistaWide = 0;
    std::memset(&_look, 0, sizeof _look);
    for (int p = 0; p < kFsNumParams; p++) _knob[p] = kFsParams[p].def;
    frost::liveview::add(self);
    [self pull];
    return self;
}
- (void)auGone:(void *)gone { frost::liveview::auGone(gone, _ticket, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
FROST_INK_SWEEP_ANSWERS
-(int)bowingSeats { return _bowingSeats; }
-(int)vistaWide { return _vistaWide; }
-(NSRect)seatInk { return _seatInk; }
-(long)crackInkInWords { return fsv::crackInkInWords(); }

// read the plugin: the look, the chosen sound and every knob; YES when something on screen moved
- (BOOL)pull {
    if (!_au) return NO;
    AudioUnit au = _au; BOOL moved = NO;
    frost::live::with(_ticket, [&] {
        FsLook now; UInt32 n = sizeof now;
        if (AudioUnitGetProperty(au, kFsLookProperty, kAudioUnitScope_Global, 0, &now, &n) == noErr && std::memcmp(&now, &_look, sizeof now)) { _look = now; moved = YES; }
        UInt32 which = 0; n = sizeof which;
        if (AudioUnitGetProperty(au, kFsSoundProperty, kAudioUnitScope_Global, 0, &which, &n) == noErr && which < (UInt32)fstr::kNumSounds && (int)which != _sound) { _sound = (int)which; moved = YES; }
        for (int p = 0; p < kFsNumParams; p++) {
            AudioUnitParameterValue v = 0;
            if (AudioUnitGetParameter(au, p, kAudioUnitScope_Global, 0, &v) != noErr || v == _knob[p]) continue;
            _knob[p] = v; moved = YES;
        }
    });
    return moved;
}
- (void)tick { if ([self pull] || _look.level > 0.01f) [self setNeedsDisplay:YES]; }   // (while it plays, the bows travel)
- (void)turn:(int)p to:(float)v {
    _knob[p] = fstr::held(v, kFsParams[p].min, kFsParams[p].max);
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, _knob[p]);
    [self setNeedsDisplay:YES];
}
- (void)note:(int)k velocity:(int)v {
    if (!_au || k < 0) return;
    AudioUnit au = _au;
    frost::live::with(_ticket, [&] { MusicDeviceMIDIEvent(au, v > 0 ? 0x90 : 0x80, (UInt32)k, (UInt32)v, 0); });
}
- (void)pick:(int)i {
    if (_au) { AudioUnit au = _au; UInt32 which = (UInt32)i; frost::live::with(_ticket, [&] { AudioUnitSetProperty(au, kFsSoundProperty, kAudioUnitScope_Global, 0, &which, sizeof which); }); }
    _sound = i; [self setNeedsDisplay:YES];
}
- (void)start:(int)i {   // a starting point: every knob to where it says, each as one gesture the host can record
    for (int p = 0; p < kFsNumParams; p++) {
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, true);
        [self turn:p to:fsStartValue(kFsStarts[i], p)];
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, false);
    }
}

- (void)mouseDown:(NSEvent *)e {
    using namespace fsv;
    const CGPoint at = [self convertPoint:e.locationInWindow fromView:nil];
    for (int g = 0; g < 3; g++) for (int i = 0; i < kGroups[g].n; i++) {
        const CGPoint c = knobCentre(g, i);
        if (std::hypot(at.x - c.x, at.y - c.y) > kKnobR + 8) continue;
        const int p = kGroups[g].knob[i];
        if (e.clickCount > 1) { [self turn:p to:kFsParams[p].def]; return; }
        _held = p; _fromY = at.y; _fromValue = _knob[p];
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, true);
        return;
    }
    for (int i = 0; i < fstr::kNumSounds; i++) if (CGRectContainsPoint(soundCard(i), at)) { [self pick:i]; return; }
    for (int i = 0; i < kFsNumStarts; i++) if (CGRectContainsPoint(startRow(i), at)) { [self start:i]; return; }
    _key = keyUnder(at);
    if (_key < 0) return;
    const CGRect b = keyBox(_key);
    [self note:_key velocity:(int)std::lround(40 + 87 * fstr::held((float)((at.y - b.origin.y) / b.size.height), 0, 1))];
}
- (void)mouseDragged:(NSEvent *)e {
    const CGPoint at = [self convertPoint:e.locationInWindow fromView:nil];
    if (_held >= 0) {
        const FsParamSpec &spec = kFsParams[_held];
        [self turn:_held to:_fromValue + (float)((_fromY - at.y) / 200.0) * (spec.max - spec.min)];
        return;
    }
    if (_key < 0) return;
    const int now = fsv::keyUnder(at);
    if (now == _key) return;
    if (now >= 0) [self note:now velocity:96];   // the next key goes down before the last comes up: a bowed run, no gap
    [self note:_key velocity:0];
    _key = now;
}
- (void)mouseUp:(NSEvent *)e {
    if (_held >= 0) frost::liveview::gesture(_au, _listener, (__bridge void *)self, _held, false);
    if (_key >= 0) [self note:_key velocity:0];
    _held = -1; _key = -1;
}

// THE SECTION, seen from above, in its well. Seats are placed as the engine places its players: a desk's players spread
// evenly across the Width knob's share of the room (src/strings.hpp noteOn: desk sides 0 and -0.35).
- (void)drawStage:(const fstr::Sound &)s {
    using namespace fsv;
    carved(@"THE SECTION", CGPointMake(CGRectGetMidX(kStage), kStage.origin.y + 18), slab(20, true), 300);
    // a seat is filled and bowing only while the engine has that player sounding (FsLook.desk, the loudest key's desks):
    // the knobs say how many seats there are, the engine which of them are playing. No count in words: the filled seats say it
    const bool bowing = _look.level > 0.01f; _bowingSeats = 0; _seatInk = CGRectNull;
    const int note = fstr::playersOf(s.players, _knob[kFsSection]);
    const bool octave = _knob[kFsOctave] > fstr::kOctaveOff + 0.5f;
    const int up = octave ? fstr::playersOf(s.upPlayers, _knob[kFsSection]) : 0;
    const float wide = fstr::held(s.width * _knob[kFsWidth], 0, 1);
    const CGFloat midX = CGRectGetMidX(kWell), half = kWell.size.width / 2 - 52, frontY = kWell.origin.y + 66, backY = kWell.origin.y + 26;
    // (half: an end seat's bow, 42 at most and sliding 4, stays in the well; the host test holds it there)
    const double sweep = std::sin(CACurrentMediaTime() * 2 * M_PI * 0.7);   // the bows travel while the section plays
    auto seat = [&](int i, int n, float side, CGFloat y, bool square) {
        const bool plays = bowing && i < (int)std::lround(_look.desk[square ? 1 : 0]); if (plays) _bowingSeats++;
        const float place = n > 1 ? 2.0f * i / (n - 1) - 1 : 0;   // -1..1 across the desk
        // a seat is at most 34 across and 0.55 of the step to the next, so a full desk's seats stay apart (a narrow Width
        // stacks them, as the engine stacks the players); a bow reaches 0.42 of the step at most and slides 0.1 of its
        // reach, so neighbouring bows keep apart even sliding towards each other: one bow a player, never one chain
        const CGFloat step = n > 1 ? half * 2 * wide * 0.65 / (n - 1) : 1e9;
        const CGFloat x = midX + half * fstr::held(side + place * wide * 0.65f, -1, 1), size = std::clamp<CGFloat>(0.55 * step, 14, 34);
        const CGFloat reach = std::max<CGFloat>(size / 2 + 4, std::min<CGFloat>(42, 0.42 * step));
        const CGRect r = CGRectMake(x - size / 2, y - size / 2, size, size);
        NSBezierPath *shape = square ? [NSBezierPath bezierPathWithRect:r] : [NSBezierPath bezierPathWithOvalInRect:r];
        if (plays) {   // a bowing player: lit pale, raised out of the stone, its bow across it (a light rod in a dark edge, sliding)
            const CGFloat slide = 0.1 * reach * sweep * (i % 2 ? -1 : 1), rise = std::min<CGFloat>(15, reach * 15 / 42);
            NSBezierPath *bow = [NSBezierPath bezierPath]; bow.lineCapStyle = NSLineCapStyleRound;
            [bow moveToPoint:NSMakePoint(x - reach + slide, y + rise)]; [bow lineToPoint:NSMakePoint(x + reach + slide, y - rise)];
            [[NSColor colorWithWhite:0 alpha:0.6] setStroke]; bow.lineWidth = 6.5; [bow stroke];
            _seatInk = CGRectUnion(_seatInk, CGRectInset(bow.bounds, -3.25, -3.25));   // (its round caps)
            [[rgb(kSilver) blendedColorWithFraction:fstr::held(_look.level * 1.6f, 0, 1) ofColor:rgb(kWhite)] setFill]; [shape fill];
            [rgb(kInk) setStroke]; shape.lineWidth = 2; [shape stroke];
            [rgb(kIce) setStroke]; bow.lineWidth = 3.5; [bow stroke];
        } else {   // a silent seat: an empty socket cut in the stone, dark inside, a dark rim and a light lip on its lower right
            [[NSColor colorWithWhite:0 alpha:0.3] setFill]; [shape fill];
            NSBezierPath *lip = [shape copy]; NSAffineTransform *t = [NSAffineTransform transform]; [t translateXBy:1.3 yBy:1.3]; [lip transformUsingAffineTransform:t];
            [[NSColor colorWithWhite:1 alpha:0.4] setStroke]; lip.lineWidth = 1.5; [lip stroke];
            [[NSColor colorWithWhite:0 alpha:0.85] setStroke]; shape.lineWidth = 2.5; [shape stroke];
        }
        _seatInk = CGRectUnion(_seatInk, CGRectInset(r, -2.6, -2.6));
    };
    for (int i = 0; i < up; i++) seat(i, up, -0.35f * wide, backY, true);
    for (int i = 0; i < note; i++) seat(i, note, 0, frontY, false);
    // the key to it, along the well's bottom; with the octave row empty, its words say "off" and its square is dashed
    const CGFloat keyY = CGRectGetMaxY(kWell) - 14, keyX = kWell.origin.x + 12;
    [rgb(kCarve) setStroke]; { NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:CGRectMake(keyX, keyY - 6, 12, 12)]; o.lineWidth = 2; [o stroke]; }
    carved(@"the note", CGPointMake(keyX + 18, keyY), slab(13, false), 90, -1);
    {
        NSBezierPath *q = [NSBezierPath bezierPathWithRect:CGRectMake(keyX + 112, keyY - 6, 12, 12)]; q.lineWidth = 2;
        if (!octave) { const CGFloat dash[2] = {3, 2.5}; [q setLineDash:dash count:2 phase:0]; }
        [rgb(kCarve) setStroke]; [q stroke];
    }
    carved(octave ? @"an octave up" : @"an octave up: off", CGPointMake(keyX + 130, keyY), slab(13, false), 160, -1);
#ifdef FS_TEXT_CONTROL   // the overlap sweep's failing control: a word printed on top of "the note"
    carved(@"OCTAVE", CGPointMake(keyX + 30, keyY), slab(13, true), 80, -1);
#endif
}

- (void)drawRect:(NSRect)dirty {
    using namespace fsv;
    inkBeginPass();
    const fstr::Sound &s = fstr::kSounds[_sound];
    [stoneOf([NSBundle bundleForClass:[self class]], _vistaWide) drawInRect:self.bounds fromRect:NSZeroRect operation:NSCompositingOperationCopy
                                                                  fraction:1 respectFlipped:YES hints:nil];
    // ---- the sounds and the starting points
    carved(@"SOUNDS", CGPointMake(CGRectGetMidX(kLeft), kLeft.origin.y + 24), slab(22, true), 180);
    for (int i = 0; i < fstr::kNumSounds; i++) {
        const CGRect c = soundCard(i); const bool on = i == _sound;
        const CGRect box = CGRectMake(c.origin.x + 9, c.origin.y + 10, 10, 10);   // (on the left, as the starting points' are)
        if (on) {
            raisedPlate(c, 6, 3);
            [rgb(kCarve) setFill]; NSRectFill(box);
            line(@(fstr::kSounds[i].name), CGPointMake(c.origin.x + 27, c.origin.y + 15), slab(16, true), rgb(kCarve), c.size.width - 37, -1);
            line(@(fstr::kSounds[i].about), CGPointMake(c.origin.x + 10, c.origin.y + 33), slab(13, false), rgb(kPlate), c.size.width - 20, -1);
        } else {
            emptySquare(box);
            carved(@(fstr::kSounds[i].name), CGPointMake(c.origin.x + 27, c.origin.y + 15), slab(16, true), c.size.width - 37, -1);
            carved(@(fstr::kSounds[i].about), CGPointMake(c.origin.x + 10, c.origin.y + 33), slab(13, false), c.size.width - 20, -1);
        }
    }
    carved(@"STARTING POINTS", CGPointMake(kLeft.origin.x + 14, startsY() - 12), slab(15, true), kLeft.size.width - 28, -1);
    for (int i = 0; i < kFsNumStarts; i++) {
        const CGRect b = startRow(i); bool here = true;
        for (int p = 0; p < kFsNumParams && here; p++) here = std::fabs(_knob[p] - fsStartValue(kFsStarts[i], p)) < 1e-4f * (kFsParams[p].max - kFsParams[p].min);
        const CGRect box = CGRectMake(b.origin.x + 9, CGRectGetMidY(b) - 5, 10, 10);
        const CGPoint at = CGPointMake(b.origin.x + 27, CGRectGetMidY(b) + 1);
        if (here) {
            raisedPlate(b, 5, 2.5);
            [rgb(kCarve) setFill]; NSRectFill(box);
            line(@(kFsStarts[i].name), at, slab(15, true), rgb(kCarve), b.size.width - 34, -1);
        } else { emptySquare(box); carved(@(kFsStarts[i].name), at, slab(15, false), b.size.width - 34, -1); }
    }
    carved(@"FROST", CGPointMake(CGRectGetMidX(kLeft), CGRectGetMaxY(kLeft) - 44), slab(30, true), 190);
    carved(@"STRINGS", CGPointMake(CGRectGetMidX(kLeft), CGRectGetMaxY(kLeft) - 18), slab(17, true), 190);
    // ---- the section
    [self drawStage:s];
    // ---- the knobs
    for (int g = 0; g < 3; g++) {
        const CGRect r = groupRect(g);
        carved(@(kGroups[g].title), CGPointMake(CGRectGetMidX(r), r.origin.y + 20), slab(16, true), r.size.width - 20);
        for (int i = 0; i < kGroups[g].n; i++) {
            const int p = kGroups[g].knob[i]; const CGPoint c = knobCentre(g, i); const FsParamSpec &spec = kFsParams[p];
            const CGRect cap = CGRectMake(c.x - kKnobR, c.y - kKnobR, 2 * kKnobR, 2 * kKnobR);
            [[NSColor colorWithWhite:0 alpha:0.45] setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectOffset(CGRectInset(cap, -2, -2), 1.5, 2.5)] fill];   // its shadow
            // a stone knob: a dark rim, a grey stone cap lit from above with a light edge on its upper left, and a notch cut
            // into it (a dark groove with a light lip) pointing at its setting
            [[NSColor colorWithWhite:0 alpha:0.75] setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectInset(cap, -2, -2)] fill];
            NSBezierPath *capPath = [NSBezierPath bezierPathWithOvalInRect:cap];
            [[[NSGradient alloc] initWithStartingColor:rgb(kCapHi) endingColor:rgb(kCapLo)] drawInBezierPath:capPath angle:90];
            [NSGraphicsContext saveGraphicsState]; [capPath addClip];
            NSBezierPath *rimLight = [NSBezierPath bezierPathWithOvalInRect:CGRectOffset(CGRectInset(cap, 1.2, 1.2), 1, 1)]; rimLight.lineWidth = 1.6;
            [[NSColor colorWithWhite:1 alpha:0.45] setStroke]; [rimLight stroke];
            [NSGraphicsContext restoreGraphicsState];
            const double a = (-135 + 270 * (_knob[p] - spec.min) / (spec.max - spec.min)) * M_PI / 180;
            NSBezierPath *notch = [NSBezierPath bezierPath]; notch.lineCapStyle = NSLineCapStyleRound;
            [notch moveToPoint:NSMakePoint(c.x + 4 * std::sin(a), c.y - 4 * std::cos(a))];
            [notch lineToPoint:NSMakePoint(c.x + (kKnobR - 3) * std::sin(a), c.y - (kKnobR - 3) * std::cos(a))];
            { NSBezierPath *lip = [notch copy]; NSAffineTransform *t = [NSAffineTransform transform]; [t translateXBy:0.9 yBy:0.9]; [lip transformUsingAffineTransform:t];
              lip.lineWidth = 3; [[NSColor colorWithWhite:1 alpha:0.55] setStroke]; [lip stroke]; }
            notch.lineWidth = 3.5; [rgb(kInk) setStroke]; [notch stroke];
            // its name cut in the stone; its reading in dark letters in a light box cut beside it, as the concept has them. A
            // reading too wide for the box goes on two lines, the number over its unit, the box growing down (the name stays put)
            const CGFloat wx = c.x - kKnobR - 6 + kWordsIn, room = kWordsWide - 10;
            NSString *says = fsv::reading(p, _knob[p], s); const NSRange gap = [says rangeOfString:@" "];
            const bool two = [says sizeWithAttributes:@{NSFontAttributeName: slab(13, false)}].width > room && gap.location != NSNotFound;
            carved(@(spec.name), CGPointMake(wx, c.y - 10), slab(14, true), kWordsWide, -1);
            const CGRect box = readingBox(c, two);
            sunk(box, 3, rgb(kInset, 0.7));
            if (two) {
                line([says substringToIndex:gap.location], CGPointMake(wx + 6, c.y + 11.5), slab(13, false), rgb(kCarve), room, -1);
                line([says substringFromIndex:gap.location + 1], CGPointMake(wx + 6, c.y + 27.5), slab(13, false), rgb(kCarve), room, -1);
            } else line(says, CGPointMake(wx + 6, CGRectGetMidY(box) + 1.5), slab(13, false), rgb(kCarve), room, -1);
        }
    }
    // ---- the keys, in their stone frame: white ones first, then the black ones over them
    fillRound(CGRectInset(kKeys, -3, -3), 3, rgb(kInk));
    for (int pass = 0; pass < 2; pass++) for (int k = kLo; k <= kHi; k++) {
        if (black(k) != (pass == 1)) continue;
        const CGRect r = keyBox(k); const bool lit = _look.key[k] > 0.05f;
        if (lit) { [rgb(0xFFFFFF) setFill]; NSRectFill(pass ? r : CGRectInset(r, 0.75, 0)); }
        else if (pass) { [rgb(kKeyB) setFill]; NSRectFill(r); [rgb(0x45474B) setFill]; NSRectFill(CGRectMake(r.origin.x + 2, r.origin.y, r.size.width - 4, 2)); }
        else [[[NSGradient alloc] initWithStartingColor:rgb(kKeyW) endingColor:rgb(kKeyWLow)] drawInRect:CGRectInset(r, 0.75, 0) angle:90];
        if (lit) {   // a sounding key: white, with a dark dot; a black one also a thick dark frame, so it never reads as missing
            if (pass) strokeRound(CGRectInset(r, 1.5, 1.5), 2, rgb(kInk), 3);
            [rgb(kInk) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(CGRectGetMidX(r) - 5, CGRectGetMaxY(r) - (pass ? 20 : 36), 10, 10)] fill];
        }
        if (!pass && k % 12 == 0) line([NSString stringWithFormat:@"C%d", k / 12 - 1], CGPointMake(CGRectGetMidX(r), CGRectGetMaxY(r) - 12), slab(13, false), rgb(0x4C5158), r.size.width + 6);
    }
    inkEndPass();
}
@end

@interface FS_FACTORY : NSObject <AUCocoaUIBase>
@end
@implementation FS_FACTORY
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Strings"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[FS_VIEW alloc] initWithAU:au]); }
@end
