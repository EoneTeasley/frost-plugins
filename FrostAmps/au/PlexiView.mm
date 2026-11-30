// DESIGN 2026-11-23: the Plexi's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle
// by au/build-plexi.sh); also drawn without a plugin by PedalCircuits' tools/design-views.sh ../FrostAmps/au/Plexi.
// The real amp, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where they are but clearly be
// frost versions"): the 1969 Marshall JMP 1959 Super Lead 100 W head -- black levant, the gold piping and the gold line
// across, the white script logo in the top half (FROST where Marshall's was), the brushed gold panel at the bottom with,
// left to right, OFF/ON, STANDBY, the INDICATOR jewel, PRESENCE BASS MIDDLE TREBLE (named above), VOLUME I and VOLUME II
// (named below), 0-10 printed round each knob, and the four INPUTS, I and II -- from two Wikimedia Commons photos:
// "1969 Marshall JMP 1959 Super Lead Plexi 100W with new Tlex.jpg" (the panel's printing) and "Marshall 1959 Super Lead
// 100 Reissue Front.jpg" (the head's proportions and where each control sits, as fractions of the panel). The panel is
// drawn wider (0.68 of the head, not 0.55) and taller than the real one's share of the head so every word is 13 pt; the order and spacing are the
// photo's. The JMP mark at the panel's left end is a snowflake.
// OFF/ON is the plugin's On (its footswitch), and the INDICATOR lights with it; STANDBY is not in the engine, so it is
// drawn dim, on, and does not move. The leads say Jumpered: the guitar in High Treble I, in Normal I, or in High Treble I
// with the short jumper lead from High Treble II to Normal I -- click a jack to move them. Input level is not on the real
// amp: it sits below it. He is colour-blind: on and off read by the lever, the lit jewel and the words, never by hue.
#include "../src/plexi.hpp"
#include <iterator>
using plexi::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostPlexiView_2
#define FACTORY_CLASS FrostPlexiViewFactory_2
#define PV_BASE FrostPlexiViewBase_2
#include "../../PedalCircuits/au/pedal_view.h"
using namespace plexi;

static const int kOn = (int)std::size(kParams);                       // the footswitch (pedal_au.hpp's "On")
static const CGFloat W = 1240, H = 730;
static const NSRect kHead = NSMakeRect(30, 70, 1180, 430);
static const NSRect kPanel = NSMakeRect(220, 342, 800, 130);
static CGFloat px(CGFloat f) { return kPanel.origin.x + f * kPanel.size.width; }   // the photo's fractions of the panel
static const CGFloat kKY = 342 + 65;                                   // the knobs' and toggles' line
static const CGFloat kJ1 = kKY - 26, kJ2 = kKY + 26;                   // the two rows of inputs
static const NSPoint kMains = {px(0.079), kKY}, kStandby = {px(0.138), kKY}, kJewel = {px(0.199), kKY};
static const NSPoint kInTop1 = {px(0.836), kJ1}, kInBot1 = {px(0.836), kJ2}, kInTop2 = {px(0.926), kJ1}, kInBot2 = {px(0.926), kJ2};
static const Ctl kKnobs[] = {
    {kPresence, px(0.286), kKY, 19, "Presence"}, {kBass, px(0.379), kKY, 19, "Bass"}, {kMiddle, px(0.469), kKY, 19, "Middle"},
    {kTreble, px(0.561), kKY, 19, "Treble"}, {kVol1, px(0.653), kKY, 19, "Volume I"}, {kVol2, px(0.746), kKY, 19, "Volume II"},
};
// below the amp: what the real one does not have
static const Picker kPickers[] = { {kJumper, 50, 584, 232, 48, 3, false} };
static const Ctl kInputKnob = {kInput, 900, 600, 26, "Input level"};
static const int kPrint = 0x161310, kGold = 0xc8a860;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (BOOL)on { return [self get:kOn] >= 0.5f; }

