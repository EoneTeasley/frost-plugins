// FROST CHIP's main screen: the wave as a CLOUD over the village. One cycle of the sound's wave is laid out left to
// right and built of puffs, three deep, so it is a solid 3D cloud you look at from a little above: a sine is a soft
// rolling cloud, a square a cloud with cliffs, a saw a row of leaning ramps. It sways slowly so its depth reads, it
// swells while the sound plays and rains onto the village (the live hills of au/ChipScene.hpp along the bottom).
// Drawn into a 462 x 258 pixel picture shown 3x with hard pixels, like the rest of the window. No image files.
// Lightness tells the cloud's lit tops from its shade and its outline (he is colour-blind), never hue alone.
#pragma once
#include "ChipScene.hpp"
#include <vector>

namespace chipcloud {

using chipscene::Canvas; using chipscene::hashf;
enum { CW = chipscene::SW, CH = 258, VY = CH - chipscene::SH, NW = 256 };   // VY: the top row of the village strip
// the cloud's tones, lightest to darkest, then its outline and its rain
struct Pal { int lit, mid, shade, deep, line, rain; };
static const Pal kPals[3] = {
    {0xffffff, 0xeaf1f8, 0xc4d2e4, 0x93a6c4, 0x5d7299, 0xe8f4ff},     // MEADOW: white, blue-grey underneath
    {0xffe2b0, 0xe2a8a6, 0x9a73a6, 0x56437e, 0x1a1438, 0xc8d8ff},     // FIRESIDE: lit by the low sun on top, violet beneath
    {0xf6ead0, 0xe9d7a8, 0xd2bd8a, 0xb7a06c, 0x3c2a16, 0x4a3420},     // OLD MAP: paper puffs drawn in ink
};
// where the cloud is: its middle on the picture, pixels per unit (the cycle runs -1..1), and how tall the wave stands
static const double kCX = CW / 2.0, kCY = 90, kScale = 150, kAmp = 0.28, kDepth = 0.17, kCam = 7.0;
struct Puff { double x, y, z, r; };
struct Seen { float sx, sy, R, z; int id; };

// the puffs: stations every so far along the wave's line (so a square's cliffs are filled too), three across its depth
static inline std::vector<Puff> puffs(const float *wave, double T, float amount) {
    std::vector<Puff> out; const double step = 0.05;
    double px = -1, py = kAmp * wave[0], carry = 0; int j = 0;
    auto put = [&](double x, double y) {
        for (int k = 0; k < 3; k++) {
            int h = j * 3 + k;
            double r = 0.068 * (0.72 + 0.6 * hashf(h + 11)) * (1 + 0.2 * amount) * (1 + 0.05 * std::sin(T * 1.3 + j * 0.7 + k));
            out.push_back({x + 0.03 * (hashf(h + 3) - 0.5), y + 0.03 * (hashf(h + 5) - 0.5), (k - 1) * kDepth + 0.06 * (hashf(h + 7) - 0.5), r});
            if (k == 1 && hashf(h + 19) > 0.35) out.push_back({x + 0.03 * (hashf(h + 23) - 0.5), y + 0.06 + 0.02 * hashf(h + 29), 0.02, r * (0.6 + 0.3 * hashf(h + 31))});   // bumps on top
            if (k == 2 && hashf(h + 37) > 0.6) out.push_back({x, y - 0.04, kDepth + 0.04, r * 0.6});                                                       // and a few in front
        }
        j++;
    };
    put(px, py);
    for (int i = 1; i < NW; i++) {
        double x = -1 + 2.0 * i / (NW - 1), y = kAmp * wave[i], seg = std::hypot(x - px, y - py), at = step - carry;
        while (at <= seg) { double t = at / seg; put(px + (x - px) * t, py + (y - py) * t); at += step; }
        carry = seg - (at - step); px = x; py = y;
    }
    return out;
}

// the picture: sky, the village strip (already drawn into `village`, 462 x 64), the cloud, its rain
static inline void render(uint32_t *px, const uint32_t *village, int scene, double T, const float *wave, float amount) {
    scene = std::max(0, std::min(2, scene));
    const chipscene::Look &L = chipscene::kLooks[scene]; const Pal &P = kPals[scene];
    Canvas c{px};
    auto put = [&](int x, int y, int hex) { if (x >= 0 && x < CW && y >= 0 && y < CH) px[y * CW + x] = chipscene::C(hex); };
    // ---- the sky above the village strip, which carries on into the strip's own sky
    for (int y = 0; y < VY; y++) for (int x = 0; x < CW; x++) {
        int col = L.sky[0];
        if (scene == 2) col = hashf(x * 7 + y * 131) > 0.985f ? 0xd6c08c : (hashf(x / 9 + (y / 7) * 97) > 0.93f ? 0xdcc796 : 0xe2cd9a);   // foxed paper
        put(x, y, col);
    }
    if (scene == 1) for (int k = 0; k < 90; k++) {                                       // stars that twinkle
        int x = (int)(hashf(k + 500) * CW), y = (int)(hashf(k + 700) * (VY - 4));
        if (hashf(k * 7 + (int)(T * 1.5 + hashf(k) * 9)) > 0.25f) put(x, y, k % 5 ? 0xd8d4f0 : 0xfffbe6);
    }
    if (scene == 0) for (int k = 0; k < 3; k++) {                                         // little far clouds drifting
        int cx = (int)std::fmod(70.0 + k * 151.0 + T * (0.8 + 0.3 * k), CW + 60.0) - 30, cy = 18 + k * 47;
        c.disc(cx, cy, 3, 0xd9ecf8); c.disc(cx + 5, cy - 1, 4, 0xd9ecf8); c.disc(cx + 10, cy, 3, 0xd9ecf8); c.rect(cx - 3, cy + 1, 17, 2, 0xd9ecf8);
    }
    for (int y = 0; y < chipscene::SH; y++) std::memcpy(px + (size_t)(VY + y) * CW, village + (size_t)y * CW, CW * 4);

    // ---- the cloud: every puff a ball, drawn nearest-wins into a depth buffer
    std::vector<Puff> ps = puffs(wave, T, amount);
    const double yaw = 0.16 * std::sin(T * 0.21), tilt = 0.24, cy0 = std::cos(yaw), sy0 = std::sin(yaw), ct = std::cos(tilt), st = std::sin(tilt);
    static float zb[CW * CH]; static int idb[CW * CH];
    std::fill(zb, zb + CW * CH, -1e9f); std::fill(idb, idb + CW * CH, -1);
    static unsigned char tone[CW * CH];
    const double lx = -0.45, ly = 0.75, lz = 0.5, ln = std::sqrt(lx * lx + ly * ly + lz * lz);
    std::vector<Seen> seen; seen.reserve(ps.size());
    for (size_t i = 0; i < ps.size(); i++) {
        const Puff &p = ps[i];
        double x1 = p.x * cy0 + p.z * sy0, z1 = -p.x * sy0 + p.z * cy0;
        double y2 = p.y * ct - z1 * st, z2 = p.y * st + z1 * ct;
        double k = kCam / (kCam - z2);
        seen.push_back({(float)(kCX + kScale * x1 * k), (float)(kCY - kScale * y2 * k), (float)(kScale * p.r * k), (float)z2, (int)i});
    }
    for (const Seen &s : seen) {
        int x0 = (int)std::floor(s.sx - s.R), x1 = (int)std::ceil(s.sx + s.R), y0 = (int)std::floor(s.sy - s.R), y1 = (int)std::ceil(s.sy + s.R);
        for (int y = std::max(0, y0); y <= std::min(CH - 1, y1); y++) for (int x = std::max(0, x0); x <= std::min(CW - 1, x1); x++) {
            double dx = (x + 0.5 - s.sx) / s.R, dy = (y + 0.5 - s.sy) / s.R, d2 = dx * dx + dy * dy;
            if (d2 > 1) continue;
            double nz = std::sqrt(1 - d2), z = s.z + ps[s.id].r * nz;
            int at = y * CW + x; if (z <= zb[at]) continue;
            zb[at] = (float)z; idb[at] = s.id;
            double lit = (dx * lx - dy * ly + nz * lz) / ln;
            double dith = ((x + y) & 1) ? 0.05 : -0.05;
            tone[at] = lit + dith > 0.55 ? 0 : (lit + dith > 0.12 ? 1 : (lit + dith > -0.3 ? 2 : 3));
        }
    }
    const int tones[4] = {P.lit, P.mid, P.shade, P.deep};
    for (int y = 0; y < CH; y++) for (int x = 0; x < CW; x++) {
        int at = y * CW + x; if (idb[at] < 0) continue;
        bool edge = x == 0 || y == 0 || x == CW - 1 || y == CH - 1 || idb[at - 1] < 0 || idb[at + 1] < 0 || idb[at - CW] < 0 || idb[at + CW] < 0;
        int col = tones[tone[at]];
        if (edge) col = P.line;
        else {                                                                           // where a nearer puff stands in front of a farther one
            for (int nb : {at + 1, at + CW}) if (idb[nb] >= 0 && idb[nb] != idb[at] && zb[at] - zb[nb] > 0.07f) { col = scene == 2 ? P.line : tones[std::min(3, tone[at] + 1)]; break; }
            if (scene == 2 && tone[at] >= 2 && ((x + 2 * y) % 4 == 0)) col = P.line;     // the map hatches the cloud's shade in ink
        }
        put(x, y, col);
    }
    // ---- rain while it plays: drops fall from under the cloud onto the village
    if (amount > 0.03f && !seen.empty()) {
        int n = (int)(6 + amount * 40);
        for (int k = 0; k < n; k++) {
            const Seen &s = seen[(size_t)(hashf(k * 13 + 1) * seen.size()) % seen.size()];
            float ph = (float)std::fmod(T * 0.9 + hashf(k + 77), 1.0);
            int x = (int)(s.sx + (hashf(k + 31) - 0.5f) * s.R), top = (int)(s.sy + s.R * 0.6f), bot = VY + 30;
            int y = top + (int)(ph * (bot - top));
            for (int t = 0; t < 3; t++) { int at = (y + t) * CW + x; if (y + t >= 0 && y + t < CH && x >= 0 && x < CW && idb[at] < 0 && (scene != 2 || t != 1)) put(x, y + t, P.rain); }
        }
    }
    if (scene == 2) {                                                                    // the map's border round the whole picture, and its compass
        for (int x = 0; x < CW; x++) for (int y : {0, 1, CH - 2, CH - 1}) put(x, y, 0xe9d7a8);
        for (int y = 0; y < CH; y++) for (int x : {0, 1, CW - 2, CW - 1}) put(x, y, 0xe9d7a8);
        for (int x = 2; x < CW - 2; x++) { put(x, 2, 0x5a4026); put(x, CH - 3, 0x5a4026); }
        for (int y = 2; y < CH - 2; y++) { put(2, y, 0x5a4026); put(CW - 3, y, 0x5a4026); }
    }
}

} // namespace chipcloud
