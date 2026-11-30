// DESIGN 2026-11-23: the Dumble's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle
// by au/build-dumble.sh); also drawn without a plugin by PedalCircuits' tools/design-views.sh ../FrostAmps/au/Dumble.
// The real amp, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where they are but clearly be
// frost versions"): the Steel String Singer head in John Mayer's rig -- black tolex with chrome corners, the silver
// faceplate with black printing, two inputs at the left, nine chrome knobs, five small red-capped toggles, the
// "STEEL-STRING SINGER" lettering (a bold italic serif: Georgia here) with "by DUMBLE" under it (FROST where DUMBLE was), the red jewel at the right, and the
// black grille with its silver diamond lattice inside a white piping -- from the Flickr photo 4778288550 ("Dumble Steel
// String Singer | John Mayer's ...", live.staticflickr.com, found by image search 2026-11-23); every place is a fraction
// of the faceplate measured off it. The photo is 1024 px, so the faceplate's words cannot be read: the names here are
// the #002 drawing's own controls (SSS-No-002-colgan-ampgarage.asc: VOL, BRIGHT, GUITARMIC, DEEP, TREB, MID, BASS, High,
// Low, REV, REVSEND, REVRET, ACCENT, MASTER) laid on the photo's nine knobs and five toggles in that order, which fits
// the count exactly; the order of the three toggles in the first group is not legible. NOTE schematics/dumble-sss-002/
// SOURCE.md says #002's faceplate has no master and no accent: this photo shows nine knobs, so one of the two is wrong.
// The engine has VOLUME, BRIGHT, GTR/MIC, DEEP, TREBLE, MIDDLE, BASS, HIGH, LOW; REVERB, SEND, RETURN, ACCENT and
// MASTER are not in it (the reverb is its own Frost plugin; the drawing's master is a fixed 1M), so they are drawn dim
// and do not move. HIGH and LOW are the 7-way switches: click the left or right half to step. The jewel is the plugin's
// On (its footswitch), also beside the amp. Every word 13 pt or more; he is colour-blind: a toggle's state is where its
// lever points, a switch's position is its number, never a hue.
#include "../src/dumble.hpp"
#include <iterator>
using dumble::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostDumbleView_2
#define FACTORY_CLASS FrostDumbleViewFactory_2
#define PV_BASE FrostDumbleViewBase_2
#include "../../PedalCircuits/au/pedal_view.h"
using namespace dumble;

static const int kOn = (int)std::size(kParams);                       // the footswitch (pedal_au.hpp's "On")
static const CGFloat W = 1360, H = 600, kSX = 1232;
static const NSRect kHead = NSMakeRect(30, 70, 1072, 490);
static const NSRect kPlate = NSMakeRect(63, 111, 1000, 92), kGrille = NSMakeRect(67, 213, 1000, 312);
static CGFloat px(CGFloat f) { return kPlate.origin.x + f * kPlate.size.width; }   // the photo's fractions of the faceplate
static const CGFloat kKY = 152, kKR = 22;
// the nine knobs (-2: on the amp, not in the engine)
static const Ctl kKnobs[] = {
    {pVolume, px(0.108), kKY, kKR, "Volume"}, {pTreble, px(0.244), kKY, kKR, "Treble"}, {pMiddle, px(0.307), kKY, kKR, "Middle"},
    {pBass, px(0.369), kKY, kKR, "Bass"}, {pHigh, px(0.432), kKY, kKR, "High"}, {pLow, px(0.495), kKY, kKR, "Low"},
    {-2, px(0.579), kKY, kKR, "Send"}, {-2, px(0.643), kKY, kKR, "Return"}, {-2, px(0.724), kKY, kKR, "Master"},
};
// the five toggles: param (-2 = not in the engine), x
struct Tog { int param; CGFloat x; };
static const Tog kToggles[] = { {pBright, px(0.151)}, {pInput, px(0.177)}, {pDeep, px(0.203)}, {-2, px(0.537)}, {-2, px(0.685)} };
static const NSPoint kInTop = {px(0.049), 144}, kInBot = {px(0.049), 182};
static const NSPoint kJewel = {px(0.952), 156}, kLed = {kSX - 40, 96};
static const int kPrint = 0x141414;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (float)norm:(int)p { return p < 0 ? 0.5f : [super norm:p]; }        // the dim knobs sit at noon
- (BOOL)isSwitch:(int)p { return p == pHigh || p == pLow; }

