// FROST CHIP's picture: the sound drawn as LAND. Each moment of the plugin's output is one row of ground; the newest
// row is at your feet and older rows roll away to the horizon, so a note raises hills (a square wave makes terraced
// cliffs, the triangle makes peaks, noise makes crags) and silence lets them settle back into gentle downs.
// Drawn into a small pixel picture (360 x 64) that the window shows three times bigger with hard pixels, the way an
// old console drew a screen. No image files. Three scenes: MEADOW (a bright day), FIRESIDE (dusk, a lit cottage,
// fireflies) and OLD MAP (ink ridgelines on parchment). Nothing here depends on colour to be read: it is scenery.
// Five ways to draw the sound (the 3D VIEW control), each in whichever scene is picked:
//   HILLS        the wave as rows of land (the first view)
//   TUNNEL RIDE  each moment is a ring shaped by the wave; the rings fly at you out of the far end of a tunnel
//   NOTE CITY    a street of time going away from you; every note sounding is a building in its pitch's lane (low left,
//                high right), so a held note is a long block and a chord is a row of towers
//   MOUNTAINS    the land's height is the PITCHES in the sound (low notes left, high right): a bright sound is a range of
//                peaks, a pure one a lone snowy mountain
//   SPINNING ORB a globe whose skin is the wave: the newest sound rings its equator and ripples out to the poles
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace chipscene {

enum { SW = 462, SH = 64, ROWS = 16, PTS = 96, HORIZON = 26, NB = 48 };
static inline int X(int x360) { return x360 * SW / 360; }      // the scenery was laid out 360 wide
// a window of the wave, -1..1; amount 0 = silence; spec: how loud each of NB pitch bands is, 0..1, low to high (55 Hz up,
// seven to an octave); notes/gains: what each voice is sounding (MIDI note) and how loud (0 = silent)
struct Slice { float v[PTS]; float amount; float spec[NB]; float notes[8], gains[8]; };
struct State { Slice rows[ROWS]; double time = 0; State() { std::memset(rows, 0, sizeof rows); } };
// GRAB THE PICTURE: how far the picture has been dragged, -1..1 each way (tone left-right, brightness up-down). The views
// bend with it, so the picture moves the way the sound does: the hills swell, the tunnel swings, the orb turns.
static float gGrabX = 0, gGrabY = 0;
// the main screen draws this picture as the strip of village under its cloud: no map border, cartouche or compass of its own
static bool gBare = false;

static inline void push(State &s, const Slice &sl) { std::memmove(&s.rows[1], &s.rows[0], sizeof(Slice) * (ROWS - 1)); s.rows[0] = sl; }

// The newest stretch of sound as one row. The stretch is a fixed length (two cycles of middle C) and starts where the
// wave crosses zero going up, so a held note stands still, low notes are broad hills and high notes tight ridges.
static inline float bandHz(int b) { return 55.0f * std::pow(2.0f, b / 7.0f); }
static inline Slice slice(const float *s, int n, float sampleRate, const float *notes = nullptr, const float *gains = nullptr) {
    Slice out; std::memset(&out, 0, sizeof out);
    if (notes && gains) for (int i = 0; i < 8; i++) if (gains[i] > 0.003f) { out.notes[i] = notes[i]; out.gains[i] = std::min(1.0f, gains[i] * 1.6f); }
    if (sampleRate < 8000) return out;
    int win = std::min(n - 4, (int)(2.0f * sampleRate / 261.63f));
    float peak = 0; for (int i = n - 2 * win; i < n; i++) if (i >= 0) peak = std::max(peak, std::fabs(s[i]));
    if (peak < 0.003f) return out;
    int end = n - 1;
    for (int e = n - 1; e > n - 1 - win && e > win; e--) if (s[e - 1] < 0 && s[e] >= 0) { end = e; break; }
    int start = end - win; if (start < 0) start = 0;
    for (int j = 0; j < PTS; j++) {
        float pos = start + (float)j * win / PTS; int k = (int)pos; float fr = pos - k;
        float v = s[k] * (1 - fr) + s[std::min(n - 1, k + 1)] * fr;
        out.v[j] = std::max(-1.2f, std::min(1.2f, v / std::max(peak, 0.02f)));
    }
    out.amount = std::max(0.0f, std::min(1.0f, peak * 8.0f));
    // the pitch bands: a Goertzel filter for each, over the newest 2048 samples through a Hann window
    int N = std::min(n, 2048), from = n - N; double wsum = 0;
    for (int b = 0; b < NB; b++) {
        double w = 2 * 3.14159265358979 * bandHz(b) / sampleRate, cw = 2 * std::cos(w), s1 = 0, s2 = 0; wsum = 0;
        for (int i = 0; i < N; i++) { double h = 0.5 - 0.5 * std::cos(2 * 3.14159265358979 * i / (N - 1)); double x = s[from + i] * h + cw * s1 - s2; s2 = s1; s1 = x; wsum += h; }
        double mag = std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - cw * s1 * s2)) * 2 / wsum, db = 20 * std::log10(mag + 1e-9);
        out.spec[b] = (float)std::max(0.0, std::min(1.0, (db + 54) / 46));
    }
    return out;
}

