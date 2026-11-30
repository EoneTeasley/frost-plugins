// FROST CHIP's own window, drawn in code (no image files). Left: every factory sound as a button, on five pages
// (ADVENTURE, CASTLE, CASTLE FX, GENESIS, GAME BOY, JUNGLE) -- click one to load it and hear it. Right: every control as a row,
// in three columns: a bar to drag (double-click = default, Shift = fine, scroll = nudge), a row of choices, an ON/OFF
// switch, or a stepper; the third column is the GENESIS FM chip (with a drawing of how its four operators are hooked
// up), the GAME BOY wave (a box you draw your own wave in) and the picture. Across the top: the sound itself drawn in
// one of five 3D views (au/ChipScene.hpp), in one of three scenes -- and the panels below dress to match the scene:
// wood planks and grass in the MEADOW, stone and torches at the FIRESIDE, ink on parchment on the OLD MAP.
// The right side has two faces, switched at the bottom left (KNOBS | 3D HANDS): the knobs above, or 3D HANDS -- a ROOM to
// stand the sound in round your head, a WAVE LAND to drive a path across, a ball to SCULPT (au/ChipHands.hpp) -- and in
// either, the picture across the top can be GRABBED: drag it sideways for tone, up and down for brightness, scroll for space.
// Every 3D move is a control, so FL records and draws it as automation like any knob.
// He is colour-blind: the chosen sound / choice is told from the rest by LIGHTNESS (a pale block among dark ones, or on
// the map an ink block among pale ones) and a ▶ mark, a switch by where its lever sits and the word ON or OFF, never by hue.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../src/chip_params.h"
#include "ChipScene.hpp"
#include "../src/chip.hpp"
#include "ChipHands.hpp"
#include "ChipCloud.hpp"
#include "host_window.h"
#include <functional>
#include "../../FrostSuite/kit/live_au.hpp"                  // frost::live: every call into the plugin goes through with()
static void chipViewsAUGone(void *au);                        // below; frost::live::gone calls it (onGone, in init)
static NSHashTable *chipLiveViews() { static NSHashTable *t; static dispatch_once_t o; dispatch_once(&o, ^{ t = [NSHashTable weakObjectsHashTable]; }); return t; }
#include <cmath>
#include <vector>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS FrostChipView_14
#define FACTORY_CLASS FrostChipViewFactory_14

static const CGFloat W = 1386, H = 774, kSceneH = 192;    // the scene is 462 x 64 pixels shown 3x
static const CGFloat kPresetX = 20, kLayerY = 240, kPageY = 301, kPresetY = 338, kPresetW = 150, kPresetH = 22;     // the sounds: song layers, then the page's sounds
static const CGFloat kLeftR = 476, kRightL = 494, kRightR = 1374, kPanelTop = 206;
static const CGFloat kColA = 502, kColB = 788, kColC = 1080, kRowsY = 210, kRowH = 28, kHeadH = 32;   // the controls
static const CGFloat kBarDX = 108, kBarW = 118, kValDX = 234, kSegW = 172;
static const CGFloat kAudX = 20, kAudY = 748;
static const CGFloat kAlgoH = 56, kDrawH = 80;            // the operator drawing and the wave-drawing box
static const CGFloat kStageH = 226, kStageW = 272;         // a 3D HANDS stage (its picture is 136 x 111 shown 2x)
static const CGFloat kModeX = 290, kModeW = 88;            // the KNOBS | 3D HANDS switch, bottom left

enum { rkHeader = 0, rkSlider, rkSeg, rkToggle, rkStepper, rkChip, rkAlgo, rkDraw, rkRoom, rkLand, rkSculpt, rkUse, rkTool, rkStart };
enum { stNone = 0, stRoom, stLand, stSculpt, stGrab, stCloud };      // what a drag is moving
enum { toolShape = 0, toolSmooth, toolTurn };
struct Row { int kind; int param; const char *label; CGFloat x, y, h; };

static std::vector<Row> buildRows(bool hands) {
    struct Def { int kind, param; const char *label; };
    static const Def a[] = {
        {rkHeader, -1, "WAVE"}, {rkChip, kcWave, "SOUND CHIP"}, {rkSeg, kcWave, "NES WAVE"}, {rkSeg, kcDuty, "PULSE WIDTH"}, {rkSlider, kcDutyCycle, "WIDTH CYCLE"},
        {rkHeader, -1, "VOLUME"}, {rkSlider, kcAttack, "ATTACK"}, {rkSlider, kcDecay, "DECAY"}, {rkSlider, kcSustain, "SUSTAIN"},
        {rkSlider, kcRelease, "RELEASE"}, {rkSlider, kcLevel, "LEVEL"},
        {rkHeader, -1, "EXTRAS"}, {rkToggle, kcCrunch, "CRUNCH"}, {rkSlider, kcDetune, "DETUNE"}, {rkSlider, kcEchoLevel, "ECHO"}, {rkSlider, kcEchoTime, "ECHO TIME"},
        {rkSlider, kcShimmer, "SHIMMER"}, {rkSlider, kcSpread, "SPREAD"},
    };
    static const Def b[] = {
        {rkHeader, -1, "PITCH"}, {rkSlider, kcSlideFrom, "SLIDE FROM"}, {rkSlider, kcSlideTime, "SLIDE TIME"}, {rkSlider, kcSweep, "SWEEP ST/SEC"},
        {rkSlider, kcVibDepth, "VIBRATO"}, {rkSlider, kcVibRate, "VIB RATE"}, {rkSlider, kcVibDelay, "VIB DELAY"}, {rkToggle, kcMono, "ONE NOTE"}, {rkSlider, kcGlide, "GLIDE"},
        {rkHeader, -1, "ARP"}, {rkStepper, kcArp, "PATTERN"}, {rkSlider, kcArpSpeed, "NOTES A SEC"}, {rkToggle, kcArpLoop, "LOOP"}, {rkStepper, kcArpSync, "MATCH BPM"},
        {rkHeader, -1, "NOISE"}, {rkSlider, kcNoiseLayer, "NOISE LAYER"}, {rkToggle, kcNoiseMetal, "METAL"}, {rkToggle, kcKit, "DRUM KIT"},
    };
    static const Def c[] = {
        {rkHeader, -1, "GENESIS FM"}, {rkStepper, kcFmAlgo, "HOOK-UP"}, {rkAlgo, kcFmAlgo, ""}, {rkStepper, kcFmRatioA, "OP 1 PITCH"}, {rkStepper, kcFmRatioB, "OP 2 PITCH"},
        {rkStepper, kcFmRatioC, "OP 3 PITCH"}, {rkSlider, kcFmDepth, "BRIGHTNESS"}, {rkSeg, kcFmFeedback, "FEEDBACK"}, {rkSlider, kcFmFall, "BRIGHT FALL"},
        {rkHeader, -1, "GAME BOY WAVE"}, {rkStepper, kcWaveShape, "SHAPE"}, {rkDraw, kcWaveShape, ""},
        {rkHeader, -1, "PICTURE"}, {rkSeg, kcScene, "SCENE"}, {rkStepper, kcView, "3D VIEW"},
        {rkToggle, kcKitOuts, "DRUM OUTS"},             // the kit: each drum out of its own output (here because the NOISE column is full)
    };
    // 3D HANDS
    static const Def ha[] = {
        {rkHeader, -1, "ROOM"}, {rkRoom, -1, ""}, {rkSlider, kcRoomX, "LEFT RIGHT"}, {rkSlider, kcRoomFront, "FRONT BACK"}, {rkSlider, kcRoomHeight, "HEIGHT"},
        {rkStepper, kcRoomOrbit, "CIRCLE YOU"},
        {rkHeader, -1, "GRAB THE PICTURE"}, {rkSlider, kcGrabTone, "TONE"}, {rkSlider, kcGrabBright, "BRIGHT"}, {rkSlider, kcGrabSpace, "SPACE"},
    };
    static const Def hb[] = {
        {rkHeader, -1, "WAVE LAND"}, {rkLand, -1, ""}, {rkUse, 6, "PLAY IT"}, {rkSlider, kcLandPlace, "PLACE"}, {rkSlider, kcLandTilt, "TILT"},
        {rkStepper, kcLandTravel, "TRAVEL"}, {rkSlider, kcLandSpan, "TRAVEL WIDTH"},
    };
    static const Def hc[] = {
        {rkHeader, -1, "SCULPT"}, {rkSculpt, -1, ""}, {rkUse, 7, "PLAY IT"}, {rkTool, -1, "HAND"}, {rkStart, -1, "START FROM"},
        {rkSlider, kcSculptDepth, "DENT SIZE"}, {rkSlider, kcSculptTilt, "TIP"}, {rkSlider, kcSculptSpin, "TURN"},
    };
    std::vector<Row> rows;
    auto col = [&](const Def *d, size_t n, CGFloat x) {
        CGFloat y = kRowsY;
        for (size_t i = 0; i < n; i++) {
            const int k = d[i].kind;
            CGFloat h = k == rkHeader ? kHeadH : k == rkAlgo ? kAlgoH : k == rkDraw ? kDrawH : (k == rkRoom || k == rkLand || k == rkSculpt) ? kStageH : kRowH;
            rows.push_back({k, d[i].param, d[i].label, x, y + h / 2, h}); y += h;
        }
    };
    if (hands) { col(ha, sizeof ha / sizeof *ha, kColA); col(hb, sizeof hb / sizeof *hb, kColB); col(hc, sizeof hc / sizeof *hc, kColC); }
    else { col(a, sizeof a / sizeof *a, kColA); col(b, sizeof b / sizeof *b, kColB); col(c, sizeof c / sizeof *c, kColC); }
    return rows;
}
static const std::vector<Row> &rows(bool hands) { static std::vector<Row> r[2] = {buildRows(false), buildRows(true)}; return r[hands ? 1 : 0]; }
static const Row *rowOf(int kind, bool hands = false) { for (const Row &r : rows(hands)) if (r.kind == kind) return &r; return nullptr; }
static NSRect stageRect(const Row &r) { return NSMakeRect(r.x, r.y - r.h / 2 + 2, kStageW, kStageH - 4); }
// ---------------------------------------------------------------- the MAIN screen: the cloud over the village
// The whole window is the picture (462 x 258 pixels shown 3x). Across the bottom of the sky a board holds the few simple
// things: four shapes, SHAPE / BEND / SYNC, CHIP STEPS, and whether a click plays a note. Everything else -- the 229
// sounds, every knob, the 3D HANDS -- is one click away behind the two buttons top right; BACK TO THE CLOUD comes home.
static const NSRect kCloudHit = NSMakeRect(140, 50, W - 280, 410);          // press the cloud here to bend it
static const CGFloat kBoardY = 480, kBoardH = 96, kShapeX = 34, kShapeW = 116, kShapeGap = 8;
static const NSRect kMenuBtn[2] = {NSMakeRect(W - 470, 18, 220, 32), NSMakeRect(W - 240, 18, 220, 32)};   // SOUNDS + KNOBS, 3D HANDS
static const NSRect kBackBtn = NSMakeRect(W - 560, 12, 240, 28);             // on the sounds-and-knobs screen
static const NSRect kDrumsBtn = NSMakeRect(W - 700, 18, 220, 32);            // the main screen's third door: DRUMS
static const NSRect kSideBtn = NSMakeRect(W - 300, 12, 220, 28);
static const NSRect kYourBtn = NSMakeRect(W - 930, 18, 220, 32);             // the main screen's fourth door: YOUR SOUND             // beside BACK: DRUMS (on the knobs screen) or SOUNDS + KNOBS (on DRUMS)
static const CGFloat kHearX = 1210;                                           // CLICK PLAYS A NOTE, on the board
static const char *kShapeNames[4] = {"SINE", "TRIANGLE", "SQUARE", "SAW"};
static NSRect shapeBtn(int i) { return NSMakeRect(kShapeX + i * (kShapeW + kShapeGap), kBoardY + 10, kShapeW, kBoardH - 20); }
static const std::vector<Row> &mainRows() {
    static std::vector<Row> r = {
        {rkSlider, kcShape, "SHAPE", 540, kBoardY + 28, kRowH}, {rkSlider, kcShapeBend, "BEND", 880, kBoardY + 28, kRowH},
        {rkSlider, kcShapeSync, "SYNC", 540, kBoardY + 68, kRowH}, {rkToggle, kcCrunch, "CHIP STEPS", 880, kBoardY + 68, kRowH},
    };
    return r;
}
// the SOUND CHIP row: NES, GENESIS, GAME BOY and 3D (WAVE LAND or SCULPT), sized to their names
static const char *kChips[4] = {"NES", "GENESIS", "GAME BOY", "3D"};
static const CGFloat kChipWeight[4] = {0.8, 1.15, 1.3, 0.75};
static void chipSpan(int i, CGFloat &x0, CGFloat &w) { CGFloat sum = 0, at = 0; for (CGFloat k : kChipWeight) sum += k; for (int k = 0; k < i; k++) at += kChipWeight[k]; x0 = kSegW * at / sum; w = kSegW * kChipWeight[i] / sum; }

// which factory sound sits in which cell
struct Cell { int preset; CGFloat x, y; };
//   ADVENTURE   instruments | sound effects (two columns)        CASTLE     leads | keys and chords | bass and drums
//   CASTLE FX   the castle sound effects, three columns          GENESIS    leads | keys and chords | bass and drums
//   GAME BOY    leads | keys and chords | bass and drums         the song layers show on every page
//   JUNGLE      leads | pads and keys | bass and drums
enum { kNumPages = 6 };
static const char *kPages[kNumPages] = {"ADVENTURE", "CASTLE", "CASTLE FX", "GENESIS", "GAME BOY", "JUNGLE"};
static const char *kHeads[kNumPages][3] = {{"INSTRUMENTS", "SOUND EFFECTS", ""}, {"LEADS", "KEYS CHORDS", "BASS DRUMS"}, {"SOUND EFFECTS", "", ""},
                                           {"LEADS", "KEYS CHORDS", "BASS DRUMS"}, {"LEADS", "KEYS CHORDS", "BASS DRUMS"}, {"LEADS", "PADS KEYS", "BASS DRUMS"}};
static const CGFloat kPageX = 62, kPageW = 68;           // each page button
static int pageOf(int preset) {
    switch (kChipPresets[preset].group) {
        case cgInstrument: case cgEffect: return 0;
        case cgCastleLead: case cgCastleKeys: case cgCastleLow: return 1;
        case cgCastleEffect: return 2;
        case cgGenLead: case cgGenKeys: case cgGenLow: return 3;
        case cgGbLead: case cgGbKeys: case cgGbLow: return 4;
        case cgJungleLead: case cgJungleKeys: case cgJungleLow: return 5;
        default: return -1;
    }
}
static std::vector<Cell> buildCells(int page) {
    std::vector<int> col[3], lay, fx;
    static const int threeCols[kNumPages][3] = {{-1, -1, -1}, {cgCastleLead, cgCastleKeys, cgCastleLow}, {-1, -1, -1}, {cgGenLead, cgGenKeys, cgGenLow}, {cgGbLead, cgGbKeys, cgGbLow}, {cgJungleLead, cgJungleKeys, cgJungleLow}};
    for (int i = 0; i < kNumChipPresets; i++) {
        int g = kChipPresets[i].group;
        if (g == cgLayer) lay.push_back(i);
        else if (page == 0 && g == cgInstrument) col[0].push_back(i);
        else if (page == 0 && g == cgEffect) fx.push_back(i);
        else if (page == 2 && g == cgCastleEffect) fx.push_back(i);
        else for (int k = 0; k < 3; k++) if (g == threeCols[page][k]) col[k].push_back(i);
    }
    int first = page == 0 ? 1 : 0, cols = page == 0 ? 2 : 3;          // the effects fill the columns after the instruments', evenly
    if (!fx.empty()) { size_t per = (fx.size() + cols - 1) / cols; for (size_t i = 0; i < fx.size(); i++) col[first + i / per].push_back(fx[i]); }
    std::vector<Cell> c;
    for (size_t i = 0; i < lay.size(); i++) c.push_back({lay[i], kPresetX + kPresetW * (i % 3), kLayerY + (i / 3) * kPresetH});      // the song layers, three across
    for (int k = 0; k < 3; k++) for (size_t i = 0; i < col[k].size(); i++) c.push_back({col[k][i], kPresetX + kPresetW * k, kPresetY + i * kPresetH});
    return c;
}
static const std::vector<Cell> &cells(int page) { static std::vector<Cell> c[kNumPages] = {buildCells(0), buildCells(1), buildCells(2), buildCells(3), buildCells(4), buildCells(5)}; return c[std::max(0, std::min(kNumPages - 1, page))]; }

