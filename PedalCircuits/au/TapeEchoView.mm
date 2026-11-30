// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real machine, Frost version (his rule 2026-11-23: "stay the color and keep the knobs
// where they are but clearly be frost versions"), drawn as the Machine setting says:
//  - the Maestro Echoplex EP-3: the black case, the diamond-pattern tape cover with its rings and the ECHO DELAY lever
//    in its slot (drag it: TIME), the front panel with its two chicken-head knobs, jacks and red RECORDING lamp --
//    from a photo of a real EP-3 (equipboard.com via image search, 2026-11-23); FROST on the badge where Maestro was;
//  - the Roland RE-201 Space Echo: the silver name strip, the black panel with the VU meter, the green MODE SELECTOR
//    and the green knob panel, the silver jack strip -- places measured off Wikimedia Commons "RE201 Face.JPG"; FROST
//    where the Roland logo was. REPEAT RATE is TIME, INTENSITY is REPEATS, ECHO VOLUME is MIX, the MODE SELECTOR picks
//    the RE-201 machine (the engine has modes 1-4 and 11; the others are printed dim). The RE-201's knobs this engine
//    does not have (mic and instrument volume, bass, treble, reverb volume) are drawn dim and do not turn.
// Wow/flutter, tape age, the machine choice and the ON light (the footswitch) are not on the real units: they sit
// beside it. Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); he is colour-blind, so choices read
// by frame, lightness and words. ON is the PROPOSED parameter (the pedal has none yet).
#include "../src/tapeecho.hpp"
#include <iterator>
using tapeecho::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostTapeEchoView_2
#define FACTORY_CLASS FrostTapeEchoViewFactory_2
#define PV_BASE FrostTapeEchoViewBase_2
#include "pedal_view.h"
using namespace tapeecho;

static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 1330, H = 560;
// the RE-201, photo pixels (Commons "RE201 Face.JPG" at 800 wide) to window points
static const CGFloat kS = 1.2, kOX = 30, kOY = 60 - 40 * kS;
static CGFloat rx(CGFloat x) { return kOX + x * kS; }
static CGFloat ry(CGFloat y) { return kOY + y * kS; }
// the EP-3's case, cover and panel
static const NSRect kCase = NSMakeRect(40, 40, 940, 470);
static const NSRect kCover = NSMakeRect(80, 58, 860, 280), kFront = NSMakeRect(70, 356, 880, 136);
static const NSRect kSlot = NSMakeRect(80 + 0.42 * 860, 58 + 0.84 * 280 - 11, 0.36 * 860, 22);
static const Ctl kLever = {kTime, kSlot.origin.x + 18, NSMidY(kSlot), kSlot.size.width - 36, kParams[kTime].name};
static const Ctl kEPKnobs[] = { {kRepeats, 70 + 0.17 * 880, 356 + 0.6 * 136, 30, kParams[kRepeats].name},
                                {kMix, 70 + 0.26 * 880, 356 + 0.6 * 136, 30, kParams[kMix].name} };
static const Ctl kREKnobs[] = { {kTime, rx(452), ry(270), 24, "Repeat rate"}, {kRepeats, rx(522), ry(270), 24, "Intensity"},
                                {kMix, rx(600), ry(270), 24, "Echo volume"} };
static const Ctl kSideKnobs[] = { {kWow, 1100, 440, 28, kParams[kWow].name}, {kAge, 1240, 440, 28, kParams[kAge].name} };
static const NSPoint kMode = {rx(342), ry(222)};
static const int kModeNumber[] = {0, 1, 2, 3, 4, 11};                  // machine index -> RE-201 dial position
static const char *const kMachineGroups[] = {"Echoplex EP-3", "Roland RE-201"};
static const Picker kPickers[] = { {kMachine, 1050, 160, 240, 50, 2, true} };
static const NSPoint kLed = {1135, 82};
static const int kPrint = 0xf0f0f0;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (int)machine { return (int)std::lround([self get:kMachine]); }
- (float)norm:(int)p { return p < 0 ? 0.5f : [super norm:p]; }        // the dim knobs the engine does not have sit at noon