// ---- pixels: bytes R, G, B, X
static inline uint32_t C(int hex) { return 0xff000000u | ((uint32_t)(hex & 0xff) << 16) | (uint32_t)(hex & 0xff00) | ((uint32_t)(hex >> 16) & 0xff); }
static inline int mixHex(int a, int b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    int r = (int)(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t + 0.5f), g = (int)(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t + 0.5f),
        bl = (int)((a & 255) * (1 - t) + (b & 255) * t + 0.5f);
    return (r << 16) | (g << 8) | bl;
}
static inline float hashf(int i) { float x = std::sin(i * 12.9898f + 4.1f) * 43758.547f; return x - std::floor(x); }

struct Canvas {
    uint32_t *px;
    inline void put(int x, int y, int hex) { if (x >= 0 && x < SW && y >= 0 && y < SH) px[y * SW + x] = C(hex); }
    inline void rect(int x, int y, int w, int h, int hex) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) put(i, j, hex); }
    inline void disc(int cx, int cy, int r, int hex) { for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) if (i * i + j * j <= r * r + r / 2) put(cx + i, cy + j, hex); }
    inline void line(int x0, int y0, int x1, int y1, int hex) {
        int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
        for (;;) { put(x0, y0, hex); if (x0 == x1 && y0 == y1) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
    }
};

struct Look {
    int sky[5]; int nSky;
    int mountA, mountB;
    int farFill, nearFill, farEdge, nearEdge, farLit, nearLit;      // the ground, far to near: fill, top line, the line under it
    int canopy, canopyLit, trunk;
    int wall, roof, roofLit, door, window, smoke;
    int castle, castleRoof;
};
static const Look kLooks[3] = {
    // MEADOW
    {{0x58b5f0, 0x7cc8f4, 0xa5dbf6, 0xcfeef6, 0xf6f1cf}, 5, 0x9fb9dc, 0x86a6d2,
     0xaed9a4, 0x3d9a3c, 0x66a56e, 0x1c5a28, 0xcdeab8, 0x86d457, 0x2c7a31, 0x5cb84c, 0x6b4a2b,
     0xf4e4ba, 0x9a5b2c, 0xc9903e, 0x4b6b2d, 0xffe58f, 0xf2f6f8, 0xc3cfe6, 0x8ea2cc},
    // FIRESIDE
    {{0x15123a, 0x2a2060, 0x562d72, 0xa5446f, 0xee8748}, 5, 0x2c2664, 0x221d50,
     0x3f3d80, 0x101d36, 0x4c4c90, 0x7f9ad8, 0x46448a, 0x16263f, 0x0b2a2a, 0x1e4c49, 0x1a1410,
     0x3b3552, 0x1d1a30, 0x2c2846, 0x14121e, 0xffd36b, 0x7a779c, 0x1b173f, 0x15122f},
    // OLD MAP (ink on parchment: the fills are paper, the edges ink)
    {{0xe2cd9a, 0xe6d3a2, 0xe9d7a8, 0xe9d7a8, 0xe9d7a8}, 5, 0x5a4026, 0x5a4026,
     0xe3cf9c, 0xf0e2b8, 0xbfa873, 0x3c2a16, 0xd2bd8a, 0x9a7c4c, 0x4a3420, 0x4a3420, 0x4a3420,
     0xf0e2b8, 0x4a3420, 0x4a3420, 0x4a3420, 0x4a3420, 0x8a6a40, 0x4a3420, 0x4a3420},
};

static inline float depth(int i) {                      // 1 at your feet, 0 at the horizon
    float t = (float)i / (ROWS - 1), persp = 1.0f / (1.0f + 3.2f * t), far = 1.0f / 4.2f;
    return (persp - far) / (1.0f - far);
}
static inline float ground(const State &s, int i, int x, float p) {      // the height of row i at column x, in pixels up from its base line
    float sx = 0.45f + 0.55f * p, u = ((x + 0.5f) / SW - 0.5f) / sx - gGrabX * 0.25f;
    float rest = 0.55f * std::sin(u * 7.0f + i * 1.7f) + 0.3f * std::sin(u * 17.0f + i * 0.6f + 1.3f);
    const Slice &sl = s.rows[i];
    float f = u + 0.5f; f -= std::floor(f);
    float pos = f * PTS; int k = (int)pos; float fr = pos - k;
    float w = sl.v[k % PTS] * (1 - fr) + sl.v[(k + 1) % PTS] * fr;
    return (rest * 0.95f * (1 - sl.amount) + w * sl.amount) * (3.0f + 12.0f * p) * (1 + 0.6f * gGrabY);
}
static inline int baseLine(float p) { return (int)(HORIZON + 1 + (60 - HORIZON) * p + 0.5f); }

struct Thing { int row, x, kind; };                      // kind: 0 tree, 1 cottage, 2 bush, 3 a burrow house dug into the hill, 4 a sheep
static const Thing kThings[] = {
    {13, 40, 0}, {12, 118, 0}, {12, 131, 0}, {11, 250, 0}, {10, 196, 0}, {9, 66, 0}, {9, 78, 2}, {8, 300, 0}, {7, 150, 0},
    {6, 232, 1}, {6, 258, 0}, {5, 22, 0}, {5, 108, 2}, {4, 330, 0}, {3, 180, 0}, {3, 64, 2}, {2, 284, 0}, {1, 16, 0}, {1, 150, 2},
    {2, 96, 3}, {3, 222, 4}, {3, 236, 4}, {2, 206, 4}, {5, 304, 4}, {2, 44, 4},
};

