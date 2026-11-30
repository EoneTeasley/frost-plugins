// The main screen's cloud by itself: for each scene and a few shapes, play a note on SHAPES through the engine (the
// village strip's hills come from that sound) and write the 462 x 258 picture 3x bigger, as the window shows it.
//   cloud_preview <out-prefix> [silent]
#include "../src/chip.hpp"
#include "../au/ChipCloud.hpp"
#include <cstdio>
#include <string>
#include <vector>
static void bmp(const char *path, const uint32_t *px, int w, int h, int k) {
    int W = w * k, H = h * k, row = (W * 3 + 3) / 4 * 4; std::vector<uint8_t> img((size_t)row * H);     // rows padded to 4 bytes
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint32_t c = px[(y / k) * w + x / k]; uint8_t *p = &img[(size_t)(H - 1 - y) * row + x * 3]; p[2] = c & 255; p[1] = (c >> 8) & 255; p[0] = (c >> 16) & 255; }
    FILE *o = fopen(path, "wb"); uint32_t sz = 54 + img.size(), off = 54, hs = 40, z = 0; uint16_t pl = 1, bpp = 24; int32_t ww = W, hh = H;
    fwrite("BM", 1, 2, o); fwrite(&sz, 4, 1, o); fwrite(&z, 4, 1, o); fwrite(&off, 4, 1, o); fwrite(&hs, 4, 1, o); fwrite(&ww, 4, 1, o); fwrite(&hh, 4, 1, o);
    fwrite(&pl, 2, 1, o); fwrite(&bpp, 2, 1, o); for (int i = 0; i < 6; i++) fwrite(&z, 4, 1, o); fwrite(img.data(), 1, img.size(), o); fclose(o);
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    bool silent = argc > 2 && !strcmp(argv[2], "silent");
    struct S { const char *name; float shape, bend, sync; } shapes[] = {{"sine", 0, 0, 0}, {"triangle", 100, 0, 0}, {"square", 200, 0, 0}, {"saw", 300, 0, 0}, {"bent", 0, 55, 0}, {"sync", 200, 0, 40}};
    for (const S &sh : shapes) for (int scene = 0; scene < 3; scene++) {
        chip::Engine e; e.prepare(48000); e.p.v[kcWave] = 8; e.p.v[kcCrunch] = 0; e.p.v[kcSustain] = 100;
        e.p.v[kcShape] = sh.shape; e.p.v[kcShapeBend] = sh.bend; e.p.v[kcShapeSync] = sh.sync;
        chipscene::State st; std::vector<float> ring(2048, 0.0f);
        if (!silent) e.noteOn(57, 110);
        for (int tick = 0; tick < 24; tick++) {
            for (int i = 0; i < 4000; i++) { float y = (float)e.process(); memmove(&ring[0], &ring[1], 2047 * sizeof(float)); ring[2047] = y; }
            chipscene::push(st, chipscene::slice(ring.data(), 2048, 48000, e.voiceNote, e.voiceGain)); st.time += 1.0 / 12;
        }
        st.time += 20;
        static uint32_t village[chipscene::SW * chipscene::SH], px[chipcloud::CW * chipcloud::CH];
        chipscene::gBare = true; chipscene::render(st, scene, 0, village); chipscene::gBare = false;
        float w[chipcloud::NW]; double mean = 0, peak = 0;
        for (int i = 0; i < chipcloud::NW; i++) { w[i] = (float)chipShapeAt(sh.shape, sh.bend, sh.sync, (double)i / (chipcloud::NW - 1)); mean += w[i] / chipcloud::NW; }
        for (float &v : w) { v -= (float)mean; peak = std::max(peak, (double)std::fabs(v)); } if (peak > 0) for (float &v : w) v /= (float)peak;
        chipcloud::render(px, village, scene, st.time, w, silent ? 0.0f : st.rows[0].amount);
        static const char *sn[3] = {"meadow", "fireside", "oldmap"};
        std::string p = std::string(argv[1]) + "-" + sh.name + "-" + sn[scene] + ".bmp"; bmp(p.c_str(), px, chipcloud::CW, chipcloud::CH, 3);
        printf("%s\n", p.c_str());
    }
}
