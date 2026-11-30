// MICRO AMP's checks (src/microamp.hpp): silent, numbers only. Build and run:
//   clang++ -std=c++17 -O2 -arch arm64 -o build/microamptest tools/microamptest.cpp && build/microamptest
// The reference is the schematic solved exactly at each frequency (nodal analysis, the TL061 as a one-pole op-amp with
// the datasheet's A0 and GBW, its 100 ohm output inside the loop, the amp's 1M on the jack) -- a different calculation
// from the engine's, which designs filters from a closed form. What each check would read if the thing it guards were
// broken is written beside it.
#include "../src/microamp.hpp"
#include "lighttest.hpp"
#include "testkit.hpp"
#include <chrono>
#include <complex>
#include <random>
#include <vector>

using namespace microamp;
using cd = std::complex<double>;

// the circuit, solved: jack volts per input volt at f (Hz), GAIN knob k (0..1)
static cd circuit(double f, double k) {
    using namespace part;
    const cd s(0, 2 * M_PI * f);
    const cd A = kA0 / (1.0 + s * kA0 / (2 * M_PI * kGBW));                  // the op-amp, one pole
    const cd Yf = 1.0 / R4 + s * C2, Yg = 1.0 / (r5(k) + R6 + 1.0 / (s * C3));
    const cd p = s * C1 * R2 / (1.0 + s * C1 * R2);                            // + input (R3 carries no current)
    const cd Y5 = s * C5, Yr = 1.0 / kRout, Y9 = 1.0 / R9, Yl = 1.0 / rLoad();
    // unknowns m (- input), o (output pin), q (C5 / R9), j (jack); the op-amp's source e = A (p - m) behind kRout
    std::vector<std::vector<cd>> M = {
        {Yg + Yf, -Yf, 0, 0},
        {-Yf + A * Yr, Yr + Yf + Y5, -Y5, 0},                                   // (o - A(p - m)) Yr + (o - m) Yf + (o - q) Y5 = 0
        {0, -Y5, Y5 + Y9, -Y9},
        {0, 0, -Y9, Y9 + Yl}};
    std::vector<cd> b = {0, A * Yr * p, 0, 0};
    return testkit::csolve(M, b)[3];
}

// the engine's gain at f: a steady sine, lock-in over whole cycles after it settles
static double engineDb(double fs, double f, double k, double amp = 0.01, int forceR = 0) {
    Engine e; e.forceR = forceR; e.prepare(fs, 512); e.set(kGain, (float)(100 * k)); e.reset();
    double settle = std::max(2.0, 8.0 / f), secs = settle + std::max(0.2, 40.0 / f);
    int n = (int)(secs * fs), from = (int)(settle * fs), lat = e.latency();
    testkit::LockIn in, out;
    for (int i = 0; i < n; i++) {
        double x = amp * std::sin(2 * M_PI * f * i / fs), y = e.processV(x);
        if (i >= from) { in.add(x, 2 * M_PI * f * (i - lat) / fs); out.add(y, 2 * M_PI * f * i / fs); }
    }
    return 20 * std::log10(std::abs(out.val()) / std::abs(in.val()));
}

// a block DFT magnitude at bin frequency f (Hann window)
static double dftAt(const std::vector<double> &x, double f, double fs) {
    cd s = 0; size_t n = x.size();
    for (size_t i = 0; i < n; i++) { double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)); s += w * x[i] * std::polar(1.0, -2 * M_PI * f * i / fs); }
    return std::abs(s) / (0.25 * n);
}

// the worst alias: energy in a clipped sine at frequencies that are NOT harmonics of it, relative to the fundamental
static double aliasDb(int forceR, double fs = 48000, double f0 = 4321, double amp = 0.5) {
    Engine e; e.forceR = forceR; e.prepare(fs, 512); e.set(kGain, 100); e.reset();
    int n = 1 << 15, skip = (int)fs;
    std::vector<double> y; y.reserve(n);
    for (int i = 0; i < skip + n; i++) { double v = e.processV(amp * std::sin(2 * M_PI * f0 * i / fs)); if (i >= skip) y.push_back(v); }
    double fund = dftAt(y, f0, fs), worst = 0;
    for (double f = 100; f < 0.45 * fs; f += 37.3) {                        // a comb of non-harmonic probes
        double nearest = std::round(f / f0) * f0; if (std::fabs(f - nearest) < 150) continue;
        worst = std::max(worst, dftAt(y, f, fs));
    }
    return 20 * std::log10(worst / fund);
}