// a black knob of the old kind: a round boss with a long pointed head ("chicken head") pointing at the value
- (void)chickenHead:(const Ctl &)k g:(CGContextRef)g {
    CGFloat a = -0.75 * M_PI + 1.5 * M_PI * [self norm:k.param];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 3), 5, rgb(0x000000, 0.7).CGColor);
    NSBezierPath *h = [NSBezierPath bezierPath];
    CGPoint tip = polar(k.x, k.y, k.r * 1.25, a), l = polar(k.x, k.y, k.r * 0.55, a - M_PI / 2), r = polar(k.x, k.y, k.r * 0.55, a + M_PI / 2);
    CGPoint tail = polar(k.x, k.y, k.r * 0.7, a + M_PI);
    [h moveToPoint:tip]; [h curveToPoint:r controlPoint1:polar(k.x, k.y, k.r * 0.5, a + 0.35) controlPoint2:polar(k.x, k.y, k.r * 0.6, a + 1.1)];
    [h curveToPoint:l controlPoint1:polar(k.x, k.y, k.r * 1.1, a + M_PI - 0.3) controlPoint2:polar(k.x, k.y, k.r * 1.1, a + M_PI + 0.3)];
    [h curveToPoint:tip controlPoint1:polar(k.x, k.y, k.r * 0.6, a - 1.1) controlPoint2:polar(k.x, k.y, k.r * 0.5, a - 0.35)];
    (void)tail;
    [[[NSGradient alloc] initWithColors:@[rgb(0x4a4a50), rgb(0x0a0a0b)]] drawInBezierPath:h angle:-60];
    CGContextRestoreGState(g);
    h.lineWidth = 2; [rgb(0xd2d2d6) setStroke]; [h stroke];          // a bright edge, so it shows on the dark panel
    NSBezierPath *ln = [NSBezierPath bezierPath]; [ln moveToPoint:polar(k.x, k.y, k.r * 0.2, a)]; [ln lineToPoint:polar(k.x, k.y, k.r * 1.1, a)];
    ln.lineWidth = 4.5; ln.lineCapStyle = NSLineCapStyleRound; [rgb(0xffffff) setStroke]; [ln stroke];
    text([[NSString stringWithUTF8String:k.label] uppercaseString], k.x, k.y + 44, font(@"AvenirNextCondensed-DemiBold", [self pt:14]), rgb(kPrint), 1);
    if (_drag == k.param) text([self valueText:k.param], k.x, k.y - 40, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(kPrint));
}
// the tolex and diamond-plate textures: a fine crosshatch over a dark fill
- (void)diamond:(NSRect)r g:(CGContextRef)g {
    CGContextSaveGState(g); NSRectClip(r);
    [[[NSGradient alloc] initWithColors:@[rgb(0x2a2b2e), rgb(0x141416)]] drawInRect:r angle:-90];
    [rgb(0xffffff, 0.06) setStroke];
    for (CGFloat d = -r.size.height; d < r.size.width; d += 9) {
        NSBezierPath *a = [NSBezierPath bezierPath]; [a moveToPoint:NSMakePoint(r.origin.x + d, r.origin.y)];
        [a lineToPoint:NSMakePoint(r.origin.x + d + r.size.height, NSMaxY(r))]; [a stroke];
        NSBezierPath *b = [NSBezierPath bezierPath]; [b moveToPoint:NSMakePoint(r.origin.x + d + r.size.height, r.origin.y)];
        [b lineToPoint:NSMakePoint(r.origin.x + d, NSMaxY(r))]; [b stroke];
    }
    CGContextRestoreGState(g);
}

