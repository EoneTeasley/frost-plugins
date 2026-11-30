// The plugin's own window: one pedal, drawn in code (no image files). Three sections, left to right as the signal
// runs: OCTAVES (five sliders: -2, -1, DRY, +1, +2), FUZZ (Output), PHASE (Speed), a small Input trim, and a stomp
// switch with an LED under each section, and a POLY / MONO slide switch for the octaves. Drag a knob or a slider cap
// up/down (Shift = fine), click a slider's track to jump there, double-click for the default, scroll to nudge; click a
// switch, its LED or the slide switch to toggle.
// He is colour-blind: on/off reads by lightness, a glow and the words ON/OFF, never by hue alone.
// The knob, stomp switch, slide switch, screws, enclosure and mouse are the pedal window kit (au/pedal_view.h), shared
// with the Bass Maker's window; this file is the layout and the words.
#include "params.h"

#define VIEW_CLASS FrostPedalCircuitsView_4
#define FACTORY_CLASS FrostPedalCircuitsViewFactory_4
#define PV_BASE FrostPedalCircuitsViewBase_4
#include "pedal_view.h"

static const CGFloat W = 880, H = 500;
static const CGFloat kDiv1 = 438, kDiv2 = 658;                       // section dividers

static const Ctl kKnobs[] = {
    {kFuzzOut, 548, 212, 44, "OUTPUT"},
    {kSpeed, 760, 212, 48, "SPEED"},
    {kInput, 804, 48, 14, "INPUT LEVEL"},
};
// sliders: x, top of the track (y), length (r)
static const Ctl kSliders[] = {
    {kSub2, 80, 146, 140, "\u22122"}, {kSub1, 154, 146, 140, "\u22121"}, {kDry, 228, 146, 140, "DRY"},
    {kUp1, 302, 146, 140, "+1"}, {kUp2, 376, 146, 140, "+2"},
};
static const Ctl kSwitches[] = { {kOctOn, 228, 440, 26, "OCTAVES"}, {kFuzzOn, 548, 440, 26, "FUZZ"}, {kPhaseOn, 760, 440, 26, "PHASE"} };
static const CGFloat kLedDY = -62;   // LED sits above its switch
static const CGFloat kModeX = 108, kModeY = 430;                    // the octaves' POLY / MONO switch

@interface VIEW_CLASS : PV_BASE
@end

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au { return [super initWithAU:au size:NSMakeSize(W, H) params:kNumParams]; }

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self shell:Shell{0x2f5fa8, 0x1d3f78, 0x112a55, 7, 260, 0.16, false} g:g];   // deep blue, brushed, bevelled

    // lettering: cream silkscreen
    NSColor *cream = rgb(0xf3ead3);
    text(@"OCTAVES  \u2192  FUZZ  \u2192  PHASE", 168, 38, font(@"AvenirNextCondensed-DemiBold", 15), cream, 2.2, -1);
    text(@"POLYPHONIC OCTAVES \u00b7 BLUE BOX FUZZ \u00b7 PHASE 90", 168, 57,
         font(@"AvenirNextCondensed-Medium", 10), rgb(0xf3ead3, 0.65), 1.4, -1);

    // the three sections
    for (CGFloat x : {kDiv1, kDiv2}) {
        [rgb(0x000000, 0.35) setStroke];
        NSBezierPath *div = [NSBezierPath bezierPath]; [div moveToPoint:NSMakePoint(x, 92)]; [div lineToPoint:NSMakePoint(x, H - 26)];
        div.lineWidth = 2; [div stroke];
        [rgb(0xffffff, 0.12) setStroke]; div = [NSBezierPath bezierPath]; [div moveToPoint:NSMakePoint(x + 2, 92)]; [div lineToPoint:NSMakePoint(x + 2, H - 26)]; [div stroke];
    }
    for (const Ctl &s : kSwitches) text([NSString stringWithUTF8String:s.label], s.x, 106, font(@"AvenirNextCondensed-Bold", 14), cream, 3.5);

    for (const Ctl &k : kKnobs) [self knob:k g:g];
    for (const Ctl &s : kSliders) [self slider:s g:g];
    for (const Ctl &s : kSwitches) [self stomp:s ledDY:kLedDY g:g];
    // the octaves' POLY / MONO slide switch
    [self modeSwitch:kMono x:kModeX y:kModeY off:@"POLY" on:@"MONO" offLine:@"EVERY NOTE OF A CHORD" onLine:@"LOWEST NOTE ONLY" g:g];
}

