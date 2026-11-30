// backfix_biquad: proves a pedal header renders the SAME audio before and after its local `Biquad` moved onto the
// suite's one frost::Biquad (FrostSuite/kit/biquad.hpp). Silent: it writes raw floats to a file and prints numbers;
// nothing is played. Build one binary per header copy (old copy first on the include path, or the live src/):
//   clang++ -std=c++17 -O3 -arch arm64 -DPEDAL_NS=tubescreamer -DPEDAL_HEADER='"tubescreamer.hpp"' \
//           -I <dir holding the header> -I src tools/backfix_biquad.cpp -o /private/tmp/.../bf_ts_old
//   bf render out.bin [nudge]     every knob extreme, each Indexed choice, knob moves mid-render, 3 sample rates
//   bf cmp a.bin b.bin            sample count, bit-identical count, max |a-b|; exit 0 when max |a-b| <= 1e-6
// "nudge" scales the input by (1 + 1e-7): the control that shows the compare can see a tiny change.
#include PEDAL_HEADER
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace P = PEDAL_NS;

static std::vector<float> signal(double fs, double secs, double nudge) {
    size_t n = (size_t)(fs * secs); std::vector<float> x(n);
    uint32_t r = 12345;
    for (size_t i = 0; i < n; i++) {
        double t = i / fs, u = (double)i / n, v;
        r = r * 1664525u + 1013904223u; double noise = ((r >> 8) / 16777216.0) * 2 - 1;
        if (u < 0.30) v = 0.30 * std::sin(2 * M_PI * (40 * t + 0.5 * 4000 * t * t / (0.30 * secs)));   // sweep 40 Hz up
        else if (u < 0.45) v = 0.9 * noise;                                                          // loud noise
        else if (u < 0.50) v = (i == (size_t)(0.45 * n)) ? 1.0 : 0.0;                                // impulse, silence
        else if (u < 0.80) v = 1.0 * std::sin(2 * M_PI * 110 * t) + 0.3 * std::sin(2 * M_PI * 1650 * t);   // hot chord
        else v = 0.02 * std::sin(2 * M_PI * 440 * t) + 0.01 * noise;                                 // quiet tail
        x[i] = (float)(v * nudge);
    }
    return x;
}

struct Case { std::vector<float> v; int moveId = -1; float moveA = 0, moveB = 0; };

static std::vector<Case> cases() {
    const size_t N = P::kInfo.paramCount; std::vector<Case> c;
    std::vector<float> def(N), lo(N), hi(N);
    for (size_t i = 0; i < N; i++) { def[i] = P::kParams[i].def; lo[i] = P::kParams[i].min; hi[i] = P::kParams[i].max; }
    c.push_back({def}); c.push_back({lo}); c.push_back({hi});
    for (size_t i = 0; i < N; i++) {
        auto a = def; a[i] = lo[i]; c.push_back({a});
        a = def; a[i] = hi[i]; c.push_back({a});
        if (P::kParams[i].unit == frost::Unit::Indexed)
            for (int k = (int)lo[i]; k <= (int)hi[i]; k++) { a = hi; a[i] = (float)k; c.push_back({a}); a = lo; a[i] = (float)k; c.push_back({a}); }
        Case m{def}; m.moveId = (int)i; m.moveA = hi[i]; m.moveB = lo[i]; c.push_back(m);   // automation mid-render
    }
    return c;
}

static int render(const char *path, double nudge) {
    FILE *f = std::fopen(path, "wb"); if (!f) { std::printf("cannot write %s\n", path); return 2; }
    const int slices[] = {208, 2, 64, 1, 113, 208, 37};
    double sum2 = 0; size_t total = 0; int nc = 0;
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        auto x = signal(fs, 0.75, nudge);
        for (auto &cs : cases()) {
            P::Engine e; for (size_t i = 0; i < cs.v.size(); i++) e.set((int)i, cs.v[i]);
            e.prepare(fs, 208); e.reset(); for (size_t i = 0; i < cs.v.size(); i++) e.set((int)i, cs.v[i]);
            std::vector<float> L = x, R = x; size_t pos = 0; int si = 0;
            while (pos < L.size()) {
                if (cs.moveId >= 0 && pos >= L.size() / 2 && pos < L.size() / 2 + 300) e.set(cs.moveId, cs.moveA);
                if (cs.moveId >= 0 && pos >= 3 * L.size() / 4 && pos < 3 * L.size() / 4 + 300) e.set(cs.moveId, cs.moveB);
                int n = (int)std::min<size_t>(slices[si++ % 7], L.size() - pos);
                e.process(L.data() + pos, R.data() + pos, n); pos += n;
            }
            std::fwrite(L.data(), sizeof(float), L.size(), f); std::fwrite(R.data(), sizeof(float), R.size(), f);
            for (size_t i = 0; i < L.size(); i++) sum2 += (double)L[i] * L[i];
            total += L.size(); nc++;
        }
    }
    std::fclose(f);
    std::printf("rendered %d cases, %zu samples per channel, output RMS %.6g (not silent: %s)\n", nc, total,
                std::sqrt(sum2 / total), sum2 > 0 ? "yes" : "NO");
    return 0;
}

static std::vector<float> load(const char *p) {
    std::vector<float> v; FILE *f = std::fopen(p, "rb"); if (!f) return v;
    float b[4096]; size_t k; while ((k = std::fread(b, sizeof(float), 4096, f)) > 0) v.insert(v.end(), b, b + k);
    std::fclose(f); return v;
}

static int cmp(const char *a, const char *b) {
    auto x = load(a), y = load(b);
    if (x.empty() || x.size() != y.size()) { std::printf("size mismatch: %zu vs %zu\n", x.size(), y.size()); return 1; }
    size_t same = 0, first = (size_t)-1; double mx = 0; int nonfinite = 0;
    for (size_t i = 0; i < x.size(); i++) {
        if (std::memcmp(&x[i], &y[i], sizeof(float)) == 0) same++; else if (first == (size_t)-1) first = i;
        if (!std::isfinite(x[i]) || !std::isfinite(y[i])) nonfinite++;
        double d = std::fabs((double)x[i] - (double)y[i]); if (d > mx) mx = d;
    }
    std::printf("samples %zu, bit-identical %zu (%s), max |a-b| %.3g, first differing index %lld, non-finite %d -> %s\n",
                x.size(), same, same == x.size() ? "all" : "NOT all", mx, first == (size_t)-1 ? -1LL : (long long)first,
                nonfinite, mx <= 1e-6 && nonfinite == 0 ? "SAME" : "DIFFERENT");
    return mx <= 1e-6 && nonfinite == 0 ? 0 : 1;
}

int main(int argc, char **argv) {
    std::string m = argc > 1 ? argv[1] : "";
    if (m == "render" && argc > 2) return render(argv[2], argc > 3 && std::string(argv[3]) == "nudge" ? 1 + 1e-7 : 1.0);
    if (m == "cmp" && argc > 3) return cmp(argv[2], argv[3]);
    std::printf("usage: bf render out.bin [nudge] | bf cmp a.bin b.bin\n"); return 2;
}
