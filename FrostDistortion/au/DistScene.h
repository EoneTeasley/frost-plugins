// Frost Distortion's window: the owner's pick (2026-11-20) is a CLAYMATION Frost on a little clay set that goes from
// a calm rainbow meadow to hell as DRIVE turns up, SPLIT: the calm Frost on the left fades with CLEAN, the wrecked one
// on the right with DISTORTED. Under it a live WAVEFORM strip with a CLIP light and an output meter (his ask the same
// day: "a better way to show clip and clean"), then the panel: STARTING POINTS, the twelve mode pads, the five big
// knobs and the three shape knobs.
// The set is three painted stages (art/stage-calm.png, stage-hot.png, stage-hell.png, Meshy GPT Image 2 from his
// character sheet); DRIVE blends calm -> hot -> hell, and everything else is done to the picture live, the way the
// sound is treated:
//   MODE        SOFT blurs, TUBE glows, TAPE wobbles side to side, GLUE pulls everything closer together; CLIP cuts the
//               top and bottom off, FUZZ fills it with grain, DIODE burns the highlights out flat, FLIP folds it over,
//               FOLD folds it into mirrored strips; BITS takes colours away, RATE makes big pixels, CRUSH does both.
//   TONE        dark = a dimmer, shadowed picture; bright = a punchier, brighter one.
//   BIAS        the wrecked picture leans over (lopsided).
//   CLEAN LOWS  the ground under the wrecked Frost stays calm (the low end stays clean).
//   HIGH CUT    the wrecked picture goes soft (the fizz taken off).
//   DISTORTED and CLEAN fade the two pictures in and out; the live sound shakes the wrecked one (still in silence).
// Colour-blind rule: no state is told by hue alone. The selected mode is a cream pad with a thick white frame and dark
// lettering; in the waveform the sound before is a thin DASHED line and after is a thick SOLID one; the CLIP light
// changes shape (a burst) and its word goes bold when lit.
#pragma once
#import <Cocoa/Cocoa.h>
#include <cmath>
#include <algorithm>
#include <vector>
#include <cstdint>
#include <cstring>
#include "../src/frost_distortion.hpp"

