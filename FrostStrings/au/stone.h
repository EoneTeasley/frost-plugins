// FROST STRINGS's stone: the window's carved slabs, baked once per process into one picture the window draws under its
// knobs, words and keys. His pick, 2026-11-25: the stone world of Creed's "One Last Breath" video (concepts/4, made from
// words). Grey stone, never sepia or brown (he reads those as yellow), so the stone is neutral with the faintest cool.
//   bake(size, scale, slabs, wells, keepClear, world, worldAt, cracks)
//     the sky behind; the world (a picture) over it, its edges faded into the sky; each slab (a thick side face along its
//     bottom and right, chipped corners, a bevel lit from the top left, a drop shadow, cracks); then each well (the same
//     stone sunk and darkened, its inner edges shaded). A crack ends before it reaches any rect in `keepClear` (the words,
//     the boxes, the chosen plates: drawn see-through over the stone, they would show a crack through them).
// Everything is seeded, so the same window always gets the same stone. ObjC++, header only (one plugin uses it).
#pragma once
#import <Cocoa/Cocoa.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace fstone {

inline uint32_t hash(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16);
}
inline float lattice(int x, int y, uint32_t s) { return (hash(x, y, s) & 0xFFFF) / 65535.0f; }
inline float noise(float x, float y, uint32_t s) {   // value noise, 0..1
    const int xi = (int)std::floor(x), yi = (int)std::floor(y); float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    const float a = lattice(xi, yi, s), b = lattice(xi + 1, yi, s), c = lattice(xi, yi + 1, s), d = lattice(xi + 1, yi + 1, s);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
inline float fbm(float x, float y, uint32_t s, int octaves) {
    float amp = 0.5f, sum = 0, norm = 0;
    for (int o = 0; o < octaves; o++) { sum += amp * noise(x, y, s + 101u * o); norm += amp; x *= 2.03f; y *= 2.03f; amp *= 0.5f; }
    return sum / norm;
}
struct Rand {
    uint64_t s;
    float next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (float)((s >> 40) * (1.0 / 16777216.0)); }
    float range(float a, float b) { return a + (b - a) * next(); }
};

// a raised stone slab; `edges` says which of its edges cracks may start from (1 top, 2 right, 4 bottom, 8 left)
struct Slab { CGRect r; int cracks; uint32_t seed; unsigned edges = 15; };
struct Well { CGRect r; float dark; };   // a sunk, darkened stone (0 none .. 1 black)
constexpr CGFloat kDeep = 7;             // a slab's thickness: its side face shows this far along its bottom (and 0.6 of it right)

// a slab's outline: its rect with every corner chipped off at its own angle and the edges a little broken
inline CGMutablePathRef outline(CGRect r, Rand &rnd) {
    CGMutablePathRef p = CGPathCreateMutable();
    const CGFloat x0 = r.origin.x, y0 = r.origin.y, x1 = CGRectGetMaxX(r), y1 = CGRectGetMaxY(r);
    CGFloat chip[4][2];
    for (auto &c : chip) { const bool deep = rnd.next() < 0.5f; c[0] = rnd.range(4, deep ? 17 : 9); c[1] = rnd.range(4, deep ? 17 : 9); }
    auto edge = [&](CGFloat ax, CGFloat ay, CGFloat bx, CGFloat by, bool first) {   // a broken straight edge, a nick here and there
        const CGFloat len = std::hypot(bx - ax, by - ay); const int n = std::max(2, (int)(len / 12));
        const CGFloat nx = -(by - ay) / len, ny = (bx - ax) / len;
        for (int i = 0; i <= n; i++) {
            const CGFloat t = (CGFloat)i / n, j = (i == 0 || i == n) ? 0 : rnd.range(-1.4f, 1.4f) - (rnd.next() < 0.08f ? 3.5f : 0);
            const CGFloat x = ax + (bx - ax) * t + nx * j, y = ay + (by - ay) * t + ny * j;
            if (first && i == 0) CGPathMoveToPoint(p, nullptr, x, y); else CGPathAddLineToPoint(p, nullptr, x, y);
        }
    };
    edge(x0 + chip[0][0], y0, x1 - chip[1][0], y0, true);
    edge(x1, y0 + chip[1][1], x1, y1 - chip[2][1], false);
    edge(x1 - chip[2][0], y1, x0 + chip[3][0], y1, false);
    edge(x0, y1 - chip[3][1], x0, y0 + chip[0][1], false);
    CGPathCloseSubpath(p);
    return p;
}

