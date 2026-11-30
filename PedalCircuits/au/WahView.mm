// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real pedal, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"): the wah seen from above as the chosen model -- the Vox V846's chrome
// rocker (Hendrix's King Vox Wah: Wikimedia Commons, "1968 King Vox Wah pedal.JPG") or the Cry Baby GCB-95's black one
// -- the toe plate with FROST where the maker's name was, and the long rubber tread with its lengthwise ribs. Drag
// the tread: toe = treble. A click on the toe plate is the toe switch, the PROPOSED ON parameter (the pedal has none
// yet); its light sits beside the pedal, since the real ones have none. The model, the auto-wah and the guitar's own
// knobs are not on the real pedal: they sit beside it. Every word 13 pt or more (FrostSuite SUITE.md "Readable
// windows"); he is colour-blind, so choices read by frame, lightness and words.
#include "../src/wah.hpp"
#include <iterator>
using wah::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostWahView_2
#define FACTORY_CLASS FrostWahViewFactory_2
#define PV_BASE FrostWahViewBase_2
#include "pedal_view.h"
using namespace wah;

static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 860, H = 700;
static const CGFloat kCX = 200, kTop = 56, kLen = 590, kToeW = 196, kHeelW = 176;   // the rocker, 3.1 : 1 as the photo
static const NSRect kToePlate = NSMakeRect(kCX - 82, kTop + 12, 164, 0.17 * kLen);
static const Ctl kTreadle = {kPedal, kCX, kTop + 0.205 * kLen, 0.77 * kLen, kParams[kPedal].name};
static const CGFloat kTreadW = 148;
static const Ctl kKnobs[] = {
    {kAuto, 500, 340, 34, kParams[kAuto].name}, {kSpeed, 680, 340, 34, kParams[kSpeed].name},
    {kGuitarVolume, 500, 540, 28, "Volume"}, {kGuitarTone, 680, 540, 28, "Tone"},
};
static const Picker kPickers[] = { {kModel, 465, 176, 250, 50, 2, true} };
static const NSPoint kLed = {562, 76};

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    BOOL vox = std::lround([self get:kModel]) == 0;

    // the housing under the rocker, then the rocker: tapered from toe to heel, chrome (Vox) or black (Cry Baby)
    NSRect house = NSMakeRect(kCX - kToeW / 2 - 14, kTop - 6, kToeW + 28, kLen + 14);
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 14), 22, rgb(0x000000, 0.75).CGColor);
    [rgb(0x1c1c1e) setFill]; [[NSBezierPath bezierPathWithRoundedRect:house xRadius:26 yRadius:26] fill];
    CGContextRestoreGState(g);
    NSBezierPath *rk = [NSBezierPath bezierPath];
    [rk moveToPoint:NSMakePoint(kCX - kToeW / 2 + 14, kTop)]; [rk lineToPoint:NSMakePoint(kCX + kToeW / 2 - 14, kTop)];
    [rk curveToPoint:NSMakePoint(kCX + kToeW / 2, kTop + 18) controlPoint1:NSMakePoint(kCX + kToeW / 2, kTop) controlPoint2:NSMakePoint(kCX + kToeW / 2, kTop + 8)];
    [rk lineToPoint:NSMakePoint(kCX + kHeelW / 2, kTop + kLen - 10)];
    [rk curveToPoint:NSMakePoint(kCX + kHeelW / 2 - 10, kTop + kLen) controlPoint1:NSMakePoint(kCX + kHeelW / 2, kTop + kLen) controlPoint2:NSMakePoint(kCX + kHeelW / 2 - 4, kTop + kLen)];
    [rk lineToPoint:NSMakePoint(kCX - kHeelW / 2 + 10, kTop + kLen)];
    [rk curveToPoint:NSMakePoint(kCX - kHeelW / 2, kTop + kLen - 10) controlPoint1:NSMakePoint(kCX - kHeelW / 2 + 4, kTop + kLen) controlPoint2:NSMakePoint(kCX - kHeelW / 2, kTop + kLen)];
    [rk lineToPoint:NSMakePoint(kCX - kToeW / 2, kTop + 18)];
    [rk curveToPoint:NSMakePoint(kCX - kToeW / 2 + 14, kTop) controlPoint1:NSMakePoint(kCX - kToeW / 2, kTop + 8) controlPoint2:NSMakePoint(kCX - kToeW / 2, kTop)];
    [rk closePath];
    [[[NSGradient alloc] initWithColors:vox ? @[rgb(0xf4f4f6), rgb(0xa9a9ae), rgb(0x5d5d62), rgb(0xd5d5d9), rgb(0x8a8a90)]
                                            : @[rgb(0x3a3a3e), rgb(0x1c1c1f), rgb(0x0c0c0d), rgb(0x2a2a2d)]] drawInBezierPath:rk angle:0];
    [rgb(0x000000, 0.6) setStroke]; rk.lineWidth = 1.5; [rk stroke];

    // the toe plate: black with white printing, FROST where VOX / Dunlop was; pressed, it is the toe switch
    BOOL down = _pressed == kOn;
    NSRect tp = down ? NSOffsetRect(kToePlate, 0, 2) : kToePlate;
    [[[NSGradient alloc] initWithColors:@[rgb(0x1a1a1c), rgb(0x0a0a0b)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:tp xRadius:6 yRadius:6] angle:-90];
    text(@"❄ FROST", NSMidX(tp), NSMinY(tp) + 0.34 * tp.size.height, font(vox ? @"Didot-Bold" : @"Futura-CondensedExtraBold", [self pt:26]), rgb(0xf2f2f2), vox ? 2 : 1);
    text(vox ? @"WAH-WAH" : @"cry baby", NSMidX(tp), NSMinY(tp) + 0.72 * tp.size.height,
         font(vox ? @"Didot-Bold" : @"MarkerFelt-Wide", [self pt:vox ? 22 : 24]), rgb(0xf2f2f2), vox ? 1.5 : 0.5);

    // the rubber tread with its lengthwise ribs, then where your foot has it
    NSRect tread = NSMakeRect(kCX - kTreadW / 2, kTreadle.y, kTreadW, kTreadle.r);
    [[[NSGradient alloc] initWithColors:@[rgb(0x26262a), rgb(0x111113)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:tread xRadius:6 yRadius:6] angle:-90];
    for (CGFloat x = tread.origin.x + 7; x < NSMaxX(tread) - 4; x += 9) {
        [rgb(0x000000, 0.65) setFill]; NSRectFillUsingOperation(NSMakeRect(x, tread.origin.y + 6, 3, tread.size.height - 12), NSCompositingOperationSourceOver);
        [rgb(0xffffff, 0.07) setFill]; NSRectFillUsingOperation(NSMakeRect(x + 3, tread.origin.y + 6, 1, tread.size.height - 12), NSCompositingOperationSourceOver);
    }
    [self treadleMark:kTreadle width:kTreadW toeY:kTop - 24 heelY:kTop + kLen + 26 g:g];

    // beside the pedal: what the real one does not have
    [self aside:590 y:36];
    [self led:kOn x:kLed.x y:kLed.y g:g];
    text(@"THE TOE SWITCH", 590, kLed.y + 30, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(_ink, 0.7), 1.5);
    text([@(kParams[kModel].name) uppercaseString], 590, 156, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self picker:kPickers[0] names:kModelNames g:g];
    [self knob:kKnobs[0] g:g]; [self knob:kKnobs[1] g:g];
    text(@"THE GUITAR", 590, 466, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self knob:kKnobs[2] g:g]; [self knob:kKnobs[3] g:g];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)sliderAt:(NSPoint)p { return NSPointInRect(p, NSMakeRect(kCX - kTreadW / 2, kTreadle.y, kTreadW, kTreadle.r)) ? kPedal : -1; }
- (const Ctl *)sliderFor:(int)param { return param == kPedal ? &kTreadle : nullptr; }
- (int)switchAt:(NSPoint)p { return NSPointInRect(p, kToePlate) || std::hypot(p.x - kLed.x, p.y - kLed.y) <= 16 ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Wah circuit")
