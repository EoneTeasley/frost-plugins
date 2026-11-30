// FROST PIANO's own window. Drawn in code, no pictures.
// Left, the SHELF: one card per piano in src/pianos.hpp (its little picture, its name, what it is); click one to play
// it; the wheel scrolls the shelf once there are more than fit. Middle, the piano that is playing, with its ten knobs on
// the board above the keys (drag up and down; double-click puts a knob back). Bottom, its 88 keys: each lights while it
// sounds, and can be clicked (lower on the key is a harder blow; drag to run along them).
// He is colour-blind: no state is told by hue. A sounding key turns lighter AND carries a dot; the playing piano's card
// has a thick light frame AND the word PLAYING; the pedal says PEDAL DOWN in words.
// Every word is 13 pt or more and is shrunk or wrapped to fit, never cut off (FrostSuite SUITE.md "Readable windows"):
// -worstFit is the smallest size any word needed and -cutWords how many still did not fit, for tools/hosttest.mm.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "pn_params.h"
#include "../src/pianos.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"     // the window clock, keep-with-FL, the live-view list (SUITE.md rule 1)
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized (SUITE.md rule 1)
#include "../../FrostSuite/kit/view_ink.h"        // rgb, slab, line, wrapped, fillRound, strokeRound, shade and the word sweep
#include <cmath>
#include <cstring>

#define VIEW_CLASS FrostPianoView_1
#define FACTORY_CLASS FrostPianoViewFactory_1

