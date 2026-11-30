// DESIGN 2026-11-23: the Bassbreaker 15's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its
// bundle by au/build-bassbreaker15.sh); also drawn without a plugin by PedalCircuits' tools/design-views.sh
// ../FrostAmps/au/Bassbreaker15. HIS amp, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"): the top control panel as you look down on it, every control where the
// owner's manual's drawing puts it (schematics/bassbreaker-15/panel-top.png, measured as fractions of the panel's
// width) -- INPUT, the BRIGHT button, GAIN, STRUCTURE (LOW / MED / HIGH), BASS, MIDDLE, TREBLE, MASTER, REVERB, the
// white jewel, MUTE and POWER -- big black pointer knobs marked 0 and 10, the names on the grey strip along the bottom,
// "FROST MUSICAL INSTRUMENTS" where the maker's line was and the model's name on the right. Under it the front of the
// combo: dark grey tweed, the block-letter plate (FROST where Fender's was), a dark grille, running off the bottom.
// POWER is the plugin's On (its footswitch) and the jewel lights with it; MUTE is not in the engine: drawn dim, and it
// does not move. STRUCTURE: click LOW, MED or HIGH, or click the knob to step round. Output and Input level are not on
// the real amp's top and sit beside it. Every word 13 pt or more. He is colour-blind: a button that is on is LIT
// (white-hot, with a frame) and one that is off is dark; a toggle reads by where its lever points; nothing reads by hue.
#include "../src/bassbreaker15.hpp"
#include <iterator>
using bassbreaker15::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostBassbreaker15View_1
#define FACTORY_CLASS FrostBassbreaker15ViewFactory_1
#define PV_BASE FrostBassbreaker15ViewBase_1
#include "../../PedalCircuits/au/pedal_view.h"
using namespace bassbreaker15;

static const int kOn = (int)std::size(kParams);                       // the footswitch (pedal_au.hpp's "On")
static const CGFloat W = 1620, H = 640, kSX = 1470;                  // kSX: the middle of the side column
static const NSRect kAmp = NSMakeRect(20, 72, 1300, 680);             // runs off the bottom
static const NSRect kPanel = NSMakeRect(40, 90, 1260, 204);
static CGFloat px(CGFloat f) { return kPanel.origin.x + f * kPanel.size.width; }   // the manual drawing's fractions
static const CGFloat kKY = 90 + 96, kKR = 34, kStripH = 38;          // the knobs' line; the grey strip of names
static const CGFloat kNameY = 90 + 204 - 19;
static const Ctl kKnobs[] = {
    {pGain, px(0.179), kKY, kKR, "Gain"}, {pBass, px(0.363), kKY, kKR, "Bass"}, {pMid, px(0.454), kKY, kKR, "Middle"},
    {pTreb, px(0.546), kKY, kKR, "Treble"}, {pMaster, px(0.637), kKY, kKR, "Master"}, {pReverb, px(0.729), kKY, kKR, "Reverb"},
};
static const NSPoint kInput = {px(0.044), kKY}, kBright = {px(0.105), kKY + 22}, kStruct = {px(0.271), kKY};
static const NSPoint kJewel = {px(0.827), kKY}, kMute = {px(0.891), kKY}, kPower = {px(0.954), kKY};
static const CGFloat kStructAngle[3] = {-0.52, 0, 0.52};              // LOW, MED, HIGH: about 11, 12 and 1 o'clock
static const Picker kPickers[] = { {pOutput, kSX - 130, 150, 260, 50, 4, true} };
static const Ctl kInputKnob = {pInput, kSX, 468, 30, "Input level"};
static const int kPrint = 0xe9e7e0, kStrip = 0x9c9c9e, kStripInk = 0x141414;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (BOOL)isOn:(int)p { return [self get:p] >= 0.5f; }
- (int)structure { return std::max(0, std::min(2, (int)std::lround([self get:pStructure]))); }