// a texture into an RGBA image, pixel by pixel; `scale` pixels a point, so the grain is the same at any size
template <class F> CGImageRef paint(int w, int h, F &&grey) {
    std::vector<uint8_t> px((size_t)w * h * 4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float r, g, b; grey(x, y, r, g, b);
        uint8_t *q = &px[((size_t)y * w + x) * 4];
        q[0] = (uint8_t)std::lround(255 * std::fmin(1.f, std::fmax(0.f, r)));
        q[1] = (uint8_t)std::lround(255 * std::fmin(1.f, std::fmax(0.f, g)));
        q[2] = (uint8_t)std::lround(255 * std::fmin(1.f, std::fmax(0.f, b))); q[3] = 255;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CFDataRef data = CFDataCreate(nullptr, px.data(), (CFIndex)px.size());
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(data);
    CGImageRef img = CGImageCreate(w, h, 8, 32, (size_t)w * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp); CFRelease(data); CGColorSpaceRelease(cs);
    return img;
}

// an image the right way up in a top-left-origin context (CGContextDrawImage alone would land it upside down)
inline void upright(CGContextRef cg, CGRect r, CGImageRef img) {
    CGContextSaveGState(cg); CGContextTranslateCTM(cg, r.origin.x, r.origin.y + r.size.height); CGContextScaleCTM(cg, 1, -1);
    CGContextDrawImage(cg, CGRectMake(0, 0, r.size.width, r.size.height), img); CGContextRestoreGState(cg);
}

// is (x, y) on or within `margin` of any rect to keep clear?
inline bool kept(const std::vector<CGRect> &clear, CGFloat x, CGFloat y, CGFloat margin) {
    for (const CGRect &r : clear) if (CGRectContainsPoint(CGRectInset(r, -margin, -margin), CGPointMake(x, y))) return true;
    return false;
}

// the whole picture as a CGImage, in the window's own points (top-left origin, like the flipped view), at `scale` pixels
// a point. `world` (may be null) fills `worldAt` (cut to fit, never stretched), its edges faded into the sky
inline CGImageRef bakeImage(CGSize size, CGFloat scale, const std::vector<Slab> &slabs, const std::vector<Well> &wells,
                            const std::vector<CGRect> &keepClear, CGImageRef world, CGRect worldAt, bool cracks) {
    const int W = (int)std::lround(size.width * scale), H = (int)std::lround(size.height * scale);
    // the sky: an overcast grey, lighter towards the horizon, soft clouds with a few long silver streaks
    CGImageRef sky = paint(W, H, [&](int x, int y, float &r, float &g, float &b) {
        const float u = x / scale, v = y / scale, t = v / size.height;
        const float cloud = fbm(u / 130.f, v / 45.f, 29, 4), streak = fbm(u / 260.f, v / 16.f, 11, 3);
        const float c = 0.30f + 0.13f * t + 0.22f * (cloud - 0.5f) + 0.12f * std::fmax(0.f, streak - 0.56f) * 2;
        r = c * 0.99f; g = c; b = c * 1.025f;
    });
    // the stone: a grey with broad mottling, layered strata, darker veins, a fine grain and pits
    CGImageRef stone = paint(W, H, [&](int x, int y, float &r, float &g, float &b) {
        const float u = x / scale, v = y / scale;
        const float broad = fbm(u / 60.f, v / 60.f, 3, 4), strata = fbm(u / 150.f, v / 18.f, 17, 3), grain = noise(u * 0.9f, v * 0.9f, 41);
        const float vein = std::fabs(fbm(u / 45.f, v / 45.f, 53, 3) - 0.5f);   // near 0 along a vein
        const bool pit = (hash(x, y, 77) & 0x3FF) < 4;
        const float c = 0.60f + 0.30f * (broad - 0.5f) + 0.12f * (strata - 0.5f) + 0.09f * (grain - 0.5f)
                      - 0.035f * std::fmax(0.f, 1 - vein / 0.025f) - (pit ? 0.14f : 0);
        r = c * 0.985f; g = c; b = c * 1.012f;
    });
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef cg = CGBitmapContextCreate(nullptr, W, H, 8, (size_t)W * 4, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    CGContextTranslateCTM(cg, 0, H); CGContextScaleCTM(cg, scale, -scale);   // points, top-left origin
    const CGRect all = CGRectMake(0, 0, size.width, size.height);
    upright(cg, all, sky);
    if (world) {   // the world, cut to fill its place: its middle kept
        const CGFloat iw = CGImageGetWidth(world), ih = CGImageGetHeight(world), k = std::max(worldAt.size.width / iw, worldAt.size.height / ih);
        const CGRect at = CGRectMake(CGRectGetMidX(worldAt) - iw * k / 2, CGRectGetMidY(worldAt) - ih * k / 2, iw * k, ih * k);
        // its edges fade into the sky over `soft` points (a hard picture edge read as a photo pasted on the window)
        const CGFloat soft = 34; const int mw = (int)std::lround(worldAt.size.width * scale), mh = (int)std::lround(worldAt.size.height * scale);
        std::vector<uint8_t> m((size_t)mw * mh);
        for (int y = 0; y < mh; y++) for (int x = 0; x < mw; x++) {
            const CGFloat px = (x + 0.5) / scale, py = (y + 0.5) / scale;
            const CGFloat e = std::min({px, worldAt.size.width - px, py, worldAt.size.height - py}) / soft;
            const CGFloat t = std::fmin(1, std::fmax(0, e)); m[(size_t)y * mw + x] = (uint8_t)std::lround(255 * t * t * (3 - 2 * t));
        }
        CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
        CFDataRef md = CFDataCreate(nullptr, m.data(), (CFIndex)m.size()); CGDataProviderRef mp = CGDataProviderCreateWithCFData(md);
        CGImageRef mask = CGImageCreate(mw, mh, 8, 8, mw, gray, kCGImageAlphaNone, mp, nullptr, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(mp); CFRelease(md); CGColorSpaceRelease(gray);
        CGContextSaveGState(cg);
        CGContextTranslateCTM(cg, worldAt.origin.x, worldAt.origin.y + worldAt.size.height); CGContextScaleCTM(cg, 1, -1);
        CGContextClipToMask(cg, CGRectMake(0, 0, worldAt.size.width, worldAt.size.height), mask);   // (the mask is the same either way up)
        CGContextScaleCTM(cg, 1, -1); CGContextTranslateCTM(cg, -worldAt.origin.x, -(worldAt.origin.y + worldAt.size.height));
        upright(cg, at, world);
        CGContextRestoreGState(cg); CGImageRelease(mask);
    }
    CGContextSetLineJoin(cg, kCGLineJoinRound); CGContextSetLineCap(cg, kCGLineCapRound);
    for (const Slab &s : slabs) {
        Rand rnd{0x9E3779B97F4A7C15ULL ^ ((uint64_t)s.seed * 0x2545F4914F6CDD1DULL) ^ 1};
        CGMutablePathRef path = outline(s.r, rnd);
        CGAffineTransform down = CGAffineTransformMakeTranslation(kDeep * 0.6, kDeep);
        CGPathRef side = CGPathCreateCopyByTransformingPath(path, &down);
        // its shadow on the world, down and to the right (a shadow's offset is in pixels, y up), cast by the whole block
        CGContextSaveGState(cg);
        CGColorRef dark = CGColorCreateGenericGray(0, 0.8);
        CGContextSetShadowWithColor(cg, CGSizeMake(4 * scale, -6 * scale), 9 * scale, dark); CGColorRelease(dark);
        CGContextAddPath(cg, side); CGContextSetGrayFillColor(cg, 0.2, 1); CGContextFillPath(cg);
        CGContextRestoreGState(cg);
        // the side face: the same stone in shade, the block's thickness showing along its bottom and right
        CGContextSaveGState(cg); CGContextAddPath(cg, side); CGContextClip(cg);
        CGContextDrawImage(cg, all, stone); CGContextSetGrayFillColor(cg, 0, 0.52); CGContextFillRect(cg, all);
        CGContextAddPath(cg, side); CGContextSetGrayStrokeColor(cg, 0, 0.55); CGContextSetLineWidth(cg, 2); CGContextStrokePath(cg);
        CGContextRestoreGState(cg);
        // the top face
        CGContextSaveGState(cg);
        CGContextAddPath(cg, path); CGContextClip(cg);
        CGContextDrawImage(cg, all, stone);
        // the bevel: lit from the top left, so the top and left inner edges are light and the bottom and right dark
        CGContextSaveGState(cg); CGContextTranslateCTM(cg, 2, 2); CGContextAddPath(cg, path);
        CGContextSetGrayStrokeColor(cg, 1, 0.5); CGContextSetLineWidth(cg, 4); CGContextStrokePath(cg); CGContextRestoreGState(cg);
        CGContextSaveGState(cg); CGContextTranslateCTM(cg, -2, -2); CGContextAddPath(cg, path);
        CGContextSetGrayStrokeColor(cg, 0, 0.45); CGContextSetLineWidth(cg, 4); CGContextStrokePath(cg); CGContextRestoreGState(cg);
        // the cracks, as in the concept: few, jagged and mostly straight, across the open stone. Each starts at a point of
        // the slab with 10 pt clear around it (the slabs are mostly words and knobs, so a crack from an edge would end at
        // once) and runs out both ways as a handful of straight pieces 8-22 pt long, bending 0.2-0.6 radians at each
        // joint; one arm may fork once. Each arm tapers to its tip: a dark hairline with a lit lip under it. Coming within
        // 3 pt of anything kept clear an arm turns away (0.5 or 1 radian, twice at most) and ends when no turn clears,
        // its turns are spent or it leaves its slab
        for (int k = 0; k < s.cracks; k++) {
            const CGFloat width = rnd.range(1.3f, 2.1f);
            CGFloat x = 0, y = 0; bool found = false;
            for (int tries = 0; tries < 60 && !found; tries++) {
                x = s.r.origin.x + 8 + rnd.next() * (s.r.size.width - 16); y = s.r.origin.y + 8 + rnd.next() * (s.r.size.height - 16);
                found = !kept(keepClear, x, y, 10 + width);
            }
            if (!found) continue;
            auto walk = [&](CGFloat &px, CGFloat &py, float a, CGFloat len) {   // false (and the piece stops short) at anything kept clear
                for (CGFloat d = 1; d <= len; d += 1) {
                    const CGFloat qx = px + d * std::cos(a), qy = py + d * std::sin(a);
                    if (kept(keepClear, qx, qy, 3 + width) || !CGRectContainsPoint(CGRectInset(s.r, 3, 3), CGPointMake(qx, qy))) {
                        px = px + (d - 1) * std::cos(a); py = py + (d - 1) * std::sin(a); return false; }
                }
                px += len * std::cos(a); py += len * std::sin(a); return true;
            };
            const float heading = rnd.range(0.0f, (float)M_PI);
            std::vector<std::vector<CGPoint>> arms;
            bool forked = false;
            for (int arm = 0; arm < 2; arm++) {
                CGFloat ax = x, ay = y; float angle = heading + (arm ? (float)M_PI : 0) + rnd.range(-0.3f, 0.3f);
                std::vector<CGPoint> pts = {CGPointMake(ax, ay)}; int turns = 0;
                const int pieces = 2 + (int)(rnd.next() * 4);
                for (int i = 0; i < pieces; i++) {
                    if (i) angle += (rnd.next() < 0.5f ? -1 : 1) * rnd.range(0.2f, 0.6f);
                    const CGFloat len = rnd.range(8, 22);
                    bool on = walk(ax, ay, angle, len); pts.push_back(CGPointMake(ax, ay));
                    for (int t = 0; !on && turns < 2 && t < 4; t++) {   // blocked: turn away, the smaller turn first, either side
                        const float turn = (t % 2 ? -1 : 1) * (t < 2 ? 0.5f : 1.0f);
                        CGFloat cx = ax, cy = ay;
                        if (walk(cx, cy, angle + turn, len)) { ax = cx; ay = cy; angle += turn; turns++; on = true; pts.push_back(CGPointMake(ax, ay)); }
                    }
                    if (!on) break;
                    if (!forked && i >= 1 && rnd.next() < 0.3f) {   // the one fork: two or three short straight pieces off to one side
                        forked = true; CGFloat fx = ax, fy = ay; float fa = angle + (rnd.next() < 0.5f ? -1 : 1) * rnd.range(0.5f, 0.9f);
                        std::vector<CGPoint> f = {CGPointMake(fx, fy)};
                        for (int j = 0, n = 2 + (int)(rnd.next() * 2); j < n; j++) {
                            if (j) fa += (rnd.next() < 0.5f ? -1 : 1) * rnd.range(0.2f, 0.5f);
                            const bool fon = walk(fx, fy, fa, rnd.range(6, 12)); f.push_back(CGPointMake(fx, fy)); if (!fon) break;
                        }
                        arms.push_back(f);
                    }
                }
                arms.insert(arms.begin(), pts);
            }
            if (cracks) {   // each piece narrower than the last, down to a third of the width at the tip
                bool first = true;
                for (const auto &pts : arms) {
                    const size_t n = pts.size(); if (n < 2) continue;
                    const CGFloat w0 = first || pts.front().x == x ? width : width * 0.6; first = false;
                    for (int pass = 0; pass < 2; pass++)
                        for (size_t i = 1; i < n; i++) {
                            const CGFloat w = w0 * (1 - 0.67 * (CGFloat)(i - 1) / std::max<size_t>(1, n - 2));
                            const CGFloat o = pass ? 0 : 0.9;
                            CGContextMoveToPoint(cg, pts[i - 1].x + o, pts[i - 1].y + o); CGContextAddLineToPoint(cg, pts[i].x + o, pts[i].y + o);
                            CGContextSetLineCap(cg, kCGLineCapRound);
                            if (pass) CGContextSetGrayStrokeColor(cg, 0.06, 0.85); else CGContextSetGrayStrokeColor(cg, 1, 0.3);
                            CGContextSetLineWidth(cg, pass ? w : w * 0.7); CGContextStrokePath(cg);
                        }
                }
            }
        }
        CGContextRestoreGState(cg);
        CGPathRelease(side); CGPathRelease(path);
    }
    for (const Well &w : wells) {   // sunk stone: darkened, its top and left inner edges in shadow, its bottom and right lit
        CGPathRef path = CGPathCreateWithRoundedRect(w.r, 4, 4, nullptr);
        CGContextSaveGState(cg); CGContextAddPath(cg, path); CGContextClip(cg);
        CGContextSetGrayFillColor(cg, 0, w.dark); CGContextFillRect(cg, w.r);
        CGContextSaveGState(cg); CGContextTranslateCTM(cg, 3, 3); CGContextAddPath(cg, path);
        CGContextSetGrayStrokeColor(cg, 0, 0.6); CGContextSetLineWidth(cg, 7); CGContextStrokePath(cg); CGContextRestoreGState(cg);
        CGContextSaveGState(cg); CGContextTranslateCTM(cg, -1.5, -1.5); CGContextAddPath(cg, path);
        CGContextSetGrayStrokeColor(cg, 1, 0.4); CGContextSetLineWidth(cg, 3); CGContextStrokePath(cg); CGContextRestoreGState(cg);
        CGContextRestoreGState(cg);
        CGPathRelease(path);
    }
    CGImageRef out = CGBitmapContextCreateImage(cg);
    CGContextRelease(cg); CGImageRelease(sky); CGImageRelease(stone);
    return out;
}

inline NSImage *bake(CGSize size, CGFloat scale, const std::vector<Slab> &slabs, const std::vector<Well> &wells,
                     const std::vector<CGRect> &keepClear, CGImageRef world = nullptr, CGRect worldAt = CGRectZero, bool cracks = true) {
    CGImageRef out = bakeImage(size, scale, slabs, wells, keepClear, world, worldAt, cracks);
    NSImage *img = [[NSImage alloc] initWithCGImage:out size:size];
    CGImageRelease(out);
    return img;
}

// how many pixels inside `inside` differ between two bakes of the same size (the cracks' ink, baked with and without)
inline long differIn(CGImageRef a, CGImageRef b, CGFloat scale, const std::vector<CGRect> &inside) {
    const size_t W = CGImageGetWidth(a), H = CGImageGetHeight(a);
    std::vector<uint8_t> pa(W * H * 4), pb(W * H * 4);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    for (int i = 0; i < 2; i++) {
        CGContextRef c = CGBitmapContextCreate((i ? pb : pa).data(), W, H, 8, W * 4, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        CGContextDrawImage(c, CGRectMake(0, 0, W, H), i ? b : a); CGContextRelease(c);
    }
    CGColorSpaceRelease(cs);
    long n = 0;
    for (size_t y = 0; y < H; y++) for (size_t x = 0; x < W; x++) {   // (memory row 0 is the top, as the points are)
        const CGPoint p = CGPointMake((x + 0.5) / scale, (y + 0.5) / scale); bool in = false;
        for (const CGRect &r : inside) if (CGRectContainsPoint(r, p)) { in = true; break; }
        if (in && std::memcmp(&pa[(y * W + x) * 4], &pb[(y * W + x) * 4], 3)) n++;
    }
    return n;
}

}  // namespace fstone
