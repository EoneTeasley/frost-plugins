// FROST CHIP's 3D HANDS: three small 3D stages you move the sound with, drawn in code into pixel pictures shown 2x with
// hard edges, like the picture across the top.
//   ROOM       a stone room seen from behind your head. The ball is the sound: drag it round you (left, right, in front,
//              behind), scroll for its height. If it is circling you, the ring is its path and the ball where it is now.
//   WAVE LAND  the twelve GAME BOY waves laid side by side as ridges, the soft sine nearest, the buzz farthest. The bright
//              path across them IS the wave being played: drag up and down to move it, sideways to tilt it.
//   SCULPT     a ball you dent. Its OUTLINE as you see it is the sound (drawn bright round it, and unrolled underneath):
//              drag at the edge to pull it out or push it in, SMOOTH to rub dents away, TURN to roll other dents round.
// He is colour-blind: everything here reads by lightness and shape (a pale ball on dark, or ink on the map; the path and
// the outline are the brightest lines), never by hue.
#pragma once
#include "ChipScene.hpp"
#include "../src/chip_params.h"
#include <cmath>
#include <algorithm>
#include <vector>

namespace chiphands {

enum { PW = 136, PH = 111 };            // each stage, in pixels (shown 2x: 272 x 222)

// per scene: the stage's floor, a faint line, a 5-step ramp from shadow to the brightest (on the map: paper to ink)
struct Pal { int bg, bg2, faint; int ramp[5]; };
static const Pal kPals[3] = {
    {0x170e06, 0x21150a, 0x4a3420, {0x2a1a0e, 0x5a3a1c, 0x9a6a3c, 0xd9b27a, 0xfff4dc}},      // MEADOW: walnut, honey to cream
    {0x0b0a10, 0x13121b, 0x34303e, {0x1d1b27, 0x3a3644, 0x6a6478, 0xb0a8c4, 0xf6f0e0}},      // FIRESIDE: slate to candle-white
    {0xeedfb2, 0xe6d3a2, 0xc2a874, {0xe9d7a8, 0xc8ae78, 0x9a7c4c, 0x5e4226, 0x2a1b0c}},      // OLD MAP: paper to ink
};

struct Pix {
    uint32_t *px; int w = PW, h = PH;
    inline void put(int x, int y, int hex) { if (x >= 0 && x < w && y >= 0 && y < h) px[y * w + x] = chipscene::C(hex); }
    inline void rect(int x, int y, int ww, int hh, int hex) { for (int j = y; j < y + hh; j++) for (int i = x; i < x + ww; i++) put(i, j, hex); }
    inline void disc(float cx, float cy, float r, int hex) { for (int j = (int)(cy - r - 1); j <= (int)(cy + r + 1); j++) for (int i = (int)(cx - r - 1); i <= (int)(cx + r + 1); i++) { float dx = i + 0.5f - cx, dy = j + 0.5f - cy; if (dx * dx + dy * dy <= r * r) put(i, j, hex); } }
    inline void line(int x0, int y0, int x1, int y1, int hex, int dotted = 0) {
        int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy, n = 0;
        for (;;) { if (!dotted || (n++ / dotted) % 2 == 0) put(x0, y0, hex); if (x0 == x1 && y0 == y1) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
    }
    inline void thick(float x0, float y0, float x1, float y1, int hex) { for (int oy = 0; oy < 2; oy++) for (int ox = 0; ox < 2; ox++) line((int)std::lround(x0) + ox, (int)std::lround(y0) + oy, (int)std::lround(x1) + ox, (int)std::lround(y1) + oy, hex); }
    void clear(const Pal &P) { for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) put(x, y, ((x / 4 + y / 4) & 1) && y % 4 == 0 ? P.bg2 : P.bg); }
};

// ---------------------------------------------------------------- a simple camera
struct V3 { float x, y, z; };
static inline V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline V3 norm(V3 a) { float l = std::sqrt(dot(a, a)); return {a.x / l, a.y / l, a.z / l}; }
struct Cam {
    V3 eye, f, r, u; float F, cx, cy;
    Cam(V3 e, V3 at, float focal, float cx_, float cy_) : eye(e), F(focal), cx(cx_), cy(cy_) { f = norm(sub(at, e)); r = norm(cross({0, 1, 0}, f)); u = cross(f, r); }
    bool proj(V3 p, float &sx, float &sy, float &depth) const { V3 d = sub(p, eye); depth = dot(d, f); if (depth < 0.05f) return false; sx = cx + F * dot(d, r) / depth; sy = cy - F * dot(d, u) / depth; return true; }
    // the point on the level plane y = h under screen point (sx, sy)
    bool onPlane(float sx, float sy, float h, float &x, float &z) const {
        V3 d = {f.x * F + r.x * (sx - cx) - u.x * (sy - cy), f.y * F + r.y * (sx - cx) - u.y * (sy - cy), f.z * F + r.z * (sx - cx) - u.z * (sy - cy)};
        if (std::fabs(d.y) < 1e-5f) return false; float t = (h - eye.y) / d.y; if (t <= 0) return false;
        x = eye.x + t * d.x; z = eye.z + t * d.z; return true;
    }
};

// ---------------------------------------------------------------- ROOM
// the room's camera: above and behind your head, looking forward and down. Room units: x -1..1 (left, right), z -1..1
// (behind, in front), y -1..1 (floor, ceiling; your ears at 0)
static inline Cam roomCam() { return Cam({0, 1.25f, -2.05f}, {0, -0.55f, 0.25f}, 112, PW / 2.0f, PH / 2.0f + 4); }
static void room(Pix &c, int scene, float x, float z, float h, bool orbiting, float liveX, float liveZ) {
    const Pal &P = kPals[scene]; c.clear(P); Cam cam = roomCam();
    auto at = [&](V3 p, float &sx, float &sy) { float d; return cam.proj(p, sx, sy, d); };
    float ax, ay, bx, by;
    // the floor: a grid of flagstones, and the walls' edges
    for (int i = 0; i <= 8; i++) {
        float t = -1 + i * 0.25f; int col = i == 4 ? P.ramp[1] : P.faint;
        if (at({t, -1, -1}, ax, ay) && at({t, -1, 1}, bx, by)) c.line((int)ax, (int)ay, (int)bx, (int)by, col);
        if (at({-1, -1, t}, ax, ay) && at({1, -1, t}, bx, by)) c.line((int)ax, (int)ay, (int)bx, (int)by, col);
    }
    for (float sx : {-1.0f, 1.0f}) { if (at({sx, -1, 1}, ax, ay) && at({sx, 1, 1}, bx, by)) c.line((int)ax, (int)ay, (int)bx, (int)by, P.ramp[1]); }
    if (at({-1, 1, 1}, ax, ay) && at({1, 1, 1}, bx, by)) c.line((int)ax, (int)ay, (int)bx, (int)by, P.ramp[1], 2);
    // things are drawn far to near, so whoever is nearer the camera stands in front
    struct Item { float depth; int kind; };            // 0 the head, 1 the sound
    float hd, sd, sx, sy; cam.proj({0, 0, 0}, sx, sy, hd);
    float bxp = orbiting ? liveX : x, bzp = orbiting ? liveZ : z;
    cam.proj({bxp, h, bzp}, sx, sy, sd);
    Item items[2] = {{hd, 0}, {sd, 1}}; if (items[0].depth < items[1].depth) std::swap(items[0], items[1]);
    // the orbit's path, and where the circle started from
    if (orbiting) {
        float rr = std::hypot(x, z); if (rr < 0.15f) rr = 0.5f;
        float px0 = 0, py0 = 0; bool have = false;
        for (int k = 0; k <= 64; k++) { float a = k / 64.0f * 6.2831853f, qx, qy; if (at({rr * std::sin(a), h, rr * std::cos(a)}, qx, qy)) { if (have && k % 2 == 0) c.line((int)px0, (int)py0, (int)qx, (int)qy, P.ramp[2]); px0 = qx; py0 = qy; have = true; } }
    }
    for (const Item &it : items) {
        if (it.kind == 0) {                                // your head, seen from behind: ears either side, nose pointing to the front
            float hx, hy; at({0, 0, 0}, hx, hy); float fx, fy; at({0, -1, 0}, fx, fy);
            c.disc(fx, fy, 6, P.bg2);                      // its shadow
            c.disc(hx, hy, 6.5f, P.ramp[1]); c.disc(hx - 0.7f, hy - 0.8f, 5.2f, P.ramp[2]);
            c.rect((int)hx - 8, (int)hy - 1, 2, 3, P.ramp[3]); c.rect((int)hx + 7, (int)hy - 1, 2, 3, P.ramp[3]);
            float nx, ny; if (at({0, 0, 0.17f}, nx, ny)) { c.line((int)hx, (int)hy - 2, (int)nx, (int)ny - 2, P.ramp[3]); }
        } else {                                           // the sound: a lit ball, a line down to its shadow on the floor
            float bx2, by2, fx, fy, d; cam.proj({bxp, h, bzp}, bx2, by2, d); at({bxp, -1, bzp}, fx, fy);
            float rad = std::max(3.0f, 0.15f * cam.F / d);
            c.disc(fx, fy, rad * 0.8f, P.bg2); c.line((int)bx2, (int)by2, (int)fx, (int)fy, P.ramp[2], 2);
            c.disc(bx2, by2, rad + 1, P.ramp[0]); c.disc(bx2, by2, rad, P.ramp[3]); c.disc(bx2 - rad * 0.3f, by2 - rad * 0.3f, rad * 0.55f, P.ramp[4]);
            if (orbiting) { float ox, oy, od; if (cam.proj({x, h, z}, ox, oy, od)) { float r2 = std::max(2.5f, 0.1f * cam.F / od); for (int a = 0; a < 24; a++) { float an = a / 24.0f * 6.2831853f; c.put((int)(ox + r2 * std::cos(an)), (int)(oy + r2 * std::sin(an)), P.ramp[3]); } } }
        }
    }
}

// ---------------------------------------------------------------- WAVE LAND
static inline Cam landCam() { return Cam({0, 2.2f, -1.1f}, {0, 0.0f, 1.6f}, 92, PW / 2.0f, PH / 2.0f + 6); }
static inline V3 landPoint(float k, float row, float level) { return {(k / 31.0f - 0.5f) * 3.6f, level / 15.0f * 0.42f, row * 0.3f}; }
static void land(Pix &c, int scene, float pos, float tilt) {
    const Pal &P = kPals[scene]; c.clear(P); Cam cam = landCam();
    double lv[12][32]; for (int r = 0; r < 12; r++) { unsigned char w[32]; chipWaveShape(kChipLandRow[r], w); for (int k = 0; k < 32; k++) lv[r][k] = w[k]; }
    static float top[PW];
    for (int r = 11; r >= 0; r--) {                    // far rows first; each fills down to the floor so the nearer ones cover it
        float haze = r / 11.0f; int fill = chipscene::mixHex(P.ramp[1], P.bg2, haze * 0.6f), edge = chipscene::mixHex(P.ramp[3], P.ramp[1], haze * 0.7f);
        if (r & 1) fill = chipscene::mixHex(fill, P.bg, 0.45f);          // every other ridge darker, so each one reads on its own
        for (int x = 0; x < PW; x++) top[x] = 1e9f;
        float px = 0, py = 0; bool have = false;
        for (int s = 0; s <= 62; s++) {                // each step of the wave is a flat step, as the chip plays it
            int k = s / 2; float kk = (s & 1) ? k + 1.0f : (float)k; float xx, yy, d, bx, by, bd;
            if (!cam.proj(landPoint(std::min(31.0f, kk), r, (float)lv[r][k]), xx, yy, d)) continue;
            cam.proj(landPoint(std::min(31.0f, kk), r, 0), bx, by, bd);
            if (have) { int x0 = (int)std::floor(std::min(px, xx)), x1 = (int)std::ceil(std::max(px, xx));
                for (int x = x0; x <= x1; x++) { float t = x1 > x0 ? (x - px) / (xx - px + 1e-6f) : 0; float yt = py + (yy - py) * std::max(0.0f, std::min(1.0f, t)); c.rect(x, (int)yt, 1, std::max(0, (int)by + 2 - (int)yt), fill); if (x >= 0 && x < PW) top[x] = std::min(top[x], yt); }
                c.line((int)px, (int)py, (int)xx, (int)yy, edge); }
            px = xx; py = yy; have = true;
        }
    }
    // the path: the wave that is playing, bright, over the land
    float lx = 0, ly = 0;
    for (int s = 0; s <= 62; s++) {
        int k = s / 2; float kk = (s & 1) ? k + 1.0f : (float)k;
        float row = std::max(0.0f, std::min(11.0f, pos + tilt * (k / 31.0f - 0.5f) * 8.0f)); int i = std::min(10, (int)row); float fr = row - i;
        float l = (float)(lv[i][k] * (1 - fr) + lv[i + 1][k] * fr), xx, yy, d;
        if (!cam.proj(landPoint(std::min(31.0f, kk), row, l), xx, yy, d)) continue;
        if (s) { c.thick(lx, ly - 1, xx, yy - 1, P.ramp[0]); c.thick(lx, ly - 2, xx, yy - 2, P.ramp[4]); }
        lx = xx; ly = yy;
    }
    for (int end = 0; end < 2; end++) {                // a marker post at each end of the path
        int k = end ? 31 : 0; float row = std::max(0.0f, std::min(11.0f, pos + tilt * (k / 31.0f - 0.5f) * 8.0f)), xx, yy, d;
        if (cam.proj(landPoint((float)k, row, 17), xx, yy, d)) { c.rect((int)xx - 1, (int)yy - 2, 3, 3, P.ramp[4]); c.line((int)xx, (int)yy, (int)xx, (int)yy + 6, P.ramp[3]); }
    }
}

// ---------------------------------------------------------------- SCULPT
enum { kBallCX = PW / 2, kBallCY = 46 };
static const float kBallR = 25;                         // a smooth ball's radius in pixels (dents reach out to 1.45x)
// the outline the sound is made of: 128 points of r(angle), for drawing it over the ball and unrolled underneath
static void sculpt(Pix &c, int scene, const ChipSculpt &h, float depth, float tiltDeg, float spinDeg) {
    const Pal &P = kPals[scene]; c.clear(P);
    const double t = tiltDeg * M_PI / 180, sp = spinDeg * M_PI / 180;
    static float zb[PW * PH]; for (auto &z : zb) z = -1e9f;
    const float lx = -0.5f, ly = 0.62f, lz = 0.6f;     // light from the upper left, in front
    auto surf = [&](double la, double lo, V3 &out) {    // a point of the dented ball, in view space
        double bx = std::cos(la) * std::cos(lo), by = std::sin(la), bz = std::cos(la) * std::sin(lo);
        double vx = bx * std::cos(sp) + bz * std::sin(sp), z1 = -bx * std::sin(sp) + bz * std::cos(sp);
        double vy = by * std::cos(t) - z1 * std::sin(t), vz = by * std::sin(t) + z1 * std::cos(t);
        double r = chip::Engine::sculptRadius(h, depth, t, sp, vx, vy, vz);
        out = {(float)(vx * r), (float)(vy * r), (float)(vz * r)};
    };
    c.disc(kBallCX + 3, kBallCY + kBallR * 1.5f + 6, 4, P.bg2);
    for (int i = -16; i <= 16; i++) c.rect(kBallCX + i * 2, (int)(kBallCY + kBallR * 1.48f + 5 - std::sqrt(256.0f - i * i) * 0.18f), 2, (int)(std::sqrt(256.0f - i * i) * 0.36f) + 1, P.bg2);     // its shadow
    const int NLA = 90, NLO = 180;
    for (int a = 0; a <= NLA; a++) for (int b = 0; b < NLO; b++) {
        double la = (a / (double)NLA - 0.5) * M_PI, lo = b / (double)NLO * 2 * M_PI, e = 0.02;
        V3 p, pa, pb; surf(la, lo, p); surf(std::min(M_PI / 2, la + e), lo, pa); surf(la, lo + e, pb);
        if (p.z < -0.3f) continue;
        V3 n = norm(cross(sub(pb, p), sub(pa, p))); if (dot(n, p) < 0) n = {-n.x, -n.y, -n.z};
        float lum = std::max(0.0f, n.x * lx + n.y * ly + n.z * lz) * 0.85f + 0.15f;
        int sx = (int)std::lround(kBallCX + p.x * kBallR), sy = (int)std::lround(kBallCY - p.y * kBallR);
        int step = std::min(4, (int)(lum * 4.6f + (((sx + sy) & 1) ? 0.25f : 0.0f)));
        if (scene == 2) step = std::max(1, 4 - step);                                  // on the map the ink is the shadow, the paper the light
        if (a % 15 == 0 || b % 30 == 0) step = scene == 2 ? std::min(4, step + 1) : std::max(0, step - 1);     // a few lines, so the turn shows
        for (int oy = 0; oy < 2; oy++) for (int ox = 0; ox < 2; ox++) { int X = sx + ox, Y = sy + oy; if (X < 0 || X >= PW || Y < 0 || Y >= PH) continue; if (zb[Y * PW + X] < p.z) { zb[Y * PW + X] = p.z; c.put(X, Y, P.ramp[step]); } }
    }
    // the outline as you see it: THE SOUND. Drawn bright all round the ball, and unrolled into a wave underneath
    double out[chip::kLinN]; chip::Engine::sculptOutline(h, depth, tiltDeg, spinDeg, out);
    float px0 = 0, py0 = 0;
    for (int k = 0; k <= chip::kLinN; k++) {
        double th = 2 * M_PI * (k % chip::kLinN) / chip::kLinN, s = std::sin(th), r = chip::Engine::sculptRadius(h, depth, t, sp, std::cos(th), s, 0);
        float x = (float)(kBallCX + std::cos(th) * r * kBallR), y = (float)(kBallCY - s * r * kBallR);
        if (k) { c.thick(px0, py0, x, y, P.ramp[4]); }
        px0 = x; py0 = y;
    }
    const float wy = PH - 11, wa = 6.5f;                 // the unrolled wave
    c.line(6, (int)wy, PW - 7, (int)wy, P.faint);
    for (int k = 0; k < chip::kLinN; k++) {
        float x0 = 6 + (PW - 13) * k / (float)chip::kLinN, x1 = 6 + (PW - 13) * (k + 1) / (float)chip::kLinN;
        float y0 = wy - (float)out[k] * wa, y1 = wy - (float)out[(k + 1) % chip::kLinN] * wa;
        c.line((int)x0, (int)y0, (int)x1, (int)y1, P.ramp[4]);
    }
}

// where on the ball's outline the screen point (sx, sy) in stage pixels is: its angle, and how far out (1 = a smooth ball)
static inline void sculptPolar(float sx, float sy, double &theta, double &rho) {
    double dx = (sx - kBallCX) / kBallR, dy = -(sy - kBallCY) / kBallR; theta = std::atan2(dy, dx); rho = std::hypot(dx, dy);
}
// pull or push the dents round the outline's point at `theta` toward radius `rho` (a soft brush, 0.22 rad wide)
static void sculptPull(ChipSculpt &h, float depth, float tiltDeg, float spinDeg, double theta, double rho, bool smooth) {
    const double t = tiltDeg * M_PI / 180, sp = spinDeg * M_PI / 180;
    double vx = std::cos(theta), vy = std::sin(theta), vz = 0;
    double y1 = vy * std::cos(t) + vz * std::sin(t), z1 = -vy * std::sin(t) + vz * std::cos(t);
    double x2 = vx * std::cos(sp) - z1 * std::sin(sp), z2 = vx * std::sin(sp) + z1 * std::cos(sp);           // the point, on the ball
    double target = (rho - 1) / 0.45 * 100 / std::max(0.25, depth / 100.0); target = std::max(-100.0, std::min(100.0, target));
    double avg = 0, wsum = 0;
    if (smooth) for (int i = 0; i < kChipSculptLat; i++) for (int j = 0; j < kChipSculptLon; j++) {
        double la = ((i + 0.5) / kChipSculptLat - 0.5) * M_PI, lo = (j + 0.5) / kChipSculptLon * 2 * M_PI;
        double d = std::cos(la) * std::cos(lo) * x2 + std::sin(la) * y1 + std::cos(la) * std::sin(lo) * z2, ang = std::acos(std::max(-1.0, std::min(1.0, d)));
        double w = std::exp(-(ang / 0.35) * (ang / 0.35)); avg += w * h.h[i][j]; wsum += w;
    }
    if (smooth) target = avg / std::max(1e-9, wsum);
    for (int i = 0; i < kChipSculptLat; i++) for (int j = 0; j < kChipSculptLon; j++) {
        double la = ((i + 0.5) / kChipSculptLat - 0.5) * M_PI, lo = (j + 0.5) / kChipSculptLon * 2 * M_PI;
        double d = std::cos(la) * std::cos(lo) * x2 + std::sin(la) * y1 + std::cos(la) * std::sin(lo) * z2, ang = std::acos(std::max(-1.0, std::min(1.0, d)));
        double w = std::exp(-(ang / 0.22) * (ang / 0.22)) * (smooth ? 0.35 : 1.0); if (w < 0.01) continue;
        h.h[i][j] = (signed char)std::lround(std::max(-100.0, std::min(100.0, h.h[i][j] + (target - h.h[i][j]) * w)));
    }
}

} // namespace chiphands