static NSColor *rgb(int hex, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255) / 255.0 green:((hex >> 8) & 255) / 255.0 blue:(hex & 255) / 255.0 alpha:a];
}
// the controls' colours in each scene. fg: words and lines; on / onText: the chosen block and its words; off: an unchosen
// block (drawn over the panel at offA); track: a bar's slot; handle / mark: a bar's handle and the line in it.
// On the map the chosen block is DARK ink among pale parchment ones: still told by lightness and the ▶, never by hue.
struct Theme { int fg, on, onText, off; CGFloat offA; int track, handle, mark, title, titleDrop; };
static const Theme kThemes[3] = {
    {0xf6edd2, 0xf6edd2, 0x1c120a, 0x1e1309, 0.80, 0x120a04, 0xffffff, 0x1c120a, 0xfffbe6, 0x1c4a78},     // MEADOW: cream on walnut
    {0xf1e9d2, 0xf1e9d2, 0x121317, 0x121118, 0.86, 0x09080c, 0xffffff, 0x121317, 0xfffbe6, 0x0a0820},     // FIRESIDE: cream on slate
    {0x2e1f10, 0x2e1f10, 0xf6ead0, 0xf8eed6, 0.92, 0xd9c391, 0x2e1f10, 0xf6ead0, 0x3a2816, 0xf0e2b8},     // OLD MAP: ink on parchment
};

static void fill(NSRect r) { NSRectFillUsingOperation(r, NSCompositingOperationSourceOver); }   // NSRectFill ignores a colour's alpha
// tools/au_check.mm's record of the words drawn (FrostSuite "Readable windows"): what to record (1 the YOUR SOUND screen, 2 the
// scene strip -- the check's control, it has 10 pt words -- 3 the drop overlay), and each word's size and box
static int gWordsWhat = 0; static bool gWordsNow = false; static NSMutableArray<NSDictionary *> *gWords; static NSRect gRoom = NSZeroRect;   // gRoom: the button the word must fit
static void text(NSString *s, CGFloat x, CGFloat y, CGFloat size, NSColor *c, int align = -1, BOOL bold = YES) {   // align: -1 left, 0 centre, 1 right
    NSFont *f = [NSFont fontWithName:bold ? @"Menlo-Bold" : @"Menlo-Regular" size:size] ?: [NSFont boldSystemFontOfSize:size];
    NSDictionary *at = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c};
    NSSize sz = [s sizeWithAttributes:at];
    CGFloat ox = align == 0 ? -sz.width / 2 : (align < 0 ? 0 : -sz.width);
    if (gWordsNow && gWords) [gWords addObject:@{@"text": s, @"size": @(size), @"box": [NSValue valueWithRect:NSMakeRect(x + ox, y - sz.height / 2, sz.width, sz.height)], @"room": [NSValue valueWithRect:gRoom]}];
    [s drawAtPoint:NSMakePoint(x + ox, y - sz.height / 2) withAttributes:at];
}

// a 5x7 dot-matrix alphabet for the title and the section names, the way an old console drew letters
static const char *kGlyphs[26] = {
    "01110100011000111111100011000110001", "11110100011000111110100011000111110", "01110100011000010000100001000101110", "11110100011000110001100011000111110",
    "11111100001000011110100001000011111", "11111100001000011110100001000010000", "01110100011000010111100011000101111", "10001100011000111111100011000110001",
    "01110001000010000100001000010001110", "00111000100001000010000101001001100", "10001100101010011000101001001010001", "10000100001000010000100001000011111",
    "10001110111010110101100011000110001", "10001110011010110011100011000110001", "01110100011000110001100011000101110", "11110100011000111110100001000010000",
    "01110100011000110001101011001001101", "11110100011000111110101001001010001", "01111100001000001110000010000111110", "11111001000010000100001000010000100",
    "10001100011000110001100011000101110", "10001100011000110001100010101000100", "10001100011000110101101011101110001", "10001100010101000100010101000110001",
    "10001100010101000100001000010000100", "11111000010001000100010001000011111",
};
static CGFloat dots(const char *s, CGFloat x, CGFloat y, CGFloat px, NSColor *c) {          // returns the width drawn
    [c setFill]; CGFloat x0 = x;
    for (; *s; s++) {
        if (*s >= 'A' && *s <= 'Z') {
            const char *g = kGlyphs[*s - 'A'];
            for (int r = 0; r < 7; r++) for (int k = 0; k < 5; k++) if (g[r * 5 + k] == '1') fill(NSMakeRect(x + k * px, y + r * px, px, px));
        }
        x += 6 * px;
    }
    return x - x0;
}

// ---------------------------------------------------------------- the dressed panels, baked once per scene
// Drawn at half size into pixels and shown 2x with hard edges, like the scene: wood planks, stone, or parchment.
namespace dress {
enum { BW = (int)W / 2, BH = (int)H / 2 };
static inline float hsh(int a, int b = 0) { float x = std::sin(a * 12.9898f + b * 78.233f + 3.7f) * 43758.547f; return x - std::floor(x); }
static inline int mix(int a, int b, float t) { return chipscene::mixHex(a, b, t); }
static inline bool inPanel(int u, int v) {
    int top = (int)kPanelTop / 2, bot = (int)(H - 8) / 2;
    return v >= top && v < bot && ((u >= 6 && u < (int)kLeftR / 2) || (u >= (int)kRightL / 2 && u < (int)kRightR / 2));
}
static inline int panelEdge(int u, int v) {          // distance into the nearest panel from its edge (0 = on the edge), -1 = outside
    int top = (int)kPanelTop / 2, bot = (int)(H - 8) / 2 - 1;
    int l = u < (int)kLeftR / 2 ? 6 : (int)kRightL / 2, r = u < (int)kLeftR / 2 ? (int)kLeftR / 2 - 1 : (int)kRightR / 2 - 1;
    if (!inPanel(u, v)) return -1;
    return std::min(std::min(u - l, r - u), std::min(v - top, bot - v));
}
static int meadow(int u, int v) {
    int e = panelEdge(u, v);
    if (e < 0) {                                     // the wall: light oak planks with seams and nails
        int pl = v / 9, off = (int)(hsh(pl) * 90);
        if (v % 9 == 0) return 0x4a2e18;
        int seamU = (u + off) % 90; if (seamU == 0) return 0x4a2e18;
        if ((seamU == 2 || seamU == 87) && (v % 9 == 2 || v % 9 == 7)) return 0x2a1a0e;
        static const int tone[3] = {0x9a6a3c, 0x8e6036, 0xa37244};
        int base = tone[(int)(hsh(pl, (u + off) / 90) * 3)];
        float g = std::sin(u * 0.13f + hsh(pl) * 20 + std::sin(u * 0.04f + pl) * 2.5f + v * 0.9f);
        return g > 0.82f ? mix(base, 0x5a3a1c, 0.45f) : (g < -0.9f ? mix(base, 0xc08a52, 0.35f) : base);
    }
    if (e < 3) { if (e == 0) return 0x1e1208; return e == 1 ? 0xb07a44 : 0x7a5028; }                 // the frame
    if (e == 3) return 0x1a0f07;
    int pl = v / 11, base = (int)(hsh(pl + 50) * 3) == 0 ? 0x3d2816 : ((int)(hsh(pl + 50) * 3) == 1 ? 0x382413 : 0x412b18);
    if (v % 11 == 0) return 0x24170b;
    float g = std::sin(u * 0.09f + hsh(pl + 9) * 30 + std::sin(u * 0.03f + pl * 2) * 3);
    return g > 0.9f ? mix(base, 0x24170b, 0.5f) : base;
}
static int fireside(int u, int v) {
    int e = panelEdge(u, v);
    // the torches' glow on the wall: they hang in the gap between the panels
    auto glow = [&](int c) { float best = 0; for (int ty : {125, 300}) { float d = std::hypot((float)(u - 242), (float)(v - ty) * 1.2f); best = std::max(best, 1 - d / 46); }
        return best > 0 ? mix(c, 0x9a5a30, best * best * 0.6f) : c; };
    if (e < 0) {                                     // the wall: stone blocks with mortar
        int course = v / 7, row0 = course & 1 ? 7 : 0, bu = (u + row0) / 14;
        if (v % 7 == 0 || (u + row0) % 14 == 0) return glow(0x15131b);
        static const int tone[4] = {0x3a3644, 0x34303e, 0x403b4b, 0x2f2c38};
        int c = tone[(int)(hsh(course, bu) * 4)];
        if (v % 7 == 1 || (u + row0) % 14 == 1) c = mix(c, 0x6a6478, 0.35f);
        if (hsh(u, v) > 0.93f) c = mix(c, 0x1c1a24, 0.5f);
        return glow(c);
    }
    if (e < 3) {                                     // an iron frame, riveted
        int along = (u + v) % 24;
        if (e == 1 && along < 2) return 0x9a94a4;
        return e == 0 ? 0x0e0d12 : (e == 1 ? 0x4a4652 : 0x35323c);
    }
    if (e == 3) return 0x0a090e;
    int c = 0x1d1b25; float n = hsh(u / 3, v / 3);
    return n > 0.8f ? 0x211f2a : (n < 0.12f ? 0x19171f : c);
}
static int oldmap(int u, int v) {
    int e = panelEdge(u, v);
    float fox = std::sin(u * 0.05f + std::sin(v * 0.11f) * 2) * std::sin(v * 0.07f + u * 0.013f);
    if (e < 0) {                                     // the table the map is pinned to: older, darker paper with a crease
        int c = 0xcbb07a;
        if (fox > 0.55f) c = 0xbe9f64; else if (fox < -0.6f) c = 0xd6bd88;
        if (u == BW / 2 || v == 290) c = mix(c, 0x8a6a40, 0.35f);
        return c;
    }
    if (e == 0 || e == 1) return 0x3a2816;            // a ruled double border, in ink
    if (e == 2) return 0xf0e2b8;
    if (e == 3) return 0x6a4c2a;
    int c = 0xf0e2b8;
    if (fox > 0.62f) c = 0xe8d6a6; else if (fox < -0.7f) c = 0xf5ead0;
    return c;
}
// grass growing up over the panels' top edges in the meadow; ivy down the gap between them
static void meadowTrim(uint32_t *px) {
    auto put = [&](int u, int v, int c) { if (u >= 0 && u < BW && v >= 0 && v < BH) px[v * BW + u] = chipscene::C(c); };
    int top = (int)kPanelTop / 2;
    for (int u = 4; u < (int)kRightR / 2 + 2; u++) {
        if (!inPanel(u, top + 4) && !inPanel(u - 2, top + 4) && !inPanel(u + 2, top + 4)) continue;
        int h = 1 + (int)(hsh(u, 7) * 4.5f);
        for (int k = 0; k < h; k++) put(u, top + 2 - k, k == h - 1 ? 0x86d457 : (k ? 0x5cb84c : 0x3d9a3c));
        if (hsh(u, 3) > 0.95f) put(u, top + 1 - h, hsh(u, 4) > 0.5f ? 0xffffff : 0xffe066);
    }
    for (int v = top + 6; v < 250; v++) {
        int u = 242 + (int)std::lround(std::sin(v * 0.21f) * 1.6f);
        put(u, v, 0x2c7a31);
        if (v % 5 == 0) { int s = (v / 5) & 1 ? 1 : -1; put(u + s, v, 0x5cb84c); put(u + 2 * s, v, 0x86d457); put(u + s, v - 1, 0x5cb84c); }
    }
}
static CGImageRef bake(int scene) {
    std::vector<uint32_t> px((size_t)BW * BH);
    for (int v = 0; v < BH; v++) for (int u = 0; u < BW; u++)
        px[(size_t)v * BW + u] = chipscene::C(scene == 0 ? meadow(u, v) : scene == 1 ? fireside(u, v) : oldmap(u, v));
    if (scene == 0) meadowTrim(px.data());
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CFDataRef data = CFDataCreate(nullptr, (const UInt8 *)px.data(), px.size() * 4);
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(data);
    CGImageRef img = CGImageCreate(BW, BH, 8, 32, BW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp); CFRelease(data); CGColorSpaceRelease(cs);
    return img;
}
} // namespace dress