- (BOOL)smallKnob:(const Ctl &)k { return k.param == kInput; }
- (NSString *)valueText:(int)p {
    if (p == kInput) return [NSString stringWithFormat:@"%.1f", [self get:p]];
    return [super valueText:p];
}

- (void)slider:(const Ctl &)s g:(CGContextRef)g {
    NSColor *cream = rgb(0xf3ead3);
    CGFloat x = s.x, top = s.y, len = s.r, bot = top + len, y = [self sliderY:s];
    // scale ticks either side, long every 50%
    for (int i = 0; i <= 10; i++) {
        CGFloat ty = bot - len * i / 10.0, w = i % 5 ? 5 : 9;
        [rgb(0xf3ead3, i % 5 ? 0.55 : 0.85) setStroke];
        for (int side : {-1, 1}) {
            NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:NSMakePoint(x + side * 12, ty)];
            [t lineToPoint:NSMakePoint(x + side * (12 + w), ty)]; t.lineWidth = i % 5 ? 1 : 1.6; [t stroke];
        }
    }
    // the slot: a dark groove, lit (by lightness) from the bottom up to the value
    NSRect slot = NSMakeRect(x - 4, top - 6, 8, len + 12);
    [rgb(0x05070c, 0.85) setFill]; [[NSBezierPath bezierPathWithRoundedRect:slot xRadius:4 yRadius:4] fill];
    [rgb(0xffffff, 0.18) setStroke]; NSBezierPath *lip = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(slot, -1, -1) xRadius:5 yRadius:5]; lip.lineWidth = 1; [lip stroke];
    if (y < bot) { [rgb(0xfff6dc, 0.9) setFill]; [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x - 1.5, y, 3, bot - y) xRadius:1.5 yRadius:1.5] fill]; }
    // the cap: a chrome block with a black index line, shadowed
    NSRect cap = NSMakeRect(x - 17, y - 11, 34, 22);
    CGContextSaveGState(g);
    CGContextSetShadowWithColor(g, CGSizeMake(0, 4), 6, rgb(0x000000, 0.65).CGColor);
    [rgb(0x202022) setFill]; [[NSBezierPath bezierPathWithRoundedRect:cap xRadius:4 yRadius:4] fill];
    CGContextRestoreGState(g);
    NSGradient *chrome = [[NSGradient alloc] initWithColors:@[rgb(0xf4f4f6), rgb(0xa9a9ae), rgb(0x56565b), rgb(0x8d8d92)]];
    [chrome drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:cap xRadius:4 yRadius:4] angle:-90];
    [rgb(0x000000, 0.5) setStroke]; NSBezierPath *edge = [NSBezierPath bezierPathWithRoundedRect:cap xRadius:4 yRadius:4]; edge.lineWidth = 1; [edge stroke];
    [rgb(0x000000, 0.9) setStroke]; NSBezierPath *ix = [NSBezierPath bezierPath];
    [ix moveToPoint:NSMakePoint(x - 13, y)]; [ix lineToPoint:NSMakePoint(x + 13, y)]; ix.lineWidth = 2.5; [ix stroke];
    // label and value
    text([NSString stringWithUTF8String:s.label], x, bot + 30, font(@"AvenirNextCondensed-Bold", 16), cream, 1.5);
    text([self valueText:s.param], x, bot + 48, font(@"AvenirNextCondensed-Medium", 12), rgb(0xf3ead3, _drag == s.param ? 1.0 : 0.7), 1);
}

// ---------------------------------------------------------------- where things are (the mouse itself is the kit's)
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)sliderAt:(NSPoint)p {
    for (const Ctl &s : kSliders) if (std::fabs(p.x - s.x) <= 22 && p.y >= s.y - 16 && p.y <= s.y + s.r + 16) return s.param;
    return -1;
}
- (const Ctl *)sliderFor:(int)param { for (const Ctl &s : kSliders) if (s.param == param) return &s; return nullptr; }
- (int)switchAt:(NSPoint)p { return pvOnSlide(p, kModeX, kModeY, 60) ? kMono : pvStompAt(kSwitches, kLedDY, p); }
@end

PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost pedal")
