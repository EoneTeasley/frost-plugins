// Self-test for kit/fir.hpp: frost::kaiserLowpassFIR must give the SAME BYTES as the two designs it replaces,
// FrostChip/src/chip.hpp chip::Engine::design() and LookAtMe/src/frost808.hpp f808::Engine::design(), read from
// their own headers (not copies), at every oversampling factor they can use; then it is measured against
// PedalCircuits/src/audio.hpp audio::lowpass (the StreamOversampler's Kaiser design).
//   clang++ -std=c++17 -O3 -arch arm64 fir_test.cpp -o /tmp/fir_test && /tmp/fir_test
// Exit 0 = every byte comparison passed. A control: break one character of fir.hpp and this must exit 1.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
// Both engines keep fir and design() private; the test reads them without changing either engine's header.
#define private public
#include "../../FrostChip/src/chip.hpp"
#include "../../LookAtMe/src/frost808.hpp"
#undef private
#include "../../PedalCircuits/src/audio.hpp"
#include "../kit/fir.hpp"

static int fails = 0, oks = 0;
static void check(bool ok, const char *what) { (ok ? oks : fails)++; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); }
static bool sameBytes(const std::vector<double> &a, const std::vector<double> &b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(double)) == 0;
}
static int differingTaps(const std::vector<double> &a, const std::vector<double> &b) {
    if (a.size() != b.size()) return -1;
    int n = 0; for (size_t i = 0; i < a.size(); i++) n += std::memcmp(&a[i], &b[i], sizeof(double)) != 0; return n;
}
// |H| in dB at f (cycles per HIGH-rate sample)
static double gainDb(const std::vector<double> &h, double f) {
    std::complex<double> s = 0; for (size_t i = 0; i < h.size(); i++) s += h[i] * std::polar(1.0, -2 * M_PI * f * (double)i);
    return 20 * std::log10(std::max(1e-300, std::abs(s)));
}
struct Resp { double at40, at45, at50, at55, worstPast55, worstPast60, ripple40, minus6; };
// frequencies in fractions of the OUTPUT rate (os = high / output)
static Resp measure(const std::vector<double> &h, int os) {
    Resp r{}; auto g = [&](double fOut) { return gainDb(h, fOut / os); };
    r.at40 = g(0.40); r.at45 = g(0.45); r.at50 = g(0.50); r.at55 = g(0.55);
    r.worstPast55 = -1e9; r.worstPast60 = -1e9;
    for (double f = 0.55; f <= os * 0.5; f += 0.0005) { double d = g(f); r.worstPast55 = std::max(r.worstPast55, d); if (f >= 0.60) r.worstPast60 = std::max(r.worstPast60, d); }
    double lo = 1e9, hi = -1e9; for (double f = 0; f <= 0.40; f += 0.0005) { double d = g(f); lo = std::min(lo, d); hi = std::max(hi, d); }
    r.ripple40 = hi - lo;
    double a = 0.3, b = 0.6; for (int k = 0; k < 60; k++) { double c = 0.5 * (a + b); (g(c) > -6.0206 ? a : b) = c; } r.minus6 = 0.5 * (a + b);
    return r;
}

int main() {
    char buf[256];
    std::vector<double> kit;

    // 1. LookAtMe frost808: the engine's own design() through its own prepare(), oversample 1..16 (it uses 4, and 1 as
    //    the checks' control; FrostTrap ships this header with the default 4)
    for (int os = 1; os <= 16; os++) {
        f808::Engine e; e.oversample = os; e.prepare(48000);
        frost::kaiserLowpassFIR(kit, os);
        std::snprintf(buf, sizeof buf, "frost808 os=%-2d taps=%-3zu kit == f808::Engine::design() byte for byte", os, e.fir.size());
        check(sameBytes(kit, e.fir), buf);
    }
    // 2. FrostChip through its real prepare(): 48 kHz -> 8x, 96 kHz -> 4x, 192 kHz -> 2x (the rates it picks)
    const double rates[] = {44100, 48000, 88200, 96000, 176400, 192000};
    for (double sr : rates) {
        auto *e = new chip::Engine(); e->prepare(sr);
        frost::kaiserLowpassFIR(kit, e->os);
        std::snprintf(buf, sizeof buf, "chip prepare(%.0f) os=%d taps=%zu kit == chip::Engine::design() byte for byte", sr, e->os, e->fir.size());
        check(sameBytes(kit, e->fir), buf);
        delete e;
    }
    //    and its design() at every os 1..16 (its os==1 branch included)
    for (int os = 1; os <= 16; os++) {
        auto *e = new chip::Engine(); e->prepare(48000); e->os = os; e->design();
        frost::kaiserLowpassFIR(kit, os);
        std::snprintf(buf, sizeof buf, "chip os=%-2d taps=%-3zu kit == chip::Engine::design() byte for byte", os, e->fir.size());
        check(sameBytes(kit, e->fir), buf);
        delete e;
    }

    // 3. audio::lowpass (PedalCircuits/src/audio.hpp). Not a byte test: numbers only, nothing changes there.
    std::printf("\n-- audio::lowpass asked for the SAME filter (L = 24*os, fc = 1/os of Nyquist, beta 8): rounding only --\n");
    for (int os : {2, 4, 8}) {
        frost::kaiserLowpassFIR(kit, os);
        std::vector<double> h = audio::lowpass(24 * os, 1.0 / os, 8.0);
        double md = 0; for (size_t i = 0; i < h.size(); i++) md = std::max(md, std::fabs(h[i] - kit[i]));
        std::printf("os=%d: %d of %zu taps differ in their bytes, largest difference %.3g\n", os, differingTaps(h, kit), kit.size(), md);
    }
    std::printf("\n-- as each is USED (gains in dB; frequencies as fractions of the output rate) --\n");
    std::printf("%-44s %6s %8s %8s %8s %8s %9s %9s %8s %6s\n", "filter", "taps", "0.40", "0.45", "0.50", "0.55", ">=0.55", ">=0.60", "ripple", "-6dB@");
    for (int os : {2, 4, 8}) {
        struct Row { const char *name; std::vector<double> h; } rows[3];
        frost::kaiserLowpassFIR(kit, os);
        rows[0] = {"kit kaiserLowpassFIR (Chip, 808)", kit};
        rows[1] = {"StreamOversampler prepare(R) 32/R b10", audio::lowpass(32 * os + 1, 0.9 / os, 10.0)};
        rows[2] = {"StreamOversampler prepare(R,64) b10", audio::lowpass(64 * os + 1, 0.9 / os, 10.0)};
        for (auto &row : rows) {
            Resp r = measure(row.h, os);
            std::printf("os=%d %-38s %6zu %8.3f %8.2f %8.2f %8.2f %9.2f %9.2f %8.4f %6.4f\n", os, row.name, row.h.size(),
                        r.at40, r.at45, r.at50, r.at55, r.worstPast55, r.worstPast60, r.ripple40, r.minus6);
        }
    }
    std::printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