static const CGFloat kTorchX = 476, kTorchW = 18, kTorchY[2] = {250, 600};
static NSRect torchRect(int i) { return NSMakeRect(kTorchX, kTorchY[i] - 30, kTorchW, 44); }

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    AUEventListenerRef _listener;
    int _drag;            // control being dragged, -1 none
    CGFloat _lastX;
    BOOL _audition;       // clicking a sound plays it
    int _auditionNote;    // the key the last click is still holding, -1 none
    int _auditionSerial;
    int _page;            // which page of sounds is showing
    BOOL _drawing; int _drawLast;     // drawing your own wave: the last column touched
    chipscene::State _scene;          // the last second or so of sound, as rows of ground
    ChipScope _scope; unsigned _lastCount;
    NSTimer *_timer; unsigned _frame;
    uint32_t _px[chipscene::SW * chipscene::SH];
    CGImageRef _dress[3];
    BOOL _hands;                      // the right side shows 3D HANDS, not the knobs
    int _tool;                        // the sculpt's hand: shape, smooth or turn
    int _stage;                       // what a drag is moving (stRoom ...), stNone
    NSPoint _from; float _fromA, _fromB; double _lastTheta;
    BOOL _holding;                    // a 3D drag is holding a note so you hear it change
    uint32_t _roomPx[chiphands::PW * chiphands::PH], _landPx[chiphands::PW * chiphands::PH], _sculptPx[chiphands::PW * chiphands::PH];
    ChipSculpt _sculptShown; float _sculptKey[4];     // what the sculpt picture was last drawn from
    int _menu;                        // 0 the main screen (the CLOUD over the village), 1 the sounds and knobs (or 3D HANDS), 2 the DRUMS
    int _drumSel;                     // DRUMS: the pad picked (0..11, KICK..CRASH)
    uint32_t _cloudPx[chipcloud::CW * chipcloud::CH], _villagePx[chipscene::SW * chipscene::SH];
    BOOL _dropHover;                  // a sound is being dragged over the window
    ChipYourSoundInfo _your;          // YOUR SOUND as the plugin last built it (name, both waves)
}
- (void)tick;
- (instancetype)initWithAU:(AudioUnit)au;
@end

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {
    [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES];
}

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, W, H)])) return nil;
    _au = au; _drag = -1; _audition = YES; _auditionNote = -1; _drawLast = -1; _sculptKey[0] = -999;
    _hands = [self wave] == 6 || [self wave] == 7; _menu = 0;     // it opens on the cloud
    { int cur = [self presentPreset]; _page = cur >= 0 && cur < kNumChipPresets ? std::max(0, pageOf(cur)) : 0; }      // open on the page the loaded sound is on
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < kcNumParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
        for (AudioUnitPropertyID pid : {(AudioUnitPropertyID)kAudioUnitProperty_PresentPreset, (AudioUnitPropertyID)kChipProperty_UserWave, (AudioUnitPropertyID)kChipProperty_Sculpt}) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_PropertyChange;
            e.mArgument.mProperty = {_au, pid, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    __weak VIEW_CLASS *weak = self;                       // twelve new rows of ground a second
    _timer = [NSTimer timerWithTimeInterval:1.0 / 12 repeats:YES block:^(NSTimer *t) { [weak tick]; }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
    [chipLiveViews() addObject:self];
    frost::live::onGone(chipViewsAUGone);
    [self registerForDraggedTypes:@[NSPasteboardTypeFileURL, @"NSFilenamesPboardType"]];     // drop any sound on the window
    memset(&_your, 0, sizeof _your); [self readYour];
    return self;
}
// the plugin is going: stop the timer and the listener, and never call it again
- (void)auGone:(AudioUnit)u {
    if (u != _au) return;
    [_timer invalidate]; _timer = nil;
    if (_listener) { AUListenerDispose(_listener); _listener = nullptr; }
    _auditionNote = -1; _au = nullptr;
}
- (void)viewDidMoveToWindow {
    if (!self.window) return;
    __weak NSView *weak = self;   // FL places its frame (the bar with the ✕) just after it adds the picture
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.25 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ if (weak.window) frostKeepWithFL(weak); });
}
- (void)dealloc {
    [_timer invalidate];
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    if (_listener) AUListenerDispose(_listener);
    for (auto &d : _dress) if (d) CGImageRelease(d);
}
- (int)sceneNo { return std::max(0, std::min(2, (int)std::lround([self get:kcScene]))); }
- (const Theme &)theme { return kThemes[[self sceneNo]]; }
- (NSColor *)fg:(CGFloat)a { return rgb([self theme].fg, a); }
// one more row of ground from the newest sound; if the host has stopped asking for sound the land settles
- (void)tick {
    UInt32 sz = sizeof _scope; chipscene::Slice sl; memset(&sl, 0, sizeof sl);
    AudioUnit u = _au; OSStatus got = -1;
    if (!frost::live::with(u, [&] { got = AudioUnitGetProperty(u, kChipProperty_Scope, kAudioUnitScope_Global, 0, &_scope, &sz); })) { [self auGone:u]; return; }
    if (got == noErr && _scope.count != _lastCount) {
        _lastCount = _scope.count; sl = chipscene::slice(_scope.samples, kChipScopeN, _scope.sampleRate, _scope.notes, _scope.gains);
    }
    chipscene::push(_scene, sl); _scene.time += 1.0 / 12; _frame++;
    if ([self readYour] && _menu == 3) [self setNeedsDisplay:YES];      // YOUR SOUND was (re)built: draw its new waves
    if (_menu == 0) { [self setNeedsDisplay:YES]; return; }     // the main screen: the cloud sways and rains, the village moves
    [self setNeedsDisplayInRect:NSMakeRect(0, 0, W, kSceneH)];
    if ([self sceneNo] == 1) for (int i = 0; i < 2; i++) [self setNeedsDisplayInRect:torchRect(i)];     // the torches flicker
    if (_hands && _menu == 1) {                           // the ball circling you and the path travelling move on their own
        if ([self get:kcRoomOrbit] >= 0.5f) [self setNeedsDisplayInRect:stageRect(*rowOf(rkRoom, true))];
        if ([self get:kcLandTravel] >= 0.5f) [self setNeedsDisplayInRect:stageRect(*rowOf(rkLand, true))];
    }
}
- (void)drawScene {
    gWordsNow = gWordsWhat == 2;
    int scene = [self sceneNo], view = std::max(0, std::min(4, (int)std::lround([self get:kcView])));
    chipscene::render(_scene, scene, view, _px, [self get:kcGrabTone] / 100.0f, [self get:kcGrabBright] / 100.0f);
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef dp = CGDataProviderCreateWithData(nullptr, _px, sizeof _px, nullptr);
    CGImageRef img = CGImageCreate(chipscene::SW, chipscene::SH, 8, 32, chipscene::SW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
    CGContextSaveGState(g);
    CGContextSetInterpolationQuality(g, kCGInterpolationNone);          // hard pixels
    CGContextTranslateCTM(g, 0, kSceneH); CGContextScaleCTM(g, 1, -1);
    CGContextDrawImage(g, CGRectMake(0, 0, W, kSceneH), img);
    CGContextRestoreGState(g);
    CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
    // the name, lettered over the sky: pale with a dark drop by day and night, ink on the map
    const Theme &T = kThemes[scene];
    NSColor *face = rgb(T.title), *drop = rgb(T.titleDrop);
    dots("FROST CHIP", 24 + 3, 18 + 3, 5, drop); dots("FROST CHIP", 24, 18, 5, face);
    text(@"OLD GAME CONSOLE SOUND CHIP", 27, 66, 10, drop); text(@"OLD GAME CONSOLE SOUND CHIP", 26, 65, 10, face);
    const char *vn = kChipParams[kcView].choices[view];
    text([NSString stringWithFormat:@"3D VIEW: %s", vn], W - 29, kSceneH - 25, 10, drop, 1); text([NSString stringWithFormat:@"3D VIEW: %s", vn], W - 30, kSceneH - 26, 10, face, 1);
    // GRAB THE PICTURE: a cross-hair where it is held, and what it is doing
    float gx = [self get:kcGrabTone], gy = [self get:kcGrabBright], gs = [self get:kcGrabSpace];
    if (gx != 0 || gy != 0 || gs != 0 || _stage == stGrab) {
        CGFloat cx = W / 2 + gx / 100 * (W / 2 - 80), cy = kSceneH / 2 - gy / 100 * (kSceneH / 2 - 34), rr = 9 + gs / 100 * 16;
        for (int pass = 0; pass < 2; pass++) {
            NSColor *col = pass ? face : drop; CGFloat o = pass ? 0 : 1.5;
            [col setStroke]; NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - rr + o, cy - rr + o, 2 * rr, 2 * rr)]; b.lineWidth = 2.5; [b stroke];
            [col setFill]; fill(NSMakeRect(cx - rr - 8 + o, cy - 1 + o, 7, 2.5)); fill(NSMakeRect(cx + rr + 1 + o, cy - 1 + o, 7, 2.5)); fill(NSMakeRect(cx - 1 + o, cy - rr - 8 + o, 2.5, 7)); fill(NSMakeRect(cx - 1 + o, cy + rr + 1 + o, 2.5, 7));
        }
        NSString *g = [NSString stringWithFormat:@"GRAB:  TONE %@   BRIGHT %@   SPACE %@   (DOUBLE-CLICK TO LET GO)", [self valueText:kcGrabTone], [self valueText:kcGrabBright], [self valueText:kcGrabSpace]];
        text(g, 27, kSceneH - 25, 10, drop); text(g, 26, kSceneH - 26, 10, face);
    } else { NSString *g = @"DRAG THE PICTURE TO BEND THE SOUND, SCROLL ON IT FOR SPACE"; text(g, 27, kSceneH - 25, 10, drop); text(g, 26, kSceneH - 26, 10, face); }
    [self button:kBackBtn title:@"◀ BACK TO THE CLOUD" on:NO];       // home to the main screen
    [self button:kSideBtn title:_menu == 2 ? @"SOUNDS + KNOBS \xe2\x96\xb6" : @"DRUMS \xe2\x96\xb6" on:NO];      // straight across to the other screen
    [rgb(scene == 2 ? 0x3a2816 : 0xf1e9d2) setFill]; fill(NSMakeRect(0, kSceneH, W, 3));
    [rgb(scene == 2 ? 0xf0e2b8 : 0x121317) setFill]; fill(NSMakeRect(0, kSceneH + 3, W, 2));
    gWordsNow = false;
}
- (void)drawDress {
    int scene = [self sceneNo];
    if (!_dress[scene]) _dress[scene] = dress::bake(scene);
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    CGContextSaveGState(g);
    CGContextSetInterpolationQuality(g, kCGInterpolationNone);
    CGContextTranslateCTM(g, 0, H); CGContextScaleCTM(g, 1, -1);
    CGContextDrawImage(g, CGRectMake(0, 0, W, H), _dress[scene]);
    CGContextRestoreGState(g);
}
// a torch on an iron bracket in the gap between the panels, its flame redrawn every frame
- (void)drawTorch:(int)i {
    CGFloat cx = kTorchX + kTorchW / 2, y = kTorchY[i];
    [rgb(0x2a2630) setFill]; fill(NSMakeRect(cx - 6, y + 4, 12, 3)); fill(NSMakeRect(cx - 1, y + 4, 2, 8));     // bracket
    [rgb(0x6b4a2b) setFill]; fill(NSMakeRect(cx - 2, y - 8, 4, 14));                                            // the stick
    [rgb(0x3a2a1a) setFill]; fill(NSMakeRect(cx - 3, y - 9, 6, 3));
    unsigned f = _frame + i * 5;
    static const int kFlame[3] = {0xc2502e, 0xf09a48, 0xffe39a};       // dark outer, middle, pale core: told apart by lightness
    static const CGFloat kW[3] = {10, 7, 3};
    for (int layer = 0; layer < 3; layer++) {
        CGFloat h = 14 - layer * 4 + std::sin(f * 1.7 + layer) * 2 + std::sin(f * 0.6 + i) * 1.5;
        CGFloat sway = std::sin(f * 0.9 + i * 2) * 1.5;
        [rgb(kFlame[layer]) setFill];
        for (int k = 0; k < (int)h; k += 2) { CGFloat w = kW[layer] * (1 - (CGFloat)k / h); fill(NSMakeRect(std::round(cx - w / 2 + sway * k / h), y - 10 - k - 2, std::max<CGFloat>(2, std::round(w)), 2)); }
    }
    if (f % 7 < 2) { [rgb(0xffe39a) setFill]; fill(NSMakeRect(cx + std::sin(f) * 4, y - 28, 2, 2)); }       // a spark
}
// ---------------------------------------------------------------- the MAIN screen
// a button that is not a control's choice: the menu doors and BACK. Pale block with dark words (the map: ink block)
- (void)button:(NSRect)q title:(NSString *)t on:(BOOL)on {
    const Theme &T = [self theme];
    NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:3 yRadius:3];
    [rgb(T.titleDrop) setFill]; [[NSBezierPath bezierPathWithRoundedRect:NSOffsetRect(q, 2, 2) xRadius:3 yRadius:3] fill];     // a hard drop under it
    [(on ? rgb(T.off) : rgb(T.on)) setFill]; [b fill];
    [rgb(T.onText, 0.8) setStroke]; b.lineWidth = 1.5; [b stroke];
    text(t, NSMidX(q), NSMidY(q), 10.5, on ? rgb(T.on) : rgb(T.onText), 0);
}
// one cycle of the wave the sound is making now, -1..1, for the cloud: worked out from the controls (not the live output),
// so the cloud holds still and shows the shape itself, whether or not a key is down
- (void)cloudWave:(float *)w {
    const int N = chipcloud::NW; const int wave = [self wave]; std::vector<double> v(N);
    if (wave == 8) for (int i = 0; i < N; i++) v[i] = chipShapeAt([self get:kcShape], [self get:kcShapeBend], [self get:kcShapeSync], (double)i / (N - 1));
    else if (wave == 0) { static const double d[4] = {0.125, 0.25, 0.5, 0.75}; double du = d[std::max(0, std::min(3, (int)std::lround([self get:kcDuty])))]; for (int i = 0; i < N; i++) v[i] = (double)i / N < du ? 1 : -1; }
    else if (wave == 1) for (int i = 0; i < N; i++) { int k = i * 32 / N, s = k < 16 ? 15 - k : k - 16; v[i] = (s - 7.5) / 7.5; }
    else if (wave == 2) for (int i = 0; i < N; i++) v[i] = 2.0 * i / N - 1;
    else if (wave == 3) { int seed = (int)(_scene.time * 6); for (int i = 0; i < N; i++) v[i] = chipscene::hashf(i * 32 / N * 7 + seed * 131) * 2 - 1; }
    else if (wave == 4) {                                  // GENESIS FM, run to a steady cycle the way the engine runs it
        const unsigned char *feeds = kChipFmFeeds[std::max(0, std::min(7, (int)std::lround([self get:kcFmAlgo])))];
        const double r[4] = {chipFmRatio((int)std::lround([self get:kcFmRatioA])), chipFmRatio((int)std::lround([self get:kcFmRatioB])), chipFmRatio((int)std::lround([self get:kcFmRatioC])), 1.0};
        static const double fbAmt[8] = {0, 0.12, 0.25, 0.42, 0.65, 0.95, 1.35, 1.9};
        const double index = [self get:kcFmDepth] / 100.0 * 7.0 / (2 * chip::kPi), fb = fbAmt[std::max(0, std::min(7, (int)std::lround([self get:kcFmFeedback])))] / (2 * chip::kPi);
        double ph[4] = {0, 0, 0, 0}, f0 = 0, f1 = 0;
        for (int n = 0; n < 3 * N; n++) {
            double in[4] = {0, 0, 0, 0}, heard = 0;
            for (int o = 0; o < 4; o++) {
                double x = o == 0 ? ph[0] + fb * 0.5 * (f0 + f1) : ph[o] + in[o], out = std::sin(2 * chip::kPi * x);
                if (o == 0) { f1 = f0; f0 = out; }
                if (feeds[o]) { for (int t = 1; t < 4; t++) if (feeds[o] & (1 << t)) in[t] += index * out; } else heard += out;
                ph[o] += r[o] / N; ph[o] -= std::floor(ph[o]);
            }
            if (n >= 2 * N) v[n - 2 * N] = heard;
        }
    } else if (wave == 5) { ChipUserWave g = [self shownWave]; for (int i = 0; i < N; i++) v[i] = (g.v[i * 32 / N] - 7.5) / 7.5; }
    else if (wave == 6) {                                  // WAVE LAND where the path stands (not travelling)
        double pos = [self get:kcLandPlace] / 100.0 * 11.0, tilt = [self get:kcLandTilt] / 100.0;
        unsigned char rows[12][32]; for (int r = 0; r < 12; r++) chipWaveShape(kChipLandRow[r], rows[r]);
        for (int i = 0; i < N; i++) { int k = i * 32 / N; double rr = std::max(0.0, std::min(11.0, pos + tilt * (k / 31.0 - 0.5) * 8.0)); int a = std::min(10, (int)rr); double f = rr - a; v[i] = rows[a][k] * (1 - f) + rows[a + 1][k] * f; }
    } else {                                               // SCULPT: the ball's outline
        double o[chip::kLinN]; chip::Engine::sculptOutline([self sculptNow], [self get:kcSculptDepth], [self get:kcSculptTilt], [self get:kcSculptSpin], o);
        for (int i = 0; i < N; i++) { double x = (double)i / N * chip::kLinN; int k = (int)x; double f = x - k; v[i] = o[k % chip::kLinN] * (1 - f) + o[(k + 1) % chip::kLinN] * f; }
    }
    double mean = 0, peak = 0; for (double x : v) mean += x / N;
    for (double &x : v) { x -= mean; peak = std::max(peak, std::fabs(x)); }
    for (int i = 0; i < N; i++) w[i] = peak > 1e-6 ? (float)(v[i] / peak) : 0.0f;
}
- (void)drawMain {
    const int scene = [self sceneNo]; const Theme &T = kThemes[scene];
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    // ---- the picture: the village (the live sound as hills, the first 3D view) under the cloud
    chipscene::gBare = true; chipscene::render(_scene, scene, 0, _villagePx, [self get:kcGrabTone] / 100.0f, [self get:kcGrabBright] / 100.0f); chipscene::gBare = false;
    float w[chipcloud::NW]; [self cloudWave:w];
    chipcloud::render(_cloudPx, _villagePx, scene, _scene.time, w, _scene.rows[0].amount);
    {
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGDataProviderRef dp = CGDataProviderCreateWithData(nullptr, _cloudPx, sizeof _cloudPx, nullptr);
        CGImageRef img = CGImageCreate(chipcloud::CW, chipcloud::CH, 8, 32, chipcloud::CW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
        CGContextSaveGState(g); CGContextSetInterpolationQuality(g, kCGInterpolationNone);
        CGContextTranslateCTM(g, 0, H); CGContextScaleCTM(g, 1, -1); CGContextDrawImage(g, CGRectMake(0, 0, W, H), img);
        CGContextRestoreGState(g); CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
    }
    // ---- the name and what is playing, lettered over the sky
    NSColor *face = rgb(T.title), *drop = rgb(T.titleDrop);
    dots("FROST CHIP", 24 + 3, 18 + 3, 5, drop); dots("FROST CHIP", 24, 18, 5, face);
    const int wave = [self wave], cur = [self presentPreset];
    NSString *now = wave == 8 ? [NSString stringWithFormat:@"THE CLOUD IS YOUR WAVE:  %@", [self valueText:kcShape]]
                              : [NSString stringWithFormat:@"THE CLOUD IS YOUR WAVE:  %s%@", kChipParams[kcWave].choices[wave], cur >= 0 && cur < kNumChipPresets ? [NSString stringWithFormat:@"  (%s)", kChipPresets[cur].name] : @""];
    if ([self yourPlays]) now = [NSString stringWithFormat:@"THE KEYS PLAY YOUR SOUND:  %@ (8-BIT)", [self yourName]];
    NSString *dropHint = @"DROP ANY SOUND HERE TO 8-BITIFY IT";
    text(dropHint, W - 23, 67, 13, drop, 1); text(dropHint, W - 24, 66, 13, face, 1);
    [self button:kYourBtn title:@"YOUR SOUND \xe2\x96\xb6" on:NO];
    text(now, 27, 67, 11, drop); text(now, 26, 66, 11, face);
    [self button:kMenuBtn[0] title:@"SOUNDS + KNOBS \xe2\x96\xb6" on:NO];
    [self button:kMenuBtn[1] title:@"3D HANDS \xe2\x96\xb6" on:NO];
    [self button:kDrumsBtn title:@"DRUMS \xe2\x96\xb6" on:NO];
    NSString *hint = @"DRAG THE CLOUD:  SIDEWAYS = SHAPE    UP / DOWN = BEND    SCROLL ON IT = SYNC    DOUBLE-CLICK = STRAIGHT AGAIN";
    text(hint, W / 2 + 1, kBoardY - 15, 10, drop, 0); text(hint, W / 2, kBoardY - 16, 10, face, 0);
    // ---- the board: a strip of the scene's own panel (planks, stone or parchment) with a hard frame
    if (!_dress[scene]) _dress[scene] = dress::bake(scene);
    NSRect board = NSMakeRect(16, kBoardY, W - 32, kBoardH);
    CGImageRef strip = CGImageCreateWithImageInRect(_dress[scene], CGRectMake(256, 140, 420, kBoardH / 2));
    CGContextSaveGState(g); CGContextClipToRect(g, board); CGContextSetInterpolationQuality(g, kCGInterpolationNone);
    for (CGFloat x = board.origin.x; x < NSMaxX(board); x += 840) { CGContextSaveGState(g); CGContextTranslateCTM(g, 0, kBoardY + kBoardH); CGContextScaleCTM(g, 1, -1); CGContextDrawImage(g, CGRectMake(x, 0, 840, kBoardH), strip); CGContextRestoreGState(g); }
    CGContextRestoreGState(g); CGImageRelease(strip);
    [rgb(scene == 2 ? 0x3a2816 : 0x121317) setStroke]; NSBezierPath *fr = [NSBezierPath bezierPathWithRect:NSInsetRect(board, -1.5, -1.5)]; fr.lineWidth = 3; [fr stroke];
    [rgb(scene == 2 ? 0x8a6a40 : 0xf1e9d2, 0.6) setStroke]; NSBezierPath *fr2 = [NSBezierPath bezierPathWithRect:NSInsetRect(board, 1.5, 1.5)]; fr2.lineWidth = 1; [fr2 stroke];
    // ---- four shapes: the chosen one is the pale block (on the map, the ink one) with a ▶, its line drawn dark
    for (int i = 0; i < 4; i++) {
        NSRect q = shapeBtn(i); BOOL on = wave == 8 && std::fabs([self get:kcShape] - i * 100) < 0.5f;
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:3 yRadius:3];
        [(on ? rgb(T.on) : rgb(T.off, T.offA)) setFill]; [b fill];
        if (!on) { [[self fg:0.35] setStroke]; b.lineWidth = 1; [b stroke]; }
        NSColor *ink = on ? rgb(T.onText) : [self fg:0.95];
        NSBezierPath *ln = [NSBezierPath bezierPath]; NSRect ic = NSMakeRect(q.origin.x + 14, q.origin.y + 8, q.size.width - 28, 30);
        for (int k = 0; k <= 64; k++) {
            double u = k / 64.0, y = chipShapeAt(i * 100, 0, 0, std::min(u, 0.9999));
            NSPoint pt = NSMakePoint(ic.origin.x + u * ic.size.width, NSMidY(ic) - y * ic.size.height / 2);
            if (k == 0) [ln moveToPoint:pt]; else [ln lineToPoint:pt];
        }
        [ink setStroke]; ln.lineWidth = 3; ln.lineJoinStyle = NSLineJoinStyleRound; [ln stroke];
        if (on) { [ink setFill]; NSBezierPath *t = [NSBezierPath bezierPath]; CGFloat ty = NSMaxY(q) - 14; [t moveToPoint:NSMakePoint(q.origin.x + 8, ty - 5)]; [t lineToPoint:NSMakePoint(q.origin.x + 15, ty)]; [t lineToPoint:NSMakePoint(q.origin.x + 8, ty + 5)]; [t closePath]; [t fill]; }
        text(@(kShapeNames[i]), NSMidX(q) + (on ? 5 : 0), NSMaxY(q) - 14, 10.5, ink, 0);
    }
    // ---- SHAPE, BEND, SYNC and CHIP STEPS, drawn like every other control
    for (const Row &r : mainRows()) {
        BOOL off = [self dimmed:r];
        text(@(r.label), r.x, r.y, 10.5, [self fg:off ? 0.45 : 0.95]);
        if (r.kind == rkSlider) [self bar:r dim:off]; else [self lever:[self get:r.param] >= 0.5f x:r.x + kBarDX y:r.y];
    }
    text(@"A CLICK PLAYS A NOTE", kHearX, kBoardY + 28, 10, [self fg:0.9]);
    [self lever:_audition x:kHearX y:kBoardY + 68];
}
// a press on the main screen: YES if it was taken (the rows below take the rest)
- (BOOL)mainDown:(NSPoint)p event:(NSEvent *)e {
    for (int i = 0; i < 2; i++) if (NSPointInRect(p, kMenuBtn[i])) { _menu = 1; _hands = i == 1; [self setNeedsDisplay:YES]; return YES; }
    if (NSPointInRect(p, kDrumsBtn)) { _menu = 2; [self setNeedsDisplay:YES]; return YES; }
    if (NSPointInRect(p, kYourBtn)) { _menu = 3; [self setNeedsDisplay:YES]; return YES; }
    for (int i = 0; i < 4; i++) if (NSPointInRect(p, shapeBtn(i))) {
        if ([self wave] != 8) [self change:kcWave to:8];
        [self change:kcShape to:i * 100];
        if (_audition) {                                  // play it for a moment, like a factory sound
            [self hold]; _holding = NO; int serial = _auditionSerial; __weak VIEW_CLASS *weak = self;
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 600 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ VIEW_CLASS *me = weak; if (me) [me release:serial]; });
        }
        [self setNeedsDisplay:YES]; return YES;
    }
    if (p.x >= kHearX - 4 && p.x <= kHearX + 100 && std::fabs(p.y - (kBoardY + 68)) <= 12) { _audition = !_audition; if (!_audition) [self release:_auditionSerial]; [self setNeedsDisplay:YES]; return YES; }
    if (NSPointInRect(p, kCloudHit) && p.y < kBoardY - 26) {
        if (e.clickCount == 2) { [self change:kcShapeBend to:0]; [self change:kcShapeSync to:0]; return YES; }
        if ([self wave] != 8) [self change:kcWave to:8];
        _stage = stCloud; _from = p; _fromA = [self get:kcShape]; _fromB = [self get:kcShapeBend];
        [self gesture:kcShape begin:YES]; [self gesture:kcShapeBend begin:YES]; [self hold]; return YES;
    }
    return NO;
}
// ---------------------------------------------------------------- the YOUR SOUND screen: a dropped recording, 8-bitified
// Owner 2026-11-23: "you should be able to drag a sound into frost chip to 8 bitify it". Drop a sound anywhere on the window
// (from Finder, or FL's browser if it hands the file over) or LOAD A SOUND; the keys then play it the way the chip would have
// (src/bitify.hpp). Both waves are drawn, as recorded and as the chip plays it. Every word here is 13 pt (FrostSuite
// "Readable windows"); on/off is told by the lever's place and its ON / OFF word, never by hue.
// Laid out like the DRUMS screen, round the panel's pillar (kLeftR..kRightL): the switches, buttons and notes in the left panel,
// the two waves (or the place to drop one) in the right.
static const CGFloat kYourL = 24, kYourColR = 466, kWaveL = 506, kWaveR = W - 24, kWaveH = 196, kWave1Y = 240, kWave2Y = 478;
static const NSRect kYourLoad = NSMakeRect(24, 560, 442, 32), kYourHear = NSMakeRect(24, 602, 214, 32), kYourForget = NSMakeRect(252, 602, 214, 32);
static const NSRect kYourZone = NSMakeRect(506, 240, W - 530, 434), kYourLoadBig = NSMakeRect(506 + (W - 530) / 2 - 150, 520, 300, 36);
static const CGFloat kYourBarX = 180;                // where the bars and levers start; their 13 pt names are lettered to the left
static const std::vector<Row> &yourRows() {
    static std::vector<Row> r = {
        {rkToggle, kcDrop, "THE KEYS PLAY IT", kYourBarX - kBarDX, 372, kRowH}, {rkToggle, kcDropMetal, "METAL BUZZ", kYourBarX - kBarDX, 410, kRowH},
        {rkSlider, kcDropNoise, "CHIP NOISE", kYourBarX - kBarDX, 448, kRowH}, {rkSlider, kcDropRate, "STEP RATE", kYourBarX - kBarDX, 486, kRowH},
    };
    return r;
}
static NSArray<NSString *> *kAudioExts() { return @[@"wav", @"wave", @"aif", @"aiff", @"aifc", @"mp3", @"m4a", @"aac", @"flac", @"caf", @"ogg"]; }
// a sound file as mono floats at its own rate, up to kChipYourMaxSeconds (ExtAudioFile reads every format macOS knows)
static bool readSound(NSURL *url, std::vector<float> &x, double &rate) {
    ExtAudioFileRef f = nullptr; if (ExtAudioFileOpenURL((__bridge CFURLRef)url, &f) != noErr || !f) return false;
    AudioStreamBasicDescription ff{}; UInt32 sz = sizeof ff; bool ok = false;
    if (ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileDataFormat, &sz, &ff) == noErr && ff.mSampleRate > 0 && ff.mChannelsPerFrame > 0) {
        const UInt32 ch = ff.mChannelsPerFrame; rate = ff.mSampleRate;
        AudioStreamBasicDescription cf{}; cf.mSampleRate = rate; cf.mFormatID = kAudioFormatLinearPCM; cf.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        cf.mChannelsPerFrame = ch; cf.mBitsPerChannel = 32; cf.mFramesPerPacket = 1; cf.mBytesPerFrame = cf.mBytesPerPacket = 4 * ch;
        if (ExtAudioFileSetProperty(f, kExtAudioFileProperty_ClientDataFormat, sizeof cf, &cf) == noErr) {
            const size_t most = (size_t)(kChipYourMaxSeconds * rate); std::vector<float> buf(4096 * ch); x.clear();
            while (x.size() < most) {
                UInt32 n = 4096; AudioBufferList bl; bl.mNumberBuffers = 1; bl.mBuffers[0] = {ch, (UInt32)(buf.size() * 4), buf.data()};
                if (ExtAudioFileRead(f, &n, &bl) != noErr || n == 0) break;
                for (UInt32 i = 0; i < n && x.size() < most; i++) { double a = 0; for (UInt32 c = 0; c < ch; c++) a += buf[i * ch + c]; x.push_back((float)(a / ch)); }
            }
            ok = !x.empty();
        }
    }
    ExtAudioFileDispose(f); return ok;
}
- (BOOL)readYour {                     // the plugin's newest YOUR SOUND info; YES when it changed
    ChipYourSoundInfo i; UInt32 sz = sizeof i;
    if (!_au || AudioUnitGetProperty(_au, kChipProperty_YourSoundInfo, kAudioUnitScope_Global, 0, &i, &sz) != noErr || i.version == _your.version) return NO;
    _your = i; return YES;
}
- (BOOL)yourHas { return _your.frames > 0; }
- (BOOL)yourPlays { return [self yourHas] && [self get:kcDrop] >= 0.5f; }
- (NSString *)yourName { char n[65] = {}; memcpy(n, _your.name, 64); return [[NSString stringWithUTF8String:n] ?: @"YOUR SOUND" uppercaseString]; }
// hand a sound file to the plugin and switch the keys over to it; NO if it could not be read
- (BOOL)loadYour:(NSURL *)url {
    std::vector<float> x; double rate = 0;
    if (!_au || !readSound(url, x, rate)) return NO;
    std::vector<char> blob(sizeof(ChipYourSoundHead) + x.size() * sizeof(float));
    ChipYourSoundHead h{(unsigned)x.size(), (float)rate, {}}; strncpy(h.name, url.URLByDeletingPathExtension.lastPathComponent.UTF8String ?: "", sizeof h.name - 1);
    memcpy(blob.data(), &h, sizeof h); memcpy(blob.data() + sizeof h, x.data(), x.size() * sizeof(float));
    if (AudioUnitSetProperty(_au, kChipProperty_YourSound, kAudioUnitScope_Global, 0, blob.data(), (UInt32)blob.size()) != noErr) return NO;
    [self change:kcDrop to:1]; _menu = 3; [self setNeedsDisplay:YES];
    if (_audition) { __weak VIEW_CLASS *weak = self; dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 250 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [weak hearYour]; }); }   // once it is built, play it
    return YES;
}
- (void)hearYour {
    if (!_au || ![self yourPlays]) return;
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    _auditionNote = 60; int serial = ++_auditionSerial; MusicDeviceMIDIEvent(_au, 0x90, 60, 110, 0);
    __weak VIEW_CLASS *weak = self;                       // it plays to its end anyway; the key comes up after a moment
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ VIEW_CLASS *me = weak; if (me) [me release:serial]; });
}
- (void)forgetYour {
    ChipYourSoundHead h{0, 0, {}}; AudioUnitSetProperty(_au, kChipProperty_YourSound, kAudioUnitScope_Global, 0, &h, sizeof h);
    [self change:kcDrop to:0]; [self setNeedsDisplay:YES];
}
- (void)openYour {
    NSOpenPanel *op = [NSOpenPanel openPanel]; op.canChooseDirectories = NO; op.allowsMultipleSelection = NO; op.message = @"Pick a sound for Frost Chip to 8-bitify";
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    op.allowedFileTypes = kAudioExts();
#pragma clang diagnostic pop
    NSURL *lib = [NSURL fileURLWithPath:[NSHomeDirectory() stringByAppendingPathComponent:@"Music/FL Samples"]];
    if ([[NSFileManager defaultManager] fileExistsAtPath:lib.path]) op.directoryURL = lib;
    __weak VIEW_CLASS *weak = self;
    [op beginWithCompletionHandler:^(NSModalResponse r) { if (r == NSModalResponseOK && op.URL) [weak loadYour:op.URL]; }];
}
// a wave as columns of its loudest point, mirrored round the middle line
- (void)yourWave:(const float *)pk in:(NSRect)q {
    const Theme &T = [self theme];
    [rgb(T.track) setFill]; fill(q);
    [[self fg:0.35] setStroke]; NSBezierPath *f = [NSBezierPath bezierPathWithRect:NSInsetRect(q, 0.5, 0.5)]; f.lineWidth = 1; [f stroke];
    [[self fg:0.3] setFill]; fill(NSMakeRect(q.origin.x + 2, NSMidY(q) - 0.5, q.size.width - 4, 1));
    const CGFloat cw = (q.size.width - 4) / kChipYourCols; [[self fg:0.9] setFill];
    for (int c = 0; c < kChipYourCols; c++) { CGFloat h = std::max(1.0f, pk[c] * (float)(q.size.height / 2 - 4)); fill(NSMakeRect(q.origin.x + 2 + c * cw, NSMidY(q) - h, std::max((CGFloat)1, cw), 2 * h)); }
}
- (void)startWords:(NSNumber *)what { gWords = [NSMutableArray array]; gWordsWhat = what.intValue; }
- (NSArray *)stopWords { NSArray *a = gWords; gWords = nil; gWordsWhat = 0; return a; }
- (void)drawYour {
    gWordsNow = gWordsWhat == 1;
    const Theme &T = [self theme]; NSColor *note = [self fg:0.9];
    dots("YOUR SOUND", kYourL + 2, 218, 2, [self fg:1]);
    text(@"DROP ANY SOUND ON FROST CHIP AND", kYourL, 252, 13, [self fg:0.85], -1, NO);
    text(@"IT COMES OUT AS IF THE CHIP MADE IT", kYourL, 272, 13, [self fg:0.85], -1, NO);
    if ([self yourHas]) {
        NSString *nm = [self yourName]; if (nm.length > 52) nm = [[nm substringToIndex:50] stringByAppendingString:@".."];
        text(nm, kYourL, 308, 13, [self fg:1]);
        text([NSString stringWithFormat:@"%.2f S, RECORDED AT %.0f HZ", _your.seconds, _your.rate], kYourL, 330, 13, note, -1, NO);
        text(@"AS RECORDED", kWaveL, kWave1Y - 16, 13, note); [self yourWave:_your.before in:NSMakeRect(kWaveL, kWave1Y, kWaveR - kWaveL, kWaveH)];
        text(@"AS FROST CHIP PLAYS IT", kWaveL, kWave2Y - 16, 13, note); [self yourWave:_your.after in:NSMakeRect(kWaveL, kWave2Y, kWaveR - kWaveL, kWaveH)];
        text(@"DROP ANOTHER SOUND ANYWHERE ON THE WINDOW TO SWAP IT", kWaveL, 702, 13, note, -1, NO);
        [self choice:kYourLoad title:@"LOAD ANOTHER SOUND..." on:NO size:13];
        [self choice:kYourHear title:@"HEAR IT ON C4" on:NO size:13];
        [self choice:kYourForget title:@"FORGET IT" on:NO size:13];
    } else {                                             // nothing yet: one big place to drop it
        text(@"NO SOUND YET", kYourL, 308, 13, [self fg:1]);
        NSBezierPath *z = [NSBezierPath bezierPathWithRoundedRect:kYourZone xRadius:6 yRadius:6];
        [rgb(T.off, T.offA) setFill]; [z fill];
        const CGFloat dash[2] = {10, 7}; [z setLineDash:dash count:2 phase:0]; z.lineWidth = 3; [[self fg:0.8] setStroke]; [z stroke];
        text(@"DROP A SOUND HERE", NSMidX(kYourZone), 360, 26, [self fg:1], 0);
        text(@"FROM FINDER, OR FROM FL STUDIO'S BROWSER", NSMidX(kYourZone), 408, 13, note, 0);
        text(@"WAV, AIFF, MP3, M4A, FLAC: THE FIRST 20 SECONDS", NSMidX(kYourZone), 432, 13, note, 0);
        text(@"OR", NSMidX(kYourZone), 488, 13, note, 0);
        [self choice:kYourLoadBig title:@"LOAD A SOUND..." on:NO size:13];
    }
    for (const Row &r : yourRows()) {
        text(@(r.label), r.x + kBarDX - 14, r.y, 13, [self fg:0.95], 1);
        if (r.kind == rkSlider) [self bar:r dim:NO size:13]; else [self lever:[self get:r.param] >= 0.5f x:r.x + kBarDX y:r.y size:13];
    }
    text(@"LOWER STEP RATE = GRITTIER", kYourL, 522, 13, note, -1, NO);
    static NSString *const notes[5] = {@"C4 PLAYS IT AS RECORDED; HIGHER KEYS", @"PLAY IT FASTER AND HIGHER.", @"EACH KEY PLAYS IT ONCE, TO THE END.",
                                       @"SAVED WITH YOUR PROJECT. A FACTORY", @"SOUND SWITCHES THE KEYS BACK TO THE CHIP."};
    for (int i = 0; i < 5; i++) text(notes[i], kYourL, 662 + i * 22, 13, note, -1, NO);
    gWordsNow = false;
}
- (BOOL)yourDown:(NSPoint)p event:(NSEvent *)e {        // YES if taken (the rows below take the rest)
    if (NSPointInRect(p, kBackBtn)) { _menu = 0; [self setNeedsDisplay:YES]; return YES; }
    if (NSPointInRect(p, kSideBtn)) { _menu = 2; [self setNeedsDisplay:YES]; return YES; }
    if (p.y < kSceneH) { [self handsDown:p event:e]; return YES; }          // the picture can still be grabbed
    if (![self yourHas]) { if (NSPointInRect(p, kYourLoadBig)) { [self openYour]; return YES; } }
    else {
        if (NSPointInRect(p, kYourLoad)) { [self openYour]; return YES; }
        if (NSPointInRect(p, kYourHear)) { [self hearYour]; return YES; }
        if (NSPointInRect(p, kYourForget)) { [self forgetYour]; return YES; }
    }
    return NO;
}
// ---- a sound dragged over the window from Finder or a sample browser
- (NSURL *)soundIn:(id<NSDraggingInfo>)info {
    NSPasteboard *pb = info.draggingPasteboard;
    NSMutableArray<NSURL *> *urls = [NSMutableArray array];
    for (NSURL *u in [pb readObjectsForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}] ?: @[]) [urls addObject:u];
    id names = [pb propertyListForType:@"NSFilenamesPboardType"];
    if ([names isKindOfClass:NSArray.class]) for (id n in names) if ([n isKindOfClass:NSString.class]) [urls addObject:[NSURL fileURLWithPath:n]];
    for (NSURL *u in urls) if ([kAudioExts() containsObject:u.pathExtension.lowercaseString]) return u;
    return nil;
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info { BOOL ok = [self soundIn:info] != nil; if (ok != _dropHover) { _dropHover = ok; [self setNeedsDisplay:YES]; } return ok ? NSDragOperationCopy : NSDragOperationNone; }
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)info { return [self soundIn:info] ? NSDragOperationCopy : NSDragOperationNone; }
- (void)draggingExited:(id<NSDraggingInfo>)info { _dropHover = NO; [self setNeedsDisplay:YES]; }
- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)info { return [self soundIn:info] != nil; }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)info { _dropHover = NO; NSURL *u = [self soundIn:info]; BOOL ok = u && [self loadYour:u]; [self setNeedsDisplay:YES]; return ok; }
- (void)drawDropHover {                                  // the whole window says it will take the sound: dimmed, a heavy frame, big words
    gWordsNow = gWordsWhat == 3;
    [[NSColor colorWithWhite:0 alpha:0.72] setFill]; fill(NSMakeRect(0, 0, W, H));
    [[NSColor colorWithWhite:0.04 alpha:0.96] setFill]; fill(NSMakeRect(19, H / 2 - 40, W - 38, 110));   // a solid band so nothing under the words shows through
    [[NSColor colorWithWhite:0.96 alpha:1] setFill]; fill(NSMakeRect(19, H / 2 - 40, W - 38, 2)); fill(NSMakeRect(19, H / 2 + 68, W - 38, 2));
    for (int pass = 0; pass < 2; pass++) { NSBezierPath *b = [NSBezierPath bezierPathWithRect:NSInsetRect(NSMakeRect(0, 0, W, H), 10 + pass * 6, 10 + pass * 6)]; b.lineWidth = pass ? 3 : 8; [(pass ? [NSColor colorWithWhite:0.08 alpha:1] : [NSColor colorWithWhite:0.96 alpha:1]) setStroke]; [b stroke]; }
    text(@"LET GO: FROST CHIP WILL 8-BITIFY IT", W / 2 + 3, H / 2 + 3, 30, [NSColor colorWithWhite:0.05 alpha:1], 0);
    text(@"LET GO: FROST CHIP WILL 8-BITIFY IT", W / 2, H / 2, 30, [NSColor colorWithWhite:0.97 alpha:1], 0);
    text(@"THE KEYS WILL PLAY IT: C4 AS RECORDED", W / 2, H / 2 + 44, 15, [NSColor colorWithWhite:0.97 alpha:1], 0);
    gWordsNow = false;
}

