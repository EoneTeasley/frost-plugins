// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real unit, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"): Hendrix's own Shin-ei Uni-Vibe -- the grey box with its black front
// panel (VOLUME, the red-and-white CHORUS / VIBRATO rocker, INTENSITY, the fuse, the red pilot lamp, the jacks and the
// POWER switch) and the foot control beside it (chrome top, two rubber strips) that sets SPEED -- places measured off
// the photo of his unit at the EMP Museum (Wikimedia Commons, "Shin-ei Uni-Vibe (1968), Jimi Hendrix, EMP Museum
// (clean).jpg"). The script name stays (it is the unit's name); FROST is on the panel where the maker's plate would
// be. Every control is on the real unit, so nothing sits beside it; the POWER switch and lamp are the PROPOSED ON
// parameter (the pedal has none yet). Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); he is
// colour-blind, so the rocker reads by which half is pressed in and which word is bright, the lamp by lightness, the
// power lever by where it points.
#include "../src/univibe.hpp"
#include <iterator>
using univibe::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostUniVibeView_2
#define FACTORY_CLASS FrostUniVibeViewFactory_2
#define PV_BASE FrostUniVibeViewBase_2
#include "pedal_view.h"
using namespace univibe;

static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 960, H = 520;
static const NSRect kBox = NSMakeRect(270, 70, 660, 410);              // the main unit
static const NSRect kPanel = NSMakeRect(270 + 0.043 * 660, 70 + 0.018 * 410, 0.92 * 660, 0.79 * 410);
static CGFloat px(CGFloat f) { return kPanel.origin.x + f * kPanel.size.width; }
static CGFloat py(CGFloat f) { return kPanel.origin.y + f * kPanel.size.height; }
static const Ctl kKnobs[] = { {kVolume, px(0.094), py(0.41), 26, kParams[kVolume].name},
                              {kIntensity, px(0.535), py(0.40), 26, kParams[kIntensity].name} };