namespace fdscene {

// mode numbers are the plugin's saved MODE values (fd_params.h); kSlot puts them on the pads in the panel's order
enum Mode { kSoft, kTube, kTape, kClip, kFuzz, kFlip, kBits, kRate, kGlue, kDiode, kFold, kCrush, kModeCount };
static const char *kModeName[kModeCount] = {"SOFT", "TUBE", "TAPE", "CLIP", "FUZZ", "FLIP", "BITS", "RATE",
                                            "GLUE", "DIODE", "FOLD", "CRUSH"};
static const char *kModeHint[kModeCount] = {"round", "valve glow", "old tape", "flat top", "buzzy", "octave up",
                                            "crunchy", "blocky", "gentle", "one-sided", "synthy", "bits+rate"};
static const int kSlot[kModeCount] = {kSoft, kTube, kTape, kGlue, kClip, kFuzz, kDiode, kFlip, kFold, kBits, kRate, kCrush};
static const int kGroupFirst[3] = {0, 4, 9}, kGroupLast[3] = {3, 8, 11};
static const char *kGroupName[3] = {"WARM", "HARD", "LO-FI"};
enum Knob { kKDrive, kKTone, kKWet, kKDry, kKOut, kKnobCount };
static const char *kKnobName[kKnobCount] = {"DRIVE", "TONE", "DISTORTED", "CLEAN", "OUTPUT"};
static const char *kKnobHint[kKnobCount] = {"how wrecked", "dark - bright", "the wrecked sound", "the clean sound", "final volume"};
enum Small { kSBias, kSLows, kSHigh, kSmallCount };
static const char *kSmallName[kSmallCount] = {"BIAS", "CLEAN LOWS", "HIGH CUT"};
static const char *kSmallHint[kSmallCount] = {"lopsided", "bass stays clean", "tames fizz"};

struct State {
    float drive = 0.4f, tone = 0.5f, wet = 1.0f, dry = 0.0f, out = 0.5f;   // 0..1 (out 0.5 = 0 dB)
    float bias = 0, lows = 0, highCut = 0;                                    // 0..1
    int mode = kSoft;
    bool autoLevel = true;
    float level = 0.5f;   // live output loudness 0..1
    float t = 0;          // seconds
    const char *preset = "FROST DEFAULT";   // the starting point these settings are, or "YOUR OWN"
    // the waveform strip (null = silence): n samples of the sound before (clean, as heard) and after
    const float *scClean = nullptr, *scOut = nullptr; int scN = 0;
    float scGain = 1;     // waveform zoom (the window follows the level so quiet tracks still show)
    float peakDb = -120;  // output peak, dBFS
    float clipLit = 0;    // 0..1: the CLIP light (1 = just clipped)
};

struct Pictures { CGImageRef calm = nullptr, hot = nullptr, hell = nullptr; };

constexpr float kW = 780, kSceneH = 400, kSeam = 260, kScopeY = 400, kScopeH = 88, kPanelY = 488, kH = 830;

struct RGB { float r, g, b; };
inline RGB hex(unsigned h) { return {((h >> 16) & 255) / 255.f, ((h >> 8) & 255) / 255.f, (h & 255) / 255.f}; }
inline void fill(CGContextRef c, RGB k, float a = 1) { CGContextSetRGBFillColor(c, k.r, k.g, k.b, a); }
inline void stroke(CGContextRef c, RGB k, float w, float a = 1) { CGContextSetRGBStrokeColor(c, k.r, k.g, k.b, a); CGContextSetLineWidth(c, w); }
inline float clamp01(float x) { return std::min(1.f, std::max(0.f, x)); }
inline float smooth(float a, float b, float x) { float t = clamp01((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline float hash(float x) { float s = std::sin(x * 127.1f) * 43758.5453f; return s - std::floor(s); }
inline void ellipse(CGContextRef c, float cx, float cy, float rx, float ry) { CGContextAddEllipseInRect(c, CGRectMake(cx - rx, cy - ry, rx * 2, ry * 2)); }
inline void roundRect(CGContextRef c, CGRect r, float rad) { CGPathRef p = CGPathCreateWithRoundedRect(r, rad, rad, nullptr); CGContextAddPath(c, p); CGPathRelease(p); }

// ---------- lettering: light fill over a heavy dark outline and a hard drop ----------
inline void ink(CGContextRef c, const char *s, float x, float y, float size, int align = 0, RGB fillc = {1, 0.97f, 0.9f},
                RGB inkc = {0.09f, 0.05f, 0.03f}, bool outline = true) {
    NSGraphicsContext *g = [NSGraphicsContext graphicsContextWithCGContext:c flipped:YES];
    [NSGraphicsContext saveGraphicsState]; [NSGraphicsContext setCurrentContext:g];
    NSFont *f = [NSFont fontWithName:@"AvenirNext-Heavy" size:size] ?: [NSFont boldSystemFontOfSize:size];
    NSString *str = @(s);
    NSSize sz = [str sizeWithAttributes:@{NSFontAttributeName: f}];
    float px = align == 0 ? x : align == 1 ? x - sz.width / 2 : x - sz.width;
    NSColor *ic = [NSColor colorWithDeviceRed:inkc.r green:inkc.g blue:inkc.b alpha:1];
    NSColor *fc = [NSColor colorWithDeviceRed:fillc.r green:fillc.g blue:fillc.b alpha:1];
    if (outline) {
        [str drawAtPoint:NSMakePoint(px + size * 0.06f, y + size * 0.08f) withAttributes:@{NSFontAttributeName: f, NSForegroundColorAttributeName: ic}];
        [str drawAtPoint:NSMakePoint(px, y) withAttributes:@{NSFontAttributeName: f, NSStrokeColorAttributeName: ic, NSStrokeWidthAttributeName: @20}];
    }
    [str drawAtPoint:NSMakePoint(px, y) withAttributes:@{NSFontAttributeName: f, NSForegroundColorAttributeName: fc}];
    [NSGraphicsContext restoreGraphicsState];
}

// ---------- pixel buffer (RGBA premultiplied, opaque here; row 0 is the TOP of the picture) ----------
struct Buf {
    int w = 0, h = 0; size_t bpr = 0; uint8_t *p = nullptr; CGContextRef ctx = nullptr;
    void make(int W, int H) {
        if (ctx && W == w && H == h) return;
        if (ctx) CGContextRelease(ctx);
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        ctx = CGBitmapContextCreate(nullptr, W, H, 8, 0, cs, kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(cs);
        w = W; h = H; bpr = CGBitmapContextGetBytesPerRow(ctx); p = (uint8_t *)CGBitmapContextGetData(ctx);
    }
    Buf() = default; Buf(const Buf &) = delete; Buf &operator=(const Buf &) = delete;
    ~Buf() { if (ctx) CGContextRelease(ctx); }
    uint8_t *at(int x, int y) { return p + (size_t)y * bpr + (size_t)x * 4; }
};

// draw a stage picture to cover (w x h) of a y-up context, centred, shifted by (dx, dy) and scaled by s
inline void cover(CGContextRef c, CGImageRef img, float w, float h, float dx, float dy, float s, float alpha) {
    if (!img || alpha <= 0) return;
    float iw = CGImageGetWidth(img), ih = CGImageGetHeight(img), k = std::max(w / iw, h / ih) * s;
    CGContextSaveGState(c); CGContextSetAlpha(c, alpha); CGContextSetInterpolationQuality(c, kCGInterpolationMedium);
    CGContextDrawImage(c, CGRectMake((w - iw * k) / 2 + dx, (h - ih * k) / 2 - dy, iw * k, ih * k), img);
    CGContextRestoreGState(c);
}

// separable box blur of the RGB channels, radius r px
inline void boxBlur(Buf &b, int r) {
    if (r < 1) return;
    std::vector<uint8_t> tmp((size_t)b.w * b.h * 4);
    int win = 2 * r + 1;
    for (int y = 0; y < b.h; y++) { int s[3] = {0, 0, 0};
        for (int x = -r; x <= r; x++) { uint8_t *q = b.at(std::clamp(x, 0, b.w - 1), y); for (int k = 0; k < 3; k++) s[k] += q[k]; }
        for (int x = 0; x < b.w; x++) { uint8_t *o = &tmp[((size_t)y * b.w + x) * 4]; for (int k = 0; k < 3; k++) o[k] = (uint8_t)(s[k] / win);
            uint8_t *a = b.at(std::min(x + r + 1, b.w - 1), y), *z = b.at(std::max(x - r, 0), y); for (int k = 0; k < 3; k++) s[k] += a[k] - z[k]; } }
    for (int x = 0; x < b.w; x++) { int s[3] = {0, 0, 0};
        for (int y = -r; y <= r; y++) { uint8_t *q = &tmp[((size_t)std::clamp(y, 0, b.h - 1) * b.w + x) * 4]; for (int k = 0; k < 3; k++) s[k] += q[k]; }
        for (int y = 0; y < b.h; y++) { uint8_t *o = b.at(x, y); for (int k = 0; k < 3; k++) o[k] = (uint8_t)(s[k] / win);
            uint8_t *a = &tmp[((size_t)std::min(y + r + 1, b.h - 1) * b.w + x) * 4], *z = &tmp[((size_t)std::max(y - r, 0) * b.w + x) * 4];
            for (int k = 0; k < 3; k++) s[k] += a[k] - z[k]; } }
}
inline void pixelate(Buf &b, int blk) {
    if (blk < 2) return;
    for (int y = 0; y < b.h; y += blk) for (int x = 0; x < b.w; x += blk) {
        uint8_t v[4]; memcpy(v, b.at(std::min(b.w - 1, x + blk / 2), std::min(b.h - 1, y + blk / 2)), 4);
        for (int yy = y; yy < std::min(b.h, y + blk); yy++) for (int xx = x; xx < std::min(b.w, x + blk); xx++) memcpy(b.at(xx, yy), v, 4); }
}
inline void posterize(Buf &b, int lv) {
    for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) { uint8_t *q = b.at(x, y);
        for (int c = 0; c < 3; c++) q[c] = (uint8_t)(roundf(q[c] / 255.f * (lv - 1)) / (lv - 1) * 255); }
}

// the wrecked picture: stages blended by drive, leaned by BIAS, shaken by the sound, then treated by the mode, the
// shape knobs and the tone
inline void wreck(Buf &b, const Pictures &P, const State &s, float px) {
    float d = s.drive, W = b.w, H = b.h;
    fill(b.ctx, hex(0x000000)); CGContextFillRect(b.ctx, CGRectMake(0, 0, W, H));
    float sh = d * d * 12 * s.level * px;   // shake grows with drive and with how loud it is right now; still in silence
    float dx = sh * sinf(s.t * 53.f), dy = sh * cosf(s.t * 41.f), sc = 1.0f + (sh > 0 ? 0.03f : 0) + 0.12f * s.bias;
    CGContextSaveGState(b.ctx);
    if (s.bias > 0.005f) {   // BIAS: the picture leans (a shear about its middle)
        CGContextTranslateCTM(b.ctx, W / 2, H / 2); CGContextConcatCTM(b.ctx, CGAffineTransformMake(1, 0, -0.22f * s.bias, 1, 0, 0));
        CGContextTranslateCTM(b.ctx, -W / 2, -H / 2);
    }
    cover(b.ctx, P.calm, W, H, dx, dy, sc, 1);
    cover(b.ctx, P.hot, W, H, dx, dy, sc, smooth(0.0f, 0.5f, d));
    cover(b.ctx, P.hell, W, H, dx, dy, sc, smooth(0.5f, 1.0f, d));
    CGContextRestoreGState(b.ctx);
    CGContextFlush(b.ctx);
    int w = b.w, h = b.h;
    switch (s.mode) {
        case kSoft: boxBlur(b, (int)roundf((0.5f + 4.5f * d) * px)); break;
        case kTube: {   // brights bloom outward, edges darken
            Buf glow; glow.make(w, h); memcpy(glow.p, b.p, b.bpr * h);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t *q = glow.at(x, y); float l = (q[0] + q[1] + q[2]) / 765.f;
                float k = smooth(0.55f, 0.9f, l); for (int c = 0; c < 3; c++) q[c] = (uint8_t)(q[c] * k); }
            boxBlur(glow, (int)((3 + 10 * d) * px)); boxBlur(glow, (int)((3 + 10 * d) * px));
            float amt = 0.4f + 1.2f * d;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t *q = b.at(x, y), *g = glow.at(x, y);
                float vx = (x - w * 0.5f) / (w * 0.5f), vy = (y - h * 0.5f) / (h * 0.5f), vig = 1 - 0.35f * d * (vx * vx + vy * vy);
                for (int c = 0; c < 3; c++) q[c] = (uint8_t)std::min(255.f, (q[c] + g[c] * amt) * vig); }
            break; }
        case kTape: {   // rows slide side to side (wow and flutter)
            std::vector<uint8_t> row((size_t)w * 4);
            float A = (1 + 9 * d) * px;
            for (int y = 0; y < h; y++) { int sft = (int)roundf(A * sinf(y * 0.035f / px + s.t * 3.f) + 0.4f * A * sinf(y * 0.21f / px - s.t * 11.f));
                memcpy(row.data(), b.at(0, y), (size_t)w * 4);
                for (int x = 0; x < w; x++) memcpy(b.at(x, y), &row[(size_t)std::clamp(x - sft, 0, w - 1) * 4], 4); }
            break; }
        case kGlue: {   // everything pulled closer together: less contrast, a soft warm lift
            float k = 1 - 0.45f * d;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t *q = b.at(x, y);
                for (int c = 0; c < 3; c++) q[c] = (uint8_t)(clamp01((q[c] / 255.f - 0.5f) * k + 0.5f + 0.06f * d) * 255); }
            boxBlur(b, (int)roundf(1.0f * px));
            break; }
        case kClip: {   // the picture is cut flat at the top and the bottom
            int bar = (int)(h * 0.5f * 0.6f * d);
            for (int y = 0; y < h; y++) if (y < bar || y >= h - bar) { memset(b.at(0, y), 0, (size_t)w * 4); for (int x = 0; x < w; x++) b.at(x, y)[3] = 255; }
            int lw = (int)(2 * px);
            for (int k = 0; k < lw; k++) { int ys[2] = {bar + k, h - bar - 1 - k};
                for (int y : ys) if (y >= 0 && y < h) for (int x = 0; x < w; x++) { uint8_t *q = b.at(x, y); q[0] = 245; q[1] = 236; q[2] = 220; } }
            break; }
        case kFuzz: {   // grain that sizzles
            uint32_t seed = (uint32_t)(s.t * 997) * 2654435761u + 1;
            float A = 30 + 110 * d;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { seed = seed * 1664525u + 1013904223u;
                float n = ((seed >> 8) & 0xFFFF) / 65535.f - 0.5f; uint8_t *q = b.at(x, y);
                for (int c = 0; c < 3; c++) q[c] = (uint8_t)std::clamp(q[c] + n * A, 0.f, 255.f); }
            break; }
        case kDiode: {  // the highlights burn out flat (only the top is cut: lopsided)
            float thr = 0.95f - 0.55f * d;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t *q = b.at(x, y); float l = (q[0] + q[1] + q[2]) / 765.f;
                if (l > thr) { q[0] = 250; q[1] = 244; q[2] = 228; } }
            break; }
        case kFlip: {   // folds over: the bottom half mirrored up over the top
            float k = smooth(0.0f, 1.0f, d) * 0.85f;
            for (int y = 0; y < h / 2; y++) { uint8_t *dst = b.at(0, y), *src = b.at(0, h - 1 - y);
                for (int x = 0; x < w * 4; x++) dst[x] = (uint8_t)(dst[x] * (1 - k) + src[x] * k); }
            break; }
        case kFold: {   // folded into mirrored strips: more folds as DRIVE goes up
            float n = 1 + 5 * d * d;
            std::vector<uint8_t> row((size_t)w * 4);
            for (int y = 0; y < h; y++) { memcpy(row.data(), b.at(0, y), (size_t)w * 4);
                for (int x = 0; x < w; x++) { float u = fmodf((x + 0.5f) / w * n, 2.f), f = u < 1 ? u : 2 - u;
                    memcpy(b.at(x, y), &row[(size_t)std::clamp((int)(f * w), 0, w - 1) * 4], 4); } }
            break; }
        case kBits: posterize(b, std::max(2, (int)roundf(24 * powf(1 - d, 2.0f) + 2))); break;   // fewer colour steps
        case kRate: pixelate(b, std::max(1, (int)((1 + 24 * d * d) * px))); break;            // big pixels
        case kCrush: pixelate(b, std::max(1, (int)((1 + 14 * d * d) * px))); posterize(b, std::max(3, (int)roundf(20 * powf(1 - d, 2.0f) + 3))); break;
    }
    // HIGH CUT: the fizz taken off - the wrecked picture goes soft
    if (s.highCut > 0.01f) boxBlur(b, (int)roundf((0.5f + 4.5f * s.highCut) * px));
    // TONE: dark = dimmer with shadowed edges; bright = punchier contrast and lifted highlights
    float tn = s.tone - 0.5f;
    if (fabsf(tn) > 0.01f) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t *q = b.at(x, y);
        float vx = (x - w * 0.5f) / (w * 0.5f), vy = (y - h * 0.5f) / (h * 0.5f), r2 = vx * vx + vy * vy;
        for (int c = 0; c < 3; c++) { float v = q[c] / 255.f;
            v = tn < 0 ? v * (1 + tn * 1.1f) * (1 + tn * 0.9f * r2) : (v - 0.5f) * (1 + tn * 1.4f) + 0.5f + tn * 0.12f;
            q[c] = (uint8_t)(clamp01(v) * 255); } }
    // CLEAN LOWS: the ground under the wrecked Frost stays calm - the calm picture comes back up from the bottom,
    // up to 30 % of the height, behind a soft edge with a dashed cream seam
    if (s.lows > 0.01f && P.calm) {
        static Buf calm; static CGImageRef calmFor = nullptr;   // the calm picture at this size, made once (main thread only)
        if (calmFor != P.calm || calm.w != w || calm.h != h) {
            calm.make(w, h); fill(calm.ctx, hex(0)); CGContextFillRect(calm.ctx, CGRectMake(0, 0, w, h));
            cover(calm.ctx, P.calm, w, h, 0, 0, 1, 1); CGContextFlush(calm.ctx); calmFor = P.calm;
        }
        float band = 0.30f * h * s.lows, feather = 10 * px;
        for (int y = 0; y < h; y++) { float a = smooth(h - band - feather, h - band + feather, (float)y); if (a <= 0) continue;
            uint8_t *q = b.at(0, y), *c0 = calm.at(0, y);
            for (int x = 0; x < w * 4; x++) q[x] = (uint8_t)(q[x] * (1 - a) + c0[x] * a); }
        int ly = (int)(h - band), step = std::max(1, (int)(6 * px));
        if (ly > 0 && ly < h) for (int k = 0; k < (int)(2 * px) && ly + k < h; k++)
            for (int x = 0; x < w; x++) { uint8_t *q = b.at(x, ly + k); if ((x / step) % 2 == 0) { q[0] = 245; q[1] = 236; q[2] = 220; } }
    }
}