// a chrome knob as on the photo: a knurled chrome skirt, a black line; HIGH and LOW are 7-way switches, with their 7
// stops as dots round them, the chosen one big, and the position in their name
- (void)chromeKnob:(const Ctl &)k g:(CGContextRef)g {
    BOOL live = k.param >= 0, sw = [self isSwitch:k.param];
    CGFloat cx = k.x, cy = k.y, r = k.r;
    int pos = sw ? (int)std::lround([self get:k.param]) : 0;
    CGFloat a = sw ? -0.75 * M_PI + 1.5 * M_PI * pos / 6.0 : -0.75 * M_PI + 1.5 * M_PI * [self norm:k.param];
    CGContextSaveGState(g); if (!live) CGContextSetAlpha(g, 0.42);
    if (sw)
        for (int i = 0; i < 7; i++) {
            CGPoint d = polar(cx, cy, r + 7, -0.75 * M_PI + 1.5 * M_PI * i / 6.0); CGFloat dr = i == pos ? 3.5 : 1.6;
            [rgb(kPrint, i == pos ? 1.0 : 0.6) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(d.x - dr, d.y - dr, 2 * dr, 2 * dr)] fill];
        }
    NSRect o = NSMakeRect(cx - r, cy - r, 2 * r, 2 * r);
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 3), 4, rgb(0x000000, 0.55).CGColor);
    [rgb(0x8a8a90) setFill]; [[NSBezierPath bezierPathWithOvalInRect:o] fill]; CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0xfafafc), rgb(0xa8a8ae), rgb(0x6a6a70), rgb(0xdcdce0)]] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:o] angle:-55];
    NSBezierPath *edge = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(o, 0.75, 0.75)];   // a dark edge off the silver plate
    edge.lineWidth = 1.5; [rgb(0x2a2a2c, 0.9) setStroke]; [edge stroke];
    for (int i = 0; i < 30; i++) {                                     // the knurl
        NSBezierPath *rd = [NSBezierPath bezierPath]; CGFloat t = 2 * M_PI * i / 30;
        [rd moveToPoint:polar(cx, cy, r * 0.72, t)]; [rd lineToPoint:polar(cx, cy, r * 0.97, t)];
        rd.lineWidth = 1; [rgb(0x000000, 0.18) setStroke]; [rd stroke];
    }
    CGFloat cr = r * 0.62;
    [[[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xc8c8ce), rgb(0x909096)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - cr, cy - cr, 2 * cr, 2 * cr)] angle:-60];
    NSBezierPath *ptr = [NSBezierPath bezierPath]; [ptr moveToPoint:polar(cx, cy, r * 0.15, a)]; [ptr lineToPoint:polar(cx, cy, r * 0.95, a)];
    ptr.lineWidth = 5; ptr.lineCapStyle = NSLineCapStyleRound; [rgb(0x0a0a0a) setStroke]; [ptr stroke];
    NSString *name = [[NSString stringWithUTF8String:k.label] uppercaseString];
    if (sw) name = [NSString stringWithFormat:@"%@ %d", name, pos + 1];
    text(name, cx, cy + r + 15, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(kPrint), 0.8);
    CGContextRestoreGState(g);
    if (live && !sw && _drag == k.param) text([self valueText:k.param], cx, cy - r - 14, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(kPrint));
}
// a mini toggle with a red cap, as on the photo; the lever points up or down (the state reads by where it points)
- (void)miniToggle:(const Tog &)t g:(CGContextRef)g {
    BOOL live = t.param >= 0, up = live ? [self get:t.param] >= 0.5f : NO;
    if (t.param == pInput) up = [self get:pInput] < 0.5f;              // up is GTR, down MIC
    CGContextSaveGState(g); if (!live) CGContextSetAlpha(g, 0.42);
    NSPoint c = NSMakePoint(t.x, kKY);
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 7, c.y - 7, 14, 14)] angle:-60];
    NSBezierPath *lv = [NSBezierPath bezierPath]; [lv moveToPoint:c]; [lv lineToPoint:NSMakePoint(c.x, c.y + (up ? -12 : 12))];
    lv.lineWidth = 3; [rgb(0xc8c8cc) setStroke]; [lv stroke];
    NSRect cap = NSMakeRect(c.x - 5, c.y + (up ? -24 : 10), 10, 14);
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 2), 2, rgb(0x000000, 0.5).CGColor);
    [[[NSGradient alloc] initWithColors:@[rgb(0xd03a2a), rgb(0x7a1410)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:cap xRadius:2 yRadius:2] angle:-90];
    CGContextRestoreGState(g);
    CGContextRestoreGState(g);
}