static inline void tree(Canvas &c, const Look &L, int scene, int x, int foot, float p) {
    if (scene == 2) {                                   // a mapmaker's tree: a stalk and a crown, in ink
        int h = p > 0.5f ? 5 : 3;
        c.line(x, foot, x, foot - h, L.trunk); c.put(x - 1, foot - h + 1, L.trunk); c.put(x + 1, foot - h + 1, L.trunk);
        if (h > 3) { c.put(x - 2, foot - h + 2, L.trunk); c.put(x + 2, foot - h + 2, L.trunk); c.put(x - 1, foot - h, L.trunk); c.put(x + 1, foot - h, L.trunk); }
        return;
    }
    int r = p > 0.62f ? 5 : (p > 0.32f ? 4 : (p > 0.12f ? 3 : 2)), th = r + 1, tw = r > 3 ? 2 : 1;
    c.rect(x - tw / 2, foot - th + 1, tw, th, L.trunk);
    int cy = foot - th - r + 2;
    c.disc(x, cy, r, L.canopy);
    for (int j = -r; j <= 0; j++) for (int i = -r; i <= 0; i++) if (i * i + j * j <= (r - 1) * (r - 1) && ((i + j) & 1) == 0) c.put(x + i, cy + j, L.canopyLit);
    if (r > 2) c.disc(x - r / 2, cy - r / 2, r / 3, L.canopyLit);
}
static inline void cottage(Canvas &c, const Look &L, int scene, int x, int foot, double time) {
    if (scene == 2) {                                   // a house the way a map draws one
        c.line(x - 4, foot, x - 4, foot - 4, L.roof); c.line(x + 4, foot, x + 4, foot - 4, L.roof); c.line(x - 4, foot, x + 4, foot, L.roof);
        c.line(x - 5, foot - 4, x, foot - 8, L.roof); c.line(x + 5, foot - 4, x, foot - 8, L.roof); c.put(x, foot - 1, L.roof); c.put(x, foot - 2, L.roof);
        return;
    }
    c.rect(x - 6, foot - 6, 13, 7, L.wall);
    for (int k = 0; k < 5; k++) { c.rect(x - 8 + k, foot - 7 - k, 17 - 2 * k, 1, k % 2 ? L.roofLit : L.roof); }
    c.rect(x + 3, foot - 13, 2, 4, L.roof);                                   // chimney
    c.rect(x - 1, foot - 4, 3, 5, L.door); c.put(x - 1, foot - 4, L.wall); c.put(x + 1, foot - 4, L.wall);   // a round-topped door
    c.rect(x - 5, foot - 4, 2, 2, L.window); c.rect(x + 3, foot - 4, 2, 2, L.window);
    if (scene == 1) { c.put(x - 6, foot - 3, 0x8a6a3a); c.put(x + 5, foot - 3, 0x8a6a3a); c.put(x - 5, foot - 1, 0x8a6a3a); c.put(x + 4, foot - 1, 0x8a6a3a); }   // the windows' glow on the wall
    for (int k = 0; k < 4; k++) {                                              // smoke, rising and drifting
        float ph = (float)std::fmod(time * 0.35 + k * 0.25, 1.0);
        int sx = x + 4 + (int)std::lround(std::sin(time * 0.8 + k * 1.9) * (1 + ph * 2) + ph * 4), sy = foot - 14 - (int)(ph * 12);
        c.put(sx, sy, L.smoke); if (ph > 0.3f) c.put(sx + 1, sy, L.smoke); if (ph > 0.6f) c.put(sx, sy - 1, L.smoke);
    }
}

// a home dug into the hillside: a round door and a round window in a grassy mound, a pipe of a chimney above
static inline void burrow(Canvas &c, const Look &L, int scene, int x, int foot, double time, int hill, int hillLit, int edge) {
    if (scene == 2) { for (int a = 0; a <= 12; a++) c.put(x + (int)std::lround(6 * std::cos(3.14159 * a / 12)), foot - (int)std::lround(5 * std::sin(3.14159 * a / 12)), L.roof); c.disc(x, foot - 2, 1, L.roof); return; }
    for (int j = 0; j <= 8; j++) { int hw = (int)std::lround(11 * std::sqrt(1.0 - (j / 9.0) * (j / 9.0))); c.rect(x - hw, foot - j, 2 * hw + 1, 1, scene ? hill : hillLit); c.put(x - hw, foot - j, edge); c.put(x + hw, foot - j, edge); }
    for (int i = -5; i <= 5; i++) c.put(x + i, foot - 9, edge);
    c.disc(x - 3, foot - 3, 3, scene ? 0x14121e : 0x2f5f9a); c.put(x - 3, foot - 3, scene ? 0x6b5a2a : 0xf2c14e);       // the door and its knob
    c.disc(x + 5, foot - 4, 1, L.window); c.put(x + 5, foot - 4, scene ? 0xfff3c0 : 0xfff6cf);
    c.rect(x + 3, foot - 12, 1, 3, L.trunk);
    for (int k = 0; k < 3; k++) { float ph = (float)std::fmod(time * 0.3 + k * 0.33, 1.0); c.put(x + 3 + (int)std::lround(std::sin(time * 0.7 + k * 2.1) * (1 + ph * 2) + ph * 3), foot - 13 - (int)(ph * 9), L.smoke); }
}
static inline void sheep(Canvas &c, int scene, int x, int foot, double time, int k) {
    if (scene == 2) return;
    int wool = scene ? 0x9a9cc4 : 0xfbfbf4, dark = scene ? 0x1a1830 : 0x3a3330, dir = (k & 1) ? 1 : -1, nod = std::sin(time * 0.9 + k * 2.3) > 0.4 ? 1 : 0;
    c.rect(x - 2, foot - 4, 5, 3, wool); c.put(x - 2, foot - 4, wool); c.put(x - 1, foot - 5, wool); c.put(x, foot - 5, wool); c.put(x + 1, foot - 5, wool);
    c.put(x - 1, foot - 1, dark); c.put(x + 1, foot - 1, dark);
    c.put(x + 3 * dir, foot - 4 + nod, dark); c.put(x + 3 * dir, foot - 3 + nod, dark);
}