// ---------- layout ----------
struct Layout {
    static CGRect modeButton(int slot) {   // slot 0..11, the panel's order (kSlot): groups of 4, 5 and 3
        float bw = 55, gap = 4, ggap = 12;
        float x = 30 + slot * (bw + gap) + (slot >= 4 ? ggap - gap : 0) + (slot >= 9 ? ggap - gap : 0);
        return CGRectMake(x, kPanelY + 62, bw, 46);
    }
    static CGPoint knob(int i) { return CGPointMake(82 + i * 154, kPanelY + 196); }
    static CGPoint smallKnob(int j) { return CGPointMake(46 + j * 200, kPanelY + 300); }
    static CGRect autoSwitch() { return CGRectMake(664, kPanelY + 296, 60, 18); }
    static CGRect presetPrev() { return CGRectMake(214, kPanelY + 12, 30, 26); }
    static CGRect presetNext() { return CGRectMake(536, kPanelY + 12, 30, 26); }
    static CGRect scopeBox() { return CGRectMake(12, kScopeY + 8, 580, kScopeH - 16); }
    static CGPoint clipLight() { return CGPointMake(624, kScopeY + 32); }
};

inline void clayDisc(CGContextRef c, float x, float y, float r, RGB base) {
    fill(c, hex(0x0E0805), 0.55f); ellipse(c, x + 2, y + 4, r, r); CGContextFillPath(c);   // shadow
    fill(c, base); ellipse(c, x, y, r, r); CGContextFillPath(c);
    fill(c, hex(0xFFFFFF), 0.13f); ellipse(c, x - r * 0.28f, y - r * 0.32f, r * 0.55f, r * 0.42f); CGContextFillPath(c);   // soft highlight
    fill(c, hex(0x000000), 0.10f); ellipse(c, x + r * 0.25f, y + r * 0.3f, r * 0.6f, r * 0.5f); CGContextFillPath(c);
}