// a Marshall knob: the black skirt and silver cap, 0 2 4 6 8 10 printed round it, its name above or below
- (void)marshallKnob:(const Ctl &)k below:(BOOL)below g:(CGContextRef)g {
    NSFont *num = font(@"AvenirNextCondensed-DemiBold", [self pt:13]);
    for (int i = 0; i <= 5; i++) {
        CGPoint p = polar(k.x, k.y, k.r + 11, -0.75 * M_PI + 1.5 * M_PI * i / 5.0);
        text([NSString stringWithFormat:@"%d", 2 * i], p.x, p.y, num, rgb(kPrint, 0.85));
    }
    [self capKnob:k labelDY:(below ? 46 : -46) ink:kPrint g:g];        // while it turns, its value shows past the name
}

- (void)drawHead:(CGContextRef)g {
    [self tolex:kHead color:0x171717 strap:0x141414 g:g];
    // the gold piping round the front and the gold line across it
    NSBezierPath *pipe = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(kHead, 16, 16) xRadius:9 yRadius:9];
    pipe.lineWidth = 2; [rgb(kGold, 0.9) setStroke]; [pipe stroke];
    [rgb(kGold, 0.85) setFill]; NSRectFill(NSMakeRect(kHead.origin.x + 18, 255, kHead.size.width - 36, 1.6));
    // the script logo, white, FROST where Marshall's was
    NSFont *script = font(@"SnellRoundhand-Black", 78);
    text(@"❄ Frost", NSMidX(kHead) + 3, 186, script, rgb(0x000000, 0.7));
    text(@"❄ Frost", NSMidX(kHead), 182, script, rgb(0xf4f1e8));
    // the panel: brushed gold, black printing, a dark edge where it meets the levant
    NSBezierPath *pp = [NSBezierPath bezierPathWithRoundedRect:kPanel xRadius:3 yRadius:3];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 2), 4, rgb(0x000000, 0.8).CGColor);
    [rgb(0xc9b07a) setFill]; [pp fill]; CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0xe2d09c), rgb(0xcdb47c), rgb(0xb59a60)]] drawInBezierPath:pp angle:-90];
    CGContextSaveGState(g); [pp addClip];
    for (int i = 0; i < 90; i++) {                                     // the brushing, side to side
        CGFloat y = kPanel.origin.y + std::fmod(i * 37.0, kPanel.size.height);
        [rgb(i % 2 ? 0xffffff : 0x6a5428, i % 2 ? 0.10 : 0.08) setFill];
        NSRectFillUsingOperation(NSMakeRect(kPanel.origin.x, y, kPanel.size.width, 0.8), NSCompositingOperationSourceOver);
    }
    CGContextRestoreGState(g);
    [rgb(0x5a4a26, 0.8) setStroke]; pp.lineWidth = 1.2; [pp stroke];

    NSFont *lab = font(@"AvenirNextCondensed-Bold", [self pt:13]);
    NSColor *ink = rgb(kPrint);
    text(@"❄", px(0.026), kKY, font(@"AvenirNextCondensed-Bold", 22), ink);        // where JMP was
    // OFF/ON: the plugin's On; the lever down is on, as on the amp
    text(@"OFF", kMains.x, kKY - 40, lab, ink, 1); text(@"ON", kMains.x, kKY + 40, lab, ink, 1);
    [self toggle:kMains up:![self on] g:g];
    // STANDBY: not in the engine, drawn on and dim
    text(@"STANDBY", kStandby.x + 6, kKY - 40, lab, ink, 1);
    CGContextSaveGState(g); CGContextSetAlpha(g, 0.42);
    [self toggle:kStandby up:NO g:g]; text(@"ON", kStandby.x, kKY + 40, lab, ink, 1);
    CGContextRestoreGState(g);
    // the INDICATOR: a square jewel, lit when on
    NSRect jw = NSMakeRect(kJewel.x - 10, kKY - 10, 20, 20);
    [rgb(0x2a2a2a) setFill]; NSRectFill(NSInsetRect(jw, -3, -3));
    if ([self on]) {
        CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeZero, 16, rgb(0xff3020, 0.95).CGColor);
        [[[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xff6a50), rgb(0xc01808)]] drawInRect:jw relativeCenterPosition:NSMakePoint(-0.2, 0.3)];
        CGContextRestoreGState(g);
    } else
        [[[NSGradient alloc] initWithColors:@[rgb(0x4a1410), rgb(0x1e0604)]] drawInRect:jw angle:-60];
    text(@"INDICATOR", kJewel.x + 8, kKY + 40, lab, ink, 1);
    for (const Ctl &k : kKnobs) [self marshallKnob:k below:k.param == kVol1 || k.param == kVol2 g:g];
    // INPUTS: I (High Treble) on the left, II (Normal) on the right
    for (NSPoint j : {kInTop1, kInBot1, kInTop2, kInBot2}) [self jack:j g:g];
    for (CGFloat y : {kJ1, kJ2}) { text(@"I", kInTop1.x - 24, y, lab, ink); text(@"II", kInTop2.x + 26, y, lab, ink); }
    text(@"INPUTS", (kInTop1.x + kInTop2.x) / 2, kKY, lab, ink, 1);
}