// ---------------------------------------------------------------- the DRUMS screen: swap each kit drum's sound
// Left: the kit as 12 pads in key order (C KICK .. B CRASH), each a drawing of its drum with the sound it plays now; click
// one to pick it and hear it. Right: what the picked pad can play -- its BUILT-IN sound, or any factory drum sound, in six
// families. His rule for gear pickers (Frost Room, 2026-11-22): swap the real things, not lists of switches. Every word
// here is 13 pt or more (FrostSuite "Readable windows"); the picked pad and sound are told by LIGHTNESS and a ▶, never hue.
static const CGFloat kPadX = 24, kPadY = 300, kPadW = 141, kPadH = 104, kPadGapX = 7, kPadGapY = 7;
static NSRect padRect(int d) { return NSMakeRect(kPadX + (d % 3) * (kPadW + kPadGapX), kPadY + (d / 3) * (kPadH + kPadGapY), kPadW, kPadH); }
static const CGFloat kFamX = 506, kFamW = 143, kFamY = 318, kSndH = 30, kSndStep = 35;
static const NSRect kBuiltInBtn = NSMakeRect(506, 250, 330, 32), kAllBuiltInBtn = NSMakeRect(1098, 721, 262, 32);
static const NSRect kKitLever = NSMakeRect(24, 246, 170, 26), kOutsLever = NSMakeRect(214, 246, 190, 26), kHearLever = NSMakeRect(506, 724, 330, 26);
static NSRect soundRect(int c) {                         // c = 1..kNumKitSounds: its family's column, its place in that family
    const int fam = kChipKitSounds[c - 1].family; int row = 0;
    for (int k = 0; k < c - 1; k++) row += kChipKitSounds[k].family == fam;
    return NSMakeRect(kFamX + fam * kFamW, kFamY + 22 + row * kSndStep, kFamW - 8, kSndH);
}
static const char *kKeyNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
- (int)drumChoice:(int)d { return std::max(0, std::min((int)kNumKitSounds, (int)std::lround([self get:kcKitSound + d]))); }
- (NSString *)drumSoundName:(int)d { int c = [self drumChoice:d]; return c ? @(kChipKitSounds[c - 1].name) : @"BUILT-IN"; }
// a line drawing of the drum a pad stands for, in the pad's ink
- (void)drumIcon:(int)d in:(NSRect)r ink:(NSColor *)ink {
    const CGFloat cx = NSMidX(r), cy = NSMidY(r);
    [ink setStroke]; [[ink colorWithAlphaComponent:0.18] setFill];
    auto drum = [&](CGFloat w, CGFloat h, CGFloat x, CGFloat y) {         // a shell: the head as an ellipse, the sides, the bottom rim
        NSBezierPath *b = [NSBezierPath bezierPath]; b.lineWidth = 2.5;
        [b appendBezierPathWithOvalInRect:NSMakeRect(x - w / 2, y - h / 2, w, w * 0.32)];
        [b moveToPoint:NSMakePoint(x - w / 2, y - h / 2 + w * 0.16)]; [b lineToPoint:NSMakePoint(x - w / 2, y + h / 2 - w * 0.16)];
        [b moveToPoint:NSMakePoint(x + w / 2, y - h / 2 + w * 0.16)]; [b lineToPoint:NSMakePoint(x + w / 2, y + h / 2 - w * 0.16)];
        [b appendBezierPathWithArcWithCenter:NSMakePoint(x, y + h / 2 - w * 0.16) radius:w / 2 startAngle:0 endAngle:180 clockwise:NO];
        NSBezierPath *body = [NSBezierPath bezierPathWithRect:NSMakeRect(x - w / 2, y - h / 2 + w * 0.16, w, h - w * 0.32)]; [body fill];
        [b stroke];
    };
    auto cymbal = [&](CGFloat w, CGFloat y, CGFloat lift) {               // a thin plate on a stand; lift = a second plate above (hats)
        NSBezierPath *b = [NSBezierPath bezierPath]; b.lineWidth = 2.5;
        [b appendBezierPathWithOvalInRect:NSMakeRect(cx - w / 2, y - 4, w, 8)];
        if (lift >= 0) [b appendBezierPathWithOvalInRect:NSMakeRect(cx - w / 2, y - 4 - lift - 3, w, 8)];
        [b moveToPoint:NSMakePoint(cx, y + 4)]; [b lineToPoint:NSMakePoint(cx, NSMaxY(r) - 2)];
        [b moveToPoint:NSMakePoint(cx - 12, NSMaxY(r) - 2)]; [b lineToPoint:NSMakePoint(cx + 12, NSMaxY(r) - 2)];
        [b stroke];
    };
    switch (d) {
        case 0: {                                                          // KICK: the big drum seen from the front
            NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 19, cy - 19, 38, 38)]; b.lineWidth = 2.5; [b fill]; [b stroke];
            NSBezierPath *c = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 9, cy - 9, 18, 18)]; c.lineWidth = 2; [c stroke];
            break; }
        case 1: { drum(40, 22, cx, cy + 4); NSBezierPath *s = [NSBezierPath bezierPath]; s.lineWidth = 3;      // RIM: a stick across the rim
            [s moveToPoint:NSMakePoint(cx - 26, cy - 14)]; [s lineToPoint:NSMakePoint(cx + 18, cy + 2)]; [s stroke]; break; }
        case 2: drum(46, 24, cx, cy + 2); break;                           // SNARE
        case 3: for (int h = -1; h <= 1; h += 2) {                         // CLAP: two hands meeting
            NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(cx + h * 9 - 7, cy - 17, 14, 32) xRadius:7 yRadius:7]; b.lineWidth = 2.5;
            NSAffineTransform *t = [NSAffineTransform transform]; [t translateXBy:cx + h * 9 yBy:cy]; [t rotateByDegrees:h * 18]; [t translateXBy:-(cx + h * 9) yBy:-cy];
            [b transformUsingAffineTransform:t]; [b fill]; [b stroke]; } break;
        case 4: drum(34, 18, cx, cy + 4); break;                           // TIGHT SNARE: a smaller snare
        case 5: drum(44, 34, cx, cy); break;                               // LOW TOM: the deepest
        case 7: drum(38, 28, cx, cy + 2); break;                           // MID TOM
        case 9: drum(32, 22, cx, cy + 4); break;                           // HIGH TOM: the smallest
        case 6: cymbal(44, cy - 8, 0); break;                              // CLOSED HAT: the two plates shut
        case 8: { cymbal(44, cy - 8, 0); NSBezierPath *f = [NSBezierPath bezierPath]; f.lineWidth = 3;          // PEDAL HAT: and the foot pedal
            [f moveToPoint:NSMakePoint(cx + 4, NSMaxY(r) - 2)]; [f lineToPoint:NSMakePoint(cx + 24, NSMaxY(r) - 9)]; [f stroke]; break; }
        case 10: cymbal(44, cy - 4, 9); break;                             // OPEN HAT: the plates apart
        default: {                                                         // CRASH: one wide plate, tilted
            NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 27, cy - 14, 54, 10)]; b.lineWidth = 2.5;
            NSAffineTransform *t = [NSAffineTransform transform]; [t translateXBy:cx yBy:cy - 9]; [t rotateByDegrees:-12]; [t translateXBy:-cx yBy:-(cy - 9)];
            [b transformUsingAffineTransform:t]; [b stroke];
            NSBezierPath *s = [NSBezierPath bezierPath]; s.lineWidth = 2.5; [s moveToPoint:NSMakePoint(cx, cy - 6)]; [s lineToPoint:NSMakePoint(cx, NSMaxY(r) - 2)];
            [s moveToPoint:NSMakePoint(cx - 12, NSMaxY(r) - 2)]; [s lineToPoint:NSMakePoint(cx + 12, NSMaxY(r) - 2)]; [s stroke]; }
    }
}
// a choice block: pale with dark words when chosen (a ▶ before the words), dark with pale words when not
- (void)choice:(NSRect)q title:(NSString *)t on:(BOOL)on size:(CGFloat)sz {
    const Theme &T = [self theme];
    NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:3 yRadius:3];
    [(on ? rgb(T.on) : rgb(T.off, T.offA)) setFill]; [b fill];
    if (!on) { [[self fg:0.35] setStroke]; b.lineWidth = 1; [b stroke]; }
    gRoom = q; text(on ? [@"\xe2\x96\xb6 " stringByAppendingString:t] : t, NSMidX(q), NSMidY(q), sz, on ? rgb(T.onText) : [self fg:0.95], 0); gRoom = NSZeroRect;
}
- (void)drawDrums {
    const Theme &T = [self theme]; const BOOL kitOn = [self get:kcKit] >= 0.5f; const int sel = std::max(0, std::min(11, _drumSel));
    // ---- left: the kit's switches, then the pads
    dots("DRUM KIT", kPadX + 2, 218, 2, [self fg:1]);
    text(@"KIT", kKitLever.origin.x, NSMidY(kKitLever), 13, [self fg:0.95]); [self lever:kitOn x:kKitLever.origin.x + 40 y:NSMidY(kKitLever) size:13];
    text(@"DRUM OUTS", kOutsLever.origin.x, NSMidY(kOutsLever), 13, [self fg:0.95]); [self lever:[self get:kcKitOuts] >= 0.5f x:kOutsLever.origin.x + 86 y:NSMidY(kOutsLever) size:13];
    text(kitOn ? @"CLICK A PAD: HEAR IT, PICK ITS SOUND" : @"THE KIT IS OFF: SWITCH IT ON TO PLAY", kPadX, 284, 13, [self fg:kitOn ? 0.85 : 1.0]);
    for (int d = 0; d < 12; d++) {
        NSRect q = padRect(d); const BOOL on = d == sel;
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:4 yRadius:4];
        [(on ? rgb(T.on) : rgb(T.off, T.offA)) setFill]; [b fill];
        [(on ? rgb(T.onText, 0.8) : [self fg:0.35]) setStroke]; b.lineWidth = on ? 2 : 1; [b stroke];
        NSColor *ink = on ? rgb(T.onText) : [self fg:kitOn ? 0.95 : 0.55];
        text(@(kKeyNames[d]), q.origin.x + 8, q.origin.y + 13, 13, ink);
        if (on) text(@"\xe2\x96\xb6", NSMaxX(q) - 8, q.origin.y + 13, 13, ink, 1);
        [self drumIcon:d in:NSMakeRect(q.origin.x + 30, q.origin.y + 6, kPadW - 60, 48) ink:ink];
        text(@(kChipKit[d].name), NSMidX(q), q.origin.y + 68, 13, ink, 0);
        text([self drumSoundName:d], NSMidX(q), q.origin.y + 88, 13, ink, 0, NO);
    }
    // ---- right: what the picked pad plays
    const int cur = [self drumChoice:sel];
    std::string head = std::string(kChipKit[sel].name) + " PLAYS";
    dots(head.c_str(), kFamX + 2, 218, 2, [self fg:1]);
    [self choice:kBuiltInBtn title:[NSString stringWithFormat:@"BUILT-IN %s", kChipKit[sel].name] on:cur == 0 size:13];
    BOOL anySwapped = NO; for (int d = 0; d < 12; d++) anySwapped |= [self drumChoice:d] != 0;
    [self button:kAllBuiltInBtn title:@"EVERY DRUM BUILT-IN" on:NO];
    if (!anySwapped) { [rgb(T.off, 0.5) setFill]; fill(kAllBuiltInBtn); }          // nothing to put back: faint
    for (int f = 0; f < kNumKitFamilies; f++) text(@(kChipKitFamilies[f]), kFamX + f * kFamW + 2, kFamY, 13, [self fg:0.85]);
    for (int c = 1; c <= kNumKitSounds; c++) [self choice:soundRect(c) title:@(kChipKitSounds[c - 1].name) on:c == cur size:13];
    NSColor *note = [self fg:0.85];
    text(@"A SWAPPED DRUM PLAYS THAT FACTORY SOUND ON ITS OWN KEY.", kFamX, 608, 13, note, -1, NO);
    text(@"IT KEEPS ITS DRUM OUT, ITS HAT CHOKE AND THE TUNED HAT KEYS.", kFamX, 630, 13, note, -1, NO);
    text(@"THE KNOBS DO NOT CHANGE KIT DRUMS: EACH DRUM IS ITS OWN SOUND.", kFamX, 652, 13, note, -1, NO);
    text(@"SAVED WITH YOUR PROJECT, AND KEPT WHEN YOU LOAD ANOTHER SOUND.", kFamX, 674, 13, note, -1, NO);
    text(@"A CLICK PLAYS IT", kHearLever.origin.x, NSMidY(kHearLever), 13, [self fg:0.95]); [self lever:_audition x:kHearLever.origin.x + 150 y:NSMidY(kHearLever) size:13];
}
// hear a pad: its key, for a moment (only while the kit is on -- otherwise the key would play the ordinary sound)
- (void)hitPad:(int)d {
    if (!_audition || [self get:kcKit] < 0.5f) return;
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    _auditionNote = 36 + d; int serial = ++_auditionSerial;
    MusicDeviceMIDIEvent(_au, 0x90, 36 + d, 100, 0);
    __weak VIEW_CLASS *weak = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ VIEW_CLASS *me = weak; if (me) [me release:serial]; });
}
- (void)drumsDown:(NSPoint)p event:(NSEvent *)e {
    if (NSPointInRect(p, kBackBtn)) { _menu = 0; [self setNeedsDisplay:YES]; return; }
    if (NSPointInRect(p, kSideBtn)) { _menu = 1; _hands = NO; [self setNeedsDisplay:YES]; return; }
    if (p.y < kSceneH) { [self handsDown:p event:e]; return; }          // the picture can still be grabbed
    for (int d = 0; d < 12; d++) if (NSPointInRect(p, padRect(d))) { _drumSel = d; [self hitPad:d]; [self setNeedsDisplay:YES]; return; }
    const int sel = std::max(0, std::min(11, _drumSel));
    if (NSPointInRect(p, kBuiltInBtn)) { [self change:kcKitSound + sel to:0]; [self hitPad:sel]; return; }
    for (int c = 1; c <= kNumKitSounds; c++) if (NSPointInRect(p, soundRect(c))) { [self change:kcKitSound + sel to:c]; [self hitPad:sel]; return; }
    if (NSPointInRect(p, kAllBuiltInBtn)) { for (int d = 0; d < 12; d++) if ([self drumChoice:d]) [self change:kcKitSound + d to:0]; [self hitPad:sel]; return; }
    if (NSPointInRect(p, kKitLever)) { [self change:kcKit to:[self get:kcKit] >= 0.5f ? 0 : 1]; return; }
    if (NSPointInRect(p, kOutsLever)) { [self change:kcKitOuts to:[self get:kcKitOuts] >= 0.5f ? 0 : 1]; return; }
    if (NSPointInRect(p, kHearLever)) { _audition = !_audition; if (!_audition) [self release:_auditionSerial]; [self setNeedsDisplay:YES]; return; }
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

// ---------------------------------------------------------------- values
- (float)get:(int)p { AudioUnitParameterValue v = 0; AudioUnitGetParameter(_au, p, kAudioUnitScope_Global, 0, &v); return v; }
- (int)wave { return std::max(0, std::min(8, (int)std::lround([self get:kcWave]))); }
- (const std::vector<Row> &)rowsNow { static const std::vector<Row> none; return _menu == 0 ? mainRows() : (_menu == 2 ? none : (_menu == 3 ? yourRows() : rows(_hands))); }
- (ChipSculpt)sculptNow { ChipSculpt h = {}; UInt32 sz = sizeof h; AudioUnitGetProperty(_au, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h, &sz); return h; }
- (void)setSculpt:(const ChipSculpt &)h { AudioUnitSetProperty(_au, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h, sizeof h); }
- (void)set:(int)p to:(float)v {
    const ChipParamSpec &s = kChipParams[p];
    v = std::fmin(s.max, std::fmax(s.min, v));
    if (s.kind != ckKnob) v = std::round(v);
    AudioUnitParameter ap = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0);   // tells the host too (automation, FL's own knobs)
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b {
    AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    e.mArgument.mParameter = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUEventListenerNotify(_listener, (__bridge void *)self, &e);
}
- (void)change:(int)p to:(float)v { [self gesture:p begin:YES]; [self set:p to:v]; [self gesture:p begin:NO]; }
// times are easier to set on a curve: the first half of the bar is the first quarter of the range
static BOOL curved(int p) { return !strcmp(kChipParams[p].unit, "ms"); }
- (float)norm:(int)p { const ChipParamSpec &s = kChipParams[p]; float n = ([self get:p] - s.min) / (s.max - s.min); return curved(p) ? std::sqrt(n) : n; }
- (float)valueAt:(float)n of:(int)p { const ChipParamSpec &s = kChipParams[p]; n = std::fmin(1, std::fmax(0, n)); return s.min + (s.max - s.min) * (curved(p) ? n * n : n); }
- (int)presentPreset {
    AUPreset pr{-1, nullptr}; UInt32 sz = sizeof pr;
    if (AudioUnitGetProperty(_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, &sz) != noErr) return -1;
    if (pr.presetName) CFRelease(pr.presetName);
    return pr.presetNumber;
}
- (void)loadPreset:(int)i {
    AUPreset pr{i, nullptr};
    AudioUnitSetProperty(_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
    for (int k = 0; k < kcNumParams; k++) {                       // the host's own knobs and automation follow
        AudioUnitParameter ap = {_au, (AudioUnitParameterID)k, kAudioUnitScope_Global, 0};
        AUParameterListenerNotify(nullptr, nullptr, &ap);
    }
    [self setNeedsDisplay:YES];
    if (_audition) [self play:i];
}
- (void)play:(int)i {
    const ChipPreset &ps = kChipPresets[i];
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    _auditionNote = ps.note; int serial = ++_auditionSerial;
    MusicDeviceMIDIEvent(_au, 0x90, ps.note, 100, 0);
    __weak VIEW_CLASS *weak = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)ps.holdMs * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        VIEW_CLASS *me = weak; if (!me) return;
        [me release:serial];
    });
}
- (void)release:(int)serial {
    if (serial != _auditionSerial || _auditionNote < 0) return;
    MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0); _auditionNote = -1;
}
// the wave the GAME BOY box shows: the chosen built-in shape, or the one you drew
- (ChipUserWave)shownWave {
    ChipUserWave w; int sh = std::max(0, std::min((int)kChipWaveOwn, (int)std::lround([self get:kcWaveShape])));
    if (sh == kChipWaveOwn) { UInt32 sz = sizeof w; if (AudioUnitGetProperty(_au, kChipProperty_UserWave, kAudioUnitScope_Global, 0, &w, &sz) != noErr) chipWaveShape(0, w.v); }
    else chipWaveShape(sh, w.v);
    return w;
}