// the Bassbreaker's knob body: big, black, drawn out to a blunt pointer with a white line, pointing at `a`
- (void)body:(NSPoint)c radius:(CGFloat)r angle:(CGFloat)a g:(CGContextRef)g {
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 5), 8, rgb(0x000000, 0.75).CGColor);
    NSBezierPath *body = [NSBezierPath bezierPath];
    for (int i = 0; i <= 48; i++) {
        CGFloat t = a + 2 * M_PI * i / 48.0, d = std::fabs(std::remainder(t - a, 2 * M_PI));
        CGPoint p = polar(c.x, c.y, r * (0.84 + 0.24 * std::exp(-d * d / 0.09)), t);
        if (i == 0) [body moveToPoint:p]; else [body lineToPoint:p];
    }
    [body closePath]; [rgb(0x0b0b0c) setFill]; [body fill];
    CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0x505054), rgb(0x1d1d1f), rgb(0x060607)]] drawInBezierPath:body relativeCenterPosition:NSMakePoint(-0.3, -0.45)];
    [rgb(0x8a8a90, 0.55) setStroke]; body.lineWidth = 1; [body stroke];
    NSBezierPath *ptr = [NSBezierPath bezierPath]; [ptr moveToPoint:polar(c.x, c.y, r * 0.5, a)]; [ptr lineToPoint:polar(c.x, c.y, r * 1.04, a)];
    ptr.lineWidth = 4; ptr.lineCapStyle = NSLineCapStyleRound; [rgb(0xffffff) setStroke]; [ptr stroke];
}
// a dial: ticks at 9, about 1 and 3 o'clock as on the panel, 0 and 10 printed at the ends of its travel
- (void)pointerKnob:(const Ctl &)k g:(CGContextRef)g {
    CGFloat cx = k.x, cy = k.y, r = k.r;
    for (CGFloat t : {-0.5 * M_PI, 0.19 * M_PI, 0.5 * M_PI, -0.75 * M_PI, 0.75 * M_PI}) {
        NSBezierPath *tk = [NSBezierPath bezierPath]; [tk moveToPoint:polar(cx, cy, r + 9, t)]; [tk lineToPoint:polar(cx, cy, r + 17, t)];
        tk.lineWidth = 1.6; [rgb(kPrint, 0.8) setStroke]; [tk stroke];
    }
    NSFont *num = font(@"AvenirNextCondensed-DemiBold", [self pt:14]);
    text(@"0", cx - r - 4, cy + r + 20, num, rgb(kPrint, 0.9)); text(@"10", cx + r + 6, cy + r + 20, num, rgb(kPrint, 0.9));
    [self body:NSMakePoint(cx, cy) radius:r angle:-0.75 * M_PI + 1.5 * M_PI * [self norm:k.param] g:g];
    if (_drag == k.param) text([self valueText:k.param], cx, cy - r - 26, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(kPrint));
}