// the leads, as Jumpered says: the guitar's falls away below the amp; the jumper is a short loop between the columns
- (void)drawLeads:(CGContextRef)g {
    int j = (int)std::lround([self get:kJumper]);
    NSPoint in = j == 1 ? kInTop2 : kInTop1;
    [self plug:in to:NSMakePoint(1190, H + 20) drop:200 g:g];                   // under the jumper, which is short and on top
    if (j == 2) {
        NSBezierPath *loop = [NSBezierPath bezierPath]; [loop moveToPoint:kInBot1];
        [loop curveToPoint:kInTop2 controlPoint1:NSMakePoint(kInBot1.x, kInBot1.y + 70) controlPoint2:NSMakePoint(kInTop2.x + 70, kInTop2.y + 40)];
        loop.lineWidth = 8; loop.lineCapStyle = NSLineCapStyleRound; [rgb(0x0a0a0b) setStroke]; [loop stroke];
        loop.lineWidth = 2; [rgb(0xffffff, 0.12) setStroke]; [loop stroke];
        [self plug:kInBot1 to:kInBot1 g:g]; [self plug:kInTop2 to:kInTop2 g:g];
    }
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self drawHead:g];
    [self drawLeads:g];
    // below it: what the real one does not have
    NSFont *f14 = font(@"AvenirNextCondensed-Bold", [self pt:14]);
    [self aside:W / 2 y:532 thing:@"AMP"];
    text(@"CHANNELS: WHERE THE GUITAR GOES (OR CLICK A JACK)", 400, 566, f14, rgb(_ink), 1.5);
    [self picker:kPickers[0] names:kJumperNames g:g];
    [self knob:kInputKnob g:g];
}
- (NSString *)valueText:(int)p {
    if (p == kInput) return [NSString stringWithFormat:@"%+.1f dB", [self get:p]];
    return [NSString stringWithFormat:@"%.1f", [self get:p]];
}
- (int)knobAt:(NSPoint)p {
    int k = pvKnobAt(kKnobs, p);
    return k >= 0 ? k : std::hypot(p.x - kInputKnob.x, p.y - kInputKnob.y) <= kInputKnob.r + 10 ? kInput : -1;
}
- (int)choiceAt:(NSPoint)p param:(int *)param {
    auto near = [&](NSPoint c) { return std::hypot(p.x - c.x, p.y - c.y) <= 17; };
    if (near(kInTop1)) { *param = kJumper; return 0; }
    if (near(kInTop2)) { *param = kJumper; return 1; }
    if (near(kInBot1) || near(kInBot2)) { *param = kJumper; return 2; }
    return pvPickerAt(kPickers, p, param);
}
- (int)switchAt:(NSPoint)p {
    if (std::fabs(p.x - kMains.x) <= 16 && std::fabs(p.y - kKY) <= 26) return kOn;
    return std::fabs(p.x - kJewel.x) <= 16 && std::fabs(p.y - kKY) <= 16 ? kOn : -1;
}
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Plexi")