- (NSString *)valueText:(int)p {
    float v = [self get:p]; const char *u = kChipParams[p].unit;
    if (p == kcFmFall && v <= 0) return @"stays";
    if (p == kcShape) {                                   // the shape by name, or the two it is melting between
        static const char *n[4] = {"SINE", "TRIANGLE", "SQUARE", "SAW"}; int i = std::min(2, (int)(v / 100)); float t = v / 100 - i;
        if (t < 0.005f) return @(n[i]); if (t > 0.995f) return @(n[i + 1]);
        return [NSString stringWithFormat:@"%.3s>%.3s %d%%", n[i], n[i + 1], (int)std::lround(t * 100)];
    }
    if (p == kcShapeBend) return std::fabs(v) < 0.5f ? @"STRAIGHT" : [NSString stringWithFormat:@"%+d", (int)std::lround(v)];
    if (p == kcShapeSync) return v < 0.5f ? @"OFF" : [NSString stringWithFormat:@"%d%%", (int)std::lround(v)];
    const int iv = (int)std::lround(std::fabs(v));
    if (p == kcRoomX) return iv == 0 ? @"MIDDLE" : [NSString stringWithFormat:@"%@ %d", v < 0 ? @"L" : @"R", iv];
    if (p == kcRoomFront) return iv == 0 ? @"BESIDE" : [NSString stringWithFormat:@"%@ %d", v < 0 ? @"BACK" : @"FRONT", iv];
    if (p == kcRoomHeight) return iv == 0 ? @"LEVEL" : [NSString stringWithFormat:@"%@ %d", v < 0 ? @"DOWN" : @"UP", iv];
    if (p == kcGrabTone) return iv == 0 ? @"AS IS" : [NSString stringWithFormat:@"%@ %d", v < 0 ? @"ROUND" : @"GRIT", iv];
    if (p == kcGrabBright) return iv == 0 ? @"AS IS" : [NSString stringWithFormat:@"%+d", (int)std::lround(v)];
    if (p == kcLandTilt) return iv == 0 ? @"FLAT" : [NSString stringWithFormat:@"%+d", (int)std::lround(v)];
    if (!strcmp(u, "deg")) return [NSString stringWithFormat:@"%d°", (int)std::lround(v)];
    if (!strcmp(u, "ms")) return v >= 1000 ? [NSString stringWithFormat:@"%.2f s", v / 1000] : [NSString stringWithFormat:@"%.0f ms", v];
    if (p == kcDropRate) return [NSString stringWithFormat:@"%.0f HZ", v];
    if (!strcmp(u, "Hz")) return v == 0 && p == kcDutyCycle ? @"off" : [NSString stringWithFormat:@"%.1f Hz", v];
    if (!strcmp(u, "st")) return [NSString stringWithFormat:@"%+.0f st", v];
    if (!strcmp(u, "st/s")) return [NSString stringWithFormat:@"%+.0f", v];
    if (!strcmp(u, "ct")) return [NSString stringWithFormat:@"%.0f ct", v];
    if (!strcmp(u, "/s")) return [NSString stringWithFormat:@"%.0f", v];
    return [NSString stringWithFormat:@"%.0f%%", v];
}

