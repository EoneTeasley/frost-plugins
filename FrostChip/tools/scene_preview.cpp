// The scenes by themselves: play a factory sound through the engine, turn its output into rows of ground the way the
// window does (12 rows a second), and write each scene in each 3D view as a picture 4x bigger.
//   scene_preview <out-prefix> [sound] [silent|bass]    bass: a low note held under the tune (two lanes in NOTE CITY)
#include "../src/chip.hpp"
#include "../au/ChipScene.hpp"
#include <cstdio>
#include <string>
#include <vector>
static void bmp(const char *path, const uint32_t *px, int w, int h, int k) {
    int W = w * k, H = h * k; std::vector<uint8_t> img(W * H * 3);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint32_t c = px[(y / k) * w + x / k]; uint8_t *p = &img[((H - 1 - y) * W + x) * 3]; p[2] = c & 255; p[1] = (c >> 8) & 255; p[0] = (c >> 16) & 255; }
    FILE *o = fopen(path, "wb"); uint32_t sz = 54 + img.size(), off = 54, hs = 40, z = 0; uint16_t pl = 1, bpp = 24; int32_t ww = W, hh = H;
    fwrite("BM", 1, 2, o); fwrite(&sz, 4, 1, o); fwrite(&z, 4, 1, o); fwrite(&off, 4, 1, o); fwrite(&hs, 4, 1, o); fwrite(&ww, 4, 1, o); fwrite(&hh, 4, 1, o);
    fwrite(&pl, 2, 1, o); fwrite(&bpp, 2, 1, o); for (int i = 0; i < 6; i++) fwrite(&z, 4, 1, o); fwrite(img.data(), 1, img.size(), o); fclose(o);
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    const char *sound = argc > 2 ? argv[2] : "HERO LEAD"; bool silent = argc > 3 && !strcmp(argv[3], "silent"), bass = argc > 3 && !strcmp(argv[3], "bass");
    int preset = 0; for (int i = 0; i < kNumChipPresets; i++) if (!strcasecmp(sound, kChipPresets[i].name)) preset = i;
    for (int view = 0; view < 5; view++) for (int scene = 0; scene < 3; scene++) {
        chip::Engine e; e.prepare(48000); chipPresetValues(preset, e.p.v);
        chipscene::State st; std::vector<float> ring(2048, 0.0f);
        static const int tune[] = {0, 0, 7, 7, 12, 12, 16, 12, 7, 7, 4, 4, 0, -5, 0, 0, 4, 7, 12, 19, 24, 19, 12, 7};
        int note = -1; if (bass && !silent) e.noteOn(kChipPresets[preset].note - 24, 90);
        for (int tick = 0; tick < 40; tick++) {
            if (!silent && tick % 2 == 0) { if (note >= 0) e.noteOff(note); note = kChipPresets[preset].note - 12 + tune[(tick / 2) % 24]; e.noteOn(note, 110); }
            for (int i = 0; i < 4000; i++) { float y = (float)e.process(); memmove(&ring[0], &ring[1], 2047 * sizeof(float)); ring[2047] = y; }
            chipscene::push(st, chipscene::slice(ring.data(), 2048, 48000, e.voiceNote, e.voiceGain)); st.time += 1.0 / 12;
        }
        st.time += 20;
        static uint32_t px[chipscene::SW * chipscene::SH]; chipscene::render(st, scene, view, px);
        static const char *vn[5] = {"hills", "tunnel", "city", "mountains", "orb"}, *sn[3] = {"meadow", "fireside", "oldmap"};
        std::string p = std::string(argv[1]) + "-" + vn[view] + "-" + sn[scene] + ".bmp"; bmp(p.c_str(), px, chipscene::SW, chipscene::SH, 4);
        printf("%s\n", p.c_str());
    }
}
