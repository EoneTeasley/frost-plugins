// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real cabinet, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"), drawn as the Cabinet setting says:
//  - Vibratone (Leslie 16): Fender's tall black-tolex box, metal corners, the silver grille over the whole front and
//    the aluminium strip a third of the way down with the script logo and VIBRATONE in red -- from photos of 1967
//    ones (image search, 2026-11-23); FROST where the Fender script was;
//  - Leslie 122/147: the tall walnut cabinet, its top, the raised front panel, three louvre slots high (the horn) and
//    five low (the drum), the recessed plinth -- from photos of 122s (image search, 2026-11-23); a small FROST plate
//    under the top louvres.
// The real cabinets have no knobs: everything the engine has sits beside it -- the mics seen from above (MIC
// DISTANCE and MIC SPREAD put them), the cabinet, the speed (the real thing's speed switch), the ON light (the
// footswitch parameter the window macro adds), acceleration and the drive of the amp in front. Every word 13 pt or more (FrostSuite SUITE.md "Readable
// windows"); he is colour-blind, so choices read by frame, lightness and words.
#include "../src/rotary.hpp"
#include <iterator>
using rotary::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostRotaryView_2
#define FACTORY_CLASS FrostRotaryViewFactory_2
#define PV_BASE FrostRotaryViewBase_2
#include "pedal_view.h"
using namespace rotary;

static const int kOn = (int)std::size(kParams);                       // the footswitch (FROST_PEDAL_AU_WINDOW)
static const CGFloat W = 1300, H = 680, kSX = 1110;                  // kSX: the middle of the right column
static const NSRect kBox = NSMakeRect(70, 96, 400, 540);
static const NSRect kTop = NSMakeRect(510, 96, 380, 380);              // the mics, seen from above
static const Ctl kKnobs[] = {
    {kMicDist, 600, 560, 30, kParams[kMicDist].name}, {kMicSpread, 800, 560, 30, kParams[kMicSpread].name},
    {kAccel, kSX - 75, 560, 30, kParams[kAccel].name}, {kDrive, kSX + 75, 560, 30, kParams[kDrive].name},
};
static const NSPoint kLed = {kSX - 35, 470};
static const Picker kPickers[] = { {kCabinet, kSX - 140, 120, 280, 50, 2, true}, {kSpeed, kSX - 140, 300, 280, 50, 2, true} };

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }

- (void)drawVibratone:(CGContextRef)g {
    NSRect b = kBox; NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:b xRadius:10 yRadius:10];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [rgb(0x1a1a1c) setFill]; [box fill]; CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0x2a2a2d), rgb(0x161618), rgb(0x0c0c0d)]] drawInBezierPath:box angle:-90];
    [self hammertone:box rect:b g:g];
    // the handle on top
    NSRect h = NSMakeRect(NSMidX(b) - 70, b.origin.y - 24, 140, 18);
    NSBezierPath *hp = [NSBezierPath bezierPathWithRoundedRect:h xRadius:8 yRadius:8];
    [[[NSGradient alloc] initWithColors:@[rgb(0x4a4a50), rgb(0x141416)]] drawInBezierPath:hp angle:-90];
    hp.lineWidth = 1.5; [rgb(0x8a8a90, 0.8) setStroke]; [hp stroke];
    // the silver grille over the whole front
    NSRect gr = NSInsetRect(b, 26, 26);
    CGContextSaveGState(g); NSRectClip(gr);
    [rgb(0x86888c) setFill]; NSRectFill(gr);
    for (CGFloat x = gr.origin.x + 3; x < NSMaxX(gr); x += 6) {
        [rgb(0x2a2a2e, 0.55) setFill]; NSRectFillUsingOperation(NSMakeRect(x, gr.origin.y, 2, gr.size.height), NSCompositingOperationSourceOver);
        [rgb(0xe2e2e6, 0.5) setFill]; NSRectFillUsingOperation(NSMakeRect(x + 2, gr.origin.y, 1, gr.size.height), NSCompositingOperationSourceOver);
    }
    for (CGFloat y = gr.origin.y + 3; y < NSMaxY(gr); y += 6) {
        [rgb(0x2a2a2e, 0.4) setFill]; NSRectFillUsingOperation(NSMakeRect(gr.origin.x, y, gr.size.width, 2), NSCompositingOperationSourceOver);
    }
    CGContextRestoreGState(g);
    [rgb(0x000000, 0.6) setStroke]; NSBezierPath *gb = [NSBezierPath bezierPathWithRect:gr]; gb.lineWidth = 2; [gb stroke];
    // the aluminium strip: the script logo (FROST where Fender was) and VIBRATONE in red
    NSRect strip = NSMakeRect(gr.origin.x, gr.origin.y + 0.27 * gr.size.height, gr.size.width, 36);
    [[[NSGradient alloc] initWithColors:@[rgb(0xf2f2f4), rgb(0xb0b2b6), rgb(0xd8dade)]] drawInRect:strip angle:-90];
    [rgb(0x000000, 0.4) setStroke]; NSBezierPath *sb = [NSBezierPath bezierPathWithRect:strip]; sb.lineWidth = 1; [sb stroke];
    text(@"❄ Frost", strip.origin.x + 92, NSMidY(strip) - 2, font(@"BrushScriptMT", 34), rgb(0x1c1c1e));
    text(@"VIBRATONE", strip.origin.x + 252, NSMidY(strip), font(@"Futura-CondensedExtraBold", [self pt:19]), rgb(0xc4221c), 2);
    // the metal corners
    for (int i = 0; i < 4; i++) {
        CGFloat x = i % 2 ? NSMaxX(b) - 30 : b.origin.x, y = i / 2 ? NSMaxY(b) - 30 : b.origin.y;
        NSBezierPath *c = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x, y, 30, 30) xRadius:7 yRadius:7];
        [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:c angle:-60];
        [rgb(0x000000, 0.4) setStroke]; c.lineWidth = 1; [c stroke];
    }
}

