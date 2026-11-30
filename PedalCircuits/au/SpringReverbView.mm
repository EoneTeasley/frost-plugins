// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real thing, Frost version (his rule 2026-11-23: "stay the color and keep the knobs where
// they are but clearly be frost versions"), drawn as the Voice setting says:
//  - 6G15 unit: the 1961 brown-tolex Fender Reverb -- the leather handle, the dark brown panel with DWELL, INPUT,
//    MIXER, TONE, OUTPUT in that order (brown knobs, 1-10 round them), the wheat grille with the script logo -- from a
//    photo of a 1961 6G15 (ameblo.jp via image search, 2026-11-23); FROST where the Fender logo was;
//  - Amp tank (AB763): the 1965 blackface Deluxe Reverb -- black tolex, the black panel with its NORMAL and VIBRATO
//    channels, the model script and the jewel, the silver grille with the logo at its top left -- from a photo of a
//    1965 one (image search, 2026-11-23); FROST where the Fender logo was. DWELL is the VIBRATO channel's VOLUME (the
//    drive before the tank's send) and MIX is its REVERB knob; the knobs this engine does not have are drawn dim, without
//    their numbers, and do not turn. The amp has no reverb tone, so TONE is not on it.
// Voice and the ON light (the footswitch) are not on the real units: they sit beside it. Every word 13 pt or more
// (FrostSuite SUITE.md "Readable windows"); he is colour-blind, so choices read by frame, lightness and words. ON is
// the PROPOSED parameter (the pedal has none yet).
#include "../src/springreverb.hpp"
#include <iterator>
using springreverb::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostSpringReverbView_2
#define FACTORY_CLASS FrostSpringReverbViewFactory_2
#define PV_BASE FrostSpringReverbViewBase_2
#include "pedal_view.h"
using namespace springreverb;

static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 1480, H = 600, kSX = 1368;                  // kSX: the middle of the side column
// the 6G15: the box, its panel, its grille; places as fractions of the panel off the 1961 photo
static const NSRect kUnit = NSMakeRect(290, 130, 720, 410);
static const NSRect kUPanel = NSMakeRect(330, 148, 640, 124), kUGrille = NSMakeRect(326, 300, 648, 210);
static CGFloat ux(CGFloat f) { return kUPanel.origin.x + f * kUPanel.size.width; }
static const CGFloat kUKY = 148 + 54;
static const Ctl kUKnobs[] = { {kDwell, ux(0.11), kUKY, 24, "Dwell"}, {kMix, ux(0.48), kUKY, 24, "Mixer"}, {kTone, ux(0.70), kUKY, 24, "Tone"} };
// the blackface amp
static const NSRect kAmp = NSMakeRect(20, 110, 1240, 640);            // runs off the bottom, as the Blackface does
static const NSRect kAPanel = NSMakeRect(38, 126, 1204, 116), kAGrille = NSMakeRect(36, 256, 1208, 520);
static CGFloat ax(CGFloat f) { return kAPanel.origin.x + f * kAPanel.size.width; }   // fractions of the panel, measured off
static const CGFloat kAKY = 126 + 46;                                 // the 1964 Vibroverb photo (FrostAmps' BlackfaceView.mm)
static const Ctl kAKnobs[] = { {kDwell, ax(0.423), kAKY, 26, "Volume"}, {kMix, ax(0.5865), kAKY, 26, "Reverb"} };
static const NSPoint kJewel = {ax(0.962), 126 + 54};
static const Picker kPickers[] = { {kVoice, kSX - 105, 160, 210, 50, 2, true} };
static const NSPoint kLed = {kSX - 35, 82};
static const int kPrint = 0xf0ede4;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (BOOL)amp { return std::lround([self get:kVoice]) == AmpTank; }
- (float)norm:(int)p { return p < 0 ? 0.5f : [super norm:p]; }        // the dim knobs the engine does not have sit at noon