- (void)drawAmp:(CGContextRef)g {
    [self tolex:kAmp color:0x3a3b40 strap:0x141414 g:g];                // dark grey tweed
    NSBezierPath *pp = [NSBezierPath bezierPathWithRoundedRect:kPanel xRadius:5 yRadius:5];
    [[[NSGradient alloc] initWithColors:@[rgb(0x2a2a2c), rgb(0x1c1c1e)]] drawInBezierPath:pp angle:-90];
    CGContextSaveGState(g); [pp addClip];
    NSRect strip = NSMakeRect(kPanel.origin.x, NSMaxY(kPanel) - kStripH, kPanel.size.width, kStripH);
    [[[NSGradient alloc] initWithColors:@[rgb(0xaaaaac), rgb(kStrip)]] drawInRect:strip angle:-90];
    CGContextRestoreGState(g);
    [rgb(0x6a6a70, 0.9) setStroke]; pp.lineWidth = 1.5; [pp stroke];
    NSFont *lab = font(@"AvenirNextCondensed-Bold", [self pt:15]), *small = font(@"AvenirNextCondensed-Bold", [self pt:13]);
    NSColor *ink = rgb(kStripInk), *print = rgb(kPrint);
    text(@"FROST MUSICAL INSTRUMENTS", px(0.018), kPanel.origin.y + 20, lab, rgb(kPrint, 0.7), 1.2, -1);
    text(@"❄ BASSBREAKER 15", px(0.982), kPanel.origin.y + 20, lab, rgb(kPrint, 0.7), 1.2, 1);
    [self jack:kInput g:g]; text(@"INPUT", kInput.x, kNameY, lab, ink, 1);
    // BRIGHT: its name above a small square pushbutton, lit when in
    BOOL br = [self isOn:pBright];
    text(@"BRIGHT", kBright.x, kBright.y - 30, small, rgb(kPrint, br ? 1.0 : 0.75), 0.6);
    NSRect bq = NSMakeRect(kBright.x - 9, kBright.y - 9, 18, 18);
    [rgb(0x77777c) setFill]; NSRectFill(NSInsetRect(bq, -3, -3));
    if (br) { CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeZero, 10, rgb(0xfff0c8, 0.95).CGColor); [rgb(0xfff6dc) setFill]; NSRectFill(bq); CGContextRestoreGState(g);
              NSBezierPath *fr = [NSBezierPath bezierPathWithRect:NSInsetRect(bq, -8, -8)]; fr.lineWidth = 2; [rgb(0xffffff) setStroke]; [fr stroke]; }
    else { [rgb(0x1a1a1c) setFill]; NSRectFill(bq); }
    for (const Ctl &k : kKnobs) {
        [self pointerKnob:k g:g];
        text([[NSString stringWithUTF8String:k.label] uppercaseString], k.x, kNameY, lab, ink, 1);
    }
    // STRUCTURE: three positions lettered above the knob; the chosen one is bright and underlined
    static NSString *const pos[3] = {@"LOW", @"MED", @"HIGH"}; const int st = [self structure];
    for (int i = 0; i < 3; i++) {
        NSPoint lp = [self structLabel:i];
        text(pos[i], lp.x, lp.y, small, rgb(kPrint, i == st ? 1.0 : 0.5), 0.6);
        if (i == st) { [print setFill]; NSRectFill(NSMakeRect(lp.x - 16, lp.y + 9, 32, 2.5)); }
        NSBezierPath *tk = [NSBezierPath bezierPath]; [tk moveToPoint:polar(kStruct.x, kStruct.y, kKR + 6, kStructAngle[i])]; [tk lineToPoint:polar(kStruct.x, kStruct.y, kKR + 15, kStructAngle[i])];
        tk.lineWidth = 3; [rgb(kPrint, i == st ? 1.0 : 0.45) setStroke]; [tk stroke];
    }
    [self body:kStruct radius:kKR angle:kStructAngle[st] g:g];
    text(@"STRUCTURE", kStruct.x, kNameY, lab, ink, 1);
    // the white jewel (lit with POWER), MUTE (not in the engine: dim), POWER (the plugin's On: up is on)
    BOOL on = [self isOn:kOn];
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(kJewel.x - 22, kJewel.y - 22, 44, 44)] angle:-60];
    NSRect jw = NSMakeRect(kJewel.x - 15, kJewel.y - 15, 30, 30);
    if (on) { CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeZero, 22, rgb(0xffffff, 0.95).CGColor);
              [[[NSGradient alloc] initWithColors:@[rgb(0xffffff), rgb(0xf4f6fa), rgb(0xc8ccd4)]] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:jw] relativeCenterPosition:NSMakePoint(-0.2, -0.3)];
              CGContextRestoreGState(g); }
    else [[[NSGradient alloc] initWithColors:@[rgb(0x4a4a4e), rgb(0x1a1a1c)]] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:jw] angle:-60];
    CGContextSaveGState(g); CGContextSetAlpha(g, 0.42); [self toggle:kMute up:YES g:g]; CGContextRestoreGState(g);
    text(@"MUTE", kMute.x, kNameY, lab, rgb(kStripInk, 0.55), 1);
    [self toggle:kPower up:on g:g];
    text(@"POWER", kPower.x, kNameY, lab, ink, 1);

    // the front of the combo under it: the block-letter plate on the tweed, then a dark grille
    const CGFloat fy = NSMaxY(kPanel) + 20;
    NSRect plate = NSMakeRect(NSMidX(kAmp) - 78, fy + 4, 156, 34);
    [[[NSGradient alloc] initWithColors:@[rgb(0xe6e6e8), rgb(0x9a9aa0)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:plate xRadius:3 yRadius:3] angle:-90];
    [rgb(0x0c0c0d) setFill]; NSRectFill(NSInsetRect(plate, 4, 4));
    text(@"❄ FROST", NSMidX(plate), NSMidY(plate), font(@"AvenirNext-Heavy", 20), rgb(0xf0f0f2), 3);
    NSRect gr = NSMakeRect(kAmp.origin.x + 22, fy + 52, kAmp.size.width - 44, 420);
    NSBezierPath *gp = [NSBezierPath bezierPathWithRoundedRect:gr xRadius:8 yRadius:8];
    CGContextSaveGState(g); [gp addClip]; [rgb(0x17181a) setFill]; NSRectFill(gr);
    for (CGFloat x = gr.origin.x + 3; x < NSMaxX(gr); x += 6) { [rgb(0x000000, 0.5) setFill]; NSRectFillUsingOperation(NSMakeRect(x, gr.origin.y, 2, gr.size.height), NSCompositingOperationSourceOver);
                                                                 [rgb(0x6a6c72, 0.28) setFill]; NSRectFillUsingOperation(NSMakeRect(x + 2, gr.origin.y, 1, gr.size.height), NSCompositingOperationSourceOver); }
    for (CGFloat y = gr.origin.y + 3; y < NSMaxY(gr); y += 6) { [rgb(0x000000, 0.4) setFill]; NSRectFillUsingOperation(NSMakeRect(gr.origin.x, y, gr.size.width, 2), NSCompositingOperationSourceOver); }
    CGContextRestoreGState(g); [rgb(0x000000, 0.6) setStroke]; gp.lineWidth = 2; [gp stroke];
    // the guitar in INPUT: the lead leaves to the left, off the names
    NSPoint end = NSMakePoint(kInput.x - 84, H + 20);
    [self plug:kInput to:end c1:NSMakePoint(kInput.x - 48, kInput.y + 34) c2:NSMakePoint(end.x, end.y - 240) g:g];
}
- (NSPoint)structLabel:(int)i { static const CGFloat dx[3] = {-36, 0, 40}, dy[3] = {-58, -70, -58}; return NSMakePoint(kStruct.x + dx[i], kStruct.y + dy[i]); }   // a tight arc over the knob, as printed

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self drawAmp:g];
    // beside it: what the real one's top panel does not have
    NSFont *f13 = font(@"AvenirNextCondensed-Bold", [self pt:13]), *f14 = font(@"AvenirNextCondensed-Bold", [self pt:14]);
    [self aside:kSX y:40 thing:@"AMP'S TOP"];
    text(@"WHAT COMES OUT", kSX, 128, f14, rgb(_ink), 2);
    [self picker:kPickers[0] names:kOutputNames g:g];
    static NSString *const notes[4] = {@"ITS 12-INCH, A MIC ON THE CONE", @"PUT FROST CAB AFTER IT", @"THE REAR LINE OUT, BUTTON IN", @"THE REAR LINE OUT, BUTTON OUT"};
    text(notes[std::max(0, std::min(3, (int)std::lround([self get:pOutput])))], kSX, 366, f13, rgb(_ink, 0.7), 0.8);
    [self knob:kInputKnob g:g];
    text(@"HOW HOT THE GUITAR COMES IN", kSX, 574, f13, rgb(_ink, 0.7), 0.8);
    text(@"POWER SWITCH = BYPASS", kSX, 612, f13, rgb(_ink, 0.7), 0.8);
}
- (NSString *)valueText:(int)p {
    if (p == pInput) return [NSString stringWithFormat:@"%+.1f dB", [self get:p]];
    return [NSString stringWithFormat:@"%.1f", [self get:p]];
}
- (int)knobAt:(NSPoint)p {
    int k = pvKnobAt(kKnobs, p);
    return k >= 0 ? k : std::hypot(p.x - kInputKnob.x, p.y - kInputKnob.y) <= kInputKnob.r + 10 ? (int)pInput : -1;
}
- (int)choiceAt:(NSPoint)p param:(int *)param {
    for (int i = 0; i < 3; i++) { NSPoint lp = [self structLabel:i]; if (std::fabs(p.x - lp.x) <= 24 && std::fabs(p.y - lp.y) <= 13) { *param = pStructure; return i; } }
    if (std::hypot(p.x - kStruct.x, p.y - kStruct.y) <= kKR + 6) { *param = pStructure; return ([self structure] + 1) % 3; }   // the knob steps round
    return pvPickerAt(kPickers, p, param);
}
- (int)switchAt:(NSPoint)p {
    auto near = [&](NSPoint c, CGFloat r) { return std::hypot(p.x - c.x, p.y - c.y) <= r; };
    if (std::fabs(p.x - kBright.x) <= 18 && std::fabs(p.y - kBright.y) <= 18) return pBright;
    if ((std::fabs(p.x - kPower.x) <= 16 && std::fabs(p.y - kPower.y) <= 28) || near(kJewel, 22)) return kOn;
    return -1;
}
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Bassbreaker 15")
