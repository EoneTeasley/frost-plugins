// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real pedal, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"): the Tycobrahe Octavia's blue hammertone wedge, VOLUME and BOOST up top,
// "Octavia" in its script, the stomp, and the scalloped badge -- FROST where TYCOBRAHE was. Places measured off a
// photo of a real one (a seller's photo found by image search, 2026-11-23). The window keeps this look for the Roger
// Mayer voicing too (that one was a bare box; no photo with its controls was found). Voicing and the guitar's own
// knobs are not on the real pedal: they sit beside it, with the ON light (the real one has none). Every word 13 pt or
// more (FrostSuite SUITE.md "Readable windows"); he is colour-blind, so choices read by frame, lightness and words.
// The stomp is the PROPOSED ON parameter (the pedal has none yet).
#include "../src/octavia.hpp"
#include <iterator>
using octavia::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostOctaviaView_2
#define FACTORY_CLASS FrostOctaviaViewFactory_2
#define PV_BASE FrostOctaviaViewBase_2
#include "pedal_view.h"
using namespace octavia;

static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 740, H = 624;
static const NSRect kBody = NSMakeRect(60, 36, 300, 552);
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = {
    {kVolume, bx(0.23), by(0.085), 40, kParams[kVolume].name}, {kBoost, bx(0.77), by(0.085), 40, kParams[kBoost].name},
    {kGuitarVolume, 520, 470, 28, "Volume"}, {kGuitarTone, 660, 470, 28, "Tone"},
};
static const Picker kPickers[] = { {kVoicing, 455, 160, 270, 48, 2, true} };
static const Ctl kStomp = {kOn, bx(0.5), by(0.71), 24, "ON"};
static const NSPoint kLed = {545, 80};
static const int kBlue = 0x4a80c4, kPrint = 0xf4f6f8;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    const NSRect r = kBody; const CGFloat bw = r.size.width;      // the wedge, its hammertone
    NSBezierPath *shell = [self wedge:r color:kBlue radius:12 slope:0.31 g:g];
    [self hammertone:shell rect:r g:g];

    for (int i = 0; i < 2; i++) [self capKnob:kKnobs[i] labelDY:78 ink:kPrint chrome:NO g:g];

    // the name in its script, shrunk to the real one's width
    NSString *name = @(kInfo.name); CGFloat size = 90;
    while (size > 20 && [name sizeWithAttributes:@{NSFontAttributeName: font(@"SnellRoundhand-Bold", size)}].width > 0.79 * bw) size -= 1;
    text(name, NSMidX(r), by(0.5), font(@"SnellRoundhand-Bold", size), rgb(kPrint));

    // the stomp: the kit's hex nut and chrome button, its light beside the pedal (the real one has none)
    [self stompSwitch:kStomp g:g];
    [self led:kOn x:kLed.x y:kLed.y g:g];

    // the scalloped badge, FROST where TYCOBRAHE was
    NSRect badge = NSMakeRect(NSMidX(r) - 0.27 * bw, by(0.79), 0.54 * bw, 0.075 * r.size.height);
    [rgb(kPrint, 0.9) setStroke];
    NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(badge, 4, 4)]; ring.lineWidth = 2; [ring stroke];
    NSBezierPath *scallop = [NSBezierPath bezierPath];                 // the scalloped edge: small arcs round the oval
    const int bumps = 22;
    for (int i = 0; i < bumps; i++) {
        CGFloat t0 = 2 * M_PI * i / bumps, t1 = 2 * M_PI * (i + 1) / bumps, tm = (t0 + t1) / 2;
        CGFloat ax = badge.size.width / 2 + 4, ay = badge.size.height / 2 + 4;
        NSPoint p0 = {NSMidX(badge) + ax * std::cos(t0), NSMidY(badge) + ay * std::sin(t0)};
        NSPoint p1 = {NSMidX(badge) + ax * std::cos(t1), NSMidY(badge) + ay * std::sin(t1)};
        NSPoint pc = {NSMidX(badge) + (ax + 7) * std::cos(tm), NSMidY(badge) + (ay + 7) * std::sin(tm)};
        if (!i) [scallop moveToPoint:p0];
        [scallop curveToPoint:p1 controlPoint1:pc controlPoint2:pc];
    }
    scallop.lineWidth = 1.5; [scallop stroke];
    text(@"❄ FROST", NSMidX(badge), NSMidY(badge), font(@"Copperplate-Bold", [self pt:20]), rgb(kPrint), 2);

    // beside the pedal: what the real one does not have
    [self aside:590 y:40];
    text([@(kParams[kVoicing].name) uppercaseString], 590, 140, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self picker:kPickers[0] names:kVoicingNames g:g];
    text(@"THE GUITAR", 590, 390, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self knob:kKnobs[2] g:g]; [self knob:kKnobs[3] g:g];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p {
    return std::hypot(p.x - kStomp.x, p.y - kStomp.y) <= kStomp.r + 6 || std::hypot(p.x - kLed.x, p.y - kLed.y) <= 16 ? kOn : -1;
}
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Octavia")