// ---- MOUNTAINS: the height at each spot is how loud the pitch band under it is, each band a cone of rock
static inline float peaks(const State &s, int i, int x, float p) {
    float sx = 0.45f + 0.55f * p, u = ((x + 0.5f) / SW - 0.5f) / sx - gGrabX * 0.25f, f = u + 0.5f;
    const Slice &sl = s.rows[i];
    float rest = 0.35f * std::sin(u * 9.0f + i * 1.3f) + 0.22f * std::sin(u * 23.0f + i * 0.7f + 1.0f) + 0.4f, h = 0;
    for (int b = 0; b < NB; b++) { float a = sl.spec[b]; if (a <= 0.02f) continue; h = std::max(h, a * a * 1.15f - std::fabs(f - (b + 0.5f) / NB) * 7.5f); }
    return (rest * 0.18f + std::max(0.0f, h)) * (4.0f + 30.0f * p) * (1 + 0.6f * gGrabY);
}

// ---- TUNNEL RIDE: ring k (0 nearest) is the sound of ROWS-1-k ticks ago, so each moment comes at you out of the dark
static inline void tunnel(Canvas &c, const State &s, const Look &L, int scene, double T) {
    const float cx = SW / 2.0f + gGrabX * 70, cy = 34 - gGrabY * 9, A = 3.4f;
    for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) {
        float dx = (x + 0.5f - cx) / A, dy = y + 0.5f - cy, r = std::sqrt(dx * dx + dy * dy), u = std::atan2(dy, dx) / 6.2831853f + 0.5f;
        int band = -1; float over = 0;
        for (int k = 0; k < ROWS; k++) {
            const Slice &sl = s.rows[ROWS - 1 - k];
            float pos = u * PTS; int j = (int)pos % PTS; float fr = pos - (int)pos, w = sl.v[j] * (1 - fr) + sl.v[(j + 1) % PTS] * fr;
            float R = 34.0f / (1.0f + k * 0.62f) * (1.0f + 0.3f * sl.amount * w + 0.04f * (1 - sl.amount) * std::sin(u * 12.566f + (float)T * 1.3f + k));
            if (r > R) { band = k; over = r - R; break; }
        }
        if (band < 0) continue;                                    // the far end: the sky shows through
        float p = 1.0f - (float)band / (ROWS - 1);
        int fill = mixHex(L.farFill, L.nearFill, std::pow(p, 0.8f)), lit = mixHex(L.farLit, L.nearLit, p), edge = mixHex(L.farEdge, L.nearEdge, p);
        int seg = (int)std::floor(u * 16 + T * 0.4);
        if (scene == 1) lit = mixHex(fill, mixHex(L.farEdge, L.nearEdge, p), 0.3f);      // dusk is dark: the stripes need the ring colour to show
        int col = ((seg + band) & 1) ? lit : fill;
        if (scene == 2) col = ((seg + band) & 1) && ((x + y) & 1) ? lit : fill;     // the map hatches instead of shading
        if (over < 1.0f + 1.2f * p) col = edge;
        c.put(x, y, col);
    }
}

