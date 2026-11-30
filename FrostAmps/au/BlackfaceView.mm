// DESIGN 2026-11-23: the Blackface's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its
// bundle by au/build-blackface.sh); also drawn without a plugin by PedalCircuits' tools/design-views.sh
// ../FrostAmps/au/Blackface. The real amp, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"), as Model says -- the top of the black-tolex AB763 combo: the black panel with
// its NORMAL and VIBRATO channels (inputs 1 and 2, BRIGHT, VOLUME TREBLE BASS; the Vibrato channel's REVERB SPEED
// INTENSITY), the model script with "-Amp" under it, the red jewel, and the silver grille with the logo at its top left,
// FROST where Fender's was (and on "FROST ELECT. INST. CO."). Every place is a fraction of the panel measured off the
// Wikimedia Commons photo "1964 Fender Vibroverb.JPG"; the Super Reverb adds its MIDDLE after TREBLE at the same spacing
// (no Super panel photo was sharp enough to measure: the 1967 one is 300 px), so its script sits further right; the
// Deluxe Reverb has no BRIGHT switches. The amp runs off the bottom of the window: the panel is the part you play.
// One set of knobs plays the chosen channel: its knobs are live (1-10 round them), the other channel's are drawn dim,
// without numbers, and do not turn; REVERB SPEED INTENSITY are live on the Vibrato channel only, where the amp has them.
// The guitar's lead is in the chosen channel's input 1 (click a channel's input to move it). The jewel is the plugin's
// On (its footswitch); Model, Channel and the vibrato footswitch are not on the panel and sit beside it. Every word
// 13 pt or more; he is colour-blind: choices read by frame, lightness, the lever and words, never by hue alone.
#include "../src/blackface.hpp"
#include <iterator>
#include <vector>
using blackface::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostBlackfaceView_2
#define FACTORY_CLASS FrostBlackfaceViewFactory_2
#define PV_BASE FrostBlackfaceViewBase_2
#include "../../PedalCircuits/au/pedal_view.h"
using namespace blackface;

static const int kOn = (int)std::size(kParams);                       // the footswitch (pedal_au.hpp's "On")
static const CGFloat W = 1480, H = 600, kSX = 1368;                  // kSX: the middle of the side column
static const NSRect kAmp = NSMakeRect(20, 72, 1240, 640);             // runs off the bottom
static const NSRect kPanel = NSMakeRect(38, 88, 1204, 96), kGrille = NSMakeRect(36, 198, 1208, 520);
static CGFloat px(CGFloat f) { return kPanel.origin.x + f * kPanel.size.width; }   // the photo's fractions of the panel
static const CGFloat kKY = 88 + 40, kJY = 88 + 46, kKR = 26;   // the knob's size off the photo
static const NSPoint kJewel = {px(0.962), 88 + 46};
static const Picker kPickers[] = { {pModel, kSX - 105, 176, 210, 50, 3, true}, {pChannel, kSX - 105, 368, 210, 50, 2, true} };
static const NSPoint kLed = {kSX - 40, 96}, kVibLed = {kSX - 40, 510};
static const int kPrint = 0xf0ede4;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (int)model { return (int)std::lround([self get:pModel]); }
- (int)channel { return (int)std::lround([self get:pChannel]); }          // 0 Normal, 1 Vibrato
- (BOOL)hasBright { return [self model] != 2; }                         // the Deluxe has none
- (float)norm:(int)p { return p < 0 ? 0.5f : [super norm:p]; }        // the dim knobs that are not the engine's sit at noon

