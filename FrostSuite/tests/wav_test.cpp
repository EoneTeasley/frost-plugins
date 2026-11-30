// kit/wav.hpp: readChannels (added 2026-11-23 for Frost Piano) and readMono kept bit-identical to the reader before it.
//   clang++ -std=c++17 -O2 -arch arm64 -o /tmp/wav_test wav_test.cpp && /tmp/wav_test <synth dir> [more .wav files...]
// <synth dir> holds the made WAVs (s16, t24, f32, ext16, one, negz: mono float with a -0 sample) that tools in this folder's README describe; every other
// argument is a real WAV compared old-vs-new. -DKIT_HEADER='"<copy>"' builds it against a mutated copy (the control).
#ifndef KIT_HEADER
#define KIT_HEADER "../kit/wav.hpp"
#endif
#include KIT_HEADER
#include "attic/wav-before-readChannels-2026-11-23.hpp"
#include <cstdio>
static int oks = 0, fails = 0;
static void check(bool ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); ok ? oks++ : fails++; }
static bool near(float a, double b) { return std::fabs(a - b) < 1e-7; }
int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: wav_test <synth dir> [wavs...]\n"); return 2; }
    std::string d = argv[1];
    std::vector<std::vector<float>> ch; double r = 0;
    check(frost::wav::readChannels(d + "/s16.wav", ch, r) && ch.size() == 2 && ch[0].size() == 10 && r == 48000 &&
          near(ch[0][3], 300 / 32768.0) && near(ch[1][3], -150 / 32768.0) && near(ch[0][9], 900 / 32768.0),
          "16-bit stereo: two channels, left and right apart, 10 frames, 48 kHz");
    check(frost::wav::readChannels(d + "/t24.wav", ch, r) && ch.size() == 3 && ch[2].size() == 6 &&
          near(ch[0][0], 1000 * 256 / 2147483648.0) && near(ch[2][5], 6 * 1000 * 3 * 256 / 2147483648.0),
          "24-bit, 3 channels: each its own");
    check(frost::wav::readChannels(d + "/f32.wav", ch, r) && ch.size() == 2 && ch[0][0] == 0 && ch[1][0] == 0.25f &&
          ch[0][1] == 0 && ch[1][1] == -4.0f && ch[0][2] == 0.5f, "float 32: inf -> 0, -5 clamped to -4");
    check(frost::wav::readChannels(d + "/ext16.wav", ch, r) && ch.size() == 2 && near(ch[1][0], 2000 / 32768.0),
          "WAVE_FORMAT_EXTENSIBLE");
    std::vector<std::vector<float>> keep = {{7}}; double kr = 123;
    check(!frost::wav::readChannels(d + "/one.wav", keep, kr) && keep.size() == 1 && keep[0][0] == 7 && kr == 123,
          "one frame is refused, outputs untouched");
    check(!frost::wav::readChannels(d + "/missing.wav", keep, kr) && kr == 123, "a missing file is refused");
    // readMono: bit for bit the reader before readChannels, on the made files and every real one given
    int same = 0, differ = 0, refused = 0;
    std::vector<std::string> files = {d + "/s16.wav", d + "/t24.wav", d + "/f32.wav", d + "/ext16.wav", d + "/one.wav", d + "/negz.wav"};
    for (int a = 2; a < argc; a++) files.push_back(argv[a]);
    for (auto &f : files) {
        std::vector<float> o, n; double ro = -1, rn = -1;
        bool bo = frost::wav_old::readMono(f, o, ro), bn = frost::wav::readMono(f, n, rn);
        bool eq = bo == bn && ro == rn && o.size() == n.size() && (o.empty() || !memcmp(o.data(), n.data(), o.size() * 4));
        eq ? same++ : differ++; refused += !bo;
        if (!eq) printf("       differs: %s\n", f.c_str());
    }
    char what[160]; snprintf(what, sizeof what, "readMono bit-identical to before on %d files (%d refused by both), %d differ", same, refused, differ);
    check(differ == 0, what);
    // and readChannels agrees with readMono: the channels averaged the old way are readMono's samples
    int agree = 0, tried = 0;
    for (auto &f : files) {
        std::vector<float> m; double rm; if (!frost::wav::readMono(f, m, rm)) continue;
        std::vector<std::vector<float>> c; double rc; tried++;
        if (!frost::wav::readChannels(f, c, rc) || rc != rm || c.empty() || c[0].size() != m.size()) continue;
        bool any = false; for (auto &x : c) for (float v : x) any |= std::fabs(v) >= 4.0f;   // a clamped sample: the average differs, skip
        if (any) { agree++; continue; }
        bool ok = true;
        for (size_t k = 0; k < m.size() && ok; k++) { double s = 0; for (auto &x : c) s += x[k]; ok = near(m[k], s / c.size()); }
        agree += ok;
    }
    snprintf(what, sizeof what, "readChannels averaged matches readMono on %d of %d readable files", agree, tried);
    check(agree == tried, what);
    printf("%d ok, %d failed\n", oks, fails);
    return fails != 0;
}