namespace pv {
constexpr CGFloat kW = 1100, kH = 660, kMinPt = 13;
constexpr int kLowKey = 21, kHighKey = 108;
static CGRect shelf() { return CGRectMake(18, 18, 286, 416); }
static CGRect body() { return CGRectMake(318, 18, 764, 416); }
static CGRect keys() { return CGRectMake(30, 456, 1040, 170); }
constexpr CGFloat kCardH = 116, kCardTop = 58, kWhiteW = 20, kBlackW = 12, kBlackH = 108, kKnobR = 23, kKnobY = 356;
static CGRect card(int i, CGFloat scroll) { CGRect s = shelf(); return CGRectMake(s.origin.x + 10, s.origin.y + kCardTop + i * kCardH - scroll, s.size.width - 20, kCardH - 10); }
static CGPoint knob(int i) { CGRect b = body(); return CGPointMake(b.origin.x + 12 + 74 * i + 37, kKnobY); }
static bool isBlack(int key) { int pc = key % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
static int whitesBefore(int key) { int n = 0; for (int k = kLowKey; k < key; k++) n += !isBlack(k); return n; }
static CGRect keyRect(int key) {
    CGRect r = keys(); CGFloat x = r.origin.x + whitesBefore(key) * kWhiteW;
    return isBlack(key) ? CGRectMake(x - kBlackW / 2, r.origin.y, kBlackW, kBlackH) : CGRectMake(x, r.origin.y, kWhiteW, r.size.height);
}
static int keyAt(CGPoint p) {
    if (!CGRectContainsPoint(keys(), p)) return -1;
    for (int k = kLowKey; k <= kHighKey; k++) if (isBlack(k) && CGRectContainsPoint(keyRect(k), p)) return k;
    for (int k = kLowKey; k <= kHighKey; k++) if (!isBlack(k) && CGRectContainsPoint(keyRect(k), p)) return k;
    return -1;
}
// a Clavinet's tabs and its mute slider on the big drawing (drawPiano's own units: 100 across the body, 100 down it).
// A tab is clicked anywhere from its up place to its down place, with 3 points to spare round it.
static CGRect unitRect(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { CGRect b = body(); return CGRectMake(b.origin.x + x * b.size.width / 100, b.origin.y + y * b.size.height / 100, w * b.size.width / 100, h * b.size.height / 100); }
static CGFloat tabX(int i) { return 8 + i * 4.7 + (i >= 4 ? 2.2 : 0); }
static CGRect tabHit(int i) { return CGRectInset(unitRect(tabX(i), 34.1, 3.8, 7.2), -3, -3); }
static CGRect slideHit() { return CGRectInset(unitRect(72, 34.9, 20, 4.8), -4, -4); }
// the slider's place (0..1) under a point, and where a place is drawn
static float slideAt(CGPoint p) { CGRect a = unitRect(72.6 + 1.6, 0, 15.6, 0); return (float)std::min(1.0, std::max(0.0, (p.x - a.origin.x) / a.size.width)); }
static const char *kTabName[piano::kTabs] = {"Brilliant tab: the top above 5 kHz", "Treble tab: 1.8 to 5 kHz", "Medium tab: 500 Hz to 1.8 kHz",
                                             "Soft tab: under 500 Hz", "A/B tab: down = B (with D: out of phase; with C: pickup B alone)",
                                             "C/D tab: down = D, both pickups; up = C, one pickup"};
// the knobs, left to right on the board, and the one or two lines each is called
struct Dial { int param; const char *line1, *line2; };
static const Dial kDials[kPnNumDials] = {
    {kPnVolume, "VOLUME", nullptr}, {kPnTone, "TONE", nullptr}, {kPnHammer, "HAMMER", nullptr}, {kPnOutOfTune, "OUT OF", "TUNE"}, {kPnRing, "RING", nullptr},
    {kPnRelease, "RELEASE", nullptr}, {kPnRoom, "ROOM", nullptr}, {kPnWobble, "WOBBLE", nullptr}, {kPnWidth, "WIDTH", nullptr}, {kPnTouch, "TOUCH", nullptr},
};
// what a knob's value says under it
static NSString *says(int param, float v) {
    switch (param) {
        case kPnVolume: return [NSString stringWithFormat:@"%+.0f dB", v];
        case kPnTone: return std::fabs(v) < 0.02f ? @"as it is" : v < 0 ? [NSString stringWithFormat:@"darker %.0f", -v * 100] : [NSString stringWithFormat:@"brighter %.0f", v * 100];
        case kPnHammer: return std::fabs(v) < 0.02f ? @"as it is" : v < 0 ? [NSString stringWithFormat:@"softer %.0f", -v * 100] : [NSString stringWithFormat:@"harder %.0f", v * 100];
        case kPnOutOfTune: return v < 0.01f ? @"in tune" : [NSString stringWithFormat:@"%.0f%%", v * 100];
        case kPnWobble: return v < 0.01f ? @"steady" : [NSString stringWithFormat:@"%.0f%%", v * 100];
        case kPnRoom: return v < 0.01f ? @"dry" : [NSString stringWithFormat:@"%.0f%%", v * 100];
        default: return [NSString stringWithFormat:@"%.0f%%", v * 100];
    }
}
}

// the saloon at night: dark plank wall, walnut piano, brass, candle light. Lightness carries every state.
static const int kWallHi = 0x2B1D14, kWallLo = 0x120B07, kPlank = 0x0A0604, kWood = 0x4A2C18, kWoodDark = 0x26150B, kWoodLight = 0x6B4326,
                 kBrass = 0xD9B45A, kBrassDark = 0x7A5E22, kCandle = 0xFFF3C4, kPaper = 0xF2E8D2, kInk = 0x140E0A, kIvory = 0xD6CAB0, kEbony = 0x15110D,
                 kLit = 0xFFFFFF, kLitBlack = 0xC9D6E2, kDim = 0xB7A789;


// A piano's picture inside `r` (any size: the big one in the middle and the little one on each card are this drawing).
// `art` is the row's art name: "saloon" is the weathered upright with candles and a cobweb, "organ" a Hammond with its
// drawbars and two manuals, "clavinet" a Hohner Clavinet with its rocker tabs, "boomer" the plain upright with bile run
// down it; anything else the plain upright.
static void drawPiano(CGRect r, const char *art, bool big, const piano::Registration *organ = nullptr, const piano::Clavinet *clav = nullptr) {
    const bool saloon = art && !strcmp(art, "saloon");
    const CGFloat u = r.size.width / 100;   // the drawing is 100 units wide
    auto X = [&](CGFloat x) { return r.origin.x + x * u; };
    auto Y = [&](CGFloat y) { return r.origin.y + y * r.size.height / 100; };
    auto R = [&](CGFloat x, CGFloat y, CGFloat w, CGFloat h) { return CGRectMake(X(x), Y(y), w * u, h * r.size.height / 100); };
    // its shadow on the wall, the case, the lid
    fillRound(CGRectOffset(R(3, 6, 94, 94), 0, 4 * u / 3), 2 * u, rgb(0x000000, 0.45));
    shade(R(4, 8, 92, 92), kWood, kWoodDark);
    shade(R(2, 3, 96, 7), kWoodLight, kWood);
    [rgb(kInk, 0.7) setFill]; NSRectFill(R(2, 10, 96, 0.8));
    if (art && !strcmp(art, "organ")) {
        // AN ORGAN (src/organ.hpp): two sets of nine drawbars on the rail, pulled out as far as the row's own registration (their tips
        // brown, white and black as a Hammond's are), the brass plate between them, and the two manuals
        [rgb(kInk, 0.85) setFill]; NSRectFill(R(6, 12, 88, 2));
        static const int tip[9] = {0x6B3A1E, 0x6B3A1E, 0xEDE6D6, 0xEDE6D6, 0x15110D, 0xEDE6D6, 0x15110D, 0x15110D, 0xEDE6D6};
        int out[9] = {8, 8, 8, 0, 0, 0, 0, 0, 0};
        if (organ) for (int i = 0; i < 9; i++) out[i] = organ->bars[i];
        for (CGFloat from : {8.0, 57.0}) for (int i = 0; i < 9; i++) {
            const CGFloat x = from + i * 3.9, len = 2 + out[i] * 1.9;
            [rgb(0x2A2622) setFill]; NSRectFill(R(x + 1.0, 14, 1.3, len));
            fillRound(R(x, 14 + len, 3.3, 3.2), 0.6 * u, rgb(tip[i]));
            strokeRound(R(x, 14 + len, 3.3, 3.2), 0.6 * u, rgb(kInk, 0.9), std::max(0.75, 0.15 * u));
        }
        fillRound(R(44.5, 16, 11, 10), 0.8 * u, rgb(kBrass));
        strokeRound(R(44.5, 16, 11, 10), 0.8 * u, rgb(kBrassDark), std::max(1.0, 0.2 * u));
        if (big) line(@"FROST", CGPointMake(X(50), Y(21)), slab(1.75 * u, true), rgb(kInk), 10 * u);
        for (CGFloat y : {37.0, 47.0}) {
            shade(R(5, y - 1.5, 90, 1.5), kWoodLight, kWood);
            fillRound(R(6, y, 88, 8), 0.4 * u, rgb(kIvory));
            [rgb(kEbony) setFill];
            for (int k = 0; k < 35; k++) { if (k % 7 == 2 || k % 7 == 6) continue; NSRectFill(R(6 + 88.0 * (k + 0.72) / 35, y, 88.0 / 35 * 0.56, 5)); }
            [rgb(kInk, 0.7) setFill]; NSRectFill(R(6, y + 8, 88, 0.8));
        }
    } else if (art && !strcmp(art, "clavinet")) {
        // A CLAVINET (src/clav.hpp): the low flat keyboard, seen from the front. Its black top with the lid's slats, the
        // brass plate, the panel of six rocker tabs at the left (the four tone rockers Brilliant, Treble, Medium, Soft,
        // then the two pickup rockers), its one manual of sixty keys and the mute slider at the right. A rocker that is
        // DOWN is light with a dark bar at its foot and sits lower; one that is UP is dark with a light bar at its head
        // (told by lightness and place, never by hue). They stand as the row has them.
        fillRound(R(6, 12, 88, 18), 0.8 * u, rgb(0x1C1A18));
        strokeRound(R(6, 12, 88, 18), 0.8 * u, rgb(kInk, 0.9), std::max(1.0, 0.2 * u));
        [rgb(0x3A3631) setFill]; for (int k = 0; k < 5; k++) NSRectFill(R(10 + k * 7, 15.5, 4.6, 0.9));
        for (int k = 0; k < 5; k++) NSRectFill(R(58.4 + k * 7, 15.5, 4.6, 0.9));
        fillRound(R(44.5, 15.5, 11, 10), 0.8 * u, rgb(kBrass));
        strokeRound(R(44.5, 15.5, 11, 10), 0.8 * u, rgb(kBrassDark), std::max(1.0, 0.2 * u));
        if (big) line(@"FROST", CGPointMake(X(50), Y(20.5)), slab(1.75 * u, true), rgb(kInk), 10 * u);
        // the rocker panel
        fillRound(R(6, 32.5, 33, 10), 0.6 * u, rgb(0x2A2622));
        strokeRound(R(6, 32.5, 33, 10), 0.6 * u, rgb(kInk, 0.9), std::max(0.75, 0.15 * u));
        // (the big one is the Clavinet as its tabs now make it: the window passes the row with its knobs applied)
        bool down[piano::kTabs] = {true, true, true, false, true, true};
        if (clav) piano::tabsDown(*clav, down);
        if (big && clav) {
            // each tab's name over it, in three rows so every name keeps 13 pt (a tab is 29 points wide, BRILLIANT is 85):
            // Brilliant and Soft on the top row, Treble and A/B in the middle, Medium and C/D at the foot, the same three
            // rows as the words on the right; a thin tick runs from each name down to its tab. A tab that is DOWN has its
            // name light, one that is up dim (lightness, and the tab's own height, never hue). Brilliant starts at the
            // panel's edge instead of centring on its tab, which would hang it off the panel.
            const char *names[piano::kTabs] = {"BRILLIANT", "TREBLE", "MEDIUM", "SOFT", "A/B", "C/D"};
            const int row[piano::kTabs] = {0, 1, 2, 0, 1, 2};
            for (int i = 0; i < piano::kTabs; i++) {
                const CGFloat cx = X(8 + i * 4.7 + (i >= 4 ? 2.2 : 0) + 1.9), cy = Y(19.6 + row[i] * 4.0);
                NSColor *ink = rgb(down[i] ? kPaper : kDim);
                if (i == piano::kTabBrilliant) line(@(names[i]), CGPointMake(X(7.2), cy), slab(13, down[i]), ink, 13 * u, -1);
                else line(@(names[i]), CGPointMake(cx, cy), slab(13, down[i]), ink, i >= 4 ? 4.4 * u : 8.6 * u);
                [rgb(down[i] ? kPaper : kDim, 0.6) setFill];   // its tick, from under its name to the tab panel
                const CGFloat t0 = Y(19.6 + row[i] * 4.0 + 1.3), t1 = Y(32.5);
                NSRectFill(CGRectMake(cx - 0.5, std::min(t0, t1), 1, std::fabs(t1 - t0)));
            }
            NSString *pick = down[piano::kTabCD] ? (down[piano::kTabAB] ? @"BOTH PICKUPS, OUT OF PHASE" : @"BOTH PICKUPS, IN PHASE") : (down[piano::kTabAB] ? @"PICKUP B ALONE" : @"PICKUP A ALONE");
            const float mu = std::min(1.0f, std::max(0.0f, clav->mute));
            NSString *mute = mu < 0.005f ? @"MUTE OFF" : [NSString stringWithFormat:@"MUTE %.0f%%", mu * 100];
            line(pick, CGPointMake(X(92), Y(19.6)), slab(13, true), rgb(kPaper), 34 * u, 1);
            line(mute, CGPointMake(X(92), Y(23.6)), slab(13, true), rgb(kPaper), 34 * u, 1);
            line(@"CLICK A TAB TO FLIP IT", CGPointMake(X(92), Y(27.6)), slab(13, false), rgb(kDim), 34 * u, 1);
        }
        for (int i = 0; i < 6; i++) {
            const CGFloat x = 8 + i * 4.7 + (i >= 4 ? 2.2 : 0), y = down[i] ? 35.7 : 34.1;
            fillRound(R(x, y, 3.8, 5.6), 0.4 * u, rgb(down[i] ? kIvory : 0x4A443D));
            strokeRound(R(x, y, 3.8, 5.6), 0.4 * u, rgb(kInk, 0.9), std::max(0.75, 0.15 * u));
            [rgb(down[i] ? kInk : kIvory, 0.85) setFill]; NSRectFill(R(x + 0.7, down[i] ? y + 4.0 : y + 0.8, 2.4, 0.8));
        }
        // the mute slider: a slot, and its knob as far along as the row's mute
        fillRound(R(72, 36.1, 20, 2.4), 0.4 * u, rgb(0x0E0C0A));
        fillRound(R(72.6 + 15.6 * (clav ? std::min(1.0f, std::max(0.0f, clav->mute)) : 0), 34.9, 3.2, 4.8), 0.5 * u, rgb(kBrass));
        // the manual
        shade(R(5, 44.5, 90, 1.5), kWoodLight, kWood);
        fillRound(R(6, 46, 88, 9), 0.4 * u, rgb(kIvory));
        [rgb(kEbony) setFill];
        for (int k = 0; k < 35; k++) { if (k % 7 == 2 || k % 7 == 6) continue; NSRectFill(R(6 + 88.0 * (k + 0.72) / 35, 46, 88.0 / 35 * 0.56, 5.6)); }
        [rgb(kInk, 0.7) setFill]; NSRectFill(R(6, 55, 88, 0.8));
    } else {
    // the upper panel: two sunk panels and the brass name plate
    for (CGFloat x : {9.0, 61.0}) { shade(R(x, 17, 30, 34), kWoodDark, kWood); strokeRound(R(x, 17, 30, 34), 0.8 * u, rgb(kInk, 0.8), std::max(1.0, 0.25 * u)); }
    fillRound(R(41, 27, 18, 12), 0.8 * u, rgb(kBrass));
    strokeRound(R(41, 27, 18, 12), 0.8 * u, rgb(kBrassDark), std::max(1.0, 0.2 * u));
    if (big) line(@"FROST", CGPointMake(X(50), Y(33)), slab(1.9 * u, true), rgb(kInk), 16 * u);
    if (saloon) {
        // a candle on a brass arm at each side, and its light on the wood
        for (CGFloat x : {24.0, 76.0}) {
            [[[NSGradient alloc] initWithStartingColor:rgb(kCandle, 0.32) endingColor:rgb(kCandle, 0)] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:CGRectMake(X(x) - 11 * u, Y(27) - 11 * u, 22 * u, 22 * u)] relativeCenterPosition:NSZeroPoint];
            [rgb(kBrass) setFill]; NSRectFill(CGRectMake(X(x) - 3 * u, Y(40), 6 * u, std::max(1.0, 0.5 * u)));
            NSRectFill(CGRectMake(X(x) - 0.3 * u, Y(40), 0.6 * u, 3 * u));
            [rgb(kPaper) setFill]; NSRectFill(CGRectMake(X(x) - 0.8 * u, Y(40) - 5 * u, 1.6 * u, 5 * u));
            NSBezierPath *flame = [NSBezierPath bezierPath];
            [flame moveToPoint:NSMakePoint(X(x), Y(40) - 9 * u)];
            [flame curveToPoint:NSMakePoint(X(x), Y(40) - 5.2 * u) controlPoint1:NSMakePoint(X(x) + 1.6 * u, Y(40) - 6.5 * u) controlPoint2:NSMakePoint(X(x) + 1.2 * u, Y(40) - 5.2 * u)];
            [flame curveToPoint:NSMakePoint(X(x), Y(40) - 9 * u) controlPoint1:NSMakePoint(X(x) - 1.2 * u, Y(40) - 5.2 * u) controlPoint2:NSMakePoint(X(x) - 1.6 * u, Y(40) - 6.5 * u)];
            [rgb(kCandle) setFill]; [flame fill];
        }
        // a cobweb in the top corner, and two cracks in the old wood
        [rgb(kPaper, 0.5) setStroke];
        NSBezierPath *web = [NSBezierPath bezierPath]; web.lineWidth = std::max(0.75, 0.12 * u);
        for (int k = 0; k <= 4; k++) { CGFloat a = k * M_PI / 8; [web moveToPoint:NSMakePoint(X(4), Y(11))]; [web lineToPoint:NSMakePoint(X(4) + 13 * u * std::cos(a), Y(11) + 13 * u * std::sin(a))]; }
        for (CGFloat d : {4.0, 8.0, 12.0}) { [web moveToPoint:NSMakePoint(X(4) + d * u, Y(11))];
            for (int k = 1; k <= 4; k++) { CGFloat a = k * M_PI / 8, dd = d * (k % 2 ? 0.86 : 1.0); [web lineToPoint:NSMakePoint(X(4) + dd * u * std::cos(a), Y(11) + dd * u * std::sin(a))]; } }
        [web stroke];
        [rgb(kInk, 0.75) setStroke];
        NSBezierPath *crack = [NSBezierPath bezierPath]; crack.lineWidth = std::max(0.75, 0.15 * u);
        [crack moveToPoint:NSMakePoint(X(88), Y(12))]; [crack lineToPoint:NSMakePoint(X(86.5), Y(22))]; [crack lineToPoint:NSMakePoint(X(88.5), Y(30))]; [crack lineToPoint:NSMakePoint(X(87), Y(44))];
        [crack stroke];
    }
    if (art && !strcmp(art, "boomer")) {
        // THE BOOMER's piano (Left 4 Dead 2's warning sting): the plain upright with bile run down it from the lid, thick
        // drips over both panels and a splash on the board. Decoration only: nothing on it says a state, by colour or else.
        const int kBile = 0xA3A848, kBileDark = 0x4F5A1C;
        struct Drip { CGFloat x, w, len; };
        static const Drip drips[] = {{11, 3.2, 26}, {19, 2.0, 14}, {27, 4.0, 40}, {36, 1.8, 10}, {47, 2.6, 12}, {61.5, 3.6, 34},
            {66, 2.0, 22}, {74, 3.0, 44}, {84, 2.4, 16}};   // none touches the brass plate (41-59 across, 27 down)
        fillRound(R(5, 9.5, 90, 3.2), 1.2 * u, rgb(kBileDark));
        fillRound(R(5, 9.5, 90, 2.4), 1.2 * u, rgb(kBile));
        for (const Drip &d : drips) {
            fillRound(R(d.x - 0.5, 10, d.w + 1, d.len + 0.8), (d.w + 1) * 0.5 * u, rgb(kBileDark));
            fillRound(R(d.x, 10, d.w, d.len), d.w * 0.5 * u, rgb(kBile));
            fillRound(R(d.x + 0.25 * d.w, 11.5, 0.3 * d.w, d.len * 0.6), 0.15 * d.w * u, rgb(0xE2E39A, 0.55));   // its shine
        }
        for (CGFloat x : {22.0, 52.0, 79.0}) fillRound(R(x, 62.5, 7, 2.6), 1.3 * u, rgb(kBile, 0.85));
    }
    }   // the upright's panels
    // the board above the keys (the big piano's knobs sit on it), and on a card the keys themselves
    shade(R(4, 66, 92, 30), kWoodDark, 0x1A0E07);
    [rgb(kInk, 0.8) setFill]; NSRectFill(R(4, 65.2, 92, 0.8));
    if (!big) {
        fillRound(R(6, 80, 88, 12), 0.5 * u, rgb(kIvory));
        [rgb(kEbony) setFill];
        for (int k = 0; k < 21; k++) { if (k % 7 == 2 || k % 7 == 6) continue; NSRectFill(R(6 + 88.0 * (k + 0.72) / 21, 80, 88.0 / 21 * 0.56, 7)); }
    }
}

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    frost::live::Ticket _ticket;
    AUEventListenerRef _listener;   // none: the window reads its knobs every tick
    NSTimer *_timer;
    double _last;
    float _value[kPnNumParams];
    PnLevels _levels;
    int _piano;
    CGFloat _scroll;
    int _dragKnob, _downKey;
    bool _dragSlide;                 // the Clavinet's mute slider is being dragged
    piano::Clavinet _live;           // the playing Clavinet as its tabs make it (what the big drawing shows)
    CGFloat _dragY; float _dragFrom;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
- (CGFloat)worstFit;
- (int)cutWords;
- (NSString *)cutWord;
- (int)overlaps;
- (CGFloat)tightestGap;
- (NSString *)tightPair;
- (NSString *)overlapPair;
@end

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if ((self = [super initWithFrame:NSMakeRect(0, 0, pv::kW, pv::kH)])) {
        _au = au; _ticket = frost::live::ticket(au); _listener = nullptr; _dragKnob = -1; _downKey = -1; _dragSlide = false; _piano = piano::kDefaultPiano; _scroll = 0;
        memset(&_levels, 0, sizeof _levels);
        for (int i = 0; i < kPnNumParams; i++) _value[i] = kPnParams[i].def;
        frost::liveview::add(self);
        [self readPlugin];
        [self addTabTips];
    }
    return self;
}
- (void)auGone:(void *)u { frost::liveview::auGone(u, _ticket, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
- (CGFloat)worstFit { return gWorst; }
- (int)cutWords { return gCut; }
- (NSString *)cutWord { return gCutWord; }
static CGFloat gTightGap = 1e9; static NSString *gTightPair = @"";
- (CGFloat)tightestGap { return gTightGap; }   // the narrowest space between two words on one line in the last pass (pt)
- (NSString *)tightPair { return gTightPair; }
- (int)overlaps { return gOverlapWorst; }           // the kit's overlap sweep: words printed on each other, the most in any one pass
- (NSString *)overlapPair { return gOverlapPair; }

// what the plugin says now; YES if anything the window shows has changed
- (BOOL)readPlugin {
    if (!_au) return NO;
    BOOL changed = NO;
    AudioUnit au = _au;
    frost::live::with(_ticket, [&] {
        for (int i = 0; i < kPnNumParams; i++) {
            AudioUnitParameterValue v = 0;
            if (AudioUnitGetParameter(au, i, kAudioUnitScope_Global, 0, &v) == noErr && v != _value[i]) { _value[i] = v; changed = YES; }
        }
        UInt32 index = 0, size = sizeof index;
        if (AudioUnitGetProperty(au, kPnPianoProperty, kAudioUnitScope_Global, 0, &index, &size) == noErr && (int)index != _piano && (int)index < piano::kNumPianos) { _piano = (int)index; changed = YES; [self showCard]; }
        PnLevels now; size = sizeof now;
        if (AudioUnitGetProperty(au, kPnLevelsProperty, kAudioUnitScope_Global, 0, &now, &size) == noErr && memcmp(&now, &_levels, sizeof now)) { _levels = now; changed = YES; }
    });
    return changed;
}
- (void)tick { if ([self readPlugin]) [self setNeedsDisplay:YES]; }
// the shelf scrolled so the playing piano's card is in sight (a project can open on a piano below the fold)
- (void)showCard {
    const CGFloat h = pv::shelf().size.height, top = pv::kCardTop + _piano * pv::kCardH, bottom = top + pv::kCardH - 10;
    const CGFloat most = std::max<CGFloat>(0, piano::kNumPianos * pv::kCardH + pv::kCardTop - h);
    if (bottom - _scroll > h - 8) _scroll = bottom - h + 8;
    if (top - _scroll < pv::kCardTop) _scroll = top - pv::kCardTop;
    _scroll = std::min(most, std::max<CGFloat>(0, _scroll));
}

- (void)set:(int)p to:(float)v {
    v = std::min(kPnParams[p].max, std::max(kPnParams[p].min, v));
    _value[p] = v;
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, v);
    [self setNeedsDisplay:YES];
}
- (void)choose:(int)index {
    if (!_au || index < 0 || index >= piano::kNumPianos) return;
    AudioUnit au = _au; UInt32 v = (UInt32)index;
    frost::live::with(_ticket, [&] { AudioUnitSetProperty(au, kPnPianoProperty, kAudioUnitScope_Global, 0, &v, sizeof v); });
    _piano = index; [self setNeedsDisplay:YES];
}
- (void)key:(int)key down:(int)vel {
    if (!_au || key < 0) return;
    AudioUnit au = _au;
    frost::live::with(_ticket, [&] { MusicDeviceMIDIEvent(au, vel > 0 ? 0x90 : 0x80, (UInt32)key, (UInt32)vel, 0); });
}
// how hard a click at p strikes key k: near the top of the key soft, at its bottom hard
- (int)blowAt:(CGPoint)p key:(int)k { CGRect r = pv::keyRect(k); return (int)std::lround(30 + 97 * std::min(1.0, std::max(0.0, (p.y - r.origin.y) / r.size.height))); }

// the playing piano's Clavinet as its tabs and slider make it now (nullptr: the playing piano is no Clavinet)
- (const piano::Clavinet *)liveClav {
    const piano::Clavinet *row = piano::kPianos[_piano].clav;
    if (!row) return nullptr;
    float flip[piano::kTabs]; for (int t = 0; t < piano::kTabs; t++) flip[t] = _value[kPnFirstTab + t];
    _live = piano::withTabs(*row, flip, _value[kPnClavMute]);
    return &_live;
}
// a click on a tab flips it (one automation gesture), a press on the slider moves it and starts a drag
- (BOOL)clavClick:(CGPoint)p {
    const piano::Clavinet *row = piano::kPianos[_piano].clav;
    if (!row) return NO;
    for (int t = 0; t < piano::kTabs; t++) {
        if (!CGRectContainsPoint(pv::tabHit(t), p)) continue;
        const int param = kPnFirstTab + t;
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, param, true);
        [self set:param to:_value[param] > 0.5f ? 0.0f : 1.0f];
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, param, false);
        return YES;
    }
    if (CGRectContainsPoint(pv::slideHit(), p)) {
        _dragSlide = true;
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, kPnClavMute, true);
        [self slideTo:p];
        return YES;
    }
    return NO;
}
// the slider stands where the pointer is: the knob is the row's mute plus what it adds, so it adds the difference
- (void)slideTo:(CGPoint)p {
    const piano::Clavinet *row = piano::kPianos[_piano].clav; if (!row) return;
    [self set:kPnClavMute to:pv::slideAt(p) - row->mute];
}
// hovering a tab or the slider names it (the tabs carry no words of their own: a tab is too narrow for 13 pt)
- (NSString *)view:(NSView *)v stringForToolTip:(NSToolTipTag)tag point:(NSPoint)pt userData:(void *)data {
    if (!piano::kPianos[_piano].clav) return nil;
    const int which = (int)(intptr_t)data - 1;
    if (which >= 0 && which < piano::kTabs) return [NSString stringWithFormat:@"%s (click to flip it)", pv::kTabName[which]];
    if (which == piano::kTabs) return @"Mute slider: felt on the strings, short plucks (drag it; from the next note)";
    return nil;
}
- (void)addTabTips {
    [self removeAllToolTips];
    for (int t = 0; t < piano::kTabs; t++) [self addToolTipRect:pv::tabHit(t) owner:self userData:(void *)(intptr_t)(t + 1)];
    [self addToolTipRect:pv::slideHit() owner:self userData:(void *)(intptr_t)(piano::kTabs + 1)];
}