- (void)drawLeslie:(CGContextRef)g {
    NSRect plinth = NSMakeRect(kBox.origin.x + 16, NSMaxY(kBox) - 34, kBox.size.width - 32, 34);
    NSRect body = NSMakeRect(kBox.origin.x, kBox.origin.y + 18, kBox.size.width, kBox.size.height - 18 - 34);
    NSRect top = NSMakeRect(kBox.origin.x - 8, kBox.origin.y, kBox.size.width + 16, 22);
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [rgb(0x4a2a16) setFill]; NSRectFill(body); NSRectFill(plinth);
    CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0x2a170c), rgb(0x1a0e07)]] drawInRect:plinth angle:-90];
    NSGradient *wood = [[NSGradient alloc] initWithColors:@[rgb(0x7a4a2a), rgb(0x5e361d), rgb(0x6c4024)]];
    [wood drawInRect:body angle:0];
    CGContextSaveGState(g); NSRectClip(body);                          // the walnut's grain: long wavering lines
    for (int i = 0; i < 46; i++) {
        CGFloat x0 = body.origin.x + i * body.size.width / 46 + (i * 37 % 7);
        NSBezierPath *ln = [NSBezierPath bezierPath]; [ln moveToPoint:NSMakePoint(x0, body.origin.y)];
        for (CGFloat y = body.origin.y; y <= NSMaxY(body); y += 20) [ln lineToPoint:NSMakePoint(x0 + 3 * std::sin(y * 0.021 + i), y)];
        ln.lineWidth = 1; [rgb(i % 3 ? 0x2a1408 : 0xa06a40, i % 3 ? 0.18 : 0.12) setStroke]; [ln stroke];
    }
    CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0x8a5632), rgb(0x5a3219)]] drawInRect:top angle:-90];
    [rgb(0x000000, 0.45) setStroke]; NSBezierPath *tb = [NSBezierPath bezierPathWithRect:top]; tb.lineWidth = 1; [tb stroke];
    // the raised front panel: a groove round it
    NSRect panel = NSInsetRect(body, 18, 16);
    [rgb(0x1e0f06, 0.7) setStroke]; NSBezierPath *pb = [NSBezierPath bezierPathWithRect:panel]; pb.lineWidth = 2.5; [pb stroke];
    [rgb(0xc08a58, 0.25) setStroke]; NSBezierPath *pl = [NSBezierPath bezierPathWithRect:NSInsetRect(panel, 2, 2)]; pl.lineWidth = 1; [pl stroke];
    // the louvres: three high for the horn, five low for the drum
    auto slots = [&](CGFloat y0, int n) {
        for (int i = 0; i < n; i++) {
            NSRect s = NSMakeRect(panel.origin.x + 0.12 * panel.size.width, y0 + i * 22, 0.76 * panel.size.width, 10);
            [rgb(0x0a0503) setFill]; [[NSBezierPath bezierPathWithRoundedRect:s xRadius:5 yRadius:5] fill];
            [rgb(0xc08a58, 0.3) setFill]; NSRectFillUsingOperation(NSMakeRect(s.origin.x + 5, NSMaxY(s), s.size.width - 10, 1.5), NSCompositingOperationSourceOver);
        }
    };
    slots(panel.origin.y + 24, 3);
    slots(NSMaxY(panel) - 24 - 4 * 22 - 10, 5);
    // the small plate under the top louvres, FROST on it
    NSRect plate = NSMakeRect(NSMidX(panel) - 62, panel.origin.y + 112, 124, 30);
    [[[NSGradient alloc] initWithColors:@[rgb(0xe8d08a), rgb(0xa88a44), rgb(0xd8bc74)]] drawInBezierPath:
        [NSBezierPath bezierPathWithRoundedRect:plate xRadius:5 yRadius:5] angle:-90];
    text(@"❄ FROST", NSMidX(plate), NSMidY(plate), font(@"Copperplate-Bold", [self pt:17]), rgb(0x2a1a08), 2);
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    if (std::lround([self get:kCabinet]) == 0) [self drawVibratone:g]; else [self drawLeslie:g];
    NSFont *f13 = font(@"AvenirNextCondensed-Bold", [self pt:13]), *f14 = font(@"AvenirNextCondensed-Bold", [self pt:14]);
    [self aside:(NSMinX(kTop) + kSX + 140) / 2 y:36];

    // the mics, from above: the cabinet, the drum (dashed), the horn; the front is down
    [rgb(0x000000, 0.25) setFill]; [[NSBezierPath bezierPathWithRoundedRect:kTop xRadius:10 yRadius:10] fill];
    CGFloat cx = NSMidX(kTop), cy = kTop.origin.y + 90, scale = 0.85;   // 0.85 px per cm: 30-300 cm fits
    NSRect cab = NSMakeRect(cx - 35 * scale, cy - 27 * scale, 70 * scale, 54 * scale);
    [rgb(std::lround([self get:kCabinet]) == 0 ? 0x2a2a2d : 0x6c4024) setFill]; [[NSBezierPath bezierPathWithRoundedRect:cab xRadius:4 yRadius:4] fill];
    [rgb(0xffffff, 0.35) setStroke]; NSBezierPath *cb = [NSBezierPath bezierPathWithRoundedRect:cab xRadius:4 yRadius:4]; cb.lineWidth = 1.5; [cb stroke];
    CGFloat dr = 20 * scale;
    NSBezierPath *drum = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - dr, cy - dr, 2 * dr, 2 * dr)];
    CGFloat dash[] = {4, 4}; [drum setLineDash:dash count:2 phase:0]; drum.lineWidth = 1.5; [rgb(_ink, 0.6) setStroke]; [drum stroke];
    text(@"THE MICS, FROM ABOVE", cx, kTop.origin.y + 22, f13, rgb(_ink, 0.7), 2);
    text(@"FRONT", cx, NSMaxY(cab) + 14, f13, rgb(_ink, 0.7), 2);
    CGFloat d = [self get:kMicDist] * scale, half = [self get:kMicSpread] * M_PI / 360;
    for (int s = -1; s <= 1; s += 2) {
        CGPoint m = polar(cx, cy, d, M_PI + s * half);
        m.x = std::fmin(NSMaxX(kTop) - 20, std::fmax(kTop.origin.x + 20, m.x)); m.y = std::fmin(NSMaxY(kTop) - 20, m.y);
        NSBezierPath *line = [NSBezierPath bezierPath]; [line moveToPoint:NSMakePoint(cx, cy)]; [line lineToPoint:m];
        CGFloat dd[] = {3, 4}; [line setLineDash:dd count:2 phase:0]; line.lineWidth = 1.5; [rgb(_ink, 0.45) setStroke]; [line stroke];
        [rgb(0xfff6dc) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(m.x - 12, m.y - 12, 24, 24)] fill];
        [rgb(0x000000, 0.8) setStroke]; NSBezierPath *mr = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(m.x - 12, m.y - 12, 24, 24)]; mr.lineWidth = 2; [mr stroke];
        text(m.x < cx ? @"L" : @"R", m.x, m.y, f13, rgb(0x15161a), 0);
    }
    [self knob:kKnobs[0] g:g]; [self knob:kKnobs[1] g:g];

    text([@(kParams[kCabinet].name) uppercaseString], kSX, 100, f14, rgb(_ink), 2);
    [self picker:kPickers[0] names:kCabinets g:g];
    text(@"SPEED · THE FOOTSWITCH", kSX, 280, f14, rgb(_ink), 2);
    [self picker:kPickers[1] names:kSpeeds g:g];
    [self led:kOn x:kLed.x y:kLed.y g:g];
    [self knob:kKnobs[2] g:g]; [self knob:kKnobs[3] g:g];
}
- (NSString *)valueText:(int)p {
    char t[32];   // inches and degrees as a player reads them (FrostSuite/kit/plain_words.hpp kPlainUnits)
    if ((p == kMicDist || p == kMicSpread) && frost::plainValue(kParams[p].name, [self get:p], t, sizeof t)) return @(t);
    return [super valueText:p];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p { return std::hypot(p.x - kLed.x, p.y - kLed.y) <= 16 ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Rotary Speaker")