// the panel's knobs for this model: (control, live). The chosen channel's own knobs carry its parameters; the other
// channel's are -2 (not the engine's); Reverb, Speed and Intensity are the engine's always but play on Vibrato only.
- (std::vector<std::pair<Ctl, BOOL>>)knobs {
    BOOL vib = [self channel] == 1, super = [self model] == 1;
    std::vector<std::pair<Ctl, BOOL>> ks;
    auto add = [&](CGFloat f, int p, const char *l, BOOL live) { ks.push_back({Ctl{p, px(f), kKY, kKR, l}, live}); };
    add(0.141, vib ? -2 : pVolume, "Volume", !vib); add(0.192, vib ? -2 : pTreble, "Treble", !vib); add(0.245, vib ? -2 : pBass, "Bass", !vib);
    const char *names[] = {"Volume", "Treble", "Middle", "Bass", "Reverb", "Speed", "Intensity"};
    const int params[] = {pVolume, pTreble, pMiddle, pBass, pReverb, pSpeed, pIntensity};
    CGFloat f = 0.423;
    for (int i = 0; i < 7; i++) {
        if (i == 2 && !super) continue;                                // only the Super Reverb has a Middle knob
        BOOL own = i < 4;                                              // the channel's own knobs, or the reverb and vibrato
        add(f, own && !vib ? -2 : params[i], names[i], vib);
        f += 0.0545;
    }
    return ks;
}
- (CGFloat)scriptX { return px([self model] == 1 ? 0.862 : 0.827); }
- (NSPoint)input:(int)ch { return NSMakePoint(px(ch ? 0.313 : 0.035), kJY); }
- (NSPoint)bright:(int)ch { return NSMakePoint(px(ch ? 0.382 : 0.101), kJY + 4); }

