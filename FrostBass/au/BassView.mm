// FROST FUNK BASS's own window. Drawn in code, no pictures.
// Left: the SOUNDS (one card a row of src/sounds.hpp; click one). Right: the FILTER, drawn as it stands right now on a
// pitch scale from 40 Hz to 20 kHz, so a pluck is SEEN throwing it open and sweeping shut, with two marks for where
// it rests (SHUT) and how far a full pluck opens it (OPEN). Under it the knobs (drag up and down, double-click puts one
// back). Bottom: the keys of a six-string bass, E0 to C6: each lights while it sounds and can be clicked.
// He is colour-blind: nothing is told by hue. A sounding key turns lighter AND carries a dot; the sound that is playing
// has a thick light frame AND the word PLAYING; the filter's place is a bright line AND a number in Hz; a knob that does
// nothing on the chosen sound (the filter's four, on Bare String) is drawn dim AND reads "off".
// SHUT and OPEN are marks on a row of their own above the picture, never in the row of the pitch scale's numbers: at some
// Sweep settings OPEN used to print on top of "1 kHz" (found by review; the kit's overlap sweep now tests every pass).
// Every word is 13 pt or more and fits (FrostSuite SUITE.md "Readable windows"); the drawing helpers and the word sweep
// are the suite kit's (kit/view_ink.h), included by path (SUITE.md rule 1).
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "fb_params.h"
#include "../src/sounds.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include "../../FrostSuite/kit/window_size.h"
#include "../../FrostSuite/kit/view_ink.h"   // rgb, slab, line, wrapped, fillRound, strokeRound, shade, gWorst, gCut, gCutWord
#include <cstring>

#define VIEW_CLASS FrostFunkBassView_1
#define FACTORY_CLASS FrostFunkBassViewFactory_1

namespace bv {
constexpr CGFloat kW = 1180, kH = 560;
constexpr int kFirstKey = 16, kLastKey = 84;
const CGRect kShelf = {{18, 18}, {250, 418}}, kFilter = {{286, 18}, {876, 282}}, kKeys = {{18, 446}, {1144, 96}};
constexpr CGFloat kDialY = 372, kDialR = 22, kDialStep = 73, kCardH = 42, kCardTop = 40;   // nine cards on the shelf (Soft Deep, 2026-11-25; eight were 46 tall from 46): a name and one short line each
// the night stage: near-black plum, pale lilac light. Lightness carries every state.
constexpr int kTop = 0x1D1230, kFoot = 0x08050F, kPanel = 0x120B22, kGrid = 0x3A2C5C, kGlow = 0xEFE6FF, kPaper = 0xF3EEFA, kDim = 0xA99BC8, kInk = 0x0E0818,
              kWhiteKey = 0xCFC6DE, kBlackKey = 0x130D20, kLitBlack = 0xC8D2E6, kMetal = 0xD8D2E6, kMetalDark = 0x6C6486;

inline CGRect cardRect(int i) { return CGRectMake(kShelf.origin.x + 10, kShelf.origin.y + kCardTop + i * kCardH, kShelf.size.width - 20, kCardH - 4); }   // (nine cards, 2026-11-27: a 4-point gap, not 6, so the name and its line are not under the PLAYING outline)
inline CGPoint dialAt(int i) { return CGPointMake(kFilter.origin.x + kDialStep * (i + 0.5), kDialY); }
inline bool black(int key) { static const bool b[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0}; return b[key % 12]; }
inline int whites() { int n = 0; for (int k = kFirstKey; k <= kLastKey; k++) n += !black(k); return n; }
inline CGRect keyBox(int key) {
    const CGFloat w = kKeys.size.width / whites(); int before = 0;
    for (int k = kFirstKey; k < key; k++) before += !black(k);
    return black(key) ? CGRectMake(kKeys.origin.x + before * w - w * 0.3, kKeys.origin.y, w * 0.6, kKeys.size.height * 0.62)
                      : CGRectMake(kKeys.origin.x + before * w, kKeys.origin.y, w, kKeys.size.height);
}
inline int keyUnder(CGPoint p) {
    for (int pass = 0; pass < 2; pass++) for (int k = kFirstKey; k <= kLastKey; k++) if (black(k) == (pass == 0) && CGRectContainsPoint(keyBox(k), p)) return k;
    return -1;
}
// a pitch's place across the filter picture (40 Hz at its left edge, 20 kHz at its right)
inline CGFloat xOf(double hz) { return kFilter.origin.x + 16 + (kFilter.size.width - 32) * std::log(std::min(20000.0, std::max(40.0, hz)) / 40.0) / std::log(500.0); }
// the four knobs that are the filter's own: on a sound whose filter is off they do nothing
inline bool filtersOwn(int p) { return p == kFbQuack || p == kFbSweep || p == kFbSpeed || p == kFbFilter; }
// what a knob's number says under it
inline NSString *reads(int p, float v) {
    switch (p) {
        case kFbVolume: case kFbSub: return [NSString stringWithFormat:@"%+.0f dB", v];
        case kFbMiddle: return std::fabs(v) < 0.5f ? @"as it is" : [NSString stringWithFormat:@"%+.0f dB", v];
        case kFbBright: return std::fabs(v) < 0.02f ? @"as it is" : [NSString stringWithFormat:@"%+.0f", v * 100];
        case kFbRelease: return [NSString stringWithFormat:@"%.2f s", v];
        case kFbOctave: return v < 0.01f ? @"off" : [NSString stringWithFormat:@"%.0f%%", v * 100];
        case kFbFilter: return v < 0.01f ? @"off" : [NSString stringWithFormat:@"%.0f%%", v * 100];
        default: return [NSString stringWithFormat:@"%.0f%%", v * 100];
    }
}
}

