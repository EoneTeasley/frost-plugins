// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real pedal, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"): the TS808's sea-green box with its sloped top, the three knobs in a
// triangle (DRIVE and LEVEL up top, TONE under the light), the white frame line, OUTPUT and INPUT printed sideways,
// the square switch, and FROST where Ibanez was -- places measured off a photo of a real TS808 (Wikimedia Commons,
// "Ibanez TS808 Tube Screamer (48588080527) (cropped).jpg"). The printing follows the Model setting. The input trim
// and the Model choice are not on the real pedal: they sit beside it. Every word 13 pt or more (FrostSuite SUITE.md
// "Readable windows"); he is colour-blind, so choices read by frame, lightness and words. The switch is the PROPOSED
// ON parameter (the pedal has none yet).
#include "../src/tubescreamer.hpp"
#include <iterator>
using tubescreamer::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostTubeScreamerView_2
#define FACTORY_CLASS FrostTubeScreamerViewFactory_2
#define PV_BASE FrostTubeScreamerViewBase_2
#include "pedal_view.h"
using namespace tubescreamer;

static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 720, H = 676;
static const NSRect kBody = NSMakeRect(60, 36, 330, 600);              // the TS808's face, top to toe
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = {
    {kDrive, bx(0.21), by(0.13), 42, kParams[kDrive].name}, {kLevel, bx(0.79), by(0.13), 42, kParams[kLevel].name},
    {kTone, bx(0.5), by(0.25), 42, kParams[kTone].name}, {kInput, 565, 500, 34, kParams[kInput].name},
};
static const Picker kPickers[] = { {kModel, 490, 170, 150, 50, 3, true} };
static const NSRect kSwitch = NSMakeRect(bx(0.285), by(0.71), 0.43 * 330, 0.16 * 600);
static const int kGreen = 0x14a884, kPrint = 0xf4f6f2;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    NSRect r = kBody; CGFloat bw = r.size.width;
    [self wedge:r color:kGreen radius:14 slope:0.358 g:g];

    // the light, then the knobs with their printed dot scales
    [self led:kOn x:NSMidX(r) y:by(0.04) g:g];
    for (int i = 0; i < 3; i++) {
        const Ctl &k = kKnobs[i];
        for (int d = 0; d <= 10; d++) {
            CGPoint p = polar(k.x, k.y, k.r + 8, -0.75 * M_PI + 1.5 * M_PI * d / 10);
            [rgb(kPrint, 0.85) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(p.x - 1.8, p.y - 1.8, 3.6, 3.6)] fill];
        }
        [self capKnob:k labelDY:(i == 2 ? -66 : 58) ink:kPrint chrome:NO g:g];
    }

    // the frame line, broken round OUTPUT, INPUT and the logo
    NSFont *side = font(@"AvenirNextCondensed-DemiBold", [self pt:14]);
    NSRect frame = NSMakeRect(bx(0.07), by(0.455), 0.86 * bw, by(0.977) - by(0.455));
    NSRect outR = NSMakeRect(frame.origin.x - 12, by(0.47), 24, 70), inR = NSMakeRect(NSMaxX(frame) - 12, by(0.47), 24, 60);
    NSRect logoR = NSMakeRect(NSMidX(r) - 62, NSMaxY(frame) - 14, 124, 28);
    CGContextSaveGState(g);
    NSBezierPath *clip = [NSBezierPath bezierPathWithRect:self.bounds];
    [clip appendBezierPathWithRect:outR]; [clip appendBezierPathWithRect:inR]; [clip appendBezierPathWithRect:logoR];
    clip.windingRule = NSWindingRuleEvenOdd; [clip addClip];
    NSBezierPath *fl = [NSBezierPath bezierPathWithRoundedRect:frame xRadius:6 yRadius:6];
    fl.lineWidth = 2; [rgb(kPrint, 0.9) setStroke]; [fl stroke];
    CGContextRestoreGState(g);
    [self vtext:@"OUTPUT" x:NSMidX(outR) y:NSMidY(outR) font:side color:rgb(kPrint) kern:1];
    [self vtext:@"INPUT" x:NSMidX(inR) y:NSMidY(inR) font:side color:rgb(kPrint) kern:1];

    // the printing, as the chosen model wears it
    int m = (int)std::lround([self get:kModel]);
    text(@"TUBE SCREAMER", NSMidX(r), by(0.54), font(@"AvenirNextCondensed-DemiBold", 0.105 * bw), rgb(kPrint), 0.5);
    text(m == 0 ? @"Overdrive Pro   TS808" : [NSString stringWithFormat:@"%s", kModels[m]], NSMidX(r), by(0.595),
         font(@"HelveticaNeue-Medium", [self pt:16]), rgb(kPrint), 0.5);

    // the square switch: a bright face in a metal frame; pressed, the face sits lower and darker
    BOOL down = _pressed == kOn;
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 4), 6, rgb(0x000000, 0.6).CGColor);
    [rgb(0x8d8f92) setFill]; [[NSBezierPath bezierPathWithRoundedRect:kSwitch xRadius:5 yRadius:5] fill];
    CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0xe9eaec), rgb(0x9fa1a5), rgb(0x6f7175)]]
        drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:kSwitch xRadius:5 yRadius:5] angle:-60];
    NSRect face = NSInsetRect(kSwitch, 12, 12); if (down) face = NSOffsetRect(face, 0, 2);
    [[[NSGradient alloc] initWithColors:down ? @[rgb(0x9b9da1), rgb(0x76787c)] : @[rgb(0xd8d9dc), rgb(0xa9abaf)]]
        drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:face xRadius:3 yRadius:3] angle:-90];
    [rgb(0x000000, 0.45) setStroke]; NSBezierPath *fb = [NSBezierPath bezierPathWithRoundedRect:face xRadius:3 yRadius:3];
    fb.lineWidth = 1.2; [fb stroke];

    text(@"❄ FROST", NSMidX(logoR), NSMidY(logoR), font(@"Futura-CondensedExtraBold", [self pt:22]), rgb(kPrint), 2);

    // beside the pedal: what the real one does not have
    [self aside:565 y:130];
    text([@(kParams[kModel].name) uppercaseString], 565, 156, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self picker:kPickers[0] names:kModels g:g];
    [self knob:kKnobs[3] g:g];
}
- (NSString *)valueText:(int)p { return p == kInput ? [NSString stringWithFormat:@"%.1f", [self get:p]] : [super valueText:p]; }
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p { return NSPointInRect(p, kSwitch) || std::hypot(p.x - NSMidX(kBody), p.y - by(0.04)) <= 16 ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Tube Screamer circuit")
