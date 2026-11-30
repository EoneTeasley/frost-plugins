// FROST SAMPLER's window (the player face): which recorded instrument it plays, and its keys. Drawn in code.
// Top: the name, the instrument (◀ ▶ step through the ones Frost Sampler Mic has saved), what was read. Middle: the
// keyboard from C1 to C8: a key that makes a sound is drawn full, one that makes none is a thin outline; the extras
// (mutes, body hits, noises), the notes and the harmonics are bracketed and named. A key lights while it sounds, and a
// click on a key plays it. Until an instrument has its 3D model this is the whole window.
// He is colour-blind: a sounding key is told by a white bar over it and a thick frame, never by hue. Every word is 13 pt
// or more (kit/view_ink.h's sweeps; tools/hosttest.mm reads them).
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "fs_params.h"
#include "fs_view.h"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include "../../FrostSuite/kit/view_ink.h"
#include "../../FrostSuite/kit/window_size.h"
#include <cmath>
#include <string>

#define VIEW_CLASS FrostSamplerView_1
#define FACTORY_CLASS FrostSamplerViewFactory_1

using namespace frostsampler;

namespace ply {
constexpr CGFloat kW = 1000, kH = 380;
constexpr int kBg = 0x101217, kInk = 0xE8EAF0, kDim = 0xA9AFBD, kRule = 0x2A2E38, kEdge = 0x5B6170;
constexpr int kFirstKey = 24, kLastKey = 108;   // C1 to C8
static CGRect prevBox() { return CGRectMake(300, 12, 34, 30); }
static CGRect nextBox() { return CGRectMake(694, 12, 34, 30); }
static CGRect keys() { return CGRectMake(24, 150, kW - 48, 150); }
static bool black(int key) { const int pc = key % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
static int whitesBefore(int key) { int n = 0; for (int k = kFirstKey; k < key; k++) n += !black(k); return n; }
// never nil (a nil font throws inside the drawing; see SamplerMicView.mm)
static NSFont *sans(CGFloat size, bool bold) { return [NSFont systemFontOfSize:size weight:bold ? NSFontWeightHeavy : NSFontWeightMedium] ?: [NSFont systemFontOfSize:size] ?: [NSFont userFontOfSize:size]; }
static NSString *ns(const std::string &s) { return [NSString stringWithUTF8String:s.c_str()] ?: @""; }
// where key `k` is drawn
static CGRect keyRect(int k) {
    const CGRect all = keys(); const CGFloat w = all.size.width / whitesBefore(kLastKey + 1);
    if (!black(k)) return CGRectMake(all.origin.x + whitesBefore(k) * w, all.origin.y, w, all.size.height);
    return CGRectMake(all.origin.x + whitesBefore(k) * w - w * 0.32, all.origin.y, w * 0.64, all.size.height * 0.62);
}
}  // namespace ply

@interface VIEW_CLASS : FrostSamplerBaseView_1 {
    PlayerInfo _i;
    int _down;   // the key the mouse holds (-1 none)
}
- (instancetype)initWithAU:(AudioUnit)au;
FROST_INK_SWEEP_ASKS
- (NSString *)words;   // what the window says was read (the host test reads it)
@end

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithAU:au size:NSMakeSize(ply::kW, ply::kH)])) return nil;
    _down = -1;
    [self pull];
    return self;
}
FROST_INK_SWEEP_ANSWERS
- (NSString *)words { return ply::ns(_i.words); }

- (bool)door:(void (^)(PlayerDoor *))f {
    AudioUnit u = _au;
    return frost::live::with(u, [&] {
        PlayerDoor *d = nullptr; UInt32 sz = sizeof d;
        if (AudioUnitGetProperty(u, kPlayerDoorProperty, kAudioUnitScope_Global, 0, &d, &sz) == noErr && d) f(d);
    });
}
- (void)pull { __block PlayerInfo i; __block bool got = false; [self door:^(PlayerDoor *d) { i = d->info(); got = true; }]; if (got) _i = i; }

