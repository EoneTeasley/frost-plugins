// BASS MAKER's own window, drawn in code (no image files), in the same hand as the Blue Box + Phase 90 pedal
// (au/PedalView.mm: its knob, stomp switch, slide switch and screws). One row of knobs, left to right as the sound is
// made: BASS (the octave down), ATTACK, TONE, SUSTAIN, GROWL; under them the ALL NOTES / ROOT slide switch, the stomp
// switch with its LED, and the two small mix knobs GUITAR and LEVEL. Drag a knob up/down (Shift = fine), double-click
// for the default, scroll to nudge; click the switch, its LED or the slide switch to toggle.
// He is colour-blind: on/off reads by lightness, a glow and the words ON/OFF, never by hue alone. The enclosure is
// charcoal with a pale stripe so it is told from the blue octave pedal by lightness and by its name.
// The knob, stomp switch, slide switch, screws, enclosure and mouse are the pedal window kit (au/pedal_view.h); this
// file is the layout and the words.
#include "bass_params.h"

#define VIEW_CLASS FrostBassMakerView_2
#define FACTORY_CLASS FrostBassMakerViewFactory_2
#define PV_BASE FrostBassMakerViewBase_2
#define kParams kBassParams
typedef BassParamSpec ParamSpec;
#include "pedal_view.h"

static const CGFloat W = 780, H = 470;

static const Ctl kKnobs[] = {
    {kbBass, 112, 200, 54, "BASS"},
    {kbAttack, 268, 204, 40, "ATTACK"},
    {kbTone, 396, 204, 40, "TONE"},
    {kbSustain, 524, 204, 40, "SUSTAIN"},
    {kbGrowl, 652, 204, 40, "GROWL"},
    {kbGuitar, 590, 378, 26, "GUITAR"},
    {kbLevel, 696, 378, 26, "LEVEL"},
};
static const Ctl kSwitches[] = { {kbOn, 396, 400, 26, "BASS MAKER"} };
static const CGFloat kLedDY = -58;   // LED sits above its switch
static const CGFloat kModeX = 150, kModeY = 388;                    // the ALL NOTES / ROOT switch

@interface VIEW_CLASS : PV_BASE
@end

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au { return [super initWithAU:au size:NSMakeSize(W, H) params:kbNumParams]; }

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self shell:Shell{0x4a4d55, 0x2c2e34, 0x191a1e, 11, 240, 0.14, true} g:g];   // charcoal, brushed, a pale band under the name

    // lettering: cream silkscreen
    NSColor *cream = rgb(0xf3ead3);
    text(@"BASS MAKER", 168, 36, font(@"AvenirNextCondensed-Bold", 22), cream, 4, -1);
    text(@"GUITAR IN · BASS GUITAR OUT · ONE OCTAVE DOWN", 168, 58, font(@"AvenirNextCondensed-Medium", 10), rgb(0xf3ead3, 0.7), 1.6, -1);

    // a thin divider between the sound row and the switch row
    [rgb(0x000000, 0.35) setStroke];
    NSBezierPath *div = [NSBezierPath bezierPath]; [div moveToPoint:NSMakePoint(34, 316)]; [div lineToPoint:NSMakePoint(W - 34, 316)]; div.lineWidth = 2; [div stroke];
    [rgb(0xffffff, 0.10) setStroke]; div = [NSBezierPath bezierPath]; [div moveToPoint:NSMakePoint(34, 318)]; [div lineToPoint:NSMakePoint(W - 34, 318)]; [div stroke];

    for (const Ctl &k : kKnobs) [self knob:k g:g];
    [self stomp:kSwitches[0] ledDY:kLedDY g:g];
    [self modeSwitch:kbRoot x:kModeX y:kModeY off:@"ALL NOTES" on:@"ROOT" offLine:@"EVERY NOTE YOU PLAY" onLine:@"A CHORD PLAYS ITS LOWEST NOTE" g:g];
}

- (NSString *)valueText:(int)p {
    float v = [self get:p];
    if (p == kbTone) {                                   // the tone filter's corner, as src/bassmaker.hpp works it out
        double hz = 250.0 * std::pow(16.0, v / 100.0);
        return hz >= 1000 ? [NSString stringWithFormat:@"%.1f kHz", hz / 1000] : [NSString stringWithFormat:@"%.0f Hz", hz];
    }
    return [super valueText:p];
}

// ---------------------------------------------------------------- where things are (the mouse itself is the kit's)
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)switchAt:(NSPoint)p { return pvOnSlide(p, kModeX, kModeY, 96) ? kbRoot : pvStompAt(kSwitches, kLedDY, p); }
@end

PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Bass Maker")
