// yeern_line: the YEERN 101 sound played offline, for measuring against the song with the same scripts. Plays nothing.
//   ./tools/yeern_line line out.wav [bars]         the song's one-bar bass line (138 BPM): a six-hit roll into a held D#1,
//                                                  E1 on beat 2, D#1 on beat 3, cut on beat 4 (hit times measured off the stem)
//                                                  MIDI: every start and end on a multiple of 10 ticks of 960 (= 1 tick of FL's
//                                                  default 96), each note ending 10 ticks before the next, so the gaps survive
//   ./tools/yeern_line one out.wav [note] [hold s] one held note
//   ./tools/yeern_line mid out.mid [bars]          the same line as a MIDI file (to drag into FL's piano roll)
//   id=value pairs after that override controls (f808 ids), for fitting:  ./tools/yeern_line one x.wav 27 0.43 5=30 8=0.2
#include "../src/frost808.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
using namespace f808;
static const double SR = 44100;
struct Ev { double t; int on, note; float vel; };
static const double kBar = 240.0 / 138.0;                            // s: the song is 138 BPM (its bar repeats every 1.73913 s, sample for sample)
static const double kRoll[6] = {0, 0.0384, 0.0779, 0.1179, 0.1589, 0.2006};   // the roll's hits, s after the bar starts (steady to 0.2 ms bar to bar)
static std::vector<Ev> line(int bars) {
    std::vector<Ev> ev; const double beat = kBar / 4, gap = 0.001;
    for (int b = 0; b < bars; b++) { const double t = 0.05 + b * kBar;
        for (int i = 0; i < 6; i++) { ev.push_back({t + kRoll[i], 1, 27, 1}); ev.push_back({t + (i < 5 ? kRoll[i + 1] : beat) - gap, 0, 27, 0}); }
        ev.push_back({t + beat, 1, 28, 1}); ev.push_back({t + 2 * beat - gap, 0, 28, 0});
        ev.push_back({t + 2 * beat, 1, 27, 1}); ev.push_back({t + 3 * beat - 0.012, 0, 27, 0}); }
    return ev;
}
static void writeWav(const char *path, const std::vector<float> &x) {       // the suite's one WAV writer (SUITE.md rule 1)
    if (!frost::wav::writeChannels(path, std::vector<std::vector<float>>{x}, SR, frost::wav::Format::pcm16)) fprintf(stderr, "could not write %s\n", path);
}
static void var(std::vector<uint8_t> &o, uint32_t v) { uint8_t b[5]; int n = 0; b[n++] = v & 127; while (v >>= 7) b[n++] = 0x80 | (v & 127); while (n) o.push_back(b[--n]); }
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "see the top of tools/yeern_line.cpp\n"); return 1; }
    const std::string cmd = argv[1];
    int idx = -1; for (int i = 0; i < kNumPresets; i++) if (!strcmp(kPresets[i].name, "YEERN 101")) idx = i;
    if (idx < 0) { fprintf(stderr, "no YEERN 101 sound\n"); return 1; }
    float p[kNumParams]; presetValues(idx, p);
    std::vector<double> nums;
    for (int i = 3; i < argc; i++) { const char *eq = strchr(argv[i], '='); if (eq) { int id = atoi(argv[i]); if (id >= 0 && id < kNumParams) p[id] = (float)atof(eq + 1); } else nums.push_back(atof(argv[i])); }
    std::vector<Ev> ev; double secs = 0;
    if (cmd == "one") { int note = nums.size() > 0 ? (int)nums[0] : 27; double hold = nums.size() > 1 ? nums[1] : 0.43; ev = {{0.05, 1, note, 1}, {0.05 + hold, 0, note, 0}}; secs = hold + 0.5; }
    else { int bars = nums.size() > 0 ? (int)nums[0] : 2; ev = line(bars); secs = 0.05 + bars * kBar + 0.2; }
    if (cmd == "mid") {       // one track, 960 ticks a beat, 138.00 BPM
        const double tick = (kBar / 4) / 960; std::vector<uint8_t> t; uint32_t last = 0;
        const uint32_t us = (uint32_t)std::lround(kBar / 4 * 1e6); var(t, 0); t.insert(t.end(), {0xFF, 0x51, 3, (uint8_t)(us >> 16), (uint8_t)(us >> 8), (uint8_t)us});
        std::vector<uint32_t> at(ev.size());
        for (size_t i = 0; i < ev.size(); i++) at[i] = (uint32_t)std::lround((ev[i].t - 0.05) / tick / 10.0) * 10;
        for (size_t i = 0; i + 1 < ev.size(); i++) if (!ev[i].on && ev[i + 1].on && at[i] + 10 > at[i + 1]) at[i] = at[i + 1] - 10;   // a note ends 10 ticks before the next starts
        for (size_t i = 0; i < ev.size(); i++) { const Ev &e = ev[i]; var(t, at[i] - last); last = at[i]; t.insert(t.end(), {(uint8_t)(e.on ? 0x90 : 0x80), (uint8_t)e.note, (uint8_t)(e.on ? 110 : 0)}); }
        var(t, 0); t.insert(t.end(), {0xFF, 0x2F, 0});
        FILE *f = fopen(argv[2], "wb"); if (!f) { perror(argv[2]); return 1; }
        const uint8_t head[14] = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x03, 0xC0}; fwrite(head, 1, 14, f);
        const uint32_t n = (uint32_t)t.size(); const uint8_t th[8] = {'M', 'T', 'r', 'k', (uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n}; fwrite(th, 1, 8, f); fwrite(t.data(), 1, n, f); fclose(f);
        printf("%s: %zu notes, %.2f BPM\n", argv[2], ev.size() / 2, 240 / kBar); return 0;
    }
    Engine e; e.prepare(SR); std::memcpy(e.p, p, sizeof e.p);
    std::vector<float> out((size_t)(secs * SR)); size_t k = 0;
    for (size_t i = 0; i < out.size(); i++) {
        while (k < ev.size() && ev[k].t * SR <= i) { if (ev[k].on) e.noteOn(ev[k].note, ev[k].vel); else e.noteOff(ev[k].note); k++; }
        out[i] = e.next();
    }
    double pk = 0; for (float v : out) pk = std::max(pk, (double)std::fabs(v));
    writeWav(argv[2], out); printf("%s: %.2f s, peak %.3f\n", argv[2], secs, pk); return 0;
}