- (void)drawHead:(CGContextRef)g {
    [self tolex:kHead color:0x141414 strap:0x141414 g:g];
    for (NSPoint c : {NSMakePoint(NSMinX(kHead), NSMinY(kHead)), NSMakePoint(NSMaxX(kHead), NSMinY(kHead)),
                      NSMakePoint(NSMinX(kHead), NSMaxY(kHead)), NSMakePoint(NSMaxX(kHead), NSMaxY(kHead))}) {   // the chrome corners
        NSRect cr = NSMakeRect(c.x - (c.x > NSMidX(kHead) ? 30 : 0), c.y - (c.y > NSMidY(kHead) ? 30 : 0), 30, 30);
        [[[NSGradient alloc] initWithColors:@[rgb(0xf4f4f6), rgb(0x9a9aa0), rgb(0xd8d8dc)]] drawInBezierPath:
            [NSBezierPath bezierPathWithRoundedRect:cr xRadius:7 yRadius:7] angle:-45];
    }
    // the grille: black cloth, a silver diamond lattice, the white piping round it
    NSBezierPath *gp = [NSBezierPath bezierPathWithRect:kGrille];
    [rgb(0x0b0b0c) setFill]; [gp fill];
    CGContextSaveGState(g); [gp addClip];
    const CGFloat dw = 55, dh = 68;                                    // one diamond, as on the photo: 18 across, taller than wide
    for (CGFloat x0 = kGrille.origin.x - 2 * kGrille.size.height; x0 < NSMaxX(kGrille) + 2 * kGrille.size.height; x0 += dw)
        for (int s : {1, -1}) {
            NSBezierPath *l = [NSBezierPath bezierPath];
            [l moveToPoint:NSMakePoint(x0, kGrille.origin.y)];
            [l lineToPoint:NSMakePoint(x0 + s * kGrille.size.height * dw / dh, NSMaxY(kGrille))];   // a diamond dw wide, dh tall
            l.lineWidth = 1.6; [rgb(0xc4c8c4, 0.85) setStroke]; [l stroke];
        }
    CGContextRestoreGState(g);
    NSBezierPath *pipe = [NSBezierPath bezierPathWithRect:NSInsetRect(kGrille, -2, -2)]; pipe.lineWidth = 3; [rgb(0xe8e8e4) setStroke]; [pipe stroke];
    // the faceplate: silver, black printing
    NSBezierPath *pp = [NSBezierPath bezierPathWithRoundedRect:kPlate xRadius:3 yRadius:3];
    [[[NSGradient alloc] initWithColors:@[rgb(0xf2f2ee), rgb(0xdcdcd6), rgb(0xc8c8c2)]] drawInBezierPath:pp angle:-90];
    [rgb(0x6a6a66, 0.8) setStroke]; pp.lineWidth = 1; [pp stroke];
    NSFont *lab = font(@"AvenirNextCondensed-Bold", [self pt:13]);
    NSColor *ink = rgb(kPrint);
    for (NSPoint j : {kInTop, kInBot}) {
        [rgb(0x1a1a1a) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(j.x - 11, j.y - 11, 22, 22)] fill];
        [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(j.x - 9, j.y - 9, 18, 18)] angle:-60];
        [rgb(0x050505) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(j.x - 4.5, j.y - 4.5, 9, 9)] fill];
    }
    text(@"IN", kInTop.x - 28, (kInTop.y + kInBot.y) / 2, lab, ink, 1);
    for (const Tog &t : kToggles) [self miniToggle:t g:g];
    text(@"BRIGHT", kToggles[0].x, kPlate.origin.y + 12, lab, ink, 0.5);
    text(@"DEEP", kToggles[2].x + 6, kPlate.origin.y + 12, lab, ink, 0.5);
    text(@"GTR / MIC", kToggles[1].x, kKY + 33, lab, ink, 0.5);
    CGContextSaveGState(g); CGContextSetAlpha(g, 0.42);
    text(@"REVERB", kToggles[3].x, kPlate.origin.y + 12, lab, ink, 0.5);
    text(@"ACCENT", kToggles[4].x, kPlate.origin.y + 12, lab, ink, 0.5);
    CGContextRestoreGState(g);
    for (const Ctl &k : kKnobs) [self chromeKnob:k g:g];
    // the model's lettering kept; FROST where "by DUMBLE" was
    NSFont *sl = font(@"Georgia-BoldItalic", 19);
    CGFloat sx = px(0.855);
    text(@"STEEL-", sx - 14, kPlate.origin.y + 16, sl, ink, 1);
    text(@"STRING", sx, kPlate.origin.y + 36, sl, ink, 1);
    text(@"SINGER", sx + 10, kPlate.origin.y + 56, sl, ink, 1);
    text(@"by ❄ FROST", sx + 6, kPlate.origin.y + 78, font(@"Georgia-BoldItalic", [self pt:15]), ink, 1);
    [self lamp:kJewel radius:9 on:[self get:kOn] >= 0.5f g:g];
    // the guitar in the lower input, out to the left as on the photo
    [self plug:kInBot to:NSMakePoint(14, H + 20) c1:NSMakePoint(kInBot.x - 70, kInBot.y + 10) c2:NSMakePoint(0, 380) g:g];
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self drawHead:g];
    NSFont *f13 = font(@"AvenirNextCondensed-Bold", [self pt:13]), *f14 = font(@"AvenirNextCondensed-Bold", [self pt:14]);
    [self aside:kSX y:40 thing:@"AMP"];
    [self led:kOn x:kLed.x y:kLed.y g:g];
    text(@"THE FOOTSWITCH", kSX, kLed.y + 30, f13, rgb(_ink, 0.7), 1.5);
    text([NSString stringWithFormat:@"INPUT: %s", kInputs[(int)std::lround([self get:pInput])]].uppercaseString, kSX, 180, f14, rgb(_ink), 1.5);
    text(@"BRIGHT", kSX - 50, 214, f13, rgb(_ink, 0.8), 1);
    text([self get:pBright] >= 0.5f ? @"ON" : @"OFF", kSX - 50, 234, f14, rgb(_ink), 1);
    text(@"DEEP", kSX + 50, 214, f13, rgb(_ink, 0.8), 1);
    text([self get:pDeep] >= 0.5f ? @"ON" : @"OFF", kSX + 50, 234, f14, rgb(_ink), 1);
    text(@"HIGH AND LOW: CLICK", kSX, 286, f13, rgb(_ink, 0.7), 1);
    text(@"LEFT OR RIGHT HALF", kSX, 306, f13, rgb(_ink, 0.7), 1);
    text(@"DIM: NOT IN THIS AMP'S", kSX, 350, f13, rgb(_ink, 0.6), 1);
    text(@"CIRCUIT. THE REVERB IS", kSX, 370, f13, rgb(_ink, 0.6), 1);
    text(@"FROST SPRING REVERB", kSX, 390, f13, rgb(_ink, 0.6), 1);
}
- (NSString *)valueText:(int)p { return [NSString stringWithFormat:@"%.1f", [self get:p]]; }
- (int)knobAt:(NSPoint)p {
    for (const Ctl &k : kKnobs)
        if (k.param >= 0 && ![self isSwitch:k.param] && std::hypot(p.x - k.x, p.y - k.y) <= k.r + 8) return k.param;
    return -1;
}
- (int)choiceAt:(NSPoint)p param:(int *)param {                      // HIGH and LOW: the left half steps down, the right up
    for (const Ctl &k : kKnobs)
        if ([self isSwitch:k.param] && std::hypot(p.x - k.x, p.y - k.y) <= k.r + 10) {
            int pos = (int)std::lround([self get:k.param]);
            *param = k.param; return std::clamp(pos + (p.x < k.x ? -1 : 1), 0, 6);
        }
    return -1;
}
- (int)switchAt:(NSPoint)p {
    if (std::hypot(p.x - kLed.x, p.y - kLed.y) <= 16 || std::hypot(p.x - kJewel.x, p.y - kJewel.y) <= 16) return kOn;
    for (const Tog &t : kToggles)
        if (t.param >= 0 && std::fabs(p.x - t.x) <= 10 && std::fabs(p.y - kKY) <= 26) return t.param;
    return -1;
}
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Dumble")