static const Ctl kTreadle = {kSpeed, 130, 96, 330, kParams[kSpeed].name};
static const CGFloat kTreadleW = 124;
static const NSRect kRocker = NSMakeRect(px(0.31) - 30, py(0.38) - 15, 60, 30);
static const NSPoint kPower = {px(0.92), py(0.77)}, kLamp = {px(0.92), py(0.38)};
static const int kGrey = 0x8a8c8e, kPrint = 0xf0f0f0;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    BOOL on = [self get:kOn] >= 0.5f;
    NSFont *lab = font(@"AvenirNextCondensed-DemiBold", [self pt:14]);

    // the foot control: a grey box under a chrome top with two rubber strips; drag it, toe = fast
    NSRect fb = NSMakeRect(kTreadle.x - kTreadleW / 2 - 22, kTreadle.y - 16, kTreadleW + 44, kTreadle.r + 32);
    NSBezierPath *fbp = [NSBezierPath bezierPathWithRoundedRect:fb xRadius:8 yRadius:8];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 12), 18, rgb(0x000000, 0.75).CGColor);
    [rgb(kGrey) setFill]; [fbp fill]; CGContextRestoreGState(g);
    [self hammertone:fbp rect:fb g:g];
    [self treadle:kTreadle width:kTreadleW strips:YES g:g];
    text([@(kParams[kSpeed].name) uppercaseString], kTreadle.x, NSMaxY(fb) + 44, lab, rgb(0xf3ead3), 2);

    // the main unit: grey box, black panel with a thin white border and a screw in each corner
    NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:kBox xRadius:8 yRadius:8];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [rgb(kGrey) setFill]; [box fill]; CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0xa2a4a6), rgb(kGrey), rgb(0x6c6e70)]] drawInBezierPath:box angle:-90];
    [self hammertone:box rect:kBox g:g];
    [rgb(0x000000, 0.55) setStroke]; box.lineWidth = 2; [box stroke];
    [[[NSGradient alloc] initWithColors:@[rgb(0x1a1a1c), rgb(0x0a0a0b)]] drawInBezierPath:
        [NSBezierPath bezierPathWithRoundedRect:kPanel xRadius:4 yRadius:4] angle:-90];
    NSBezierPath *border = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(kPanel, 9, 9) xRadius:3 yRadius:3];
    border.lineWidth = 1.2; [rgb(kPrint, 0.7) setStroke]; [border stroke];
    for (NSPoint c : {NSMakePoint(px(0.025), py(0.04)), NSMakePoint(px(0.975), py(0.04)), NSMakePoint(px(0.025), py(0.96)), NSMakePoint(px(0.975), py(0.96))})
        [self screw:c];

    // the name in its script, FROST on the panel's foot where the maker's plate would sit
    NSString *name = @"Uni-Vibe"; CGFloat size = 80;
    while (size > 20 && [name sizeWithAttributes:@{NSFontAttributeName: font(@"BrushScriptMT", size)}].width > 0.48 * kPanel.size.width) size -= 1;
    text(name, px(0.51), py(0.12), font(@"BrushScriptMT", size), rgb(0xd9d9dc));

    // the knobs, each with MIN / MAX printed under its ends
    for (const Ctl &k : kKnobs) {
        for (int d = 0; d <= 4; d++) {
            CGFloat t = -0.75 * M_PI + 1.5 * M_PI * d / 4;
            NSBezierPath *tk = [NSBezierPath bezierPath]; [tk moveToPoint:polar(k.x, k.y, k.r + 4, t)]; [tk lineToPoint:polar(k.x, k.y, k.r + 10, t)];
            tk.lineWidth = 1.5; [rgb(kPrint, 0.8) setStroke]; [tk stroke];
        }
        [self capKnob:k labelDY:60 ink:kPrint chrome:NO g:g];
        text(@"MIN", k.x - k.r * 0.95, k.y + k.r + 16, font(@"AvenirNextCondensed-DemiBold", [self pt:13]), rgb(kPrint, 0.75));
        text(@"MAX", k.x + k.r * 0.95, k.y + k.r + 16, font(@"AvenirNextCondensed-DemiBold", [self pt:13]), rgb(kPrint, 0.75));
    }

    // the rocker: red half CHORUS, white half VIBRATO; the chosen half is pressed in (darker) and its word is bright
    BOOL vib = [self get:kMode] >= 0.5f;
    NSRect lh = NSMakeRect(kRocker.origin.x, kRocker.origin.y, kRocker.size.width / 2, kRocker.size.height), rh = NSOffsetRect(lh, lh.size.width, 0);
    [rgb(0x2a2a2c) setFill]; [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(kRocker, -4, -4) xRadius:4 yRadius:4] fill];
    [[[NSGradient alloc] initWithColors:vib ? @[rgb(0xe8473a), rgb(0xb5281e)] : @[rgb(0x7a1a14), rgb(0x5a120e)]] drawInRect:lh angle:-90];
    [[[NSGradient alloc] initWithColors:vib ? @[rgb(0x9a9a9a), rgb(0x7a7a7a)] : @[rgb(0xffffff), rgb(0xd8d8d8)]] drawInRect:rh angle:-90];
    [rgb(0x000000, 0.6) setStroke]; NSBezierPath *rb = [NSBezierPath bezierPathWithRect:kRocker]; rb.lineWidth = 1.5; [rb stroke];
    text([@(kModeNames[0]) uppercaseString], NSMidX(lh) - 16, NSMaxY(kRocker) + 22, lab, rgb(kPrint, vib ? 0.45 : 1), 1, 0);
    text([@(kModeNames[1]) uppercaseString], NSMidX(rh) + 20, NSMaxY(kRocker) + 22, lab, rgb(kPrint, vib ? 1 : 0.45), 1, 0);

    // the fuse holder, and the pilot lamp: lit when the power is on
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(px(0.74) - 16, py(0.38) - 16, 32, 32)] angle:-60];
    [[[NSGradient alloc] initWithColors:@[rgb(0x4a4a4e), rgb(0x101012)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(px(0.74) - 12, py(0.38) - 12, 24, 24)] angle:-60];
    [self lamp:kLamp radius:13 on:on g:g];

    // the jacks and the POWER switch (lever up = ON, as printed)
    for (CGFloat f : {0.10, 0.22, 0.42}) [self jack:NSMakePoint(px(f), py(0.77)) g:g];
    text(@"INSTRUMENTS", px(0.16), py(0.77) + 32, lab, rgb(kPrint), 1);
    text(@"OUTPUT", px(0.42), py(0.77) + 32, lab, rgb(kPrint), 1);
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(px(0.62) - 17, py(0.77) - 17, 34, 34)] angle:-60];
    [rgb(0x050505) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(px(0.62) - 11, py(0.77) - 11, 22, 22)] fill];
    text(@"FOOT", px(0.62), py(0.77) + 26, lab, rgb(kPrint), 1); text(@"CONTROL", px(0.62), py(0.77) + 43, lab, rgb(kPrint), 1);
    BOOL down = _pressed == kOn;
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(kPower.x - 12, kPower.y - 12, 24, 24)] angle:-60];
    NSBezierPath *lever = [NSBezierPath bezierPath];
    [lever moveToPoint:kPower]; [lever lineToPoint:NSMakePoint(kPower.x, kPower.y + (on ? -24 : 24) * (down ? 0.8 : 1))];
    lever.lineWidth = 7; lever.lineCapStyle = NSLineCapStyleRound; [rgb(0xd8d8dc) setStroke]; [lever stroke];
    text(@"ON", kPower.x, kPower.y - 40, lab, rgb(kPrint, on ? 1 : 0.55), 1);
    text(@"POWER SW.", kPower.x, kPower.y + 42, lab, rgb(kPrint), 1);

    // FROST, on the grey lip under the panel
    text(@"❄ FROST", NSMidX(kBox), (NSMaxY(kPanel) + NSMaxY(kBox)) / 2, font(@"Futura-CondensedExtraBold", [self pt:22]), rgb(0x1c1c1e), 3);
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)sliderAt:(NSPoint)p {
    return NSPointInRect(p, NSMakeRect(kTreadle.x - kTreadleW / 2, kTreadle.y, kTreadleW, kTreadle.r)) ? kSpeed : -1;
}
- (const Ctl *)sliderFor:(int)param { return param == kSpeed ? &kTreadle : nullptr; }
- (int)switchAt:(NSPoint)p {
    if (NSPointInRect(p, NSInsetRect(kRocker, -10, -10))) return kMode;
    return std::hypot(p.x - kPower.x, p.y - kPower.y) <= 30 || std::hypot(p.x - kLamp.x, p.y - kLamp.y) <= 20 ? kOn : -1;
}
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Uni-Vibe circuit")