// ---------------------------------------------------------------- drawing
- (void)drawRect:(NSRect)dirty {
    [self drawScreen:dirty];
    if (_dropHover) [self drawDropHover];
}
- (void)drawScreen:(NSRect)dirty {
    if (_menu == 0) { [self drawMain]; return; }
    if (NSMaxY(dirty) <= kSceneH + 0.5) { [self drawScene]; return; }      // only the land moved
    const BOOL fire = [self sceneNo] == 1;
    for (int i = 0; i < 2; i++) if (fire && NSContainsRect(torchRect(i), dirty)) { [self drawDress]; [self drawTorch:i]; return; }   // only a flame moved
    if (_hands && _menu == 1) for (int k : {rkRoom, rkLand}) { const Row *sr = rowOf(k, true); if (NSContainsRect(stageRect(*sr), dirty)) { [self drawDress]; [self stage:*sr]; return; } }   // only a stage moved
    if (_menu == 2) { [self drawDress]; [self drawScene]; if ([self sceneNo] == 1) for (int i = 0; i < 2; i++) [self drawTorch:i]; [self drawDrums]; return; }
    if (_menu == 3) { [self drawDress]; [self drawScene]; if ([self sceneNo] == 1) for (int i = 0; i < 2; i++) [self drawTorch:i]; [self drawYour]; return; }
    const Theme &T = [self theme];
    [self drawDress];
    [self drawScene];
    if (fire) for (int i = 0; i < 2; i++) [self drawTorch:i];

    // ---- the sounds
    CGFloat lw = dots("SONG LAYERS", kPresetX + 2, 218, 2, [self fg:1]);
    text(@"ONE FOR EACH PART OF AN OLD GAME TUNE", kPresetX + lw + 6, 226, 9, [self fg:0.65], -1, NO);
    text(@"PAGE", kPresetX + 2, kPageY, 10, [self fg:0.85]);
    for (int i = 0; i < kNumPages; i++) {                     // the page switch: the chosen one is the light (on the map, the dark) block
        BOOL on = i == _page; NSRect q = NSMakeRect(kPageX + i * kPageW, kPageY - 9, kPageW - 4, 18);
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:2 yRadius:2];
        [(on ? rgb(T.on) : rgb(T.off, T.offA)) setFill]; [b fill];
        if (!on) { [[self fg:0.35] setStroke]; b.lineWidth = 1; [b stroke]; }
        text(@(kPages[i]), NSMidX(q), NSMidY(q), 9, on ? rgb(T.onText) : [self fg:0.9], 0);
    }
    for (int k = 0; k < 3; k++) dots(kHeads[_page][k], kPresetX + kPresetW * k + 2, kPresetY - 19, 2, [self fg:1]);
    int cur = [self presentPreset];
    for (const Cell &c : cells(_page)) {
        BOOL on = c.preset == cur;
        NSRect r = NSMakeRect(c.x, c.y, kPresetW - 6, kPresetH - 3);
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:r xRadius:3 yRadius:3];
        [(on ? rgb(T.on) : rgb(T.off, T.offA)) setFill]; [b fill];
        if (!on) { [[self fg:0.2] setStroke]; b.lineWidth = 1; [b stroke]; }
        if (on) { [rgb(T.onText) setFill]; NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:NSMakePoint(c.x + 5, c.y + 4.5)]; [t lineToPoint:NSMakePoint(c.x + 12, c.y + 9.5)]; [t lineToPoint:NSMakePoint(c.x + 5, c.y + 14.5)]; [t closePath]; [t fill]; }
        text(@(kChipPresets[c.preset].name), c.x + (on ? 16 : 7), c.y + 9.5, 10.5, on ? rgb(T.onText) : [self fg:0.95]);
    }
    text(@"CLICK A SOUND TO HEAR IT", kAudX + 2, kAudY, 10, [self fg:0.85]);
    [self lever:_audition x:kAudX + 176 y:kAudY];
    for (int i = 0; i < 2; i++) {                             // the right side's two faces: the knobs, or 3D HANDS
        BOOL on = (i == 1) == (bool)_hands; NSRect q = NSMakeRect(kModeX + i * kModeW, kAudY - 10, kModeW - 4, 20);
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:2 yRadius:2];
        [(on ? rgb(T.on) : rgb(T.off, T.offA)) setFill]; [b fill];
        if (!on) { [[self fg:0.35] setStroke]; b.lineWidth = 1; [b stroke]; }
        text(i ? @"3D HANDS" : @"KNOBS", NSMidX(q), NSMidY(q), 9.5, on ? rgb(T.onText) : [self fg:0.9], 0);
    }

    // ---- the controls
    for (const Row &r : [self rowsNow]) {
        if (r.kind == rkHeader) {
            dots(r.label, r.x, r.y - 5, 2, [self fg:1]);
            [[self fg:0.3] setFill]; fill(NSMakeRect(r.x + strlen(r.label) * 12 + 4, r.y + 1, 276 - strlen(r.label) * 12 - 4, 1));
            continue;
        }
        if (r.kind == rkAlgo) { [self algo:r]; continue; }
        if (r.kind == rkDraw) { [self drawBox:r]; continue; }
        if (r.kind == rkRoom || r.kind == rkLand || r.kind == rkSculpt) { [self stage:r]; continue; }
        BOOL off = [self dimmed:r];
        if (r.kind == rkUse || r.kind == rkTool || r.kind == rkStart) { text(@(r.label), r.x, r.y, 10, [self fg:0.9]); [self handsRow:r]; continue; }
        text(@(r.label), r.x, r.y, 10, [self fg:off ? 0.38 : 0.9]);
        if (r.kind == rkSlider) [self bar:r dim:off];
        else if (r.kind == rkSeg || r.kind == rkChip) [self seg:r dim:off];
        else if (r.kind == rkToggle) [self lever:[self get:r.param] >= 0.5f x:r.x + kBarDX y:r.y];
        else [self stepper:r dim:off];
    }
    // what the keys do when one voice is being several things
    NSColor *note = [self fg:0.95];
    if (_hands) return;
    if ([self get:kcKit] >= 0.5f)
        { text(@"EACH KEY IS A DRUM:   C KICK   C# RIM   D SNARE   D# CLAP   E TIGHT SNARE   F LOW TOM", kColA, H - 47, 9, note);
          text(@"                      F# HAT   G MID TOM   G# PEDAL HAT   A HIGH TOM   A# OPEN HAT   B CRASH", kColA, H - 35, 9, note);
          text(@"TUNED HAT:  KEYS C5 TO C7 ARE ALL THE HAT, A SEMITONE APART (C7 NORMAL): STEP A ROLL UP OR DOWN THEM", kColA, H - 23, 9, note); }
    else if ((int)std::lround([self get:kcArp]) == kArpHeld)
        text(@"HELD KEYS:  HOLD A CHORD AND THE ONE VOICE RUNS ROUND ITS NOTES, THE WAY A CHIP PLAYED CHORDS", kColA, H - 33, 9, note);
}

// a control that does nothing with the present settings is drawn faint (it still works)
- (BOOL)dimmed:(const Row &)r {
    const int p = r.param;
    if (p == kcScene || p == kcView) return NO;                                   // the picture's own, never the sound's
    if (p >= kcGrabTone && p <= kcRoomOrbit) return NO;                           // where you hold the sound: every sound
    if (p >= kcLandPlace && p <= kcLandSpan) return [self wave] != 6 || (p == kcLandSpan && [self get:kcLandTravel] < 0.5f);
    if (p >= kcSculptDepth && p <= kcSculptSpin) return [self wave] != 7;
    if (p >= kcShape && p <= kcShapeSync) return [self wave] != 8;             // the cloud's shape, bend and sync: SHAPES only
    if (p == kcKitOuts) return [self get:kcKit] < 0.5f;                          // only the kit has drums to send out
    if ([self get:kcKit] >= 0.5f) return !(p == kcKit || p == kcLevel || p == kcEchoLevel || p == kcCrunch || (p == kcEchoTime && [self get:kcEchoLevel] > 0));   // a kit's drums are sounds of their own
    int wave = [self wave];
    if (r.kind == rkChip) return NO;
    if (p == kcWave) return wave > 3;                                             // the NES waves, when another chip is playing
    if (p == kcDuty || p == kcDutyCycle) return wave != 0;
    if (p >= kcFmAlgo && p <= kcFmFall) return wave != 4;
    if (p == kcWaveShape) return wave != 5;
    if (p == kcArpLoop && (int)std::lround([self get:kcArp]) == kArpHeld) return YES;
    if (p == kcArpSpeed && [self get:kcArpSync] >= 0.5f) return YES;      // the tempo sets the speed
    if (p == kcArpSpeed || p == kcArpLoop || p == kcArpSync) return [self get:kcArp] < 0.5f;
    if (p == kcVibRate || p == kcVibDelay) return [self get:kcVibDepth] <= 0;
    if (p == kcSlideTime) return [self get:kcSlideFrom] == 0;
    if (p == kcEchoTime) return [self get:kcEchoLevel] <= 0;
    if (p == kcGlide) return [self get:kcMono] < 0.5f;
    if (p == kcNoiseLayer) return wave == 3;
    if (p == kcDetune) return wave == 3 || wave == 4;
    if (p == kcNoiseMetal) return wave != 3 && [self get:kcNoiseLayer] <= 0;
    return NO;
}