- (void)draw6G15:(CGContextRef)g {
    [self tolex:kUnit color:0x9a7c62 g:g];
    // the panel: dark brown, white printing, a bright edge under it
    [[[NSGradient alloc] initWithColors:@[rgb(0x3a2418), rgb(0x24160e)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:kUPanel xRadius:6 yRadius:6] angle:-90];
    [rgb(0xd8d8dc) setFill]; NSRectFill(NSMakeRect(kUPanel.origin.x, NSMaxY(kUPanel) - 3, kUPanel.size.width, 3));
    for (const Ctl &k : kUKnobs) [self fender:k black:NO live:YES ink:kPrint g:g];
    NSFont *lab = font(@"AvenirNextCondensed-Bold", [self pt:13]);
    for (auto j : {std::make_pair(0.30, "INPUT"), std::make_pair(0.92, "OUTPUT")}) {
        [self jack:NSMakePoint(ux(j.first), kUKY) g:g];
        text(@(j.second), ux(j.first), kUKY + 54, lab, rgb(kPrint), 1);
    }
    [self grille:kUGrille wheat:YES g:g];
    [self logo:NSMakePoint(kUGrille.origin.x + 0.27 * kUGrille.size.width, kUGrille.origin.y + 0.3 * kUGrille.size.height) size:60 tilt:-0.14 g:g];
}

- (void)drawAmp:(CGContextRef)g {
    [self tolex:kAmp color:0x1a1a1c g:g];
    [[[NSGradient alloc] initWithColors:@[rgb(0x161618), rgb(0x070708)]] drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:kAPanel xRadius:4 yRadius:4] angle:-90];
    [rgb(0xb8b8bc, 0.8) setFill]; NSRectFill(NSMakeRect(kAPanel.origin.x, NSMaxY(kAPanel) - 2, kAPanel.size.width, 2));
    NSFont *lab = font(@"AvenirNextCondensed-Bold", [self pt:13]);
    // NORMAL: two inputs, VOLUME TREBLE BASS; VIBRATO: two inputs, VOLUME TREBLE BASS REVERB SPEED INTENSITY
    struct D { CGFloat x; const char *l; };            // x: a fraction of the panel
    const D dims[] = { {0.141, "Volume"}, {0.192, "Treble"}, {0.245, "Bass"}, {0.4775, "Treble"}, {0.532, "Bass"}, {0.641, "Speed"}, {0.6955, "Intensity"} };
    for (const D &d : dims) [self fender:Ctl{-2, ax(d.x), kAKY, 26, d.l} black:YES live:NO ink:kPrint ring:9 g:g];
    for (const Ctl &k : kAKnobs) [self fender:k black:YES live:YES ink:kPrint ring:9 g:g];
    for (CGFloat x : {0.035, 0.072, 0.313, 0.347}) [self jack:NSMakePoint(ax(x), kAKY + 6) g:g];
    text(@"NORMAL", ax(0.0535), kAKY + 49, lab, rgb(kPrint, 0.7), 1);
    text(@"VIBRATO", ax(0.33), kAKY + 49, lab, rgb(kPrint, 0.7), 1);
    [rgb(0xb8b8bc, 0.35) setFill]; NSRectFill(NSMakeRect(ax(0.281), kAPanel.origin.y + 12, 1.5, kAPanel.size.height - 26));
    text(@"Deluxe Reverb", ax(0.827), kAKY - 12, font(@"SnellRoundhand-Bold", 22), rgb(kPrint));
    text(@"-Amp", ax(0.827) + 16, kAKY + 14, font(@"SnellRoundhand-Bold", 19), rgb(kPrint));
    text(@"FROST ELECT. INST. CO.", ax(0.827), kAKY + 49, lab, rgb(kPrint, 0.85), 0.5);
    [self lamp:kJewel radius:11 on:[self get:kOn] >= 0.5f g:g];
    [self grille:kAGrille wheat:NO g:g];
    [self logo:NSMakePoint(kAGrille.origin.x + 150, kAGrille.origin.y + 92) size:74 tilt:-0.32 g:g];   // top left, as on a blackface
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    BOOL amp = [self amp];
    if (amp) [self drawAmp:g]; else [self draw6G15:g];
    // beside it: what the real ones do not have
    NSFont *f13 = font(@"AvenirNextCondensed-Bold", [self pt:13]), *f14 = font(@"AvenirNextCondensed-Bold", [self pt:14]);
    [self aside:kSX y:36 thing:amp ? @"AMP" : @"UNIT"];
    [self led:kOn x:kLed.x y:kLed.y g:g];
    text(@"THE FOOTSWITCH", kSX, kLed.y + 30, f13, rgb(_ink, 0.7), 1.5);
    text([@(kParams[kVoice].name) uppercaseString], kSX, 142, f14, rgb(_ink), 2);
    [self picker:kPickers[0] names:kVoiceNames g:g];
    if (amp) {
        text(@"DWELL IS ITS VOLUME", kSX, 300, f13, rgb(_ink, 0.8), 1);
        text(@"MIX IS ITS REVERB", kSX, 322, f13, rgb(_ink, 0.8), 1);
        text(@"THE AMP HAS NO REVERB TONE", kSX, 356, f13, rgb(_ink, 0.6), 1);
    }
}
- (NSString *)valueText:(int)p { return p == kVoice ? [super valueText:p] : [NSString stringWithFormat:@"%.1f", [self get:p]]; }
- (int)knobAt:(NSPoint)p { return [self amp] ? pvKnobAt(kAKnobs, p) : pvKnobAt(kUKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p {
    if (std::hypot(p.x - kLed.x, p.y - kLed.y) <= 16) return kOn;
    return [self amp] && std::hypot(p.x - kJewel.x, p.y - kJewel.y) <= 16 ? kOn : -1;
}
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Spring Reverb")