- (void)drawRect:(NSRect)dirty {
    using namespace ply;
    inkBeginPass();
    [rgb(kBg) setFill]; NSRectFill(self.bounds);
    const PlayerInfo &i = _i;
    line(@"FROST SAMPLER", CGPointMake(24, 27), sans(22, true), rgb(kInk), 250, -1);
    // the instrument, and the arrows that step through the saved ones
    const bool many = i.all.size() > 1;
    for (int side = 0; side < 2; side++) {
        const CGRect b = side ? nextBox() : prevBox();
        strokeRound(CGRectInset(b, 1, 1), 6, rgb(many ? 0x8A90A0 : kRule), 2);
        NSBezierPath *a = [NSBezierPath bezierPath]; const CGFloat cx = CGRectGetMidX(b), cy = CGRectGetMidY(b), d = side ? 6 : -6;
        [a moveToPoint:NSMakePoint(cx + d, cy)]; [a lineToPoint:NSMakePoint(cx - d, cy - 7)]; [a lineToPoint:NSMakePoint(cx - d, cy + 7)]; [a closePath];
        [rgb(many ? kInk : kRule) setFill]; [a fill];
    }
    line(i.name.empty() ? @"NO INSTRUMENT YET" : [ply::ns(i.name) uppercaseString], CGPointMake(514, 27), sans(18, true), rgb(kInk), 340, 0);
    line(@"plays what Frost Sampler Mic recorded", CGPointMake(kW - 24, 27), sans(13, false), rgb(kDim), 250, 1);
    [rgb(kRule) setFill]; NSRectFill(CGRectMake(0, 54, kW, 1));
    wrapped(ply::ns(i.words), CGRectMake(24, 66, kW / 2 - 24, 44), sans(16, true), rgb(i.ready ? kInk : kDim));
    // the suite's note names (a guitar's low E is E2, middle C is C4) are an octave under FL's piano roll's (C5 = middle C):
    // said once, so a name here is never looked for an octave too low in FL
    wrapped(@"Names here: middle C is C4, the low E string E2. FL's piano roll names each key one octave higher (C5, E3).",
            CGRectMake(kW / 2 + 12, 68, kW / 2 - 36, 44), sans(13, false), rgb(kDim));

    // the zones' names over the keys
    auto bracket = [&](int from, int to, NSString *word) {
        const CGFloat x0 = keyRect(from).origin.x, x1 = CGRectGetMaxX(keyRect(to));
        [rgb(kEdge) setFill]; NSRectFill(CGRectMake(x0, 140, x1 - x0, 2)); NSRectFill(CGRectMake(x0, 134, 2, 8)); NSRectFill(CGRectMake(x1 - 2, 134, 2, 8));
        // the word sits over its bracket, pushed in from the window's edges when the bracket is narrower than the word
        const CGFloat w = std::max<CGFloat>(x1 - x0, 110), cx = std::min<CGFloat>(kW - 24 - w / 2, std::max<CGFloat>(24 + w / 2, (x0 + x1) / 2));
        line(word, CGPointMake(cx, 124), sans(13, true), rgb(kDim), w, 0);
    };
#ifdef FS_TEXT_CONTROL   // the host test's control: a word given too little room must be caught
    line(@"A WORD WITH TOO LITTLE ROOM", CGPointMake(24, 100), sans(13, true), rgb(kDim), 60, -1);
#endif
    if (i.extrasLast >= 0) bracket(kFirstExtraKey, std::min(kLowNoteKey - 1, i.extrasLast), @"EXTRAS");
    bracket(kLowNoteKey, kHighNoteKey, @"NOTES: a dot is a recording, every other key plays the nearest one");
    if (i.harmonicsLast >= 0) bracket(kFirstHarmonicKey, std::min(kLastKey, i.harmonicsLast), @"HARMONICS");

    // the keys: white ones first, the black ones over them
    for (int pass = 0; pass < 2; pass++) for (int k = kFirstKey; k <= kLastKey; k++) {
        if (black(k) != (pass == 1)) continue;
        const CGRect r = keyRect(k); const bool sound = i.ready && i.key[k], lit = i.level[k] > 0.003f || k == _down;
        if (pass == 0) {
            [rgb(sound ? 0xF2F3F7 : kBg) setFill]; NSRectFill(CGRectInset(r, 0.5, 0));
            strokeRound(CGRectInset(r, 0.5, 0.5), 0, rgb(sound ? 0x101217 : kRule), 1);
        } else {
            [rgb(sound ? 0x000000 : kBg) setFill]; NSRectFill(r);
            strokeRound(CGRectInset(r, 0.5, 0.5), 0, rgb(sound ? 0x8A90A0 : kRule), 1);
        }
        if (sound && i.recorded[k]) {   // a key that IS a recording: a round dot near its foot (shape, never hue)
            const CGFloat d = pass ? 8 : 10;
            [rgb(pass ? 0xFFFFFF : 0x101217) setFill];
            [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(CGRectGetMidX(r) - d / 2, CGRectGetMaxY(r) - d - (pass ? 8 : 10), d, d)] fill];
        }
        if (lit) {   // sounding: a thick frame and a white bar over the key
            strokeRound(CGRectInset(r, 2, 2), 2, rgb(pass ? 0xFFFFFF : 0x101217), 4);
            [rgb(0xFFFFFF) setFill]; NSRectFill(CGRectMake(r.origin.x + 1, r.origin.y - 8, r.size.width - 2, 6));
        }
    }
    for (int k = kFirstKey; k <= kLastKey; k += 12) line([NSString stringWithFormat:@"C%d", k / 12 - 1], CGPointMake(CGRectGetMidX(keyRect(k)), CGRectGetMaxY(keys()) + 14), sans(13, false), rgb(kDim), 40, 0);

    // what the extras and the harmonics are, in key order
    std::string ex, ha;
    for (size_t n = 0; n < i.extras.size(); n++) ex += (n ? ", " : "") + i.extras[n];
    for (size_t n = 0; n < i.harmonics.size(); n++) ha += (n ? ", " : "") + i.harmonics[n];
    if (!ex.empty()) wrapped(ply::ns("Extras: " + ex), CGRectMake(24, 326, kW / 2 - 36, 44), sans(13, false), rgb(kDim));
    if (!ha.empty()) wrapped(ply::ns("Harmonics: " + ha), CGRectMake(kW / 2 + 12, 326, kW / 2 - 36, 44), sans(13, false), rgb(kDim));
    inkEndPass();
}