@interface VIEW_CLASS : NSView {
    AudioUnit _au; frost::live::Ticket _ticket; AUEventListenerRef _listener; NSTimer *_timer; double _last;
    float _knob[kFbNumParams]; FbLook _look; int _sound, _turning, _pressed; CGFloat _grabY; float _grabValue;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
- (CGFloat)worstFit;
- (int)cutWords;
- (NSString *)cutWord;
- (int)overlaps;
- (NSString *)overlapPair;
@end

@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au {
    self = [super initWithFrame:NSMakeRect(0, 0, bv::kW, bv::kH)];
    if (!self) return nil;
    _au = au; _ticket = frost::live::ticket(au); _listener = nullptr; _turning = _pressed = -1; _sound = 0;
    memset(&_look, 0, sizeof _look);
    for (int p = 0; p < kFbNumParams; p++) _knob[p] = kFbParams[p].def;
    frost::liveview::add(self);
    [self hear];
    return self;
}
- (void)auGone:(void *)gone { frost::liveview::auGone(gone, _ticket, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (void)viewWillMoveToWindow:(NSWindow *)to { frost::liveview::willMoveToWindow(to, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(beat)); }
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (CGFloat)worstFit { return gWorst; }
- (int)cutWords { return gCut; }
- (NSString *)cutWord { return gCutWord; }
- (int)overlaps { return gOverlapWorst; }
- (NSString *)overlapPair { return gOverlapPair; }

// read the plugin; YES when something the window shows moved
- (BOOL)hear {
    AudioUnit au = _au; if (!au) return NO;
    BOOL moved = NO;
    frost::live::with(_ticket, [&] {
        FbLook look; UInt32 size = sizeof look, at = 0, atSize = sizeof at;
        if (!AudioUnitGetProperty(au, kFbLookProperty, kAudioUnitScope_Global, 0, &look, &size) && memcmp(&look, &_look, sizeof look)) { _look = look; moved = YES; }
        if (!AudioUnitGetProperty(au, kFbSoundProperty, kAudioUnitScope_Global, 0, &at, &atSize) && (int)at != _sound && (int)at < fbass::kNumSounds) { _sound = (int)at; moved = YES; }
        for (int p = 0; p < kFbNumParams; p++) { AudioUnitParameterValue v; if (!AudioUnitGetParameter(au, p, kAudioUnitScope_Global, 0, &v) && v != _knob[p]) { _knob[p] = v; moved = YES; } }
    });
    return moved;
}
- (void)beat { if ([self hear]) self.needsDisplay = YES; }
- (void)turn:(int)p to:(float)v {
    _knob[p] = std::min(kFbParams[p].max, std::max(kFbParams[p].min, v));
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, _knob[p]);
    self.needsDisplay = YES;
}
- (void)strike:(int)key hard:(int)vel {
    AudioUnit au = _au; if (!au || key < 0) return;
    frost::live::with(_ticket, [&] { MusicDeviceMIDIEvent(au, vel ? 0x90 : 0x80, (UInt32)key, (UInt32)vel, 0); });
}

- (void)mouseDown:(NSEvent *)e {
    const CGPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    for (int i = 0; i < kFbNumParams; i++) {
        const CGPoint c = bv::dialAt(i);
        if (std::hypot(p.x - c.x, p.y - c.y) > bv::kDialR + 6) continue;
        if (e.clickCount > 1) { [self turn:i to:kFbParams[i].def]; return; }
        _turning = i; _grabY = p.y; _grabValue = _knob[i];
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, i, true);
        return;
    }
    for (int i = 0; i < fbass::kNumSounds; i++) if (CGRectContainsPoint(bv::cardRect(i), p)) {
        AudioUnit au = _au; UInt32 at = (UInt32)i;
        if (au) frost::live::with(_ticket, [&] { AudioUnitSetProperty(au, kFbSoundProperty, kAudioUnitScope_Global, 0, &at, sizeof at); });
        _sound = i; self.needsDisplay = YES; return;
    }
    if ((_pressed = bv::keyUnder(p)) >= 0) { const CGRect k = bv::keyBox(_pressed); [self strike:_pressed hard:(int)(40 + 87 * std::min(1.0, std::max(0.0, (p.y - k.origin.y) / k.size.height)))]; }
}
- (void)mouseDragged:(NSEvent *)e {
    const CGPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_turning >= 0) { [self turn:_turning to:_grabValue + (float)((_grabY - p.y) / 170.0) * (kFbParams[_turning].max - kFbParams[_turning].min)]; return; }
    const int now = _pressed >= 0 ? bv::keyUnder(p) : -1;
    if (_pressed >= 0 && now != _pressed) { [self strike:_pressed hard:0]; _pressed = now; if (now >= 0) [self strike:now hard:96]; }
}
- (void)mouseUp:(NSEvent *)e {
    if (_turning >= 0) frost::liveview::gesture(_au, _listener, (__bridge void *)self, _turning, false);
    if (_pressed >= 0) [self strike:_pressed hard:0];
    _turning = _pressed = -1;
}