- (void)mouseDown:(NSEvent *)e {
    CGPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if ([self clavClick:p]) return;
    for (int i = 0; i < kPnNumDials; i++) {
        CGPoint c = pv::knob(i);
        if (std::hypot(p.x - c.x, p.y - c.y) > pv::kKnobR + 6) continue;
        int param = pv::kDials[i].param;
        if (e.clickCount >= 2) { [self set:param to:kPnParams[param].def]; return; }
        _dragKnob = param; _dragY = p.y; _dragFrom = _value[param];
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, param, true);
        return;
    }
    if (CGRectContainsPoint(pv::shelf(), p)) { for (int i = 0; i < piano::kNumPianos; i++) if (CGRectContainsPoint(pv::card(i, _scroll), p)) { [self choose:i]; return; } return; }
    int k = pv::keyAt(p);
    if (k >= 0) { _downKey = k; [self key:k down:[self blowAt:p key:k]]; }
}
- (void)mouseDragged:(NSEvent *)e {
    CGPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_dragSlide) { [self slideTo:p]; return; }
    if (_dragKnob >= 0) {
        const PnParamSpec &s = kPnParams[_dragKnob];
        [self set:_dragKnob to:_dragFrom + (float)((_dragY - p.y) / 180.0) * (s.max - s.min)];
    } else if (_downKey >= 0) {
        int k = pv::keyAt(p);
        if (k != _downKey) { [self key:_downKey down:0]; _downKey = k; if (k >= 0) [self key:k down:[self blowAt:p key:k]]; }
    }
}
- (void)mouseUp:(NSEvent *)e {
    if (_dragSlide) { frost::liveview::gesture(_au, _listener, (__bridge void *)self, kPnClavMute, false); _dragSlide = false; }
    if (_dragKnob >= 0) { frost::liveview::gesture(_au, _listener, (__bridge void *)self, _dragKnob, false); _dragKnob = -1; }
    if (_downKey >= 0) { [self key:_downKey down:0]; _downKey = -1; }
}
- (void)scrollWheel:(NSEvent *)e {
    CGFloat most = std::max<CGFloat>(0, piano::kNumPianos * pv::kCardH + pv::kCardTop - pv::shelf().size.height);
    CGFloat to = std::min(most, std::max<CGFloat>(0, _scroll - e.scrollingDeltaY));
    if (to != _scroll) { _scroll = to; [self setNeedsDisplay:YES]; }
}

