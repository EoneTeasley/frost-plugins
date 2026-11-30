// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real pedal, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"): the round Arbiter Fuzz Face in Hendrix red hammertone, the jack block on
// its rim, VOLUME and FUZZ as the eyes, FUZZ FACE painted between them, the ribbed triangle with the switch as the
// nose, and the curved plate as the smile -- FROST where DALLAS-ARBITER-ENGLAND was. Places measured off a photo of a
// real one (Wikimedia Commons, "FuzzFace Effect Pedal.jpg"). The transistors, bias, temperature and the guitar's own
// knobs are not on the real pedal: they sit beside it, with the ON light (the real one has none). Every word 13 pt or
// more (FrostSuite SUITE.md "Readable windows"); he is colour-blind, so choices read by frame, lightness and words.
// The switch is the PROPOSED ON parameter (the pedal has none yet).
#include "../src/fuzzface.hpp"
#include <iterator>
using fuzzface::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostFuzzFaceView_2
#define FACTORY_CLASS FrostFuzzFaceViewFactory_2
#define PV_BASE FrostFuzzFaceViewBase_2
#include "pedal_view.h"
using namespace fuzzface;

static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 840, H = 600;
static const CGFloat kCX = 260, kCY = 316, kR = 214;                   // the round body
static CGFloat fx(CGFloat f) { return kCX + f * kR; }
static CGFloat fy(CGFloat f) { return kCY + f * kR; }
static const Ctl kKnobs[] = {
    {kVolume, fx(-0.55), fy(-0.69), 30, kParams[kVolume].name}, {kFuzz, fx(0.56), fy(-0.69), 30, kParams[kFuzz].name},
    {kBias, 605, 300, 28, kParams[kBias].name}, {kTemperature, 755, 300, 28, kParams[kTemperature].name},
    {kGuitarVolume, 605, 490, 28, "Volume"}, {kGuitarTone, 755, 490, 28, "Tone"},
};
static const Picker kPickers[] = { {kTransistors, 545, 116, 270, 48, 2, true} };
static const NSPoint kStomp = {fx(0), fy(0.34)};
static const NSPoint kLed = {560, 64};
static const int kRed = 0xc0261d, kCream = 0xf2e6c8;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }

// letters along the smile: an arc bending up at its ends, centred on (x, y)
- (void)smile:(NSString *)s x:(CGFloat)x y:(CGFloat)y radius:(CGFloat)ra font:(NSFont *)f color:(NSColor *)c {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    NSDictionary *at = @{NSFontAttributeName: f};
    CGFloat total = 0; for (NSUInteger i = 0; i < s.length; i++) total += [[s substringWithRange:NSMakeRange(i, 1)] sizeWithAttributes:at].width + 2;
    CGFloat run = -total / 2;
    for (NSUInteger i = 0; i < s.length; i++) {
        NSString *ch = [s substringWithRange:NSMakeRange(i, 1)];
        CGFloat w = [ch sizeWithAttributes:at].width, t = (run + w / 2) / ra;   // radians round the centre above
        CGContextSaveGState(g);
        CGContextTranslateCTM(g, x + ra * std::sin(t), y - ra + ra * std::cos(t));
        CGContextRotateCTM(g, -t);
        text(ch, 0, 0, f, c);
        CGContextRestoreGState(g);
        run += w + 2;
    }
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    NSColor *red = rgb(kRed);
    NSRect disc = NSMakeRect(kCX - kR, kCY - kR, 2 * kR, 2 * kR);
    NSBezierPath *body = [NSBezierPath bezierPathWithOvalInRect:disc];
    // the jack block on the rim, behind the disc's top
    NSRect block = NSMakeRect(fx(-0.48), fy(-1.09), 0.96 * kR, 0.22 * kR);
    NSBezierPath *bk = [NSBezierPath bezierPathWithRoundedRect:block xRadius:12 yRadius:12];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [red setFill]; [body fill]; [bk fill]; CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[[red blendedColorWithFraction:0.22 ofColor:NSColor.whiteColor], red,
                                          [red blendedColorWithFraction:0.35 ofColor:NSColor.blackColor]]]
        drawInBezierPath:body relativeCenterPosition:NSMakePoint(-0.25, 0.35)];
    [self hammertone:body rect:disc g:g];
    [rgb(0x000000, 0.55) setStroke]; body.lineWidth = 2; [body stroke];
    // the jack block stands on the rim, in front of the disc
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 4), 6, rgb(0x000000, 0.6).CGColor);
    [red setFill]; [bk fill]; CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[[red blendedColorWithFraction:0.28 ofColor:NSColor.whiteColor], red]] drawInBezierPath:bk angle:-90];
    [rgb(0x000000, 0.55) setStroke]; bk.lineWidth = 1.5; [bk stroke];

    // the ribbed triangle (the nose), clipped to the disc
    NSBezierPath *tri = [NSBezierPath bezierPath];
    [tri moveToPoint:NSMakePoint(fx(-0.17), fy(-0.27))]; [tri lineToPoint:NSMakePoint(fx(0.17), fy(-0.27))];
    [tri lineToPoint:NSMakePoint(fx(0.66), fy(0.95))]; [tri lineToPoint:NSMakePoint(fx(-0.66), fy(0.95))]; [tri closePath];
    CGContextSaveGState(g); [body addClip]; [tri addClip];
    [[[NSGradient alloc] initWithColors:@[rgb(0x1c1c1e), rgb(0x0a0a0b)]] drawInRect:disc angle:-90];
    for (CGFloat x = fx(-0.7); x < fx(0.7); x += 6) {
        [rgb(0x000000, 0.6) setFill]; NSRectFillUsingOperation(NSMakeRect(x, fy(-0.3), 2, kR * 1.3), NSCompositingOperationSourceOver);
        [rgb(0xffffff, 0.07) setFill]; NSRectFillUsingOperation(NSMakeRect(x + 2, fy(-0.3), 1, kR * 1.3), NSCompositingOperationSourceOver);
    }
    CGContextRestoreGState(g);

    // the eyes, their painted names, and FUZZ FACE between them
    for (int i = 0; i < 2; i++) [self capKnob:kKnobs[i] labelDY:54 ink:kCream chrome:NO g:g];
    text(@"FUZZ FACE", fx(0), fy(-0.5), font(@"MarkerFelt-Wide", 0.125 * kR), rgb(kCream), 3);

    // the switch, and the smile: the curved plate with FROST on it
    BOOL down = _pressed == kOn; CGFloat sr = down ? 14 : 16;
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 4), 6, rgb(0x000000, 0.8).CGColor);
    [[[NSGradient alloc] initWithColors:down ? @[rgb(0xa0a0a6), rgb(0x55555a)] : @[rgb(0xffffff), rgb(0xa5a5ab), rgb(0x55555a)]]
        drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(kStomp.x - sr, kStomp.y - sr, 2 * sr, 2 * sr)]
        relativeCenterPosition:NSMakePoint(-0.3, 0.4)];
    CGContextRestoreGState(g);
    CGFloat ra = 1.25 * kR, py = fy(0.6);
    NSBezierPath *plate = [NSBezierPath bezierPath];
    [plate appendBezierPathWithArcWithCenter:NSMakePoint(kCX, py - ra) radius:ra + 16 startAngle:68 endAngle:112];
    [plate appendBezierPathWithArcWithCenter:NSMakePoint(kCX, py - ra) radius:ra - 16 startAngle:112 endAngle:68 clockwise:YES];
    [plate closePath];
    [rgb(kCream) setFill]; [plate fill];
    [rgb(0x000000, 0.5) setStroke]; plate.lineWidth = 1.5; [plate stroke];
    [self smile:@"❄ FROST" x:kCX y:py radius:ra font:font(@"Futura-CondensedExtraBold", [self pt:20]) color:rgb(0x1a1a1a)];

    // beside the pedal: what the real one does not have
    [self aside:680 y:30];
    [self led:kOn x:kLed.x y:kLed.y g:g];
    text([@(kParams[kTransistors].name) uppercaseString], 680, 100, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self picker:kPickers[0] names:kTransistorNames g:g];
    [self knob:kKnobs[2] g:g]; [self knob:kKnobs[3] g:g];
    text(@"THE GUITAR", 680, 410, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self knob:kKnobs[4] g:g]; [self knob:kKnobs[5] g:g];
}
- (NSString *)valueText:(int)p {
    char t[32];   // the room in degrees Fahrenheit, as he reads it (FrostSuite/kit/plain_words.hpp kPlainUnits)
    if (p == kTemperature && frost::plainValue(kParams[p].name, [self get:p], t, sizeof t)) return @(t);
    return [super valueText:p];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p {
    return std::hypot(p.x - kStomp.x, p.y - kStomp.y) <= 24 || std::hypot(p.x - kLed.x, p.y - kLed.y) <= 16 ? kOn : -1;
}
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Fuzz Face circuit")