- (void)drawEP3:(CGContextRef)g {
    NSFont *lab = font(@"AvenirNextCondensed-DemiBold", [self pt:14]);
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [rgb(0x101012) setFill]; [[NSBezierPath bezierPathWithRoundedRect:kCase xRadius:12 yRadius:12] fill];
    CGContextRestoreGState(g);
    // the tape cover: the rings round the name, the screws, the slot and its lever
    [self diamond:kCover g:g];
    [rgb(0x000000, 0.6) setStroke]; NSBezierPath *cb = [NSBezierPath bezierPathWithRect:kCover]; cb.lineWidth = 2; [cb stroke];
    NSPoint c = {NSMidX(kCover), kCover.origin.y + 0.52 * kCover.size.height};
    CGContextSaveGState(g); NSRectClip(NSInsetRect(kCover, 2, 2));
    [rgb(0xd8d8dc, 0.85) setStroke];
    for (CGFloat r : {100.0, 138.0}) {
        NSBezierPath *arc = [NSBezierPath bezierPath]; [arc appendBezierPathWithArcWithCenter:c radius:r startAngle:180 endAngle:0 clockwise:NO];
        arc.lineWidth = 2; [arc stroke];
    }
    NSBezierPath *base = [NSBezierPath bezierPath]; [base moveToPoint:NSMakePoint(c.x - 200, c.y)]; [base lineToPoint:NSMakePoint(c.x + 200, c.y)];
    base.lineWidth = 2; [base stroke];
    NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 62, c.y - 62, 124, 124)]; ring.lineWidth = 3; [ring stroke];
    [rgb(0x141416) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 60, c.y - 60, 120, 120)] fill];
    text(@"ECHOPLEX", c.x, c.y, font(@"Futura-CondensedExtraBold", [self pt:24]), rgb(0xe8e8ea), 1.5);
    CGContextRestoreGState(g);
    [self screw:NSMakePoint(kCover.origin.x + 0.12 * kCover.size.width, NSMaxY(kCover) - 50)];
    [self screw:NSMakePoint(NSMaxX(kCover) - 0.04 * kCover.size.width, NSMaxY(kCover) - 50)];
    [rgb(0x050505) setFill]; [[NSBezierPath bezierPathWithRoundedRect:kSlot xRadius:11 yRadius:11] fill];
    [rgb(0xd8d8dc, 0.7) setStroke]; NSBezierPath *sb = [NSBezierPath bezierPathWithRoundedRect:kSlot xRadius:11 yRadius:11]; sb.lineWidth = 1.5; [sb stroke];
    CGFloat lx = kLever.x + kLever.r * [self norm:kTime];
    [[[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xa5a5ab), rgb(0x55555a)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(lx - 13, kLever.y - 13, 26, 26)] relativeCenterPosition:NSMakePoint(-0.3, 0.4)];
    if (_drag == kTime) text([self valueText:kTime], lx, kLever.y - 30, lab, rgb(kPrint));

    // the front panel: the ECHO DELAY scale under the slot, the badge, the switch, the knobs, the jacks and the lamp
    [self diamond:kFront g:g];
    [rgb(0x000000, 0.6) setStroke]; NSBezierPath *fb = [NSBezierPath bezierPathWithRect:kFront]; fb.lineWidth = 2; [fb stroke];
    for (int i = 0; i <= 7; i++) {
        CGFloat x = kLever.x + kLever.r * i / 7.0;
        if (i == 0 || i == 7)                                          // the ends: the engine's own range (Guitar World's EP-3)
            text([NSString stringWithFormat:@"%.0f ms", i ? kEp3MaxMs : kEp3MinMs], x, kFront.origin.y + 18,
                 font(@"AvenirNextCondensed-DemiBold", [self pt:13]), rgb(kPrint, 0.85));
        [rgb(kPrint, 0.7) setFill]; NSRectFillUsingOperation(NSMakeRect(x - 0.75, kFront.origin.y + 30, 1.5, 8), NSCompositingOperationSourceOver);
    }
    text(@"ECHO DELAY", kLever.x + kLever.r / 2, kFront.origin.y + 52, lab, rgb(kPrint), 1.5);
    NSRect badge = NSMakeRect(kFront.origin.x + 18, kFront.origin.y + 14, 92, 26);
    [rgb(0xd8d8dc) setFill]; [[NSBezierPath bezierPathWithRoundedRect:badge xRadius:4 yRadius:4] fill];
    text(@"❄ FROST", NSMidX(badge), NSMidY(badge), font(@"Futura-CondensedExtraBold", [self pt:16]), rgb(0x141416), 1);
    NSPoint tg = {kFront.origin.x + 0.06 * kFront.size.width, kFront.origin.y + 0.68 * kFront.size.height};
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(tg.x - 11, tg.y - 11, 22, 22)] angle:-60];
    NSBezierPath *lv = [NSBezierPath bezierPath]; [lv moveToPoint:tg]; [lv lineToPoint:NSMakePoint(tg.x, tg.y - 22)];
    lv.lineWidth = 6; lv.lineCapStyle = NSLineCapStyleRound; [rgb(0xd8d8dc) setStroke]; [lv stroke];
    for (const Ctl &k : kEPKnobs) [self chickenHead:k g:g];
    for (CGFloat f : {0.36, 0.46, 0.555}) [self jack:NSMakePoint(kFront.origin.x + f * kFront.size.width, kFront.origin.y + 0.6 * kFront.size.height) g:g];
    BOOL on = [self get:kOn] >= 0.5f;
    CGFloat fy = kFront.origin.y + 0.6 * kFront.size.height;
    [self lamp:NSMakePoint(kFront.origin.x + 0.665 * kFront.size.width, fy) radius:11 on:on g:g];
    [self jack:NSMakePoint(kFront.origin.x + 0.77 * kFront.size.width, fy) g:g];
    text(@"RECORDING", kFront.origin.x + 0.665 * kFront.size.width, fy + 34, lab, rgb(kPrint), 1);
    text(@"PLAYBACK", kFront.origin.x + 0.77 * kFront.size.width, fy + 34, lab, rgb(kPrint), 1);
}