inline void waveIcon(CGContextRef c, int mode, CGRect r, RGB col) {
    stroke(c, col, 2.5f); CGContextSetLineJoin(c, kCGLineJoinRound); CGContextSetLineCap(c, kCGLineCapRound);
    float x0 = r.origin.x + 7, w = r.size.width - 14, cy = CGRectGetMidY(r), A = r.size.height * 0.36f;
    for (int i = 0; i <= 64; i++) {
        float ph = i / 64.f * 2 * M_PI, v = sinf(ph), y;
        switch (mode) {
            case kSoft: y = tanhf(2.2f * v) / tanhf(2.2f); break;
            case kTube: y = tanhf(2.6f * v + 0.6f) - tanhf(0.6f); break;
            case kTape: y = tanhf(1.8f * v) / tanhf(1.8f) * (1 + 0.08f * sinf(ph * 6)); break;
            case kGlue: y = (1.3f * v / sqrtf(1 + 1.69f * v * v)) / (1.3f / sqrtf(2.69f)); break;
            case kClip: y = std::max(-0.6f, std::min(0.6f, v)) / 0.6f; break;
            case kFuzz: y = (v > 0 ? 1 : -1) * (1 - 0.15f * hash(i)); break;
            case kDiode: y = v > 0 ? (1 - expf(-3 * v)) / (1 - expf(-3)) : std::max(-0.5f, v); break;
            case kFlip: y = fabsf(v) * 2 - 1; break;
            case kFold: y = sinf(2.8f * v); break;
            case kBits: y = roundf(v * 2) / 2; break;
            case kCrush: y = roundf(sinf(floorf(i / 8.f) * 8 / 64.f * 2 * M_PI) * 2) / 2; break;
            default:    y = sinf(floorf(i / 8.f) * 8 / 64.f * 2 * M_PI); break;
        }
        float px = x0 + w * i / 64.f, py = cy - y * A;
        if (!i) CGContextMoveToPoint(c, px, py); else CGContextAddLineToPoint(c, px, py);
    }
    CGContextStrokePath(c);
}