- (void)bar:(const Row &)r dim:(BOOL)off { [self bar:r dim:off size:10]; }
- (void)bar:(const Row &)r dim:(BOOL)off size:(CGFloat)sz {
    const ChipParamSpec &s = kChipParams[r.param]; const Theme &T = [self theme];
    CGFloat x = r.x + kBarDX, y = r.y - 6, n = [self norm:r.param], a = off ? 0.4 : 1.0;
    [rgb(T.track) setFill]; fill(NSMakeRect(x, y, kBarW, 12));
    [[self fg:0.35 * a] setStroke]; NSBezierPath *f = [NSBezierPath bezierPathWithRect:NSMakeRect(x + 0.5, y + 0.5, kBarW - 1, 11)]; f.lineWidth = 1; [f stroke];
    BOOL bipolar = s.min < 0;
    CGFloat from = bipolar ? 0.5 : 0, lo = std::fmin(from, n), hi = std::fmax(from, n);
    [[self fg:0.85 * a] setFill]; fill(NSMakeRect(x + 2 + lo * (kBarW - 4), y + 3, (hi - lo) * (kBarW - 4), 6));
    if (bipolar) { [[self fg:0.6 * a] setFill]; fill(NSMakeRect(x + kBarW / 2 - 0.5, y - 2, 1, 16)); }
    [rgb(T.handle, a) setFill]; fill(NSMakeRect(x + 2 + n * (kBarW - 4) - 2, y - 2, 4, 16));          // the handle
    [rgb(T.mark) setFill]; fill(NSMakeRect(x + 2 + n * (kBarW - 4) - 0.5, y + 1, 1, 10));
    text([self valueText:r.param], r.x + kValDX, r.y, sz, [self fg:(_drag == r.param ? 1.0 : 0.8) * a], -1, NO);
}

// a row of choices. The SOUND CHIP row is the Wave control seen as three chips; the NES WAVE row its first four waves
- (void)seg:(const Row &)r dim:(BOOL)off {
    const ChipParamSpec &s = kChipParams[r.param]; const Theme &T = [self theme];
    int wave = [self wave];
    int n = r.kind == rkChip ? 4 : (r.param == kcWave ? 4 : (int)s.max + 1);
    int cur = r.kind == rkChip ? (wave <= 3 ? 0 : wave == 8 ? -1 : wave >= 6 ? 3 : wave - 3) : (int)std::lround([self get:r.param]);     // SHAPES (8) is none of the chips: it lives on the cloud
    CGFloat w = kSegW / n, x = r.x + kBarDX;
    for (int i = 0; i < n; i++) {
        CGFloat x0 = i * w, ww = w; if (r.kind == rkChip) chipSpan(i, x0, ww);
        BOOL on = i == cur; NSRect q = NSMakeRect(x + x0, r.y - 9, ww - 3, 18);
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:2 yRadius:2];
        [(on ? rgb(T.on, off ? 0.45 : 1.0) : rgb(T.off, T.offA)) setFill]; [b fill];
        if (!on) { [[self fg:0.3] setStroke]; b.lineWidth = 1; [b stroke]; }
        const char *name = r.kind == rkChip ? kChips[i] : s.choices[i]; if (r.param == kcWave && r.kind != rkChip && i == 1) name = "TRI";
        text(@(name), NSMidX(q), r.y, n > 6 || r.kind == rkChip ? 8.5 : 9, on ? rgb(T.onText) : [self fg:off ? 0.4 : 0.85], 0);
    }
}

// an ON/OFF slide switch: the lever sits right and the word is bright when on
- (void)lever:(BOOL)on x:(CGFloat)x y:(CGFloat)y { [self lever:on x:x y:y size:10]; }
- (void)lever:(BOOL)on x:(CGFloat)x y:(CGFloat)y size:(CGFloat)sz {
    const Theme &T = [self theme];
    NSRect slot = NSMakeRect(x, y - 8, 40, 16);
    [rgb(T.track) setFill]; [[NSBezierPath bezierPathWithRoundedRect:slot xRadius:3 yRadius:3] fill];
    [[self fg:0.35] setStroke]; NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(slot, 0.5, 0.5) xRadius:3 yRadius:3]; b.lineWidth = 1; [b stroke];
    NSRect lv = NSMakeRect(x + (on ? 21 : 3), y - 5, 16, 10);
    [(on ? rgb(T.handle) : [self fg:0.35]) setFill]; [[NSBezierPath bezierPathWithRoundedRect:lv xRadius:2 yRadius:2] fill];
    text(on ? @"ON" : @"OFF", x + 48, y, sz, [self fg:on ? 1.0 : 0.5]);
}

- (void)stepper:(const Row &)r dim:(BOOL)off {
    const Theme &T = [self theme];
    CGFloat x = r.x + kBarDX, a = off ? 0.45 : 1.0; int cur = (int)std::lround([self get:r.param]);
    for (int side = 0; side < 2; side++) {
        NSRect q = NSMakeRect(x + (side ? kSegW - 22 : 0), r.y - 9, 22, 18);
        [rgb(T.off, T.offA) setFill]; NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:2 yRadius:2]; [b fill];
        [[self fg:0.35] setStroke]; b.lineWidth = 1; [b stroke];
        CGFloat cx = NSMidX(q), d = side ? 4 : -4; [[self fg:a] setFill];
        NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:NSMakePoint(cx + d, r.y)]; [t lineToPoint:NSMakePoint(cx - d, r.y - 5)]; [t lineToPoint:NSMakePoint(cx - d, r.y + 5)]; [t closePath]; [t fill];
    }
    BOOL lit = (r.param == kcArp || r.param == kcArpSync || r.param == kcRoomOrbit || r.param == kcLandTravel) ? cur != 0 : YES;       // an arp that is OFF reads dark; every other stepper shows its choice
    NSRect mid = NSMakeRect(x + 25, r.y - 9, kSegW - 50, 18);
    [(lit ? rgb(T.on, a) : rgb(T.track)) setFill]; [[NSBezierPath bezierPathWithRoundedRect:mid xRadius:2 yRadius:2] fill];
    NSString *v = @(kChipParams[r.param].choices[cur]);
    if (r.param >= kcFmRatioA && r.param <= kcFmRatioC) v = [@"x " stringByAppendingString:v];
    text(v, NSMidX(mid), r.y, 9.5, lit ? rgb(T.onText) : [self fg:0.6], 0);
}

// how GENESIS FM's four operators are hooked up: a box for each, lines from each to the one it bends, and the ones you
// HEAR drawn as pale (on the map, dark) boxes with a line to OUT. Operator 1's loop is its feedback.
- (void)algo:(const Row &)r {
    static const float kPos[8][4][2] = {          // (column, row) of ops 1..4
        {{0, 1.5f}, {1, 1.5f}, {2, 1.5f}, {3, 1.5f}}, {{0, 1}, {0, 2}, {1, 1.5f}, {2, 1.5f}}, {{1, 1}, {0, 2}, {1, 2}, {2, 1.5f}}, {{0, 1}, {1, 1}, {1, 2}, {2, 1.5f}},
        {{0, 1}, {1, 1}, {0, 2}, {1, 2}}, {{0, 1.5f}, {1, 0.5f}, {1, 1.5f}, {1, 2.5f}}, {{0, 0.5f}, {1, 0.5f}, {1, 1.5f}, {1, 2.5f}}, {{0, 0}, {0, 1}, {0, 2}, {0, 3}},
    };
    const Theme &T = [self theme]; BOOL off = [self wave] != 4; CGFloat a = off ? 0.45 : 1.0;
    int al = std::max(0, std::min(7, (int)std::lround([self get:kcFmAlgo])));
    const unsigned char *feeds = kChipFmFeeds[al];
    const CGFloat bx = r.x + 14, by = r.y - r.h / 2 + 4, cw = 50, rh = 12.5, bw = 26, bh = 11, outX = r.x + 236;
    auto at = [&](int o) { return NSMakePoint(bx + kPos[al][o][0] * cw, by + kPos[al][o][1] * rh + bh / 2); };
    NSColor *line = [self fg:0.75 * a];
    [line setStroke];
    for (int o = 0; o < 4; o++) {
        NSPoint p = at(o); NSBezierPath *l = [NSBezierPath bezierPath]; l.lineWidth = 1.5;
        if (feeds[o]) { for (int t = 1; t < 4; t++) if (feeds[o] & (1 << t)) { NSPoint q = at(t); [l moveToPoint:NSMakePoint(p.x + bw, p.y)]; [l lineToPoint:NSMakePoint(q.x, q.y)]; } }
        else { [l moveToPoint:NSMakePoint(p.x + bw, p.y)]; [l lineToPoint:NSMakePoint(outX - 4, p.y)]; [l lineToPoint:NSMakePoint(outX - 4, r.y)]; }
        [l stroke];
    }
    { NSBezierPath *l = [NSBezierPath bezierPath]; l.lineWidth = 1.5; NSPoint p = at(0);            // op 1's feedback loop, over its box
      [l moveToPoint:NSMakePoint(p.x + bw - 4, p.y - bh / 2)]; [l curveToPoint:NSMakePoint(p.x + 4, p.y - bh / 2) controlPoint1:NSMakePoint(p.x + bw, p.y - bh - 4) controlPoint2:NSMakePoint(p.x, p.y - bh - 4)]; [l stroke]; }
    for (int o = 0; o < 4; o++) {
        NSPoint p = at(o); NSRect q = NSMakeRect(p.x, p.y - bh / 2, bw, bh); BOOL heard = feeds[o] == 0;
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:2 yRadius:2];
        [(heard ? rgb(T.on, a) : rgb(T.off, T.offA)) setFill]; [b fill];
        [[self fg:0.7 * a] setStroke]; b.lineWidth = 1; [b stroke];
        text([NSString stringWithFormat:@"%d", o + 1], NSMidX(q), NSMidY(q), 9, heard ? rgb(T.onText) : [self fg:a], 0);
    }
    text(@"OUT", outX, r.y, 9, [self fg:a]);
    text([self sceneNo] == 2 ? @"INKED BOXES" : @"LIGHT BOXES", outX - 12, r.y + 14, 7.5, [self fg:0.75 * a], -1, NO);
    text(@"ARE HEARD", outX - 12, r.y + 22, 7.5, [self fg:0.75 * a], -1, NO);
}
- (NSRect)drawRectOf:(const Row &)r { return NSMakeRect(r.x + 4, r.y - r.h / 2 + 6, 32 * 8, 16 * 4); }
// the GAME BOY wave: 32 steps of 0..15 as a column each. Press and drag in it to draw your own (it becomes YOUR OWN)
- (void)drawBox:(const Row &)r {
    const Theme &T = [self theme]; NSRect q = [self drawRectOf:r]; ChipUserWave w = [self shownWave];
    BOOL own = (int)std::lround([self get:kcWaveShape]) == kChipWaveOwn, off = [self wave] != 5 && !own;
    [rgb(T.track) setFill]; fill(NSInsetRect(q, -3, -3));
    [[self fg:0.35] setStroke]; NSBezierPath *f = [NSBezierPath bezierPathWithRect:NSInsetRect(q, -2.5, -2.5)]; f.lineWidth = 1; [f stroke];
    [[self fg:0.12] setFill]; fill(NSMakeRect(q.origin.x, NSMidY(q), q.size.width, 1));          // the middle line
    for (int k = 0; k < 32; k++) {
        CGFloat h = (w.v[k] + 1) * 4, x = q.origin.x + k * 8;
        [[self fg:(off ? 0.35 : 0.85)] setFill]; fill(NSMakeRect(x + 1, NSMaxY(q) - h, 6, h));
        [rgb(T.handle, off ? 0.5 : 1.0) setFill]; fill(NSMakeRect(x + 1, NSMaxY(q) - h, 6, 2));    // its top, brighter
    }
    text(own ? @"YOUR OWN WAVE: DRAG TO CHANGE IT" : @"DRAG IN HERE TO DRAW YOUR OWN WAVE", q.origin.x, NSMaxY(q) + 9, 8.5, [self fg:0.75], -1, NO);
}