// ---- NOTE CITY: a street of time going away from you, a lane for every semitone from C2 (left) to C7 (right)
static inline float laneX(float note, float p) { float u = (note - 36.0f) / 60.0f; return SW / 2.0f + (u - 0.5f) * SW * 0.95f * (0.16f + 0.84f * p); }
static inline void city(Canvas &c, const State &s, const Look &L, int scene, double T) {
    for (int y = HORIZON + 1; y < SH; y++) {                  // the ground
        float p = std::max(0.0f, std::min(1.0f, (float)(y - HORIZON - 1) / (60 - HORIZON)));
        int col = mixHex(L.farFill, L.nearFill, std::pow(p, 0.8f));
        for (int x = 0; x < SW; x++) c.put(x, y, col);
        for (int n = 36; n <= 96; n += 12) { int lx = (int)std::lround(laneX((float)n, p)); c.put(lx, y, mixHex(L.farEdge, L.nearEdge, p)); }     // a line at every C
    }
    for (int i = ROWS - 1; i >= 0; i--) {                     // a faint cross line at every tick
        float p = depth(i); int y = baseLine(p); if (y >= SH) continue;
        for (int x = (int)laneX(36, p); x <= (int)laneX(96, p); x += 2) c.put(x, y, mixHex(L.farLit, L.nearLit, p));
    }
    for (int i = ROWS - 1; i >= 0; i--) {
        float p = depth(i); int base = baseLine(p); const Slice &sl = s.rows[i];
        for (int side = 0; side < 2; side++) if (i % 3 == 1) {          // street lamps down both sides
            float lx = laneX(side ? 100.0f : 32.0f, p); int h = (int)(3 + 7 * p), x0 = (int)std::lround(lx);
            c.rect(x0, base - h, 1, h, L.trunk); c.rect(x0 - (p > 0.5f ? 1 : 0), base - h - 1, p > 0.5f ? 3 : 1, 1, scene == 2 ? L.trunk : L.window);
        }
        int order[8]; int n = 0; for (int v = 0; v < 8; v++) if (sl.gains[v] > 0.02f) order[n++] = v;
        std::sort(order, order + n, [&](int a, int b) { return std::fabs(sl.notes[a] - 66) > std::fabs(sl.notes[b] - 66); });     // outer first: inner towers stand in front of their sides
        for (int k = 0; k < n; k++) {
            int v = order[k]; float note = std::max(34.0f, std::min(98.0f, sl.notes[v])), g = sl.gains[v];
            float x = laneX(note, p), w = std::max(1.5f, SW * 0.95f * (0.16f + 0.84f * p) / 60.0f * 1.7f);
            int h = (int)std::lround((4 + 24 * g) * (0.3f + 0.7f * p)), x0 = (int)std::lround(x - w / 2), x1 = (int)std::lround(x + w / 2);
            int sideW = std::max(1, (int)std::lround(w * 0.6f * std::fabs(x - SW / 2.0f) / (SW / 2.0f)));
            int sideCol = mixHex(L.wall, L.roof, 0.55f), dir = x < SW / 2.0f ? 1 : -1;
            for (int k2 = 1; k2 <= sideW; k2++) { int sx = dir > 0 ? x1 + k2 : x0 - k2; c.rect(sx, base - h + k2 / 2, 1, h - k2 / 2, sideCol); }     // the side facing the street's middle
            c.rect(x0, base - h, x1 - x0 + 1, h, L.wall);
            c.rect(x0, base - h, x1 - x0 + 1, 1, L.roofLit);
            for (int yy = base - h; yy < base; yy++) { c.put(x0, yy, L.roof); c.put(x1, yy, L.roof); }
            if (x1 - x0 >= 3 && h >= 5) for (int wy = base - h + 2; wy < base - 1; wy += 2) for (int wx = x0 + 1; wx < x1; wx += 2)
                c.put(wx, wy, hashf((int)note * 31 + i * 7 + wy * 13 + wx * 3 + (int)(T * 0.5)) < 0.3f + 0.7f * g ? L.window : L.roof);
        }
    }
}

// ---- SPINNING ORB: latitude is time (the equator the newest sound, the poles the oldest), longitude is the wave
static inline void orb(Canvas &c, const State &s, const Look &L, int scene, double T) {
    static const int ramp[3][5] = {{0x14305e, 0x1f4f96, 0x3a86d8, 0x8ccff6, 0xf2fbff}, {0x2a0c1c, 0x6e1f2c, 0xc2502e, 0xf09a48, 0xffe39a}, {0x3a2816, 0x6a4c2a, 0x9a7c4c, 0xd2bd8a, 0xf6ecd0}};
    const int *rp = ramp[scene];
    const float cx = SW / 2.0f, cy = 29, R = 21, rot = (float)T * 0.55f + gGrabX * 3.1416f, tilt = 0.38f + gGrabY * 0.55f;
    for (int y = HORIZON + 1; y < SH; y++) { float p = (float)(y - HORIZON - 1) / (SH - HORIZON - 1); int col = mixHex(L.farFill, L.nearFill, std::pow(p, 0.8f)); for (int x = 0; x < SW; x++) c.put(x, y, col); }
    for (int j = -10; j <= 10; j++) for (int i = -38; i <= 38; i++) if (i * i / 1444.0f + j * j / 100.0f <= 1) c.put((int)cx + i, 55 + j / 2, mixHex(L.nearFill, L.nearEdge, 0.55f));   // its shadow
    static float zb[SW * SH]; for (auto &z : zb) z = -1e9f;
    const Slice &now = s.rows[0];
    auto ring = [&](bool front) {                              // a ring round it made of the newest sound
        for (int a = 0; a < 360; a++) {
            float an = a * 0.0174533f + rot * 0.3f, z = std::sin(an); if ((z > 0) != front) continue;
            float w = now.v[(a * PTS / 360) % PTS] * now.amount;
            int x = (int)std::lround(cx + 1.9f * R * std::cos(an)), y = (int)std::lround(cy + 0.32f * R * z + 3.5f * w);
            c.put(x, y, rp[3]); if (now.amount > 0.3f) c.put(x, y - 1, rp[4]);
        }
    };
    ring(false);
    const float lx = -0.45f, ly = -0.6f, lz = 0.66f;
    for (int la = 0; la <= 84; la++) for (int lo = 0; lo < 256; lo++) {
        float lat = (la / 84.0f - 0.5f) * 3.14159f, lon = lo / 256.0f * 6.2831853f;
        const Slice &sl = s.rows[std::min(ROWS - 1, (int)(std::fabs(la / 84.0f - 0.5f) * 2 * ROWS))];
        float d = 1.0f + 0.16f * sl.amount * sl.v[(lo * PTS / 256) % PTS] + 0.02f * std::sin(lat * 5 + (float)T);
        float px = std::cos(lat) * std::cos(lon), py = std::sin(lat), pz = std::cos(lat) * std::sin(lon);
        float rx = px * std::cos(rot) + pz * std::sin(rot), rz = -px * std::sin(rot) + pz * std::cos(rot);       // spin
        float ry = py * std::cos(tilt) - rz * std::sin(tilt); rz = py * std::sin(tilt) + rz * std::cos(tilt);    // tip it towards you
        if (rz < -0.15f) continue;
        int sxp = (int)std::lround(cx + rx * R * d * 1.0f), syp = (int)std::lround(cy + ry * R * d);
        float lum = std::max(0.0f, rx * lx + ry * ly + rz * lz) * 0.85f + 0.15f;
        int step = std::min(4, (int)(lum * 4.6f + (((sxp + syp) & 1) ? 0.25f : 0.0f)));                       // a few hard shades, dithered
        if (la % 12 == 6 || lo % 32 == 0) step = std::max(0, step - 2);                                           // the globe's lines
        for (int oy = 0; oy < 2; oy++) for (int ox = 0; ox < 2; ox++) { int X0 = sxp + ox, Y0 = syp + oy; if (X0 < 0 || X0 >= SW || Y0 < 0 || Y0 >= SH) continue; if (zb[Y0 * SW + X0] < rz) { zb[Y0 * SW + X0] = rz; c.put(X0, Y0, rp[step]); } }
    }
    ring(true);
}

