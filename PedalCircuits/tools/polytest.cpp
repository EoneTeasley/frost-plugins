// Checks for the polyphonic octaver (src/octaver.hpp), offline, nothing played aloud.
//   polytest sines            each voice on clean sine tones 70-1200 Hz: loudness vs the input (ripple across pitch)
//                             and how much of its output is the octave it names (purity). Prints the kSumGain to use.
//   polytest chord            four chords: each note's octave in the chord against the note alone; POLY keeps every
//                             note's octave, MONO only the lowest note's
//   polytest onset            a low E note starting from silence: how long each voice takes to reach half loudness
//   polytest take take.wav    his take: each voice alone, in each 40 ms window with a clear guitar note, is its pitch
//                             the guitar's x1/4, x1/2, x2, x4 (same measure as tools/au_octcheck.cpp)
//   polytest score guitar.wav voice.wav ratio   chords too: the voice's spectrum against the guitar's moved by ratio
//   clang++ -std=c++17 -O3 -Isrc tools/polytest.cpp -o polytest
#include "octaver.hpp"
#include "audio.hpp"
#include "../tools/lighttest.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <algorithm>

using namespace pedals;
// OCT_PER / OCT_WIDTH in the environment try other band spacings and widths (the search behind kPerOct, kWidth)
static void tune(Octaver &o) {
    if (const char *p = getenv("OCT_PER")) o.perOct = atof(p);
    if (const char *w = getenv("OCT_WIDTH")) o.width = atof(w);
    if (const char *c = getenv("OCT_CYCLES")) o.pitchCycles = atof(c);
    o.prepare(44100);
}
static const char *kName[4] = {"-2", "-1", "+1", "+2"};
static const double kRatio[4] = {0.25, 0.5, 2, 4};

static void run(Octaver &o, const std::vector<double> &x, std::vector<double> y[4]) {
    for (int v = 0; v < 4; v++) y[v].assign(x.size(), 0);
    for (size_t i = 0; i < x.size(); i++) o.process(x[i], &y[0][i], &y[1][i], &y[2][i], &y[3][i]);
}
static double amp(const std::vector<double> &y, int rate, double f, size_t from) {     // lock-in amplitude at f
    double s = 0, c = 0; size_t n = 0;
    for (size_t i = from; i < y.size(); i++) { double ph = 2 * M_PI * f * i / rate; s += y[i] * std::sin(ph); c += y[i] * std::cos(ph); n++; }
    return 2 * std::hypot(s, c) / n;
}
static double rmsOf(const std::vector<double> &y, size_t from) { double e = 0; for (size_t i = from; i < y.size(); i++) e += y[i] * y[i]; return std::sqrt(e / (y.size() - from)); }