- (void)drawRect:(NSRect)dirty {
    inkBeginPass();
    // the saloon wall: dark planks
    shade(self.bounds, kWallHi, kWallLo);
    [rgb(kPlank, 0.55) setFill];
    for (CGFloat x = 0; x < pv::kW; x += 92) NSRectFill(CGRectMake(x, 0, 2, pv::kH));

    // ---- the shelf of pianos
    CGRect s = pv::shelf();
    fillRound(s, 10, rgb(0x000000, 0.38));
    line(@"PIANOS", CGPointMake(s.origin.x + 16, s.origin.y + 28), slab(22, true), rgb(kBrass), 150, -1);
#ifdef PN_TEXT_CONTROL   // the overlap sweep's failing control: a second word printed on the shelf's title
    line(@"ORGANS", CGPointMake(s.origin.x + 40, s.origin.y + 30), slab(22, true), rgb(kBrass), 150, -1);
#endif
    [NSGraphicsContext saveGraphicsState];
    NSRectClip(CGRectMake(s.origin.x, s.origin.y + pv::kCardTop - 6, s.size.width, s.size.height - pv::kCardTop));
    for (int i = 0; i < piano::kNumPianos; i++) {
        CGRect c = pv::card(i, _scroll); const piano::Piano &p = piano::kPianos[i]; const bool on = i == _piano;
        fillRound(c, 8, rgb(on ? 0x3A2718 : 0x1E130C));
        if (on) strokeRound(CGRectInset(c, 1.5, 1.5), 8, rgb(kPaper), 3);
        drawPiano(CGRectMake(c.origin.x + 10, c.origin.y + 8, 84, 68), p.art, false, p.organ, p.clav);
        CGFloat tx = c.origin.x + 106, tw = c.size.width - 116;
        line([NSString stringWithUTF8String:p.name], CGPointMake(tx, c.origin.y + 18), slab(16, true), rgb(kPaper), tw, -1);
        if (on) { fillRound(CGRectMake(c.origin.x + 10, c.origin.y + 80, 84, 20), 5, rgb(kPaper)); line(@"PLAYING", CGPointMake(c.origin.x + 52, c.origin.y + 90), slab(13, true), rgb(kInk), 78); }   // under its picture
        wrapped([NSString stringWithUTF8String:p.about], CGRectMake(tx, c.origin.y + 31, tw, c.size.height - 34), slab(13, false), rgb(kDim));
    }
    [NSGraphicsContext restoreGraphicsState];

    // ---- the piano that is playing, and its knobs
    const piano::Piano &now = piano::kPianos[_piano];
    drawPiano(pv::body(), now.art, true, now.organ, [self liveClav]);   // a Clavinet as its tabs and slider stand now
    CGRect b = pv::body();
    if (_levels.state <= 0.5f) line([[NSString stringWithUTF8String:now.name] uppercaseString], CGPointMake(CGRectGetMidX(b), b.origin.y + 252), slab(20, true), rgb(kBrass), 300);
    for (int i = 0; i < kPnNumDials; i++) {
        const pv::Dial &d = pv::kDials[i]; const PnParamSpec &sp = kPnParams[d.param]; CGPoint c = pv::knob(i);
        // on an organ Hammer is its key click, and four knobs have nothing to turn: they say so (words and a dimmer knob, not a hue)
        const bool organ = now.organ != nullptr, idle = organ && (d.param == kPnOutOfTune || d.param == kPnRing || d.param == kPnRelease || d.param == kPnTouch);
        if (organ && d.param == kPnHammer) line(@"CLICK", CGPointMake(c.x, c.y - 40), slab(13, true), rgb(kPaper), 72);
        else if (d.line2) { line(@(d.line1), CGPointMake(c.x, c.y - 53), slab(13, true), rgb(kPaper), 72); line(@(d.line2), CGPointMake(c.x, c.y - 38), slab(13, true), rgb(kPaper), 72); }
        else line(@(d.line1), CGPointMake(c.x, c.y - 40), slab(13, true), rgb(kPaper), 72);
        CGRect disc = CGRectMake(c.x - pv::kKnobR, c.y - pv::kKnobR, 2 * pv::kKnobR, 2 * pv::kKnobR);
        [rgb(0x000000, 0.5) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectOffset(disc, 0, 3)] fill];
        [[[NSGradient alloc] initWithStartingColor:rgb(kBrass) endingColor:rgb(kBrassDark)] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:disc] angle:90];
        [rgb(kInk) setStroke]; NSBezierPath *rim = [NSBezierPath bezierPathWithOvalInRect:disc]; rim.lineWidth = 1.5; [rim stroke];
        CGFloat turn = (-135 + 270 * (_value[d.param] - sp.min) / (sp.max - sp.min)) * M_PI / 180;   // 0 = straight up
        NSBezierPath *hand = [NSBezierPath bezierPath]; hand.lineWidth = 4; hand.lineCapStyle = NSLineCapStyleRound;
        [hand moveToPoint:NSMakePoint(c.x + 6 * std::sin(turn), c.y - 6 * std::cos(turn))];
        [hand lineToPoint:NSMakePoint(c.x + (pv::kKnobR - 4) * std::sin(turn), c.y - (pv::kKnobR - 4) * std::cos(turn))];
        [hand stroke];
        if (idle) [rgb(0x000000, 0.55) setFill], [[NSBezierPath bezierPathWithOvalInRect:disc] fill];
        line(idle ? @"not used" : pv::says(d.param, _value[d.param]), CGPointMake(c.x, c.y + 38), slab(13, false), rgb(idle ? kDim : kCandle), 72);
    }
    // a recorded piano whose notes are not ready says so in words IN PLACE OF its name (until 2026-11-24 the plate sat
    // 34 pt lower, on top of the knobs' labels: the kit's overlap sweep found "OUT OF" under it)
    if (_levels.state > 0.5f) {
        NSString *why = _levels.state > 1.5f ? @"ITS RECORDINGS ARE NOT ON THIS MAC" : @"READING ITS RECORDINGS";
        fillRound(CGRectMake(CGRectGetMidX(b) - 220, b.origin.y + 238, 440, 28), 6, rgb(kPaper)); line(why, CGPointMake(CGRectGetMidX(b), b.origin.y + 252), slab(15, true), rgb(kInk), 420);
    }
    if (_levels.pedal > 0.5f) { fillRound(CGRectMake(CGRectGetMaxX(b) - 150, b.origin.y + 240, 130, 26), 6, rgb(kPaper)); line(@"PEDAL DOWN", CGPointMake(CGRectGetMaxX(b) - 85, b.origin.y + 253), slab(14, true), rgb(kInk), 120); }

    // ---- the keys
    CGRect k = pv::keys();
    fillRound(CGRectInset(k, -8, -8), 6, rgb(kInk));
    for (int key = pv::kLowKey; key <= pv::kHighKey; key++) {
        if (pv::isBlack(key)) continue;
        CGRect r = pv::keyRect(key); float lit = std::min(1.0f, _levels.key[key] * 3);
        [[rgb(kIvory) blendedColorWithFraction:lit ofColor:rgb(kLit)] setFill]; NSRectFill(CGRectInset(r, 0.75, 0));
        if (lit > 0.04f) { [rgb(kInk) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(CGRectGetMidX(r) - 5, CGRectGetMaxY(r) - 24, 10, 10)] fill]; }
        if (key % 12 == 0) line([NSString stringWithFormat:@"C%d", key / 12 - 1], CGPointMake(CGRectGetMidX(r), CGRectGetMaxY(r) + 19), slab(13, false), rgb(kDim), 40);   // under the key: a key is too narrow for it
    }
    for (int key = pv::kLowKey; key <= pv::kHighKey; key++) {
        if (!pv::isBlack(key)) continue;
        CGRect r = pv::keyRect(key); float lit = std::min(1.0f, _levels.key[key] * 3);
        [[rgb(kEbony) blendedColorWithFraction:lit ofColor:rgb(kLitBlack)] setFill]; NSRectFill(r);
        if (lit > 0.04f) { [rgb(kLit) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(CGRectGetMidX(r) - 4, CGRectGetMaxY(r) - 22, 8, 8)] fill]; [rgb(kInk) setStroke]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(CGRectGetMidX(r) - 4, CGRectGetMaxY(r) - 22, 8, 8)] stroke]; }
    }
    gTightGap = 1e9;   // the overlap sweep passes two words that touch; this measures the space between them
    for (size_t i = 0; i < gInkRects.size(); i++) for (size_t j = i + 1; j < gInkRects.size(); j++) {
        const CGRect a = gInkRects[i], b = gInkRects[j];
        const CGFloat vy = std::min(CGRectGetMaxY(a), CGRectGetMaxY(b)) - std::max(CGRectGetMinY(a), CGRectGetMinY(b));
        if (vy <= 0) continue;   // not on one line
        const CGFloat gap = std::max(CGRectGetMinX(a), CGRectGetMinX(b)) - std::min(CGRectGetMaxX(a), CGRectGetMaxX(b));
        if (gap < gTightGap) { gTightGap = gap; gTightPair = [NSString stringWithFormat:@"%@ / %@", gInkWords[i], gInkWords[j]]; }
    }
    inkEndPass();
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Piano"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