inline void drawKnob(CGContextRef c, CGPoint p, float R, float v, const char *label, const char *hint, bool small) {
    RGB cream = hex(0xF4E8D2);
    float a0 = M_PI * 0.75f, a1 = M_PI * 2.25f, av = a0 + (a1 - a0) * v, ring = small ? 6 : 9;
    CGContextSetLineCap(c, kCGLineCapButt);
    stroke(c, hex(0x170F0A), small ? 6 : 9); CGContextAddArc(c, p.x, p.y, R + ring, a0, a1, 0); CGContextStrokePath(c);
    CGContextSetLineCap(c, kCGLineCapRound);
    stroke(c, cream, small ? 4.5f : 7); CGContextAddArc(c, p.x, p.y, R + ring, a0, av, 0); CGContextStrokePath(c);
    clayDisc(c, p.x, p.y, R, hex(0x6B5243));
    stroke(c, cream, small ? 4 : 6); CGContextMoveToPoint(c, p.x + cosf(av) * 5, p.y + sinf(av) * 5);
    CGContextAddLineToPoint(c, p.x + cosf(av) * (R - 4), p.y + sinf(av) * (R - 4)); CGContextStrokePath(c);
    if (small) {   // the label sits to the right of a small knob
        ink(c, label, p.x + R + 14, p.y - 19, 13, 0);
        ink(c, hint, p.x + R + 14, p.y + 1, 10, 0, hex(0xC9B8A4), hex(0x000000), false);
    } else {
        ink(c, label, p.x, p.y - R - 34, 15, 1);
        if (hint) ink(c, hint, p.x, p.y + R + 13, 11, 1, hex(0xC9B8A4), hex(0x000000), false);
    }
}