- (void)drawRE201:(CGContextRef)g {
    NSFont *lab = font(@"AvenirNextCondensed-DemiBold", [self pt:13]);
    NSRect cab = NSMakeRect(rx(0), ry(40), 800 * kS, 355 * kS);
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [rgb(0x161618) setFill]; [[NSBezierPath bezierPathWithRoundedRect:cab xRadius:14 yRadius:14] fill];
    CGContextRestoreGState(g);
    [self diamond:cab g:g];
    // the silver name strip, the black panel, the silver jack strip
    NSGradient *silver = [[NSGradient alloc] initWithColors:@[rgb(0xe9eaec), rgb(0xb9bbbf), rgb(0xd6d7da)]];
    NSRect top = NSMakeRect(rx(28), ry(88), 742 * kS, 42 * kS), panel = NSMakeRect(rx(28), ry(133), 742 * kS, 172 * kS);
    NSRect jacks = NSMakeRect(rx(28), ry(307), 742 * kS, 55 * kS);
    [silver drawInRect:top angle:-90]; [silver drawInRect:jacks angle:-90];
    [[[NSGradient alloc] initWithColors:@[rgb(0x161618), rgb(0x0b0b0c)]] drawInRect:panel angle:-90];
    text(@"SPACE ECHO", rx(70), ry(110), font(@"Futura-Bold", 22 * kS), rgb(0x141416), 2, -1);
    text(@"RE-201", rx(240), ry(112), font(@"Futura-Bold", 16 * kS), rgb(0x141416), 1, -1);
    text(@"❄ FROST", rx(715), ry(110), font(@"Futura-CondensedExtraBold", [self pt:18]), rgb(0x141416), 1.5);
    // the two green panels
    NSColor *green = rgb(0x2e4a33);
    [green setFill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(rx(282), ry(145), 118 * kS, 155 * kS) xRadius:5 yRadius:5] fill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(rx(410), ry(145), 342 * kS, 155 * kS) xRadius:5 yRadius:5] fill];
    // the section lines between the volume knobs
    [rgb(0xb9bbbf, 0.6) setFill];
    for (CGFloat x : {118.0, 200.0}) NSRectFillUsingOperation(NSMakeRect(rx(x), ry(215), 1.5, 90 * kS), NSCompositingOperationSourceOver);
    // PEAK LEVEL and the VU meter
    [self lamp:NSMakePoint(rx(75), ry(168)) radius:7 on:[self get:kOn] >= 0.5f g:g];
    text(@"PEAK", rx(75), ry(188), lab, rgb(kPrint), 1); text(@"LEVEL", rx(75), ry(188) + 16, lab, rgb(kPrint), 1);
    NSRect vu = NSMakeRect(rx(108), ry(145), 102 * kS, 55 * kS);
    [[[NSGradient alloc] initWithColors:@[rgb(0x3d4a3e), rgb(0x1e2620)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:vu xRadius:4 yRadius:4] angle:-90];
    NSPoint piv = {NSMidX(vu), NSMaxY(vu) + 18};
    NSBezierPath *scale = [NSBezierPath bezierPath]; [scale appendBezierPathWithArcWithCenter:piv radius:52 startAngle:-145 endAngle:-35];
    scale.lineWidth = 2; [rgb(0xe8e6d8) setStroke]; [scale stroke];
    NSBezierPath *red = [NSBezierPath bezierPath]; [red appendBezierPathWithArcWithCenter:piv radius:52 startAngle:-60 endAngle:-35];
    red.lineWidth = 4; [rgb(0xd04030) setStroke]; [red stroke];
    text(@"VU", piv.x, NSMaxY(vu) - 14, lab, rgb(0xe8e6d8));
    NSBezierPath *needle = [NSBezierPath bezierPath]; [needle moveToPoint:piv]; [needle lineToPoint:NSMakePoint(piv.x - 20, NSMinY(vu) + 10)];
    needle.lineWidth = 1.5; [rgb(0xf4f4f4) setStroke]; CGContextSaveGState(g); NSRectClip(vu); [needle stroke]; CGContextRestoreGState(g);

    // the knobs the engine does not have: drawn dim, they do not turn
    struct Dim { CGFloat x, y; const char *l1, *l2; };
    const Dim dims[] = { {77, 272, "MIC", "VOLUME"}, {160, 272, "MIC", "VOLUME"}, {240, 272, "INSTRUMENT", "VOLUME"},
                         {452, 195, "BASS", ""}, {522, 195, "TREBLE", ""}, {601, 195, "REVERB VOLUME", ""} };
    for (const Dim &d : dims) {
        CGContextSaveGState(g); CGContextSetAlpha(g, 0.45);
        [self capKnob:Ctl{-2, rx(d.x), ry(d.y), 22, ""} labelDY:0 ink:kPrint chrome:YES g:g];
        CGContextRestoreGState(g);
        CGFloat ly = ry(d.y) - (*d.l2 ? 50 : 40);
        text(@(d.l1), rx(d.x), ly, lab, rgb(kPrint, 0.5), 0.5);
        if (*d.l2) text(@(d.l2), rx(d.x), ly + 16, lab, rgb(kPrint, 0.5), 0.5);
    }
    // the three that are this engine's
    for (const Ctl &k : kREKnobs) {
        [self capKnob:k labelDY:-40 ink:kPrint chrome:YES g:g];
    }

    // the MODE SELECTOR: twelve places; the engine's are bright, the rest dim; the pointer at the chosen one
    text(@"MODE SELECTOR", kMode.x, ry(157), lab, rgb(kPrint), 0.5);
    int m = [self machine], pos = kModeNumber[m < 1 ? 1 : m];
    for (int i = 1; i <= 12; i++) {
        CGFloat t = -0.75 * M_PI + 1.5 * M_PI * (i - 1) / 11.0;
        CGPoint p = polar(kMode.x, kMode.y, 50, t);
        BOOL has = i <= 4 || i == 11;
        if (i <= 11) text([NSString stringWithFormat:@"%d", i], p.x, p.y, font(@"AvenirNextCondensed-Bold", [self pt:13]),
                          rgb(kPrint, i == pos ? 1 : has ? 0.75 : 0.3));
    }
    text(@"REVERB ONLY", kMode.x, ry(285), lab, rgb(kPrint, 0.3), 0.5);
    [self capKnob:Ctl{-2, kMode.x, kMode.y, 32, ""} labelDY:0 ink:kPrint chrome:YES g:g];
    {   // the pointer at the chosen mode (the knob's own line reads the parameter's range, not the dial's)
        CGFloat t = -0.75 * M_PI + 1.5 * M_PI * (pos - 1) / 11.0;
        CGContextSaveGState(g);
        [[[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xc2c2c8), rgb(0x6c6c72), rgb(0xe6e6ea)]] drawInBezierPath:
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(kMode.x - 31, kMode.y - 31, 62, 62)] angle:-55];
        NSBezierPath *ptr = [NSBezierPath bezierPath]; [ptr moveToPoint:polar(kMode.x, kMode.y, 6, t)]; [ptr lineToPoint:polar(kMode.x, kMode.y, 30, t)];
        ptr.lineWidth = 4; ptr.lineCapStyle = NSLineCapStyleRound; [rgb(0x141416) setStroke]; [ptr stroke];
        CGContextRestoreGState(g);
    }

    // POWER: the lamp and the toggle (always on in this window: ON is the footswitch beside it)
    [self lamp:NSMakePoint(rx(668), ry(270)) radius:8 on:YES g:g];
    text(@"POWER", rx(733), ry(234), lab, rgb(kPrint), 0.5);
    NSPoint tg = {rx(733), ry(272)};
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(tg.x - 10, tg.y - 10, 20, 20)] angle:-60];
    NSBezierPath *lv = [NSBezierPath bezierPath]; [lv moveToPoint:tg]; [lv lineToPoint:NSMakePoint(tg.x, tg.y - 20)];
    lv.lineWidth = 6; lv.lineCapStyle = NSLineCapStyleRound; [rgb(0xd8d8dc) setStroke]; [lv stroke];

    // the jack strip
    struct J { CGFloat x; const char *l; };
    const J js[] = { {77, "MIC"}, {157, "MIC"}, {240, "INSTRUMENT"}, {400, "FROM P.A."}, {600, "OUTPUT"}, {667, "FOOT SW"} };
    for (const J &j : js) {
        [self jack:NSMakePoint(rx(j.x), ry(338)) g:g];
        text(@(j.l), rx(j.x), ry(316), lab, rgb(0x141416), 0.5);
    }
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    int m = [self machine];
    if (m == 0) [self drawEP3:g]; else [self drawRE201:g];
    // beside the machine: what the real ones do not have
    [self aside:1170 y:36];
    [self led:kOn x:kLed.x y:kLed.y g:g];
    text(@"THE FOOTSWITCH", 1170, kLed.y + 30, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(_ink, 0.7), 1.5);
    text([@(kParams[kMachine].name) uppercaseString], 1170, 142, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self picker:kPickers[0] names:kMachineGroups chosen:m == 0 ? 0 : 1 g:g];
    text(m == 0 ? @"TAPE ECHO, ONE HEAD" : [[NSString stringWithFormat:@"MODE %d", kModeNumber[m]] uppercaseString], 1170, 288,
         font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink, 0.8), 1.5);
    for (const Ctl &k : kSideKnobs) [self knob:k g:g];
}
- (int)knobAt:(NSPoint)p {
    int k = pvKnobAt(kSideKnobs, p); if (k >= 0) return k;
    return [self machine] == 0 ? pvKnobAt(kEPKnobs, p) : pvKnobAt(kREKnobs, p);
}
- (int)sliderAt:(NSPoint)p { return [self machine] == 0 && NSPointInRect(p, NSInsetRect(kSlot, -6, -10)) ? kTime : -1; }
- (const Ctl *)sliderFor:(int)param { return param == kTime && [self machine] == 0 ? &kLever : nullptr; }
- (BOOL)sliderAcross:(int)param { return param == kTime; }
- (int)choiceAt:(NSPoint)p param:(int *)param {
    int m = [self machine];
    for (int i = 0; i < 2; i++)
        if (NSPointInRect(p, pvPlate(kPickers[0], i))) { *param = kMachine; return i == 0 ? 0 : (m >= 1 ? m : 1); }
    if (m >= 1 && std::hypot(p.x - kMode.x, p.y - kMode.y) <= 40) { *param = kMachine; return m % 5 + 1; }   // the next mode
    return -1;
}
- (int)switchAt:(NSPoint)p { return std::hypot(p.x - kLed.x, p.y - kLed.y) <= 16 ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Tape Echo")
