// Writes the Bassbreaker measurement signal (tools/bbmeasure.hpp) to a WAV and prints its parts. With --check it also
// proves the file can be read back: it plays the file through the plugin's own engine offline (silent), late and
// quieter as a recording would be, finds the sync, and reads a frequency response and a clipping staircase out of it
// that must agree with the engine measured directly.
//   clang++ -std=c++17 -O3 -fno-math-errno -I../FrostSuite/kit tools/bbmeasure-make.cpp -o build/bbmeasure-make
//   build/bbmeasure-make <out.wav> [--check]
#include "bbmeasure.hpp"
#include "../src/bassbreaker15.hpp"
#include "../../PedalCircuits/tools/testkit.hpp"
#include <cstdio>
#include <cstring>

using namespace bbmeasure;
static int fails = 0;
static void check(bool ok, const char *what) { printf("  %s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }
static double dB(double v) { return 20 * std::log10(std::max(v, 1e-300)); }
// amplitude of hz in y[a, a + n)
static double lockin(const std::vector<float> &y, long a, long n, double hz) {
    testkit::LockIn L; for (long i = 0; i < n; i++) L.add(y[a + i], 2 * M_PI * hz * i / kFs, 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)));
    return std::abs(L.val());
}
// the response at hz read out of a recorded sweep that starts at sample `at`: a 60 ms window where the sweep passes hz
static double sweepGain(const std::vector<float> &rec, const std::vector<float> &file, long recAt, long fileAt, double hz) {
    const double t = kSweepSeconds * std::log(hz / kSweepF1) / std::log(kSweepF2 / kSweepF1);
    const long n = (long)(0.06 * kFs), o = (long)(t * kFs) - n / 2;
    double a = 0, b = 0; for (long i = 0; i < n; i++) { a += (double)rec[recAt + o + i] * rec[recAt + o + i]; b += (double)file[fileAt + o + i] * file[fileAt + o + i]; }
    return dB(std::sqrt(a / b));
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: bbmeasure-make <out.wav> [--check]\n"); return 2; }
    Signal s = make();
    audio::writeWav(argv[1], s.x, (int)kFs);
    double pk = 0; for (float v : s.x) pk = std::max(pk, (double)std::fabs(v));
    printf("%s: %.2f s, mono float, 48 kHz, peak %.1f dBFS\n", argv[1], s.x.size() / kFs, dB(pk));
    std::string last;
    for (auto &g : s.segs) { if (g.name == last) continue; last = g.name; printf("  %6.2f s  %s\n", g.start, g.name.c_str()); }
    if (argc < 3 || strcmp(argv[2], "--check")) return 0;

    printf("check: the file through the plugin's engine (Structure low, Gain 6, Master 10, head only), 1234 samples late, at 0.4 of its level\n");
    const double vfs = 3.27;                                   // file full scale as volts at the jack: 0 dBFS = +9.5 dBu peak
    auto setup = [](bassbreaker15::Engine &e) { e.prepare(kFs, 512); e.set(bassbreaker15::pOutput, (float)bassbreaker15::kHeadOut); e.set(bassbreaker15::pReverb, 0); e.set(bassbreaker15::pGain, 6); e.set(bassbreaker15::pMaster, 10); };
    bassbreaker15::Engine e; setup(e);
    std::vector<float> y(s.x.size()); for (size_t i = 0; i < y.size(); i++) y[i] = (float)(s.x[i] * vfs);
    for (size_t o = 0; o < y.size(); o += 256) e.process(&y[o], &y[o], (int)std::min<size_t>(256, y.size() - o));
    const long late = 1234; std::vector<float> rec(y.size() + 48000, 0.f);
    for (size_t i = 0; i < y.size(); i++) rec[i + late] = 0.4f * y[i];
    const long fileSync = (long)std::lround(s.segs[0].start * kFs), found = findSync(rec), delay = found - fileSync;
    printf("  sync found %ld samples late (put there: %ld + the engine's own %d)\n", delay, late, e.latency());
    check(std::labs(delay - late - e.latency()) <= 2, "the sync chirp is found to within 2 samples");
    // the frequency response from the quiet sweep against the engine measured tone by tone
    const Seg *lowSweep = nullptr; for (auto &g : s.segs) if (g.name == "sweep low") lowSweep = &g;
    const long fAt = (long)std::lround(lowSweep->start * kFs);
    double worst = 0, ref1k = 0, got1k = 0;
    const double freqs[] = {80, 160, 320, 640, 1000, 2500, 5000, 10000};
    std::vector<double> got, want;
    for (double hz : freqs) {
        got.push_back(sweepGain(rec, s.x, fAt + delay, fAt, hz));
        bassbreaker15::Engine t; setup(t); const int n = 24000; std::vector<float> b(n);
        for (int i = 0; i < n; i++) b[i] = (float)(1e-3 * std::sin(2 * M_PI * hz * i / kFs));
        for (int o = 0; o < n; o += 256) t.process(&b[o], &b[o], std::min(256, n - o));
        want.push_back(dB(lockin(b, 12000, 9600, hz) / 1e-3));
        if (hz == 1000) { got1k = got.back(); ref1k = want.back(); }
    }
    for (size_t k = 0; k < got.size(); k++) {            // shapes compared: both re their own 1 kHz (the recording's gain is unknown)
        const double d = (got[k] - got1k) - (want[k] - ref1k); worst = std::max(worst, std::fabs(d));
        printf("  %6.0f Hz: from the sweep %+6.2f dB, tone by tone %+6.2f dB (re 1 kHz)\n", freqs[k], got[k] - got1k, want[k] - ref1k);
    }
    check(worst < 1.0, "the response read from the sweep is the engine's own within 1 dB, 80 Hz to 10 kHz");
    {   // CONTROL: the same file through an amp with Treble on 10 must NOT pass as the Treble-5 amp
        bassbreaker15::Engine t; setup(t); t.set(bassbreaker15::pTreb, 10);
        std::vector<float> z(s.x.size()); for (size_t i = 0; i < z.size(); i++) z[i] = (float)(s.x[i] * vfs);
        for (size_t o = 0; o < z.size(); o += 256) t.process(&z[o], &z[o], (int)std::min<size_t>(256, z.size() - o));
        const long zd = t.latency(); double w2 = 0; const double z1k = sweepGain(z, s.x, fAt + zd, fAt, 1000);
        for (size_t k = 0; k < got.size(); k++) w2 = std::max(w2, std::fabs((sweepGain(z, s.x, fAt + zd, fAt, freqs[k]) - z1k) - (want[k] - ref1k)));
        printf("  with Treble on 10 the sweep reads up to %.1f dB away from the Treble-5 amp\n", w2);
        check(w2 > 1.0, "CONTROL: a different tone setting is caught by the same reading");
    }
    // the 440 Hz staircase: output against input, where it stops rising 6 dB a step
    printf("  440 Hz staircase (input dBFS -> output dB re the first step, and the step's rise):\n   ");
    double first = 0, prev = 0; int knee = 1;      // 1: not found yet (levels are all negative)
    for (auto &g : s.segs) if (g.name == "step 440") {
        const long a = (long)std::lround(g.start * kFs) + delay + 4800, n = 9600;
        const double v = dB(lockin(rec, a, n, 440));
        if (g.db == step440Db(0)) first = v; else if (knee > 0 && v - prev < 4.5) knee = (int)std::lround(g.db);
        printf(" %+.0f:%+.1f", g.db, v - first); prev = v;
    }
    printf("\n  the rise first falls under 4.5 dB a step at %d dBFS in\n", knee);
    check(knee > -60 && knee <= -18, "the staircase shows where the amp stops being clean (it must, well before the loudest step)");
    printf(fails ? "RED: %d failed\n" : "GREEN\n", fails);
    return fails;
}