- (int)keyAt:(NSPoint)p {
    for (int pass = 1; pass >= 0; pass--) for (int k = ply::kFirstKey; k <= ply::kLastKey; k++)
        if (ply::black(k) == (pass == 1) && CGRectContainsPoint(ply::keyRect(k), p)) return k;
    return -1;
}
- (void)mouseDown:(NSEvent *)e {
    const NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    for (int side = 0; side < 2; side++) if (CGRectContainsPoint(side ? ply::nextBox() : ply::prevBox(), p) && _i.all.size() > 1) {
        size_t at = 0; for (size_t n = 0; n < _i.all.size(); n++) if (_i.all[n] == _i.name) at = n;
        const std::string pick = _i.all[(at + (side ? 1 : _i.all.size() - 1)) % _i.all.size()];
        [self door:^(PlayerDoor *d) { d->choose(pick); }];
        return;
    }
    const int k = [self keyAt:p];
    if (k < 0) return;
    // how hard: lower on the key is harder, as on Frost's other drawn keyboards
    const CGRect r = ply::keyRect(k); const int vel = (int)std::lround(30 + 97 * std::min<CGFloat>(1, std::max<CGFloat>(0, (p.y - r.origin.y) / r.size.height)));
    _down = k; [self door:^(PlayerDoor *d) { d->tap(k, vel); }]; [self setNeedsDisplay:YES];
}
- (void)mouseUp:(NSEvent *)e { if (_down >= 0) { const int k = _down; _down = -1; [self door:^(PlayerDoor *d) { d->tap(k, 0); }]; [self setNeedsDisplay:YES]; } }
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Sampler"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