static inline void render(const State &s, int scene, int view, uint32_t *px, float grabX = 0, float grabY = 0) {
    gGrabX = grabX; gGrabY = grabY;
    view = std::max(0, std::min(4, view));
    scene = std::max(0, std::min(2, scene));
    const Look &L = kLooks[scene]; Canvas c{px};
    const double T = s.time;
    // ---- sky, in bands with a row of dither where two meet
    for (int y = 0; y < SH; y++) {
        float f = (float)y / (HORIZON + 2) * (L.nSky - 1); int b = std::min(L.nSky - 1, (int)f); float fr = f - b;
        for (int x = 0; x < SW; x++) {
            int col = L.sky[b];
            if (b < L.nSky - 1 && fr > 0.6f && ((x + y) & 1)) col = L.sky[b + 1];
            c.put(x, y, col);
        }
    }
    if (scene == 0) {
        const int sx = SW - 62;
        c.disc(sx, 9, 8, 0xfdf3bd); for (int j = -8; j <= 8; j++) for (int i = -8; i <= 8; i++) if (i * i + j * j > 40 && ((i + j) & 1)) c.put(sx + i, 9 + j, L.sky[j < 0 ? 0 : 1]);
        c.disc(sx, 9, 5, 0xfffbe0);
        for (int k = 0; k < 4; k++) {                                          // clouds drifting
            int cx = (int)std::fmod(40.0 + k * 97.0 + T * (1.2 + 0.4 * k), SW + 60.0) - 30, cy = 6 + (k * 5) % 11;
            c.disc(cx, cy, 3, 0xffffff); c.disc(cx + 5, cy - 1, 4, 0xffffff); c.disc(cx + 10, cy, 3, 0xffffff); c.rect(cx - 3, cy + 1, 17, 2, 0xffffff);
            c.rect(cx - 2, cy + 3, 15, 1, 0xd5e6f2);
        }
        for (int k = 0; k < 2; k++) {                                          // birds
            int bx = (int)std::fmod(120.0 + k * 23.0 + T * 5.0, SW + 20.0) - 10, by = 17 + k * 3 + (int)std::lround(std::sin(T * 0.6 + k)), up = std::sin(T * 7.0 + k * 1.3) > 0;
            c.put(bx, by, 0x2a3550); c.put(bx - 1, by - (up ? 1 : 0), 0x2a3550); c.put(bx + 1, by - (up ? 1 : 0), 0x2a3550); c.put(bx - 2, by + (up ? -1 : 1), 0x2a3550); c.put(bx + 2, by + (up ? -1 : 1), 0x2a3550);
        }
    } else if (scene == 1) {
        for (int k = 0; k < 46; k++) {                                         // stars that twinkle
            int x = (int)(hashf(k) * SW), y = (int)(hashf(k + 100) * 20);
            if (hashf(k * 7 + (int)(T * 1.5 + hashf(k) * 9)) > 0.25f) c.put(x, y, k % 5 ? 0xd8d4f0 : 0xfffbe6);
        }
        const int mx = SW - 60;
        c.disc(mx, 8, 6, 0xfff2cc); c.put(mx - 2, 6, 0xe3d4a4); c.put(mx + 2, 10, 0xe3d4a4); c.put(mx - 1, 10, 0xe9dbb0); c.put(mx + 3, 6, 0xe9dbb0);
    } else {
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) {            // foxed paper
            float m = std::sin(x * 0.045f + std::sin(y * 0.19f) * 1.8f) * std::sin(y * 0.13f + x * 0.011f);
            if (m > 0.55f) c.put(x, y, 0xdfc994); else if (m < -0.6f) c.put(x, y, 0xeedfb4);
        }
        for (int k = 0; k < 26; k++) {                                         // the sea beyond the hills: little waves
            int x = (int)(hashf(k + 40) * SW), y = 5 + (int)(hashf(k + 80) * (HORIZON - 12));
            c.put(x, y, 0xb39a68); c.put(x + 1, y - 1, 0xb39a68); c.put(x + 2, y, 0xb39a68); c.put(x + 3, y - 1, 0xb39a68);
        }
        int bx = X(86), by = 14;                                               // a ship
        c.line(bx - 4, by, bx + 4, by, 0x4a3420); c.line(bx - 3, by + 1, bx + 3, by + 1, 0x4a3420); c.line(bx, by, bx, by - 6, 0x4a3420);
        c.line(bx + 1, by - 5, bx + 3, by - 2, 0x4a3420); c.line(bx + 1, by - 2, bx + 3, by - 2, 0x4a3420);
    }
    // ---- far mountains and the castle on the skyline
    for (int x = 0; x < SW; x++) {
        int a = HORIZON + 1 - (int)(5 + 6 * std::fabs(std::sin(x * 0.043f + 0.6f)) + 3 * std::fabs(std::sin(x * 0.117f + 1.0f)));
        int b = HORIZON + 1 - (int)(2 + 5 * std::fabs(std::sin(x * 0.061f + 2.1f)) + 2 * std::fabs(std::sin(x * 0.19f)));
        if (scene == 2) {
            c.put(x, a, L.mountA); if (x % 3 == 0 && std::sin(x * 0.043f + 0.6f) * std::cos(x * 0.043f + 0.6f) < 0) { c.put(x, a + 1, 0x8a6a40); c.put(x, a + 2, 0x8a6a40); }
            for (int y = a + 1; y <= HORIZON + 1; y++) if (!(x % 3 == 0 && y <= a + 2)) c.put(x, y, 0xe6d3a2);
        } else {
            for (int y = a; y <= HORIZON + 1; y++) c.put(x, y, L.mountA);
            for (int y = b; y <= HORIZON + 1; y++) c.put(x, y, L.mountB);
        }
    }
    if (view != 4) {                                                           // the orb stands where the castle would, so it hides it
        int x = X(206), f = HORIZON - 3;
        if (scene == 2) {
            c.line(x - 8, f, x - 8, f - 8, L.castle); c.line(x - 5, f, x - 5, f - 8, L.castle); c.line(x - 8, f - 8, x - 5, f - 8, L.castle);
            c.line(x + 5, f, x + 5, f - 8, L.castle); c.line(x + 8, f, x + 8, f - 8, L.castle); c.line(x + 5, f - 8, x + 8, f - 8, L.castle);
            c.line(x - 5, f - 4, x + 5, f - 4, L.castle); c.line(x - 2, f - 4, x - 2, f - 12, L.castle); c.line(x + 2, f - 4, x + 2, f - 12, L.castle);
            c.line(x - 3, f - 12, x, f - 16, L.castle); c.line(x + 3, f - 12, x, f - 16, L.castle); c.line(x - 8, f, x + 8, f, L.castle);
        } else {
            c.rect(x - 8, f - 5, 17, 6, L.castle); c.rect(x - 9, f - 9, 4, 10, L.castle); c.rect(x + 6, f - 9, 4, 10, L.castle); c.rect(x - 2, f - 12, 5, 13, L.castle);
            for (int k = 0; k < 2; k++) { int tx = k ? x + 6 : x - 9; c.put(tx, f - 10, L.castle); c.put(tx + 3, f - 10, L.castle); }
            for (int k = 0; k < 3; k++) c.rect(x - 2 + k, f - 13 - k, 5 - 2 * k, 1, L.castleRoof);
            c.line(x, f - 16, x, f - 19, L.castleRoof); c.put(x + 1, f - 19, scene ? 0xffd36b : 0xd9544f); c.put(x + 2, f - 18, scene ? 0xffd36b : 0xd9544f); c.put(x + 1, f - 18, scene ? 0xffd36b : 0xd9544f);
            if (scene == 1) { c.put(x, f - 8, 0xffd36b); c.put(x - 7, f - 5, 0xffd36b); c.put(x + 8, f - 5, 0xffd36b); c.put(x - 4, f - 2, 0xffd36b); c.put(x + 4, f - 2, 0xffd36b); }
        }
    }
    if (scene != 2) c.rect(0, HORIZON + 1, SW, 4, L.mountB);
    const bool mountains = view == 3;
    if (view == 1) tunnel(c, s, L, scene, T);
    else if (view == 2) city(c, s, L, scene, T);
    else if (view == 4) orb(c, s, L, scene, T);
    // ---- HILLS and MOUNTAINS: the ground, far rows first so near hills hide what is behind them
    else for (int i = ROWS - 1; i >= 0; i--) {
        float p = depth(i); int base = baseLine(p);
        int fillc = mixHex(L.farFill, L.nearFill, std::pow(p, 0.8f)), edge = mixHex(L.farEdge, L.nearEdge, p), lit = mixHex(L.farLit, L.nearLit, p);
        static int top[SW];
        for (int x = 0; x < SW; x++) {
            int y = base - (int)std::lround(mountains ? peaks(s, i, x, p) : ground(s, i, x, p)); top[x] = y;
            int y0 = std::max(0, y);
            for (int yy = y0; yy < SH; yy++) c.put(x, yy, fillc);
            c.put(x, y, edge);
            if (scene == 2) { if (p > 0.18f && (x + i * 2) % 4 == 0) { c.put(x, y + 1, lit); if (p > 0.4f) c.put(x, y + 2, lit); } }
            else {
                if (scene == 0) c.put(x, y + 1, lit);
                if (p > 0.35f && hashf(x * 31 + i * 977) > 0.93f) c.put(x, y + 3 + (int)(hashf(x + i) * 5), edge);                       // tufts
                if (scene == 0 && p > 0.5f && hashf(x * 17 + i * 131) > 0.975f) c.put(x, y + 3 + (int)(hashf(x * 3 + i) * 6), hashf(x) > 0.5f ? 0xffffff : 0xffe066);   // flowers
            }
        }
        for (int x = 1; x < SW; x++) {                                         // a cliff face where the ground steps (a square wave's edge)
            int a = top[x - 1], b = top[x];
            if (std::abs(a - b) > 1 && !(scene == 2 && p < 0.12f) && !(scene == 1 && p < 0.3f)) for (int yy = std::min(a, b); yy <= std::max(a, b); yy++) c.put(a < b ? x - 1 : x, yy, edge);
        }
        if (scene == 2 && i == 1 && !mountains) for (int x = 6; x < SW - 6; x += 3) c.put(x, top[x] + 5, 0x9c3a26);     // a dotted road
        if (scene == 2 && i == 3 && !mountains) { int x = X(116), y = top[x] + 5; c.line(x - 2, y - 2, x + 2, y + 2, 0x9c2f22); c.line(x - 2, y + 2, x + 2, y - 2, 0x9c2f22); }
        if (mountains) {                                                       // snow on the high peaks, and a ridge line down from each
            for (int x = 1; x < SW - 1; x++) {
                int h = base - top[x];
                if (h > 7 + 9 * p && top[x] <= top[x - 1] && top[x] <= top[x + 1]) {
                    int snow = scene == 2 ? 0x3c2a16 : (scene ? 0xc9c6e8 : 0xffffff);
                    for (int k = -2; k <= 2; k++) for (int d = 0; d <= 2 - std::abs(k); d++) { int xx = x + k; if (xx > 0 && xx < SW) c.put(xx, std::max(top[xx], top[x] + d), scene == 2 && d ? 0xf0e2b8 : snow); }
                    if (scene == 2) for (int d = 3; d < std::min(h, 9); d += 2) c.put(x + d / 3, top[x] + d, L.nearEdge);
                }
            }
        } else for (const Thing &t : kThings) {
            if (t.row != i) continue;
            int tx = X(t.x), foot = top[std::max(0, std::min(SW - 1, tx))];
            if (t.kind == 0) tree(c, L, scene, tx, foot, p);
            else if (t.kind == 1) cottage(c, L, scene, tx, std::max(top[tx - 5], std::max(foot, top[tx + 5])), T);
            else if (t.kind == 3) burrow(c, L, scene, tx, std::max(top[tx - 10], std::max(foot, top[tx + 10])), T, fillc, lit, edge);
            else if (t.kind == 4) sheep(c, scene, tx, foot, T, t.x);
            else if (scene != 2) { c.disc(tx, foot - 1, p > 0.4f ? 2 : 1, L.canopy); c.put(tx - 1, foot - 2, L.canopyLit); }
        }
    }
    if (scene == 1) for (int k = 0; k < 16; k++) {                             // fireflies
        int x = (int)(hashf(k + 300) * SW + std::sin(T * 0.7 + k) * 6), y = 34 + (int)(hashf(k + 400) * 26 + std::cos(T * 0.9 + k * 2.0) * 3);
        if (std::sin(T * 2.3 + k * 1.7) > -0.2) { c.put(x, y, 0xf4ff9c); if (k % 3 == 0) { c.put(x + 1, y, 0x9aa85a); c.put(x, y + 1, 0x9aa85a); } }
    }
    if (scene == 2 && !gBare) {                                               // the map's border and its compass
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) if (x < 5 || y < 5 || x > SW - 6 || y > SH - 6) c.put(x, y, 0xe9d7a8);
        for (int x = 2; x < SW - 2; x++) { c.put(x, 2, 0x5a4026); c.put(x, SH - 3, 0x5a4026); }
        for (int y = 2; y < SH - 2; y++) { c.put(2, y, 0x5a4026); c.put(SW - 3, y, 0x5a4026); }
        for (int x = 4; x < SW - 4; x++) { c.put(x, 4, 0x8a6a40); c.put(x, SH - 5, 0x8a6a40); }
        for (int y = 4; y < SH - 4; y++) { c.put(4, y, 0x8a6a40); c.put(SW - 5, y, 0x8a6a40); }
        c.rect(5, 4, 109, 22, 0xf0e2b8);                                       // the cartouche the name is lettered in
        for (int x = 5; x < 114; x++) { c.put(x, 4, 0x5a4026); c.put(x, 25, 0x5a4026); }
        for (int y = 4; y < 26; y++) { c.put(5, y, 0x5a4026); c.put(113, y, 0x5a4026); }
        for (int x = 7; x < 112; x++) c.put(x, 23, 0xb39a68);
        int cx = SW - 26, cy = 16;
        c.disc(cx, cy, 8, 0xe9d7a8);
        for (int a = 0; a < 48; a++) c.put(cx + (int)std::lround(8 * std::cos(a * 0.1309)), cy + (int)std::lround(8 * std::sin(a * 0.1309)), 0x4a3420);
        c.line(cx, cy - 7, cx, cy + 7, 0x4a3420); c.line(cx - 7, cy, cx + 7, cy, 0x4a3420);
        c.line(cx - 1, cy - 1, cx, cy - 6, 0x4a3420); c.line(cx + 1, cy - 1, cx, cy - 6, 0x4a3420); c.put(cx - 2, cy - 2, 0x8a6a40); c.put(cx + 2, cy + 2, 0x8a6a40); c.put(cx + 2, cy - 2, 0x8a6a40); c.put(cx - 2, cy + 2, 0x8a6a40);
    }
}

} // namespace chipscene
