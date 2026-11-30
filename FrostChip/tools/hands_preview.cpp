// Draws the three 3D HANDS stages (au/ChipHands.hpp) for one scene, side by side at 2x, to a .bmp -- for tuning their
// cameras without building the plugin.   hands_preview <scene 0-2> <out.bmp> [room x z h] [land pos tilt] [sculpt kind tilt spin]
#include "../src/chip.hpp"
#include "../au/ChipHands.hpp"
#include <cstdio>
#include <cstdlib>
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    int scene = atoi(argv[1]); auto A = [&](int i, float d) { return argc > i ? (float)atof(argv[i]) : d; };
    static uint32_t px[3][chiphands::PW * chiphands::PH];
    chiphands::Pix c; c.px = px[0]; chiphands::room(c, scene, A(3, 0.6f), A(4, -0.4f), A(5, 0.2f), false, 0, 0);
    c.px = px[1]; chiphands::land(c, scene, A(6, 4.4f), A(7, 0.3f));
    ChipSculpt h; chipSculptStart((int)A(8, 1), h); c.px = px[2]; chiphands::sculpt(c, scene, h, 100, A(9, 20), A(10, 30));
    const int S = 2, gap = 8, W = 3 * chiphands::PW * S + 2 * gap, H = chiphands::PH * S, row = (W * 3 + 3) & ~3;
    FILE *f = fopen(argv[2], "wb"); if (!f) return 1;
    unsigned char hd[54] = {'B', 'M'}; auto le = [&](int o, int v) { for (int k = 0; k < 4; k++) hd[o + k] = (v >> (8 * k)) & 255; };
    le(2, 54 + row * H); le(10, 54); le(14, 40); le(18, W); le(22, H); hd[26] = 1; hd[28] = 24; le(34, row * H); fwrite(hd, 1, 54, f);
    std::vector<unsigned char> line(row);
    for (int y = H - 1; y >= 0; y--) {
        std::fill(line.begin(), line.end(), 40);
        for (int s = 0; s < 3; s++) for (int x = 0; x < chiphands::PW * S; x++) {
            const unsigned char *b = (const unsigned char *)&px[s][(y / S) * chiphands::PW + x / S]; int X = s * (chiphands::PW * S + gap) + x;
            line[X * 3] = b[2]; line[X * 3 + 1] = b[1]; line[X * 3 + 2] = b[0];
        }
        fwrite(line.data(), 1, row, f);
    }
    fclose(f); return 0;
}
