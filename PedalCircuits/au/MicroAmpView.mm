// MICRO AMP's own window (2026-11-25): the real pedal, Frost version (his rule 2026-11-23: "stay the color and keep the
// knobs where they are but clearly be frost versions"). The MXR M-133 as on the photo in ElectroSmash's analysis
// (schematics/microamp-electrosmash-photo.jpg): the cream box, the one black GAIN knob at the top, the boxed logo with
// FROST where MXR was, OUTPUT and INPUT printed up the sides, the red light, the footswitch, "micro amp" along the toe.
// Places are fractions of the box measured off that photo. The input trim is not on the real pedal: it sits beside it.
// The GAIN knob is the real one (black, knurled, a white line, no scale: reviewer 2026-11-25); while you turn it, it
// shows its boost in dB from the engine's own formula (microamp::part::gainDb), never retyped.
// Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); he is colour-blind, so on/off reads by lightness,
// a glow and the words ON / OFF, never by hue.
#include "../src/microamp.hpp"
#include <iterator>
using microamp::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostMicroAmpView_1
#define FACTORY_CLASS FrostMicroAmpViewFactory_1
#define PV_BASE FrostMicroAmpViewBase_1
#include "pedal_view.h"
using namespace microamp;

static const int kOn = (int)std::size(kParams);                       // FROST_PEDAL_AU_WINDOW's footswitch
static const CGFloat W = 720, H = 660;
static const NSRect kBody = NSMakeRect(60, 40, 330, 580);              // an MXR box, 64 x 112 mm
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = { {kGain, bx(0.5), by(0.125), 40, kParams[kGain].name}, {kInput, 565, 300, 34, kParams[kInput].name} };
static const Ctl kStomp = {kOn, bx(0.5), by(0.675), 30, "ON"};
static const CGFloat kLedY = by(0.545);
static const int kCream = 0xeee7cf, kPrint = 0x161616, kFloorInk = 0xf3ead3;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
// a word turned on its side: `up` YES reads bottom to top (OUTPUT, on the left), NO top to bottom (INPUT, on the right)
- (void)side:(NSString *)s x:(CGFloat)x y:(CGFloat)y up:(BOOL)up g:(CGContextRef)g {
    CGContextSaveGState(g); CGContextTranslateCTM(g, x, y); CGContextRotateCTM(g, up ? -M_PI / 2 : M_PI / 2);
    text(s, 0, 0, font(@"HelveticaNeue-Medium", [self pt:15]), rgb(kPrint), 1.5); CGContextRestoreGState(g);
}
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    NSRect r = kBody; CGFloat bw = r.size.width;

    // the jacks' nuts standing out of the sides, then the box: cream, a soft sheen from the top, a darker rim
    for (CGFloat sx : {r.origin.x - 9, NSMaxX(r) - 3}) {
        NSRect nut = NSMakeRect(sx, by(0.36), 12, 46);
        [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90), rgb(0x55555a)]] drawInBezierPath:
            [NSBezierPath bezierPathWithRoundedRect:nut xRadius:3 yRadius:3] angle:0];
    }
    NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:r xRadius:16 yRadius:16];
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 10), 18, rgb(0x000000, 0.7).CGColor);
    [rgb(kCream) setFill]; [box fill]; CGContextRestoreGState(g);
    [[[NSGradient alloc] initWithColors:@[rgb(0xe4dcc2), rgb(kCream), rgb(0xf8f3e3)]] drawInBezierPath:box angle:-90];
    box.lineWidth = 2; [rgb(0x8f8668) setStroke]; [box stroke];

    // the printing and the controls on the box, in its black ink
    int floorInk = _ink; _ink = kPrint;
    [self capKnob:kKnobs[0] labelDY:54 ink:kPrint chrome:NO g:g];   // the real knob: black, knurled, a white line, no scale
    [self side:@"OUTPUT" x:bx(0.075) y:by(0.40) up:YES g:g];
    [self side:@"INPUT" x:bx(0.925) y:by(0.40) up:NO g:g];
    // the boxed logo, FROST where MXR was
    NSRect logo = NSMakeRect(NSMidX(r) - 0.215 * bw, by(0.385), 0.43 * bw, 0.095 * r.size.height);
    NSBezierPath *lb = [NSBezierPath bezierPathWithRoundedRect:logo xRadius:9 yRadius:9]; lb.lineWidth = 4; [rgb(kPrint) setStroke]; [lb stroke];
    text(@"FROST", NSMidX(logo), NSMidY(logo), font(@"Futura-CondensedExtraBold", 40), rgb(kPrint), 2);
    [self led:kOn x:NSMidX(r) y:kLedY g:g];
    [self stompSwitch:kStomp g:g];
    text(@"micro amp", NSMidX(r), by(0.835), font(@"Futura-Medium", 0.115 * bw, NO), rgb(kPrint), 1);
    _ink = floorInk;

    // beside the pedal: what the real one does not have
    [self aside:565 y:190];
    [self knob:kKnobs[1] g:g];
}
- (NSString *)valueText:(int)p {
    if (p == kGain) return [NSString stringWithFormat:@"%+.1f dB", part::gainDb([self get:p] / 100.0)];
    if (p == kInput) return [NSString stringWithFormat:@"%.1f", [self get:p]];
    return [super valueText:p];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)switchAt:(NSPoint)p { return std::hypot(p.x - kStomp.x, p.y - kStomp.y) <= kStomp.r + 8 || std::hypot(p.x - NSMidX(kBody), p.y - kLedY) <= 16 ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Micro Amp circuit")