// ---------- the waveform strip: before (dashed) and after (solid), the CLIP light and the output meter ----------
inline void drawScope(CGContextRef c, const State &s) {
    fill(c, hex(0x1E1611)); CGContextFillRect(c, CGRectMake(0, kScopeY, kW, kScopeH));
    stroke(c, hex(0x0E0805), 4); CGContextMoveToPoint(c, 0, kScopeY); CGContextAddLineToPoint(c, kW, kScopeY); CGContextStrokePath(c);
    CGRect box = Layout::scopeBox();
    fill(c, hex(0x110B07)); roundRect(c, box, 10); CGContextFillPath(c);
    float cy = CGRectGetMidY(box) + 4, A = box.size.height * 0.40f;
    stroke(c, hex(0xF4E8D2), 1, 0.12f); CGContextMoveToPoint(c, box.origin.x + 8, cy); CGContextAddLineToPoint(c, CGRectGetMaxX(box) - 8, cy); CGContextStrokePath(c);
    // full-scale lines: where the output clips (shown when the zoom brings them inside the box)
    float fsY = A * s.scGain;
    if (fsY < A * 1.15f) { CGFloat dsh[2] = {2, 5}; CGContextSetLineDash(c, 0, dsh, 2); stroke(c, hex(0xF4E8D2), 1, 0.35f);
        for (float yy : {cy - fsY, cy + fsY}) { CGContextMoveToPoint(c, box.origin.x + 8, yy); CGContextAddLineToPoint(c, CGRectGetMaxX(box) - 8, yy); }
        CGContextStrokePath(c); CGContextSetLineDash(c, 0, nullptr, 0); }
    const int L = 1024;
    if (s.scN >= L && s.scClean && s.scOut) {
        // hold the picture still: start on the last upward zero crossing of the clean sound that leaves L samples after it
        int start = s.scN - L;
        for (int i = s.scN - L; i > 1; i--) if (s.scClean[i - 1] < 0 && s.scClean[i] >= 0) { start = i; break; }
        float x0 = box.origin.x + 8, w = box.size.width - 16;
        CGContextSaveGState(c); CGContextClipToRect(c, CGRectInset(box, 2, 2));
        auto line = [&](const float *v) { for (int k = 0; k <= (int)w; k++) { int i = start + (int)((float)k / w * (L - 1));
            float y = cy - std::clamp(v[i] * s.scGain, -1.3f, 1.3f) * A; if (!k) CGContextMoveToPoint(c, x0 + k, y); else CGContextAddLineToPoint(c, x0 + k, y); } };
        CGFloat dash[2] = {5, 4};
        CGContextSetLineJoin(c, kCGLineJoinRound);
        CGContextSetLineDash(c, 0, dash, 2); stroke(c, hex(0xB8A894), 1.6f); line(s.scClean); CGContextStrokePath(c);
        CGContextSetLineDash(c, 0, nullptr, 0); stroke(c, hex(0xFFF6E2), 3.2f); line(s.scOut); CGContextStrokePath(c);
        CGContextRestoreGState(c);
    } else {
        ink(c, "play something to see the wave", CGRectGetMidX(box), cy - 7, 12, 1, hex(0x8A7766), hex(0x000000), false);
    }
    // the key, in the box's top left: what each line is, drawn the way it is drawn
    float kx = box.origin.x + 12, ky = box.origin.y + 5;
    CGFloat dash[2] = {5, 4}; CGContextSetLineDash(c, 0, dash, 2); stroke(c, hex(0xB8A894), 1.6f);
    CGContextMoveToPoint(c, kx, ky + 7); CGContextAddLineToPoint(c, kx + 22, ky + 7); CGContextStrokePath(c);
    CGContextSetLineDash(c, 0, nullptr, 0);
    ink(c, "BEFORE", kx + 27, ky, 10, 0, hex(0xB8A894));
    stroke(c, hex(0xFFF6E2), 3.2f); CGContextMoveToPoint(c, kx + 82, ky + 7); CGContextAddLineToPoint(c, kx + 104, ky + 7); CGContextStrokePath(c);
    ink(c, "AFTER", kx + 109, ky, 10, 0, hex(0xFFF6E2));
    if (fsY < A * 1.15f) ink(c, "CLIPS PAST HERE", CGRectGetMaxX(box) - 12, std::max((float)box.origin.y + 3, cy - fsY - 14), 9, 2, hex(0xC9B8A4));

    // the CLIP light: off = a dark lens and a dim word; lit = a white-hot burst and the word in bold lettering
    CGPoint L0 = Layout::clipLight(); float lit = clamp01(s.clipLit);
    if (lit > 0.02f) {
        fill(c, hex(0xFFF6E2), 0.9f * lit);
        for (int k = 0; k < 12; k++) { float a = k * M_PI / 6, r0 = 15, r1 = 15 + 10 * lit * (k % 2 ? 0.6f : 1);
            CGContextMoveToPoint(c, L0.x + cosf(a - 0.13f) * r0, L0.y + sinf(a - 0.13f) * r0);
            CGContextAddLineToPoint(c, L0.x + cosf(a) * r1, L0.y + sinf(a) * r1);
            CGContextAddLineToPoint(c, L0.x + cosf(a + 0.13f) * r0, L0.y + sinf(a + 0.13f) * r0); CGContextClosePath(c); }
        CGContextFillPath(c);
    }
    fill(c, hex(0x0E0805)); ellipse(c, L0.x, L0.y, 16, 16); CGContextFillPath(c);
    RGB lens = {0.16f + 0.84f * lit, 0.10f + 0.86f * lit, 0.08f + 0.81f * lit};
    fill(c, lens); ellipse(c, L0.x, L0.y, 12, 12); CGContextFillPath(c);
    stroke(c, hex(0xF4E8D2), 1.5f, 0.5f); ellipse(c, L0.x, L0.y, 12, 12); CGContextStrokePath(c);
    if (lit > 0.5f) ink(c, "CLIP", L0.x, L0.y + 24, 14, 1);
    else ink(c, "CLIP", L0.x, L0.y + 24, 12, 1, hex(0x6E5E50), hex(0x000000), false);
    // the output meter: -48 .. +6 dB; past 0 dB the bar is hatched
    CGRect mb = CGRectMake(656, kScopeY + 24, 110, 16);
    fill(c, hex(0x110B07)); roundRect(c, mb, 5); CGContextFillPath(c);
    auto xOf = [&](float db) { return (float)(mb.origin.x + 3 + (mb.size.width - 6) * clamp01((db + 48) / 54)); };
    float xp = xOf(s.peakDb), x0db = xOf(0);
    if (s.peakDb > -48) {
        fill(c, hex(0xE9DCC4)); CGContextFillRect(c, CGRectMake(mb.origin.x + 3, mb.origin.y + 3, std::min(xp, x0db) - mb.origin.x - 3, mb.size.height - 6));
        if (xp > x0db) { CGContextSaveGState(c); CGContextClipToRect(c, CGRectMake(x0db, mb.origin.y + 3, xp - x0db, mb.size.height - 6));
            fill(c, hex(0xFFFFFF)); CGContextFillRect(c, CGRectMake(x0db, mb.origin.y, xp - x0db, mb.size.height));
            stroke(c, hex(0x110B07), 2); for (float hx = x0db - 20; hx < xp; hx += 5) { CGContextMoveToPoint(c, hx, mb.origin.y + mb.size.height); CGContextAddLineToPoint(c, hx + 14, mb.origin.y); }
            CGContextStrokePath(c); CGContextRestoreGState(c); }
    }
    stroke(c, hex(0xFFFFFF), 2); CGContextMoveToPoint(c, x0db, mb.origin.y - 3); CGContextAddLineToPoint(c, x0db, CGRectGetMaxY(mb) + 3); CGContextStrokePath(c);
    char pk[32]; if (s.peakDb <= -60) snprintf(pk, sizeof pk, "OUT  quiet"); else snprintf(pk, sizeof pk, "OUT  %+.1f dB", s.peakDb);
    ink(c, pk, CGRectGetMidX(mb), CGRectGetMaxY(mb) + 6, 11, 1, s.peakDb > 0 ? hex(0xFFFFFF) : hex(0xC9B8A4), hex(0x000000), s.peakDb > 0);
    ink(c, "0 dB", x0db, mb.origin.y - 17, 9, 1, hex(0xC9B8A4), hex(0x000000), false);
}