static double rmsW(const std::vector<double> &x, size_t i0, int W) { double s = 0; for (int j = 0; j < W && i0 + j < x.size(); j++) s += x[i0 + j] * x[i0 + j]; return std::sqrt(s / W); }

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "sines";
    const int rate = 44100;
    if (mode == "sines") {
        // amplitude 0.5 V (a guitar note in volts), 1 s each, measured over the last half
        double lo[4] = {1e9, 1e9, 1e9, 1e9}, hi[4] = {0, 0, 0, 0}, sum[4] = {0, 0, 0, 0}, worstPure[4] = {1, 1, 1, 1}; int nf = 0;
        printf("  f Hz |   -2 gain pure  |   -1 gain pure  |   +1 gain pure  |   +2 gain pure\n");
        for (double f = 70; f <= 1200; f *= std::pow(2.0, 1.0 / 12)) {
            Octaver o; tune(o);
            std::vector<double> x(rate); for (int i = 0; i < rate; i++) x[i] = 0.5 * std::sin(2 * M_PI * f * i / rate);
            std::vector<double> y[4]; run(o, x, y);
            bool show = nf % 6 == 0; if (show) printf("%6.1f |", f);
            for (int v = 0; v < 4; v++) {
                double want = f * kRatio[v];
                if (want * 1.15 > 0.45 * rate) { if (show) printf("        -        |"); continue; }
                double a = amp(y[v], rate, want, rate / 2), r = rmsOf(y[v], rate / 2) * std::sqrt(2.0);
                double g = a / 0.5, pure = r > 0 ? a / r : 0;
                lo[v] = std::min(lo[v], g); hi[v] = std::max(hi[v], g); sum[v] += g; worstPure[v] = std::min(worstPure[v], pure);
                if (show) printf("  %6.3f  %5.1f%% |", g, 100 * pure);
            }
            if (show) printf("\n");
            nf++;
        }
        printf("\n");
        for (int v = 0; v < 4; v++)
            printf("%s: gain %.3f..%.3f (ripple %.2f dB, mean %.3f), worst purity %.1f%%\n", kName[v], lo[v], hi[v],
                   20 * std::log10(hi[v] / lo[v]), sum[v] / nf, 100 * worstPure[v]);
        printf("mean gains should be 1.000 (the kNorm table in src/octaver.hpp scales them)\n"); (void)
0;
        return 0;
    }
    if (mode == "chord") {
        // chords of plucked notes (harmonics 1..6 at 1/n, decaying), 2 s each. For each note, its -1 and +1 in the
        // chord are measured against the SAME note played alone through the octaver: POLY must keep each note's
        // octave (within 6 dB of alone), MONO only the lowest note's (the others 20 dB or more under alone).
        struct Ch { const char *name; std::vector<double> f; } chords[] = {
            {"E5 power chord", {82.41, 123.47, 164.81}}, {"open E", {82.41, 123.47, 164.81, 207.65}},
            {"A minor", {110.0, 130.81, 164.81}}, {"G (high strings)", {196.0, 246.94, 293.66, 392.0}}};
        auto pluck = [&](const std::vector<double> &fs) {
            std::vector<double> x(2 * rate, 0.0);
            for (double f : fs) for (int h = 1; h <= 6; h++) for (int i = 0; i < 2 * rate; i++)
                x[i] += 0.15 / h * std::exp(-1.2 * i / rate) * std::sin(2 * M_PI * f * h * i / rate + h);
            return x;
        };
        int fails = 0;
        for (auto &ch : chords) {
            auto x = pluck(ch.f);
            for (int mono = 0; mono < 2; mono++) {
                Octaver o; tune(o); o.mono = mono; std::vector<double> y[4]; run(o, x, y);
                printf("%-17s %s:", ch.name, mono ? "MONO" : "POLY");
                for (int v = 1; v <= 2; v++) {                               // -1 and +1
                    printf("  %s", kName[v]);
                    for (size_t n = 0; n < ch.f.size(); n++) {
                        double want = ch.f[n] * kRatio[v]; bool shared = false;
                        for (size_t m = 0; m < ch.f.size(); m++)            // skip a frequency another note's harmonics also make in this voice
                            for (int h = 1; h <= 6; h++)
                                if (m != n && std::fabs(ch.f[m] * h * kRatio[v] / want - 1) < 0.01) shared = true;
                        if (shared) { printf(" [%.0f shared]", want); continue; }
                        Octaver a; tune(a); a.mono = mono; std::vector<double> ya[4]; run(a, pluck({ch.f[n]}), ya);
                        double rel = 20 * std::log10(std::max(1e-9, amp(y[v], rate, want, rate / 4) / amp(ya[v], rate, want, rate / 4)));
                        bool expect = !mono || n == 0, ok = expect ? rel > -6 : rel < -20;
                        if (!ok) fails++;
                        printf(" %.0f:%+.1f%s", want, rel, ok ? "" : "!");
                    }
                }
                printf("\n");
            }
        }
        printf("(dB against the note alone; ! = failed)\n%d failed\n", fails);
        return fails ? 1 : 0;
    }
    if (mode == "score" && argc >= 5) {
        // polytest score guitar.wav voice.wav ratio: does the voice's spectrum look like the guitar's spectrum moved by
        // the ratio (every note of a chord moved, which a pitch tracker cannot judge)? Per 186 ms window where the
        // guitar plays: cosine similarity of the voice's magnitude spectrum with the guitar's at f/ratio, 15-3000 Hz.
        // Controls in the same windows: the same voice against the guitar NOT moved, and moved by the wrong ratios.
        auto g = audio::readWav(argv[2]), y = audio::readWav(argv[3]); double ratio = atof(argv[4]);
        const int N = 8192; size_t len = std::min(g.mono.size(), y.mono.size());
        auto spec = [&](const std::vector<float> &x, size_t i0) {
            std::vector<double> re(N), im(N, 0.0);
            for (int i = 0; i < N; i++) re[i] = (i0 + i < x.size() ? x[i0 + i] : 0) * (0.5 - 0.5 * std::cos(2 * M_PI * i / N));
            for (int i = 1, j = 0; i < N; i++) { int bit = N >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
            for (int L = 2; L <= N; L <<= 1) { double a = -2 * M_PI / L;
                for (int i = 0; i < N; i += L) for (int k = 0; k < L / 2; k++) {
                    double c = std::cos(a * k), s = std::sin(a * k), xr = re[i + k + L / 2] * c - im[i + k + L / 2] * s, xi = re[i + k + L / 2] * s + im[i + k + L / 2] * c;
                    re[i + k + L / 2] = re[i + k] - xr; im[i + k + L / 2] = im[i + k] - xi; re[i + k] += xr; im[i + k] += xi; } }
            std::vector<double> m(N / 2); for (int i = 0; i < N / 2; i++) m[i] = std::hypot(re[i], im[i]); return m;
        };
        auto at = [&](const std::vector<double> &m, double bin) { int b = (int)bin; double t = bin - b; return b + 1 < (int)m.size() ? m[b] * (1 - t) + m[b + 1] * t : 0.0; };
        double gmax = 0; for (size_t i = 0; i + N < len; i += N / 2) gmax = std::max(gmax, rmsW(std::vector<double>(g.mono.begin() + i, g.mono.begin() + i + N), 0, N));
        const double rs[] = {0.25, 0.5, 1, 2, 4}; std::vector<double> sc[5]; int b0 = (int)(15.0 * N / g.rate), b1 = (int)(3000.0 * N / g.rate);
        for (size_t i = 0; i + N < len; i += N / 2) {
            if (rmsW(std::vector<double>(g.mono.begin() + i, g.mono.begin() + i + N), 0, N) < 0.1 * gmax) continue;
            auto X = spec(g.mono, i), Y = spec(y.mono, i);
            for (int q = 0; q < 5; q++) {
                double num = 0, yy = 0, pp = 0;
                for (int k = b0; k <= b1; k++) { double p = at(X, k / rs[q]); num += Y[k] * p; yy += Y[k] * Y[k]; pp += p * p; }
                sc[q].push_back(yy > 0 && pp > 0 ? num / std::sqrt(yy * pp) : 0);
            }
        }
        printf("%-28s ratio %-4g windows %3zu   similarity to the guitar moved by:", argv[3] + std::max(0, (int)strlen(argv[3]) - 28), ratio, sc[0].size());
        for (int q = 0; q < 5; q++) { auto v = sc[q]; std::sort(v.begin(), v.end()); double med = v.empty() ? 0 : v[v.size() / 2];
            printf("  x%g %.2f%s", rs[q], med, std::fabs(rs[q] - ratio) < 1e-9 ? "*" : ""); }
        printf("   (median; * = the one it should be)\n");
        return 0;
    }
    if (mode == "onset") {
        for (double f : {82.41, 196.0, 659.3}) {
            std::vector<double> x(rate, 0.0); int s0 = rate / 4;
            for (int i = s0; i < rate; i++) x[i] = 0.5 * std::sin(2 * M_PI * f * (i - s0) / rate);
            Octaver o; tune(o); std::vector<double> y[4]; run(o, x, y);
            printf("%6.1f Hz:", f);
            for (int v = 0; v < 4; v++) {
                double want = f * kRatio[v];
                if (want * 1.15 > 0.45 * rate) continue;
                // the voice's envelope: rms over the one period of the wanted pitch ENDING at i; the time its centre reaches half the final level
                int P = (int)(rate / want) + 1; double fin = rmsW(y[v], rate - 2 * P, P); int t = -1;
                for (int i = s0; i < rate; i += 8) if (rmsW(y[v], i - P, P) >= 0.5 * fin) { t = i - P / 2 - s0; break; }
                printf("  %s %5.1f ms", kName[v], t < 0 ? -1.0 : 1000.0 * t / rate);
            }
            printf("\n");
        }
        return 0;
    }
    if (mode == "take" && argc >= 3) {
        auto w = audio::readWav(argv[2]);
        if (w.rate != rate) { printf("take is %d Hz, expected %d\n", w.rate, rate); return 1; }
        std::vector<double> x(w.mono.begin(), w.mono.begin() + std::min(w.mono.size(), (size_t)(20 * rate)));
        for (auto &v : x) v *= 5.5;                                         // volts, as the plugin feeds it
        const int W = (int)(0.040 * rate), hop = W / 2;
        std::vector<double> f0in; double inMax = 0;
        for (size_t i = 0; i + 2 * W < x.size(); i += hop) inMax = std::max(inMax, rmsW(x, i, W));
        for (size_t i = 0; i + 2 * W < x.size(); i += hop) f0in.push_back(rmsW(x, i, W) > 0.05 * inMax ? yin(x, i, W, rate, 70, 700) : 0);
        int notes = 0; for (double f : f0in) notes += f > 0;
        printf("windows with a clear guitar note: %d of %zu\n", notes, f0in.size());
        for (int mono = 0; mono < 2; mono++) {
            Octaver o; tune(o); o.mono = mono; std::vector<double> y[4]; run(o, x, y);
            printf("%s:\n", mono ? "MONO" : "POLY");
            for (int v = 0; v < 4; v++) {
                int hist[6] = {0}, hit = 0, silent = 0, k = 0; const double rs[5] = {0.25, 0.5, 1, 2, 4};
                double yMax = 0; for (size_t i = 0; i + 2 * W < y[v].size(); i += hop) yMax = std::max(yMax, rmsW(y[v], i, W));
                for (size_t i = 0; i + 2 * W < x.size() && k < (int)f0in.size(); i += hop, k++) {
                    if (f0in[k] <= 0) continue;
                    double fo = rmsW(y[v], i, W) > 0.02 * yMax ? yin(y[v], i, W, rate, 15, 4000) : 0;
                    if (fo <= 0) { silent++; continue; }
                    if (std::fabs(1200 * std::log2(fo / (f0in[k] * kRatio[v]))) < 60) hit++;
                    int bb = 5; for (int q = 0; q < 5; q++) if (std::fabs(1200 * std::log2(fo / (f0in[k] * rs[q]))) < 60) bb = q; hist[bb]++;
                }
                printf("  %s on its note %5.1f%%, no clear pitch %5.1f%%   (x1/4 %d, x1/2 %d, x1 %d, x2 %d, x4 %d, other %d)  loudest %.2f V vs input %.2f V\n",
                       kName[v], 100.0 * hit / notes, 100.0 * silent / notes, hist[0], hist[1], hist[2], hist[3], hist[4], hist[5], yMax, inMax);
                if (argc > 3) audio::writeWav(std::string(argv[3]) + "/" + (mono ? "mono" : "poly") + kName[v] + ".wav",
                                              std::vector<float>(y[v].begin(), y[v].end()), rate);
            }
        }
        return 0;
    }
    fprintf(stderr, "usage: polytest sines | chord | onset | take take.wav [outdir] | score guitar.wav voice.wav ratio\n");
    return 2;
}