int main() {
    printf("MICRO AMP\n");

    printf("1. gain in the band, against the parts (a wrong pot taper or a lost divider reads dB off)\n");
    for (double k : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        char w[96]; snprintf(w, sizeof w, "1 kHz gain, knob %.0f%%: engine minus the circuit solved (dB)", 100 * k);
        checkAbs(w, engineDb(48000, 1000, k) - 20 * std::log10(std::abs(circuit(1000, k))), 0.05);
    }
    printf("  knob 0 / 25 / 50 / 75 / 100%%: %.2f / %.2f / %.2f / %.2f / %.2f dB\n", part::gainDb(0), part::gainDb(0.25),
           part::gainDb(0.5), part::gainDb(0.75), part::gainDb(1));
    check("full gain, dB (ElectroSmash: 26.2)", part::gainDb(1), 26.2, 0.01);
    checkAbs("knob down, dB (ElectroSmash: 0; the plot reads ~0.5)", part::gainDb(0), 0.6);
    checkAbs("noon is inside the first 6 dB (reverse log: 'everything occurs between 0 and 50K')", std::max(0.0, part::gainDb(0.5) - 6.5), 0.0);

    printf("2. the whole response, every rate, against the circuit solved (a missing C3, GBW pole or coupling cap reads here)\n");
    for (double fs : {44100.0, 48000.0, 96000.0})
        for (double k : {0.0, 0.5, 1.0}) {
            double worst = 0, wf = 0;
            for (double f : {10.0, 20.0, 40.0, 100.0, 300.0, 1000.0, 3000.0, 6000.0, 10000.0, 14000.0, 18000.0}) {
                double d = engineDb(fs, f, k) - 20 * std::log10(std::abs(circuit(f, k)));
                if (std::fabs(d) > std::fabs(worst)) { worst = d; wf = f; }
            }
            char w[96]; snprintf(w, sizeof w, "%.1f kHz, knob %.0f%%: worst 10 Hz - 18 kHz (at %.0f Hz, dB)", fs / 1000, 100 * k, wf);
            checkAbs(w, worst, 0.15);
        }
    {
        double g1k = 20 * std::log10(std::abs(circuit(1000, 1))), g12 = 20 * std::log10(std::abs(circuit(12.5, 1)));
        double g20k = 20 * std::log10(std::abs(circuit(20000, 1)));
        printf("  full gain, the circuit: %.2f dB at 1 kHz, %.2f at 12.5 Hz, %.2f at 20 kHz\n", g1k, g12, g20k);
        checkAbs("12.5 Hz at full gain, dB (the analysis' plot: 23 dB)", g12 - 23, 0.6);
        // the analysis' SIMULATED plot reads about -0.6 dB here; the datasheet's 1 MHz op-amp, solved exactly, gives
        // -1.9 (its simulation's op-amp model is faster). Printed, not gated: the engine follows the datasheet (check 2).
        printf("  20 kHz below 1 kHz at full gain: %.2f dB with the datasheet's op-amp (the analysis' simulated plot: ~0.6)\n", g1k - g20k);
        double e20 = engineDb(96000, 20000, 1), e1 = engineDb(96000, 1000, 1);
        checkAbs("engine at 96 kHz: 20 kHz minus the circuit (dB)", e20 - g20k, 0.15);
        (void)e1;
    }

    printf("3. clean when it is not pushed (a stray nonlinearity reads as distortion)\n");
    {
        double fs = 48000, f0 = 1000; Engine e; e.prepare(fs, 512); e.set(kGain, 50); e.reset();
        int n = 1 << 15; std::vector<double> y;
        for (int i = 0; i < (int)fs + n; i++) { double v = e.processV(0.2 * std::sin(2 * M_PI * f0 * i / fs)); if (i >= (int)fs) y.push_back(v); }
        double fund = dftAt(y, f0, fs), harm = 0;
        for (int h = 2; h <= 10; h++) harm += std::pow(dftAt(y, h * f0, fs), 2);
        double thd = 10 * std::log10(harm) - 20 * std::log10(fund);
        printf("  0.2 V at noon: THD %.1f dB\n", thd);
        checkAbs("THD at 0.2 V, noon (dB, want under -90)", std::max(0.0, thd + 90), 0.0);
    }

    printf("4. pushed, it stops at the op-amp's swing, the same both ways (a missing limit reads 20 V)\n");
    {
        double fs = 48000; Engine e; e.prepare(fs, 512); e.set(kGain, 100); e.reset();
        double hi = 0, lo = 0;
        for (int i = 0; i < (int)(2 * fs); i++) { double v = e.processV(1.0 * std::sin(2 * M_PI * 200 * i / fs)); if (i > fs) { hi = std::max(hi, v); lo = std::min(lo, v); } }
        double want = part::kSwing * part::outGain();
        printf("  1 V at full gain: +%.3f / %.3f V at the jack (rails x divider = %.3f)\n", hi, lo, want);
        check("positive peak at the jack (V)", hi, want, 0.04);
        check("negative peak at the jack (V)", -lo, want, 0.04);
    }

    printf("5. driven into its rails it does not alias (control: no oversampling must read worse)\n");
    {
        double os = aliasDb(0), none = aliasDb(1);
        printf("  4321 Hz (not a divisor of the rate, so aliases miss the harmonics), 0.5 V, full gain at 48 kHz: worst alias %.1f dB oversampled, %.1f dB without\n", os, none);
        checkAbs("alias with the 4x oversampler (dB, want under -60)", std::max(0.0, os + 60), 0.0);
        checkAbs("control: without it, at least 15 dB worse (else the probe sees nothing)", std::max(0.0, os - none + 15), 0.0);
    }

    printf("6. reset() clears everything: a used engine renders as a fresh one (cabtest 3b's rule)\n");
    {
        Engine a, b; a.prepare(48000, 512); b.prepare(48000, 512); a.set(kGain, 80); b.set(kGain, 80);
        std::mt19937 rng(7); std::normal_distribution<double> nd(0, 0.8);
        for (int i = 0; i < 48000; i++) a.processV(nd(rng));
        a.set(kGain, 20); for (int i = 0; i < 300; i++) a.processV(nd(rng)); a.set(kGain, 80);
        a.reset(); b.reset();
        double worst = 0;
        for (int i = 0; i < 48000; i++) { double x = 0.3 * std::sin(2 * M_PI * 440 * i / 48000.0); worst = std::max(worst, std::fabs(a.processV(x) - b.processV(x))); }
        checkAbs("largest sample difference after reset (V)", worst, 0.0);
    }

    printf("7. the knob glides: turning it all the way at once makes no step (a jump reads as a click)\n");
    {
        double fs = 48000; Engine e; e.prepare(fs, 512); e.set(kGain, 0); e.reset();
        std::vector<float> x((int)fs);
        for (int i = 0; i < (int)x.size(); i++) x[i] = (float)(0.02 * std::sin(2 * M_PI * 220 * i / fs));
        std::vector<float> y = x; e.set(kInput, 1.0f);
        e.process(y.data(), y.data(), 12000); e.set(kGain, 100); e.process(y.data() + 12000, y.data() + 12000, (int)y.size() - 12000);
        double steady = 0, worst = 0;
        for (int i = 40000; i < (int)y.size(); i++) steady = std::max(steady, (double)std::fabs(y[i] - y[i - 1]));
        for (int i = 12001; i < 14000; i++) worst = std::max(worst, (double)std::fabs(y[i] - y[i - 1]));
        printf("  biggest sample-to-sample move: %.5f while turning, %.5f at full gain after\n", worst, steady);
        checkAbs("while turning, over the steady full-gain move (want <= 1.02)", std::max(0.0, worst / steady - 1.02), 0.0);
    }

    printf("8. latency() is where the sound is (a wrong report puts it out of time with the other tracks)\n");
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        Engine e; e.prepare(fs, 512); e.set(kGain, 50); e.reset();
        int peak = 0; double best = 0;
        for (int i = 0; i < 400; i++) { double y = std::fabs(e.processV(i == 0 ? 0.1 : 0.0)); if (y > best) { best = y; peak = i; } }
        char w[80]; snprintf(w, sizeof w, "%.1f kHz: impulse peak minus latency() (samples)", fs / 1000);
        checkAbs(w, peak - e.latency(), 1.0);
    }

    printf("9. cheap enough to run many (a pedal at 1%% of a core or less, SUITE.md)\n");
    {
        Engine e; e.prepare(48000, 512); e.set(kGain, 70);
        std::vector<float> buf(512); std::mt19937 rng(3); std::normal_distribution<float> nd(0, 0.2f);
        auto t0 = std::chrono::steady_clock::now(); int blocks = 48000 * 10 / 512;
        for (int b = 0; b < blocks; b++) { for (auto &v : buf) v = nd(rng); e.process(buf.data(), buf.data(), 512); }
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        printf("  10 s of audio in %.3f s: %.2f%% of a core (includes making the noise)\n", secs, 100 * secs / 10);
        checkAbs("share of a core (%, want under 1)", std::max(0.0, 100 * secs / 10 - 1), 0.0);
    }

    printf(fails ? "\nmicroamptest: %d FAILED\n" : "\nmicroamptest: all ok\n", fails);
    return fails ? 1 : 0;
}