inline void drawPanel(CGContextRef c, const State &s) {
    fill(c, hex(0x2B1F18)); CGContextFillRect(c, CGRectMake(0, kPanelY, kW, kH - kPanelY));
    for (int i = 0; i < 80; i++) {   // thumbprints in the clay
        float x = kW * hash(i * 1.37f), y = kPanelY + (kH - kPanelY) * hash(i * 7.91f), r = 6 + 14 * hash(i * 3.3f);
        fill(c, hash(i * 5.1f) > 0.5f ? hex(0x3A2A20) : hex(0x21170F), 0.5f); ellipse(c, x, y, r, r * 0.8f); CGContextFillPath(c);
    }
    stroke(c, hex(0x0E0805), 4); CGContextMoveToPoint(c, 0, kPanelY); CGContextAddLineToPoint(c, kW, kPanelY); CGContextStrokePath(c);
    // STARTING POINT: < name >
    for (CGRect r : {Layout::presetPrev(), Layout::presetNext()}) {
        clayDisc(c, CGRectGetMidX(r), CGRectGetMidY(r), 13, hex(0x5A4436));
        bool left = r.origin.x < kW / 2; float mx = CGRectGetMidX(r), my = CGRectGetMidY(r);
        fill(c, hex(0xF4E8D2)); CGContextMoveToPoint(c, mx + (left ? 4 : -4), my - 6); CGContextAddLineToPoint(c, mx + (left ? -5 : 5), my);
        CGContextAddLineToPoint(c, mx + (left ? 4 : -4), my + 6); CGContextClosePath(c); CGContextFillPath(c);
    }
    ink(c, "STARTING POINT", kW / 2, kPanelY + 4, 10, 1, hex(0xA8957F), hex(0x000000), false);
    ink(c, s.preset, kW / 2, kPanelY + 17, 17, 1);
    // the twelve mode pads in three groups
    for (int g = 0; g < 3; g++) { CGRect a = Layout::modeButton(kGroupFirst[g]), z = Layout::modeButton(kGroupLast[g]);
        float mid = (a.origin.x + CGRectGetMaxX(z)) / 2, y = a.origin.y - 21;
        ink(c, kGroupName[g], mid, y, 12, 1, hex(0xC9B8A4));
        stroke(c, hex(0x0E0805), 2, 0.7f); CGContextMoveToPoint(c, a.origin.x + 4, y + 8); CGContextAddLineToPoint(c, mid - 26, y + 8);
        CGContextMoveToPoint(c, mid + 26, y + 8); CGContextAddLineToPoint(c, CGRectGetMaxX(z) - 4, y + 8); CGContextStrokePath(c); }
    for (int slot = 0; slot < kModeCount; slot++) {
        int m = kSlot[slot]; CGRect r = Layout::modeButton(slot); bool on = s.mode == m;
        fill(c, hex(0x0E0805), 0.55f); roundRect(c, CGRectOffset(r, 2, 4), 12); CGContextFillPath(c);
        fill(c, on ? hex(0xF4E8D2) : hex(0x5A4436)); roundRect(c, r, 12); CGContextFillPath(c);
        fill(c, hex(0xFFFFFF), on ? 0.25f : 0.08f); roundRect(c, CGRectMake(r.origin.x + 5, r.origin.y + 4, r.size.width - 10, 8), 4); CGContextFillPath(c);
        if (on) { stroke(c, hex(0xFFFFFF), 4); roundRect(c, CGRectInset(r, -3, -3), 14); CGContextStrokePath(c); }
        RGB ic = on ? hex(0x1E120A) : hex(0xEADCC6);
        waveIcon(c, m, CGRectMake(r.origin.x, r.origin.y + 2, r.size.width, 22), ic);
        ink(c, kModeName[m], CGRectGetMidX(r), r.origin.y + 25, 12, 1, on ? hex(0x1E120A) : hex(0xF4E8D2), hex(0x000000), !on);
        ink(c, kModeHint[m], CGRectGetMidX(r), r.origin.y + r.size.height + 6, 9, 1, on ? hex(0xF4E8D2) : hex(0xA8957F), hex(0x000000), false);
    }
    // the five big knobs
    float v[kKnobCount] = {s.drive, s.tone, s.wet, s.dry, s.out};
    for (int i = 0; i < kKnobCount; i++) {
        char val[48], lab[64];
        if (i == kKOut) snprintf(val, sizeof val, "%+.0f dB", (s.out - 0.5f) * 24);
        else snprintf(val, sizeof val, "%d%%", (int)roundf(v[i] * 100));
        snprintf(lab, sizeof lab, "%s  %s", kKnobName[i], val);
        drawKnob(c, Layout::knob(i), 27, v[i], lab, i == kKOut ? nullptr : kKnobHint[i], false);
    }
    // the shape row: BIAS, CLEAN LOWS, HIGH CUT and the AUTO LEVEL switch
    stroke(c, hex(0x0E0805), 2, 0.5f); CGContextMoveToPoint(c, 24, kPanelY + 262); CGContextAddLineToPoint(c, kW - 24, kPanelY + 262); CGContextStrokePath(c);
    float sv[kSmallCount] = {s.bias, s.lows, s.highCut};
    for (int j = 0; j < kSmallCount; j++) {
        char val[32], lab[64];
        if (j == kSBias) snprintf(val, sizeof val, "%d%%", (int)roundf(s.bias * 100));
        else if (sv[j] < 0.005f) snprintf(val, sizeof val, "off");
        else if (j == kSLows) snprintf(val, sizeof val, "%.0f Hz", frostdist::lowsHz(s.lows));
        else { double hz = frostdist::highCutHz(s.highCut); snprintf(val, sizeof val, hz >= 1000 ? "%.1f kHz" : "%.0f Hz", hz >= 1000 ? hz / 1000 : hz); }
        snprintf(lab, sizeof lab, "%s  %s", kSmallName[j], val);
        drawKnob(c, Layout::smallKnob(j), 17, sv[j], lab, kSmallHint[j], true);
    }
    // AUTO LEVEL: a slide switch; the lever's side and the bright word say which (no colour)
    CGRect sw = Layout::autoSwitch();
    fill(c, hex(0x170F0A)); roundRect(c, sw, 9); CGContextFillPath(c);
    clayDisc(c, s.autoLevel ? CGRectGetMaxX(sw) - 9 : sw.origin.x + 9, CGRectGetMidY(sw), 8, s.autoLevel ? hex(0xF4E8D2) : hex(0x6B5243));
    ink(c, "AUTO LEVEL", CGRectGetMidX(sw), sw.origin.y - 20, 12, 1);
    ink(c, s.autoLevel ? "ON: drive won't get louder" : "OFF", CGRectGetMidX(sw), CGRectGetMaxY(sw) + 3, 10, 1,
        s.autoLevel ? hex(0xF4E8D2) : hex(0x8A7766), hex(0x000000), false);
}

