// DESIGN 2026-11-23, wired the same day: the plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp,
// built into its bundle by au/build-*.sh); also drawn without a plugin by tools/design-views.sh. The real pedal, Frost version (his rule 2026-11-23): its real shape, colour and knob places
// (measured off photos of the real one), FROST where the maker's logo was; anything the real pedal lacks sits beside it. Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); he is colour-blind,
// so choices read by frame, lightness and words. An ON switch marked PROPOSED is a parameter the pedal does not have yet.
#include "../src/ce2.hpp"
using ce2::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostCE2View_2
#define FACTORY_CLASS FrostCE2ViewFactory_2
#define PV_BASE FrostCE2ViewBase_2
#include "pedal_view.h"
using namespace ce2;
static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 450, H = 650;
static const NSRect kBody = NSMakeRect(60, 36, 330, 580);              // a Boss compact, 73 x 129 mm
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = { {kRate, bx(0.25), by(0.095), 32, kParams[kRate].name}, {kDepth, bx(0.75), by(0.095), 32, kParams[kDepth].name}, };

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self bossBody:kBody color:0x8fc6ea ink:0x111111 name:@"Chorus" model:@"CE-2" onParam:kOn g:g];
    for (const Ctl &k : kKnobs) [self capKnob:k labelDY:48 ink:0x111111 g:g];
}

- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)switchAt:(NSPoint)p { return [self onBossPlate:p body:kBody] ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost CE2")