// a Fender bright switch: a small black slide, up is on; the one the guitar is not in is dim and off
- (void)brightSwitch:(int)ch g:(CGContextRef)g {
    NSPoint c = [self bright:ch]; BOOL live = ch == [self channel], on = live && [self get:pBright] >= 0.5f;
    CGContextSaveGState(g); if (!live) CGContextSetAlpha(g, 0.42);
    text(@"BRIGHT", c.x, kPanel.origin.y + 16, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(kPrint), 0.8);
    NSRect slot = NSMakeRect(c.x - 6, c.y - 13, 12, 26);
    [rgb(0x2a2a2c) setFill]; [[NSBezierPath bezierPathWithRoundedRect:slot xRadius:2 yRadius:2] fill];
    [rgb(0xb8b8bc, 0.7) setStroke]; NSBezierPath *sp = [NSBezierPath bezierPathWithRoundedRect:slot xRadius:2 yRadius:2]; sp.lineWidth = 1; [sp stroke];
    NSRect nub = NSMakeRect(c.x - 5, on ? c.y - 12 : c.y, 10, 12);
    [[[NSGradient alloc] initWithColors:@[rgb(0xf0f0f2), rgb(0x8a8a90)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:nub xRadius:2 yRadius:2] angle:-90];
    CGContextRestoreGState(g);
}

- (void)drawAmp:(CGContextRef)g {
    [self tolex:kAmp color:0x1a1a1c g:g];
    [[[NSGradient alloc] initWithColors:@[rgb(0x161618), rgb(0x070708)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:kPanel xRadius:4 yRadius:4] angle:-90];
    [rgb(0xb8b8bc, 0.8) setFill]; NSRectFill(NSMakeRect(kPanel.origin.x, NSMaxY(kPanel) - 2, kPanel.size.width, 2));
    NSFont *lab = font(@"AvenirNextCondensed-Bold", [self pt:13]), *big = font(@"AvenirNextCondensed-Bold", [self pt:16]);
    int ch = [self channel];
    for (int c = 0; c < 2; c++) {
        NSPoint in = [self input:c];
        for (int j = 0; j < 2; j++) {
            NSPoint p = NSMakePoint(in.x + j * (px(0.072) - px(0.035)), kJY);
            [self jack:p g:g];
            text(j ? @"2" : @"1", p.x, kPanel.origin.y + 16, lab, rgb(kPrint, 0.9));
        }
        text(c ? @"VIBRATO" : @"NORMAL", in.x + (px(0.072) - px(0.035)) / 2, kPanel.origin.y + 78, big, rgb(kPrint, c == ch ? 1.0 : 0.6), 1);
        if ([self hasBright]) [self brightSwitch:c g:g];
    }
    [rgb(0xb8b8bc, 0.5) setFill]; NSRectFill(NSMakeRect(px(0.281), kPanel.origin.y + 8, 1.5, kPanel.size.height - 16));
    for (auto &k : [self knobs]) [self fender:k.first black:YES live:k.second ink:kPrint ring:9 g:g];
    // the model's script, FROST where Fender's name was under it
    static NSString *const scripts[] = {@"Vibroverb", @"Super Reverb", @"Deluxe Reverb"};
    CGFloat sx = [self scriptX];
    text(scripts[[self model]], sx, kKY - 14, font(@"SnellRoundhand-Bold", [self model] == 0 ? 30 : 26), rgb(kPrint));
    text(@"-Amp", sx + 18, kKY + 14, font(@"SnellRoundhand-Bold", 22), rgb(kPrint));
    text(@"FROST ELECT. INST. CO.", sx, kPanel.origin.y + 80, lab, rgb(kPrint, 0.85), 0.5);
    [self lamp:kJewel radius:11 on:[self get:kOn] >= 0.5f g:g];
    [self grille:kGrille wheat:NO g:g];
    [self logo:NSMakePoint(kGrille.origin.x + 150, kGrille.origin.y + 92) size:74 tilt:-0.32 g:g];   // top left, as on the amp
    // the guitar in the chosen channel's input 1
    NSPoint in = [self input:ch];
    NSPoint end = NSMakePoint(in.x - 60, H + 20);                      // out to the left, off the channel's name
    [self plug:in to:end c1:NSMakePoint(in.x - 50, in.y + 22) c2:NSMakePoint(end.x, end.y - 220) g:g];
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self drawAmp:g];
    // beside it: what the real one does not have
    NSFont *f13 = font(@"AvenirNextCondensed-Bold", [self pt:13]), *f14 = font(@"AvenirNextCondensed-Bold", [self pt:14]);
    [self aside:kSX y:40 thing:@"AMP"];
    [self led:kOn x:kLed.x y:kLed.y g:g];
    text(@"THE FOOTSWITCH", kSX, kLed.y + 30, f13, rgb(_ink, 0.7), 1.5);
    text(@"MODEL", kSX, 158, f14, rgb(_ink), 2);
    [self picker:kPickers[0] names:kModelNames g:g];
    text(@"CHANNEL", kSX, 350, f14, rgb(_ink), 2);
    [self picker:kPickers[1] names:kChannelNames g:g];
    [self led:pVibrato x:kVibLed.x y:kVibLed.y g:g];
    text(@"VIBRATO PEDAL", kSX, kVibLed.y + 30, f13, rgb(_ink, 0.7), 1.5);
    if (![self hasBright]) text(@"THE DELUXE HAS NO BRIGHT", kSX, 578, f13, rgb(_ink, 0.6), 1);
}
- (NSString *)valueText:(int)p { return [NSString stringWithFormat:@"%.1f", [self get:p]]; }
- (int)knobAt:(NSPoint)p {
    for (auto &k : [self knobs])
        if (k.second && k.first.param >= 0 && std::hypot(p.x - k.first.x, p.y - k.first.y) <= k.first.r + 10) return k.first.param;
    return -1;
}
- (int)choiceAt:(NSPoint)p param:(int *)param {
    for (int c = 0; c < 2; c++)                                        // a channel's input: the guitar goes there
        for (int j = 0; j < 2; j++) {
            NSPoint in = [self input:c];
            if (std::hypot(p.x - (in.x + j * (px(0.072) - px(0.035))), p.y - kJY) <= 16) { *param = pChannel; return c; }
        }
    return pvPickerAt(kPickers, p, param);
}
- (int)switchAt:(NSPoint)p {
    if (std::hypot(p.x - kLed.x, p.y - kLed.y) <= 16 || std::hypot(p.x - kJewel.x, p.y - kJewel.y) <= 18) return kOn;
    if (std::hypot(p.x - kVibLed.x, p.y - kVibLed.y) <= 16) return pVibrato;
    NSPoint b = [self bright:[self channel]];
    if ([self hasBright] && std::fabs(p.x - b.x) <= 12 && std::fabs(p.y - b.y) <= 18) return pBright;
    return -1;
}
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Blackface")