// the whole window, in a y-down context in points; bw is a reusable pixel buffer; px = pixels per point for the picture
// dirty: the part to redraw. While sound plays only the picture and the waveform change, so the panel (the costly
// lettering) is skipped unless dirty reaches it.
inline void drawWindow(CGContextRef c, const Pictures &P, const State &s, Buf &bw, float px, CGRect dirty = CGRectMake(0, 0, kW, kH)) {
    fill(c, hex(0x000000)); CGContextFillRect(c, CGRectMake(0, 0, kW, kSceneH));
    // SPLIT (his pick, 2026-11-20): the calm clay Frost on the left fades with CLEAN, the wrecked one on the right with DISTORTED
    CGRect wr = CGRectMake(kSeam, 0, kW - kSeam, kSceneH);
    bw.make((int)(wr.size.width * px), (int)(wr.size.height * px));
    wreck(bw, P, s, px);
    CGImageRef wi = CGBitmapContextCreateImage(bw.ctx);
    auto put = [&](CGImageRef img, CGRect r, float alpha) {   // a bitmap into a y-down rect
        CGContextSaveGState(c); CGContextSetAlpha(c, alpha);
        CGContextTranslateCTM(c, r.origin.x, r.origin.y + r.size.height); CGContextScaleCTM(c, 1, -1);
        CGContextDrawImage(c, CGRectMake(0, 0, r.size.width, r.size.height), img); CGContextRestoreGState(c);
    };
    auto calmIn = [&](CGRect r, float alpha) {   // the calm picture, covering r
        CGContextSaveGState(c); CGContextClipToRect(c, r);
        CGContextTranslateCTM(c, r.origin.x, r.origin.y + r.size.height); CGContextScaleCTM(c, 1, -1);
        cover(c, P.calm, r.size.width, r.size.height, 0, 0, 1, alpha); CGContextRestoreGState(c);
    };
    calmIn(CGRectMake(0, 0, kSeam, kSceneH), s.dry);
    put(wi, wr, s.wet);
    stroke(c, hex(0x0E0805), 6); CGContextMoveToPoint(c, kSeam, 0); CGContextAddLineToPoint(c, kSeam, kSceneH); CGContextStrokePath(c);
    CGImageRelease(wi);
    char b1[40], b2[40];
    snprintf(b1, sizeof b1, s.dry < 0.02f ? "CLEAN off" : "CLEAN %d%%", (int)roundf(s.dry * 100));
    snprintf(b2, sizeof b2, s.wet < 0.02f ? "DISTORTED off" : "DISTORTED %d%%", (int)roundf(s.wet * 100));
    ink(c, b1, 14, 12, 18); ink(c, b2, kSeam + 16, 12, 18);
    ink(c, "FROST DISTORTION", kW - 14, 12, 18, 2);
    drawScope(c, s);
    if (CGRectGetMaxY(dirty) > kPanelY) drawPanel(c, s);
}

}  // namespace fdscene