- (void)drawRect:(NSRect)dirty {
    using namespace bv;
    inkBeginPass();
    shade(self.bounds, kTop, kFoot);
    // ---- the sounds
    fillRound(kShelf, 10, rgb(kPanel));
    line(@"SOUNDS", CGPointMake(kShelf.origin.x + 16, kShelf.origin.y + 24), slab(22, true), rgb(kGlow), 140, -1);
    for (int i = 0; i < fbass::kNumSounds; i++) {
        const CGRect c = cardRect(i); const bool on = i == _sound; const fbass::Sound &s = fbass::kSounds[i];
        fillRound(c, 8, rgb(on ? 0x35255A : 0x1C1232));
        if (on) { strokeRound(CGRectInset(c, 1, 1), 8, rgb(kPaper), 2); fillRound(CGRectMake(CGRectGetMaxX(c) - 92, c.origin.y + 5, 82, 15), 5, rgb(kPaper)); line(@"PLAYING", CGPointMake(CGRectGetMaxX(c) - 51, c.origin.y + 12.5), slab(13, true), rgb(kInk), 72); }
        line(@(s.name), CGPointMake(c.origin.x + 12, c.origin.y + 12.5), slab(16, true), rgb(kPaper), c.size.width - (on ? 110 : 24), -1);
        wrapped(@(s.about), CGRectMake(c.origin.x + 12, c.origin.y + 20.5, c.size.width - 24, c.size.height - 20.5), slab(13, false), rgb(kDim));
    }
    // ---- the filter, as it stands now
    fillRound(kFilter, 10, rgb(kPanel));
    const fbass::Sound &now = fbass::kSounds[_sound];
    const CGFloat floorY = CGRectGetMaxY(kFilter) - 34, topY = kFilter.origin.y + 84, marksY = kFilter.origin.y + 56;
    for (double hz : {100.0, 1000.0, 10000.0}) {
        [rgb(kGrid) setFill]; NSRectFill(CGRectMake(xOf(hz), topY - 8, 1, floorY - topY + 8));
        line(hz < 1000 ? @"100 Hz" : hz < 10000 ? @"1 kHz" : @"10 kHz", CGPointMake(xOf(hz) - (hz > 5000 ? 6 : -6), floorY + 16), slab(13, false), rgb(kDim), 70, hz > 5000 ? 1 : -1);
    }
    const double fc = _look.cutoffHz > 1 ? _look.cutoffHz : now.shutHz, wet = now.filter * _knob[kFbFilter];
    // the peak drawn is the engine's own resonance for this Quack (fbass::resonanceOf), so the picture moves over
    // the whole knob as the sound does: none 1.2, the Changes sound's own 7, just short of whistling 10
    const double q = 0.7 + 0.5 / (1.05 - (double)fbass::resonanceOf(now, _knob[kFbQuack]));
    NSBezierPath *curve = [NSBezierPath bezierPath]; [curve moveToPoint:NSMakePoint(xOf(40), floorY)];
    for (CGFloat x = xOf(40); x <= xOf(20000); x += 2) {
        const double hz = 40 * std::pow(500.0, (x - xOf(40)) / (xOf(20000) - xOf(40))), r = hz / fc;
        const double db = wet <= 0.01 ? 0 : -10 * std::log10((1 - r * r) * (1 - r * r) + (r / q) * (r / q)) - 10 * std::log10(1 + r * r * r * r);
        [curve lineToPoint:NSMakePoint(x, std::min(floorY, std::max(topY, floorY - 60 - 3.6 * std::max(-18.0, std::min(24.0, db)) * wet)))];
    }
    [curve lineToPoint:NSMakePoint(xOf(20000), floorY)]; [curve closePath];
    [rgb(kGlow, 0.22) setFill]; [curve fill]; [rgb(kGlow) setStroke]; curve.lineWidth = 2.5; [curve stroke];
    line(@"FILTER", CGPointMake(kFilter.origin.x + 18, kFilter.origin.y + 24), slab(20, true), rgb(kGlow), 120, -1);
    line(wet <= 0.01 ? (now.middleDb < 0 ? @"off: string, less middle" : @"off: the bare string") : [NSString stringWithFormat:@"now at %.0f Hz", fc], CGPointMake(CGRectGetMaxX(kFilter) - 18, kFilter.origin.y + 24), slab(16, true), rgb(kPaper), 260, 1);
    if (wet > 0.01) {
        [rgb(kPaper) setFill]; NSRectFill(CGRectMake(xOf(fc) - 1.5, topY - 8, 3, floorY - topY + 8));
        const double open = now.shutHz * std::pow((double)now.openHz / now.shutHz, (double)std::min(2.0f, std::max(0.25f, _knob[kFbSweep])));
        // SHUT and OPEN: a word over a tick, on their own row above the picture
        const CGFloat shutX = xOf(now.shutHz), openX = std::max(shutX + 54, std::min(xOf(open), CGRectGetMaxX(kFilter) - 40));
        for (CGFloat x : {shutX, openX}) { [rgb(kPaper) setFill]; NSRectFill(CGRectMake(x - 1, marksY + 11, 2, topY - marksY - 13)); }
        line(@"SHUT", CGPointMake(shutX, marksY), slab(13, true), rgb(kPaper), 52);
        line(@"OPEN", CGPointMake(openX, marksY), slab(13, true), rgb(kPaper), 52);
#ifdef FB_TEXT_CONTROL   // the overlap sweep's failing control: OPEN printed where "1 kHz" is, as the first build did at Sweep 70%
        line(@"OPEN", CGPointMake(xOf(1000) + 26, floorY + 16), slab(13, true), rgb(kPaper), 52);
#endif
    }
    // ---- the knobs
    for (int i = 0; i < kFbNumParams; i++) {
        const CGPoint c = dialAt(i); const FbParamSpec &s = kFbParams[i];
        const bool idle = now.filter <= 0 && filtersOwn(i);   // this knob does nothing on this sound: dim, and it says "off"
        line([@(s.name) uppercaseString], CGPointMake(c.x, c.y - 38), slab(13, true), rgb(idle ? kMetalDark : kPaper), kDialStep - 4);
        const CGRect disc = CGRectMake(c.x - kDialR, c.y - kDialR, 2 * kDialR, 2 * kDialR);
        [[[NSGradient alloc] initWithStartingColor:rgb(idle ? 0x4A4460 : kMetal) endingColor:rgb(idle ? 0x2A2440 : kMetalDark)] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:disc] angle:90];
        if (idle) { line(@"off", CGPointMake(c.x, c.y + 37), slab(13, false), rgb(kDim), kDialStep - 4); continue; }
        const double a = (-135 + 270 * (_knob[i] - s.min) / (s.max - s.min)) * M_PI / 180;
        NSBezierPath *hand = [NSBezierPath bezierPath]; hand.lineWidth = 4; hand.lineCapStyle = NSLineCapStyleRound;
        [hand moveToPoint:NSMakePoint(c.x + 5 * std::sin(a), c.y - 5 * std::cos(a))]; [hand lineToPoint:NSMakePoint(c.x + (kDialR - 4) * std::sin(a), c.y - (kDialR - 4) * std::cos(a))];
        [rgb(kInk) setStroke]; [hand stroke];
        // Drive on a sound with no drive of its own (Soft): none up to 100%, then the drive added back (fbass::driveOf)
        NSString *says = i == kFbDrive && now.drive <= 0 ? (fbass::driveOf(now, _knob[i]) <= 0 ? @"none" : [NSString stringWithFormat:@"+%.0f%%", (_knob[i] - 1) * 100]) : reads(i, _knob[i]);
        line(says, CGPointMake(c.x, c.y + 37), slab(13, false), rgb(kGlow), kDialStep - 4);
    }
    // ---- the keys
    fillRound(CGRectInset(kKeys, -6, -6), 6, rgb(kInk));
    for (int pass = 0; pass < 2; pass++) for (int k = kFirstKey; k <= kLastKey; k++) {
        if (black(k) != (pass == 1)) continue;
        const CGRect r = keyBox(k); const float lit = std::min(1.0f, _look.key[k] * 3);
        [[rgb(pass ? kBlackKey : kWhiteKey) blendedColorWithFraction:lit ofColor:rgb(pass ? kLitBlack : 0xFFFFFF)] setFill]; NSRectFill(pass ? r : CGRectInset(r, 0.75, 0));
        if (lit > 0.04f) { [rgb(pass ? 0xFFFFFF : kInk) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(CGRectGetMidX(r) - 4, pass ? CGRectGetMaxY(r) - 16 : CGRectGetMaxY(r) - 32, 8, 8)] fill]; }
        if (!pass && k % 12 == 0) line([NSString stringWithFormat:@"C%d", k / 12 - 1], CGPointMake(CGRectGetMidX(r), CGRectGetMaxY(r) - 11), slab(13, false), rgb(0x4A4063), r.size.width + 6);   // under the black keys' feet
    }
    inkEndPass();
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Funk Bass"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
