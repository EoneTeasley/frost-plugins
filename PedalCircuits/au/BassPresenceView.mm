// BASS PRESENCE's own window (2026-11-24), drawn in code in the pedal window kit's hand (au/pedal_view.h). Our own
// box, not a copy of a real unit: a dark slate enclosure with the cream stripe. Two rows, left to right in the order the
// sound goes through it -- top row: SUB, CROSSOVER (the split), GROWL and DRIVE (the parallel copy), OCTAVE UP, SQUASH;
// bottom row: MUD CUT, DEFINITION, ATTACK, OUTPUT, the MONO LOWS and SOFT CLIP slide switches and the footswitch with
// its light.
// The knob names are the engine's own (kParams), never retyped. Every word 13 pt or more (FrostSuite SUITE.md
// "Readable windows"); he is colour-blind, so on/off reads by lightness, a glow and the words, never by hue.
#include "../src/basspresence.hpp"
using basspresence::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostBassPresenceView_1
#define FACTORY_CLASS FrostBassPresenceViewFactory_1
#define PV_BASE FrostBassPresenceViewBase_1
#include "pedal_view.h"
using namespace basspresence;

static const int kOn = (int)std::size(kParams);   // FROST_PEDAL_AU_WINDOW's footswitch, after the engine's own knobs
static const CGFloat W = 900, H = 560;

static const Ctl kKnobs[] = {
    {kSub, 112, 214, 40, kParams[kSub].name},
    {kXover, 252, 214, 40, kParams[kXover].name},
    {kGrowl, 400, 210, 50, kParams[kGrowl].name},
    {kDrive, 548, 214, 40, kParams[kDrive].name},
    {kOctUp, 688, 214, 40, kParams[kOctUp].name},
    {kSquash, 812, 214, 36, kParams[kSquash].name},
    {kMud, 112, 420, 36, kParams[kMud].name},
    {kDef, 252, 420, 36, kParams[kDef].name},
    {kAttack, 392, 420, 36, kParams[kAttack].name},
    {kOut, 532, 420, 36, kParams[kOut].name},
};
static const Ctl kSwitches[] = { {kOn, 800, 448, 26, "BASS PRESENCE"} };
static const CGFloat kLedDY = -62;
static const CGFloat kMonoX = 668, kMonoY = 392, kClipY = 492;

@interface VIEW_CLASS : PV_BASE
@end

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self shell:Shell{0x3b4350, 0x262c35, 0x14171c, 23, 260, 0.12, true} g:g];
    [self title:[NSString stringWithUTF8String:kInfo.name] sub:@"LOUDER IN THE MIX WITHOUT TURNING IT UP"];
    // a thin divider between the two rows
    [rgb(0x000000, 0.35) setStroke];
    NSBezierPath *div = [NSBezierPath bezierPath]; [div moveToPoint:NSMakePoint(34, 322)]; [div lineToPoint:NSMakePoint(W - 34, 322)]; div.lineWidth = 2; [div stroke];
    [rgb(0xffffff, 0.10) setStroke]; div = [NSBezierPath bezierPath]; [div moveToPoint:NSMakePoint(34, 324)]; [div lineToPoint:NSMakePoint(W - 34, 324)]; [div stroke];
    for (const Ctl &k : kKnobs) [self knob:k g:g];
    [self modeSwitch:kMonoLows x:kMonoX y:kMonoY off:@"STEREO" on:@"MONO" offLine:@"LOWS AS THEY CAME" onLine:@"LOWS IN THE MIDDLE" g:g];
    text([[NSString stringWithUTF8String:kParams[kMonoLows].name] uppercaseString], kMonoX, kMonoY - 40,
         font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(0xf3ead3, 0.9), 1.5);
    [self modeSwitch:kSoftClip x:kMonoX y:kClipY off:@"OFF" on:@"ON" offLine:@"PEAKS AS THEY ARE" onLine:@"PEAKS BEND UNDER 0 dB" g:g];
    text([[NSString stringWithUTF8String:kParams[kSoftClip].name] uppercaseString], kMonoX, kClipY - 36,
         font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(0xf3ead3, 0.9), 1.5);
    [self stomp:kSwitches[0] ledDY:kLedDY g:g];
}

- (NSString *)valueText:(int)p {
    float v = [self get:p];
    switch (p) {
        case kSub: case kOut: return [NSString stringWithFormat:@"%+.1f dB", v];
        case kDef: case kAttack: return [NSString stringWithFormat:@"+%.1f dB", v];
        case kMud: return v < 0.5f ? @"0 dB" : [NSString stringWithFormat:@"%.1f dB", kMudMaxDb * v / 100.0];
        case kXover: return [NSString stringWithFormat:@"%.0f Hz", v];
        default: return [super valueText:p];
    }
}

- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)switchAt:(NSPoint)p {
    if (pvOnSlide(p, kMonoX, kMonoY, 60)) return kMonoLows;
    if (pvOnSlide(p, kMonoX, kClipY, 60)) return kSoftClip;
    return pvStompAt(kSwitches, kLedDY, p);
}
@end

PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Bass Presence")