// ---------------------------------------------------------------- 3D HANDS
- (void)blit:(uint32_t *)px into:(NSRect)q {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef dp = CGDataProviderCreateWithData(nullptr, px, (size_t)chiphands::PW * chiphands::PH * 4, nullptr);
    CGImageRef img = CGImageCreate(chiphands::PW, chiphands::PH, 8, 32, chiphands::PW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
    CGContextSaveGState(g); CGContextSetInterpolationQuality(g, kCGInterpolationNone);
    CGContextTranslateCTM(g, q.origin.x, NSMaxY(q)); CGContextScaleCTM(g, 1, -1);
    CGContextDrawImage(g, CGRectMake(0, 0, q.size.width, q.size.height), img);
    CGContextRestoreGState(g); CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
}
// a line of help lettered over a stage: its brightest step on a drop of its floor
- (void)caption:(NSString *)s x:(CGFloat)x y:(CGFloat)y scene:(int)scene align:(int)al {
    const chiphands::Pal &P = chiphands::kPals[scene];
    text(s, x + 1, y + 1, 8.5, rgb(P.bg), al); text(s, x, y, 8.5, rgb(P.ramp[4]), al);
}
- (void)stage:(const Row &)r {
    const int scene = [self sceneNo]; NSRect q = stageRect(r); chiphands::Pix c;
    if (r.kind == rkRoom) {
        c.px = _roomPx; BOOL orb = [self get:kcRoomOrbit] >= 0.5f;
        float x = [self get:kcRoomX] / 100, z = [self get:kcRoomFront] / 100, h = [self get:kcRoomHeight] / 100;
        float lx = _scope.count ? _scope.roomX : x, lz = _scope.count ? _scope.roomZ : z;
        chiphands::room(c, scene, x, z, h, orb, lx, lz);
    } else if (r.kind == rkLand) {
        c.px = _landPx; float pos = [self get:kcLandTravel] >= 0.5f && _scope.count ? _scope.landPos : [self get:kcLandPlace] / 100 * 11;
        chiphands::land(c, scene, pos, [self get:kcLandTilt] / 100);
    } else {
        c.px = _sculptPx; ChipSculpt h = [self sculptNow];
        float key[4] = {[self get:kcSculptDepth], [self get:kcSculptTilt], [self get:kcSculptSpin], (float)scene};
        if (memcmp(key, _sculptKey, sizeof key) || memcmp(&h, &_sculptShown, sizeof h)) {
            chiphands::sculpt(c, scene, h, key[0], key[1], key[2]); memcpy(_sculptKey, key, sizeof key); _sculptShown = h;
        }
    }
    [self blit:c.px into:q];
    [[self fg:0.35] setStroke]; NSBezierPath *f = [NSBezierPath bezierPathWithRect:NSInsetRect(q, -0.5, -0.5)]; f.lineWidth = 1; [f stroke];
    CGFloat x0 = q.origin.x + 6, y0 = q.origin.y + 9;
    if (r.kind == rkRoom) { [self caption:@"THE BALL IS THE SOUND, YOU ARE THE HEAD" x:x0 y:y0 scene:scene align:-1]; [self caption:@"DRAG IT ROUND YOU, SCROLL FOR HEIGHT" x:x0 y:y0 + 11 scene:scene align:-1]; }
    else if (r.kind == rkLand) { [self caption:(scene == 2 ? @"THE INKED PATH IS THE WAVE YOU HEAR" : @"THE BRIGHT PATH IS THE WAVE YOU HEAR") x:x0 y:y0 scene:scene align:-1]; [self caption:@"DRAG UP OR DOWN TO MOVE IT, SIDEWAYS TO TILT" x:x0 y:y0 + 11 scene:scene align:-1];
        [self caption:@"NEAR: SOFT SINE    FAR: BUZZ" x:NSMaxX(q) - 6 y:NSMaxY(q) - 9 scene:scene align:1]; }
    else { static NSString *const kHow[3] = {@"DRAG AT THE EDGE: PULL OUT, PUSH IN", @"RUB IT TO SMOOTH THE DENTS AWAY", @"DRAG TO ROLL THE BALL ROUND"};
        [self caption:(scene == 2 ? @"ITS INKED OUTLINE IS THE SOUND" : @"ITS BRIGHT OUTLINE IS THE SOUND") x:x0 y:y0 scene:scene align:-1]; [self caption:kHow[_tool] x:x0 y:y0 + 11 scene:scene align:-1]; }
}
// a row of buttons that are not one control: PLAY IT, the sculpt's HAND, START FROM
- (void)handsRow:(const Row &)r {
    const Theme &T = [self theme]; CGFloat x = r.x + kBarDX;
    static const char *kTools[3] = {"SHAPE", "SMOOTH", "TURN"}, *kStarts[4] = {"BALL", "SPIKES", "RIDGES", "LUMPS"};
    if (r.kind == rkUse) {
        BOOL on = [self wave] == r.param; NSRect q = NSMakeRect(x, r.y - 9, kSegW - 3, 18);
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:2 yRadius:2];
        [(on ? rgb(T.on) : rgb(T.off, T.offA)) setFill]; [b fill];
        if (!on) { [[self fg:0.35] setStroke]; b.lineWidth = 1; [b stroke]; }
        else { [rgb(T.onText) setFill]; NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:NSMakePoint(x + 8, r.y - 5)]; [t lineToPoint:NSMakePoint(x + 15, r.y)]; [t lineToPoint:NSMakePoint(x + 8, r.y + 5)]; [t closePath]; [t fill]; }
        NSString *s = on ? @"PLAYING IT NOW" : (r.param == 6 ? @"PLAY THE LAND" : @"PLAY THE BALL");
        text(s, NSMidX(q) + (on ? 6 : 0), r.y, 9, on ? rgb(T.onText) : [self fg:0.9], 0);
        return;
    }
    const int n = r.kind == rkTool ? 3 : 4, cur = r.kind == rkTool ? _tool : -1; CGFloat w = kSegW / n;
    for (int i = 0; i < n; i++) {
        BOOL on = i == cur; NSRect q = NSMakeRect(x + i * w, r.y - 9, w - 3, 18);
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:q xRadius:2 yRadius:2];
        [(on ? rgb(T.on) : rgb(T.off, T.offA)) setFill]; [b fill];
        if (!on) { [[self fg:0.3] setStroke]; b.lineWidth = 1; [b stroke]; }
        text(@(r.kind == rkTool ? kTools[i] : kStarts[i]), NSMidX(q), r.y, 8.5, on ? rgb(T.onText) : [self fg:0.85], 0);
    }
}
- (NSPoint)stagePt:(NSPoint)p of:(int)kind { NSRect q = stageRect(*rowOf(kind, true)); return NSMakePoint((p.x - q.origin.x) / 2, (p.y - q.origin.y) / 2); }
- (void)hold {                                            // hold a note while a 3D drag moves, so you hear it change
    if (!_audition) return;
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    _auditionNote = 60; ++_auditionSerial; MusicDeviceMIDIEvent(_au, 0x90, 60, 100, 0); _holding = YES;
}
- (void)roomTo:(NSPoint)p {
    NSPoint s = [self stagePt:p of:rkRoom]; float x, z;
    if (chiphands::roomCam().onPlane(s.x, s.y, [self get:kcRoomHeight] / 100, x, z)) { [self set:kcRoomX to:x * 100]; [self set:kcRoomFront to:z * 100]; }
}
// the land row under a stage height: where the middle of each ridge is drawn, read backwards
- (float)landRowAt:(CGFloat)sy {
    chiphands::Cam cam = chiphands::landCam(); float ys[12];
    for (int r = 0; r < 12; r++) { float x, d; cam.proj(chiphands::landPoint(15.5f, r, 7.5f), x, ys[r], d); }
    if (sy >= ys[0]) return 0; if (sy <= ys[11]) return 11;
    for (int r = 0; r < 11; r++) if (sy <= ys[r] && sy >= ys[r + 1]) return r + (ys[r] - sy) / std::max(1e-3f, ys[r] - ys[r + 1]);
    return 0;
}
- (void)sculptTo:(NSPoint)p first:(BOOL)first {
    NSPoint s = [self stagePt:p of:rkSculpt]; double th, rho; chiphands::sculptPolar(s.x, s.y, th, rho);
    if (rho > 2.0) return;
    ChipSculpt h = [self sculptNow]; float dp = [self get:kcSculptDepth], tl = [self get:kcSculptTilt], sp = [self get:kcSculptSpin];
    double from = first ? th : _lastTheta, d = std::remainder(th - from, 2 * M_PI); int n = std::max(1, (int)std::ceil(std::fabs(d) / 0.08));
    for (int k = 1; k <= n; k++) chiphands::sculptPull(h, dp, tl, sp, from + d * k / n, rho, _tool == toolSmooth);
    _lastTheta = th; [self setSculpt:h]; [self setNeedsDisplayInRect:stageRect(*rowOf(rkSculpt, true))];
}
- (BOOL)handsDown:(NSPoint)p event:(NSEvent *)e {          // a press on a stage or on the picture: YES if it was taken
    _from = p;
    if (p.y < kSceneH) {                                  // GRAB THE PICTURE
        if (e.clickCount == 2) { for (int k : {kcGrabTone, kcGrabBright, kcGrabSpace}) [self change:k to:0]; return YES; }
        _stage = stGrab; _fromA = [self get:kcGrabTone]; _fromB = [self get:kcGrabBright];
        [self gesture:kcGrabTone begin:YES]; [self gesture:kcGrabBright begin:YES]; [self hold]; [self setNeedsDisplay:YES]; return YES;
    }
    if (!_hands) return NO;
    if (NSPointInRect(p, stageRect(*rowOf(rkRoom, true)))) {
        _stage = stRoom; [self gesture:kcRoomX begin:YES]; [self gesture:kcRoomFront begin:YES]; [self roomTo:p]; [self hold]; return YES;
    }
    if (NSPointInRect(p, stageRect(*rowOf(rkLand, true)))) {
        _stage = stLand; _fromB = [self get:kcLandTilt]; [self gesture:kcLandPlace begin:YES]; [self gesture:kcLandTilt begin:YES];
        if ([self wave] != 6) [self change:kcWave to:6];
        [self set:kcLandPlace to:[self landRowAt:[self stagePt:p of:rkLand].y] / 11 * 100]; [self hold]; return YES;
    }
    if (NSPointInRect(p, stageRect(*rowOf(rkSculpt, true)))) {
        _stage = stSculpt; if ([self wave] != 7) [self change:kcWave to:7];
        if (_tool == toolTurn) { _fromA = [self get:kcSculptSpin]; _fromB = [self get:kcSculptTilt]; [self gesture:kcSculptSpin begin:YES]; [self gesture:kcSculptTilt begin:YES]; }
        else [self sculptTo:p first:YES];
        [self hold]; return YES;
    }
    return NO;
}
- (void)handsDrag:(NSPoint)p {
    CGFloat dx = p.x - _from.x, dy = p.y - _from.y;
    if (_stage == stCloud) { [self set:kcShape to:_fromA + dx / 3]; [self set:kcShapeBend to:_fromB - dy / 2]; return; }     // the cloud: 900 px across = every shape, 200 px up = full bend
    if (_stage == stGrab) { [self set:kcGrabTone to:_fromA + dx / (W / 2 - 80) * 100]; [self set:kcGrabBright to:_fromB - dy / (kSceneH / 2 - 34) * 100]; }
    else if (_stage == stRoom) [self roomTo:p];
    else if (_stage == stLand) { [self set:kcLandPlace to:[self landRowAt:[self stagePt:p of:rkLand].y] / 11 * 100]; [self set:kcLandTilt to:_fromB + dx * 0.6f]; }
    else if (_stage == stSculpt) {
        if (_tool == toolTurn) { float sp = std::fmod(_fromA + dx * 1.2f, 360.0f); if (sp < 0) sp += 360; [self set:kcSculptSpin to:sp]; [self set:kcSculptTilt to:_fromB - dy * 0.8f]; }
        else [self sculptTo:p first:NO];
    }
}
- (void)handsUp {
    if (_stage == stCloud) { [self gesture:kcShape begin:NO]; [self gesture:kcShapeBend begin:NO]; }
    if (_stage == stGrab) { [self gesture:kcGrabTone begin:NO]; [self gesture:kcGrabBright begin:NO]; }
    else if (_stage == stRoom) { [self gesture:kcRoomX begin:NO]; [self gesture:kcRoomFront begin:NO]; }
    else if (_stage == stLand) { [self gesture:kcLandPlace begin:NO]; [self gesture:kcLandTilt begin:NO]; }
    else if (_stage == stSculpt && _tool == toolTurn) { [self gesture:kcSculptSpin begin:NO]; [self gesture:kcSculptTilt begin:NO]; }
    _stage = stNone;
    if (_holding) { _holding = NO; [self release:_auditionSerial]; }
    [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- mouse
- (const Row *)rowAt:(NSPoint)p {
    for (const Row &r : [self rowsNow]) {
        if (r.kind == rkHeader || r.kind == rkAlgo || r.kind == rkDraw || r.kind == rkRoom || r.kind == rkLand || r.kind == rkSculpt || std::fabs(p.y - r.y) > kRowH / 2 - 1) continue;
        if (p.x >= r.x + kBarDX - 6 && p.x <= r.x + kBarDX + (r.kind == rkSlider ? kBarW : (r.kind == rkToggle ? 74 : kSegW)) + 6) return &r;
    }
    return nullptr;
}
- (int)presetAt:(NSPoint)p {
    for (const Cell &c : cells(_page)) if (p.x >= c.x && p.x < c.x + kPresetW - 6 && p.y >= c.y && p.y < c.y + kPresetH - 3) return c.preset;
    return -1;
}
- (BOOL)drawAt:(NSPoint)p first:(BOOL)first {
    const Row *r = rowOf(rkDraw); NSRect q = [self drawRectOf:*r];
    if (first && !NSPointInRect(p, NSInsetRect(q, -3, -3))) return NO;
    int col = std::max(0, std::min(31, (int)((p.x - q.origin.x) / 8))), lv = std::max(0, std::min(15, (int)std::floor((NSMaxY(q) - p.y) / 4)));
    ChipUserWave w = [self shownWave];
    if (first && (int)std::lround([self get:kcWaveShape]) != kChipWaveOwn) {      // start from the shape you were looking at
        [self change:kcWaveShape to:kChipWaveOwn];
    }
    if (first && [self wave] != 5) [self change:kcWave to:5];
    int from = first || _drawLast < 0 ? col : _drawLast;
    for (int k = std::min(from, col); k <= std::max(from, col); k++) {           // fill the columns a fast drag skipped
        float t = from == col ? 1 : (float)(k - from) / (col - from); int a = w.v[from], b = lv;
        w.v[k] = (unsigned char)(k == col ? lv : std::lround(a + (b - a) * t));
    }
    _drawLast = col;
    AudioUnitSetProperty(_au, kChipProperty_UserWave, kAudioUnitScope_Global, 0, &w, sizeof w);
    [self setNeedsDisplay:YES];
    return YES;
}
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_menu == 0) { if ([self mainDown:p event:e]) return; }
    else if (_menu == 2) { [self drumsDown:p event:e]; return; }
    else if (_menu == 3) { if ([self yourDown:p event:e]) return; }
    else {
    if (NSPointInRect(p, kBackBtn)) { _menu = 0; [self setNeedsDisplay:YES]; return; }
    if (NSPointInRect(p, kSideBtn)) { _menu = 2; [self setNeedsDisplay:YES]; return; }
    if (std::fabs(p.y - kPageY) <= 10 && p.x >= kPageX && p.x < kPageX + kNumPages * kPageW) { _page = (int)((p.x - kPageX) / kPageW); [self setNeedsDisplay:YES]; return; }
    int pr = [self presetAt:p];
    if (pr >= 0) { [self loadPreset:pr]; return; }
    if (std::fabs(p.y - kAudY) <= 11 && p.x >= kAudX && p.x <= kAudX + 250) { _audition = !_audition; if (!_audition) [self release:_auditionSerial]; [self setNeedsDisplay:YES]; return; }
    if (std::fabs(p.y - kAudY) <= 11 && p.x >= kModeX && p.x < kModeX + 2 * kModeW) { _hands = p.x >= kModeX + kModeW; [self setNeedsDisplay:YES]; return; }
    if ([self handsDown:p event:e]) return;
    _drawLast = -1;
    if (!_hands && [self drawAt:p first:YES]) {                    // drawing a wave: hold a note while you draw, so you hear it change
        _drawing = YES;
        if (_audition) { if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0); _auditionNote = 60; ++_auditionSerial; MusicDeviceMIDIEvent(_au, 0x90, 60, 100, 0); }
        return;
    }
    }
    const Row *r = [self rowAt:p];
    if (!r) return;
    if (r->kind == rkUse) { if ([self wave] != r->param) [self change:kcWave to:r->param]; return; }
    if (r->kind == rkTool) { _tool = std::max(0, std::min(2, (int)((p.x - r->x - kBarDX) / (kSegW / 3)))); [self setNeedsDisplay:YES]; return; }
    if (r->kind == rkStart) {
        int i = std::max(0, std::min(3, (int)((p.x - r->x - kBarDX) / (kSegW / 4)))); ChipSculpt h; chipSculptStart(i, h); [self setSculpt:h];
        if ([self wave] != 7) [self change:kcWave to:7];
        if (_audition) { [self hold]; __weak VIEW_CLASS *weak = self; int serial = _auditionSerial;
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 700 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ VIEW_CLASS *me = weak; if (me) [me release:serial]; }); _holding = NO; }
        [self setNeedsDisplay:YES]; return;
    }
    const ChipParamSpec &s = kChipParams[r->param];
    CGFloat x = r->x + kBarDX;
    if (r->kind == rkSlider) {
        if (e.clickCount == 2) { [self change:r->param to:s.def]; return; }
        _drag = r->param; _lastX = p.x; [self gesture:_drag begin:YES];
        if (!(e.modifierFlags & NSEventModifierFlagShift)) [self set:_drag to:[self valueAt:(p.x - x - 2) / (kBarW - 4) of:_drag]];
        [self setNeedsDisplay:YES];
    } else if (r->kind == rkChip) {
        int i = 0, wave = [self wave]; for (int k = 0; k < 4; k++) { CGFloat x0, w; chipSpan(k, x0, w); if (p.x >= x + x0) i = k; }
        if (i == 0 && wave > 3) [self change:kcWave to:0]; else if (i == 1) [self change:kcWave to:4]; else if (i == 2) [self change:kcWave to:5];
        else if (i == 3) { if (wave != 6 && wave != 7) [self change:kcWave to:6]; _hands = YES; [self setNeedsDisplay:YES]; }
    } else if (r->kind == rkSeg) {
        int n = r->param == kcWave ? 4 : (int)s.max + 1, i = (int)std::floor((p.x - x) / (kSegW / n));
        if (i >= 0 && i < n) [self change:r->param to:i];
    } else if (r->kind == rkToggle) {
        [self change:r->param to:[self get:r->param] >= 0.5f ? 0 : 1];
    } else {
        int cur = (int)std::lround([self get:r->param]), n = (int)s.max + 1;
        [self change:r->param to:(cur + (p.x < x + kSegW / 2 ? n - 1 : 1)) % n];
    }
}
- (void)mouseDragged:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_drawing) { [self drawAt:p first:NO]; return; }
    if (_stage != stNone) { [self handsDrag:p]; return; }
    if (_drag < 0) return;
    CGFloat x = 0; for (const Row &r : [self rowsNow]) if (r.kind == rkSlider && r.param == _drag) x = r.x + kBarDX;
    if (e.modifierFlags & NSEventModifierFlagShift) [self set:_drag to:[self valueAt:[self norm:_drag] + (p.x - _lastX) / (kBarW - 4) / 8 of:_drag]];
    else [self set:_drag to:[self valueAt:(p.x - x - 2) / (kBarW - 4) of:_drag]];
    _lastX = p.x;
}
- (void)mouseUp:(NSEvent *)e {
    if (_drawing) { _drawing = NO; _drawLast = -1; [self release:_auditionSerial]; return; }
    if (_stage != stNone) { [self handsUp]; return; }
    if (_drag >= 0) { [self gesture:_drag begin:NO]; _drag = -1; [self setNeedsDisplay:YES]; }
}
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    const CGFloat step = e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01);
    if (_menu == 0) { if (NSPointInRect(p, kCloudHit)) { if ([self wave] != 8) [self change:kcWave to:8]; [self set:kcShapeSync to:[self get:kcShapeSync] + step * 100]; } else { const Row *r = [self rowAt:p]; if (r && r->kind == rkSlider) [self set:r->param to:[self valueAt:[self norm:r->param] + step of:r->param]]; } return; }   // the cloud: sync
    if (p.y < kSceneH) { [self set:kcGrabSpace to:[self get:kcGrabSpace] + step * 100]; return; }                       // the picture: space
    if (_hands && _menu == 1 && NSPointInRect(p, stageRect(*rowOf(rkRoom, true)))) { [self set:kcRoomHeight to:[self get:kcRoomHeight] + step * 200]; return; }   // the room: height
    const Row *r = [self rowAt:p];
    if (!r || r->kind != rkSlider) return;
    [self set:r->param to:[self valueAt:[self norm:r->param] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01) of:r->param]];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Chip"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end

static void chipViewsAUGone(void *u) {   // ChipAU's destructor (frost::live::gone): its windows stop their timers and stop calling it
    void (^stop)(void) = ^{ for (VIEW_CLASS *v in chipLiveViews().allObjects) [v auGone:(AudioUnit)u]; };
    if ([NSThread isMainThread]) stop(); else dispatch_async(dispatch_get_main_queue(), stop);
}
