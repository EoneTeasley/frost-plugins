// ds1test: the Boss DS-1. The circuit (src/ds1_circuit.hpp, offline reference) against answers worked out by hand,
// then the plugin's LIGHT engine (src/ds1.hpp) graded against the circuit, and what the engine costs.
//   ds1test test [take.wav]      reference checks + engine vs circuit (sines; with a take also the take)
//   ds1test cost [take.wav]      the engine's share of one core at 48 kHz, FL's 208 buffers sliced 2..208
//   ds1test render in.wav out.wav [dist=0.5 tone=0.5 level=0.5 inpeak=0.5 engine=1]   files only, nothing is played
// Error budget, engine vs circuit (the circuit run at 4x, as the plugin ran it until 2026-11-22):
//   small signal (1 mV)               every knob corner, 60 Hz .. 8 kHz      within 0.5 dB
//   sines 50 mV .. 1 V, 110 Hz .. 2 kHz, Dist 0 / 50 / 100%                 RMS within 0.5 dB, waveform r >= 0.95
//   his take, Dist 20 / 70 / 100%    RMS within 1 dB; every third-octave band holding >= 1e-4 of the energy within 3 dB
// Control: build with -DDS1_PLANT (VR held stiff) and the sine grades must fail (12 of them on 2026-11-22; the take
// grades stay inside their looser limits under it: -0.3 dB RMS, 1.7 dB worst band).
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/ds1test.cpp -o ds1test
#include "ds1_circuit.hpp"
#include "testkit.hpp"
#include "ds1.hpp"
#include "lighttest.hpp"
#include <complex>
#include <chrono>
#include <ctime>
#include <random>

using cd = std::complex<double>;

// ================= the reference circuit against hand math (unchanged from the circuit plugin's test) ============
namespace ref {
using namespace ds1circuit;
using testkit::LockIn;   // tools/testkit.hpp, the pedal tests' one copy
static void settle(Circuit &c, double dt) { c.be = true; c.dt = 2e-5; c.settle(4.0); c.be = false; c.dt = dt; c.settle(0.05); }

using testkit::csolve;
static cd toneByHand(double f, double tone, double level) {
    cd s(0, 2 * M_PI * f);
    enum { LP, A11, HP, TW, LW, D7, B3, N };
    std::vector<std::vector<cd>> Y(N, std::vector<cd>(N, 0.0)); std::vector<cd> I(N, 0.0);
    auto G = [&](int a, int b, cd y) { if (a >= 0) Y[a][a] += y; if (b >= 0) Y[b][b] += y; if (a >= 0 && b >= 0) { Y[a][b] -= y; Y[b][a] -= y; } };
    auto GT = [&](int a, cd y) { Y[a][a] += y; I[a] += y * 1.0; };
    auto clampPos = [](double p) { return std::min(0.999, std::max(0.001, p)); };
    double tp = clampPos(tone), lp = clampPos(1 - level);
    GT(LP, 1 / 6.8e3); G(LP, -1, s * 100e-9);
    GT(A11, s * 22e-9); G(A11, HP, 1 / 2.2e3); G(HP, -1, 1 / 6.8e3);
    G(LP, TW, 1 / (20e3 * tp)); G(TW, HP, 1 / (20e3 * (1 - tp)));
    G(TW, LW, 1 / (100e3 * lp)); G(LW, -1, 1 / (100e3 * (1 - lp)));
    G(LW, D7, 1 / (10e3 + parts::k2SK30A_on)); G(D7, -1, 1 / 1e6); G(D7, B3, s * 47e-9);
    double rload = 1.0 / (1 / 10e3 + 1 / (1e3 + 1 / (1 / 100e3 + 1 / 1e6)));
    G(B3, -1, 1 / 1e6 + 1 / (352.8 * rload));
    return csolve(Y, I)[TW];
}
static void testCircuit() {
    printf("\n== the reference circuit (src/ds1_circuit.hpp) against hand math ==\n");
    double fs = 176400;
    DS1 *p = build(0.5, 0.5, 0.5); Circuit &c = p->c; settle(c, 1 / fs);
    check("reference VR = R24/R25 10k/10k from 9 V", c.V("VR"), 4.5, 0.005);
    const double Is = 99.13e-15, Bf = 352.8, VT = mna::VT;
    {   double ie = 3.9e-4;
        for (int i = 0; i < 200; i++) { double ic = ie * Bf / (Bf + 1), vb = 4.5 - ie / (Bf + 1) * 470e3, ve = vb - VT * std::log(ic / Is + 1); ie = ve / 10e3; }
        check("Q1 emitter (follower, R2 470k bias, R3 10k)", c.V("E1"), ie * 10e3, 0.005); }
    {   auto f = [&](double ic, double &vc) {
            double vbe = VT * std::log(ic / Is + 1), ib = ic / Bf, vb = vbe + (ic + ib) * 22, i7 = vb / 100e3 + ib;
            vc = vb + i7 * 470e3; return ic - ((9 - vc) / 10e3 - i7); };
        double lo = 1e-7, hi = 1e-3, vc = 0;
        for (int i = 0; i < 100; i++) { double m = std::sqrt(lo * hi); (f(m, vc) > 0 ? hi : lo) = m; }
        f(std::sqrt(lo * hi), vc);
        check("Q2 collector (self-biased by R7 470k / R6 100k)", c.V("C2"), vc, 0.005);
        check("light engine's Q2 bias = the reference's", ds1::booster().vc0, c.V("C2"), 0.002);
        check("light engine's Q2 base bias = the reference's", ds1::booster().vb0, c.V("B2"), 0.002); }
    check("IC1A follower sits at VR (R10 100k)", c.V("O1"), c.V("VR"), 0.005);
    check("IC1B output sits at VR (C8 blocks DC: DC gain 1)", c.V("O7"), c.V("VR"), 0.005);
    check("light engine's VR = the reference's (as loaded)", ds1::part::VR, c.V("VR"), 0.001);
    destroy(p);
    for (double dist : {1.0, 0.5}) for (double f : {100.0, 1000.0, 5000.0}) {
        DS1 *q = build(dist, 0.5, 0.5); Circuit &k = q->c; settle(k, 1 / fs);
        double amp = 1e-5, w = 2 * M_PI * f; long warm = (long)(fs * 0.6), meas = (long)(fs * std::ceil(0.05 * f) / f);
        LockIn a, b; double t = 0;
        for (long i = 0; i < warm + meas; i++) { t += 1 / fs; q->in->Vv = amp * std::sin(w * t); k.step();
            if (i >= warm) { a.add(k.V("O1"), w * t); b.add(k.V("O7"), w * t); } }
        double pos = std::min(0.999, std::max(0.001, dist));
        cd s(0, w), Zf = 1.0 / (1.0 / (100e3 * pos) + s * 100e-12), Zg = 100e3 * (1 - pos) + 4.7e3 + 1.0 / (s * 0.47e-6);
        cd H = 1.0 + Zf / Zg, A = 1e5 / (1.0 + s / (2 * M_PI * 1e6 / 1e5)), Hc = H / (1.0 + H / A);
        char lbl[90]; snprintf(lbl, 90, "IC1B gain at Dist %.0f%%, %.0f Hz", dist * 100, f);
        check(lbl, std::abs(b.val() / a.val()), std::abs(Hc), 0.01);
        destroy(q);
    }
    for (double tone : {0.0, 0.5, 1.0}) for (double f : {100.0, 500.0, 2000.0, 6000.0}) {
        DS1 *q = build(0.0, tone, 1.0); Circuit &k = q->c; settle(k, 1 / fs);
        double amp = 1e-4, w = 2 * M_PI * f; long warm = (long)(fs * 0.15), meas = (long)(fs * std::ceil(0.05 * f) / f);
        LockIn a, b; double t = 0;
        for (long i = 0; i < warm + meas; i++) { t += 1 / fs; q->in->Vv = amp * std::sin(w * t); k.step();
            if (i >= warm) { a.add(k.V("T") - k.V("VR"), w * t); b.add(k.V("TW") - k.V("VR"), w * t); } }
        char lbl[90]; snprintf(lbl, 90, "tone stack |TW/T| at Tone %.0f%%, %.0f Hz", tone * 100, f);
        check(lbl, std::abs(b.val() / a.val()), std::abs(toneByHand(f, tone, 1.0)), 0.02);
        destroy(q);
    }
    {   DS1 *q = build(0.5, 0.5, 0.5); Circuit &k = q->c; settle(k, 1 / fs);
        double w = 2 * M_PI * 220, t = 0, hi = -9, lo = 9;
        for (long i = 0; i < (long)(fs * 0.3); i++) { t += 1 / fs; q->in->Vv = 0.5 * std::sin(w * t); k.step();
            if (i > fs * 0.15) { double v = k.V("T") - k.V("VR"); hi = std::max(hi, v); lo = std::min(lo, v); } }
        double iMax = (7.5 - 4.5 - 0.65) / 2.2e3, vd = 1.752 * VT * std::log(iMax / 2.52e-9 + 1);
        check("clipped peak above VR (1N4148 at the R14-limited current)", hi, vd, 0.12);
        check("clipped peak below VR equals the one above", -lo, hi, 0.05);
        destroy(q); }
}
} // namespace ref

// ================= renders ======================================================================================
static std::vector<float> renderCircuit(const std::vector<float> &x, int rate, int os, double scale, double d, double t, double l) {
    audio::Oversampler O(os); auto up = O.up(x);
    auto *p = ds1circuit::build(d, t, l); ref::settle(p->c, 1.0 / (rate * os));
    std::vector<double> y(up.size());
    for (size_t i = 0; i < up.size(); i++) { p->in->Vv = up[i] * scale; p->c.step(); y[i] = p->vout(); }
    ds1circuit::destroy(p);
    return O.down(y);
}
static std::vector<float> renderEngine(const std::vector<float> &x, int rate, double scale, double d, double t, double l, int &lat) {
    ds1::Engine e; e.prepare(rate, 512); e.set(ds1::kDist, d * 100); e.set(ds1::kTone, t * 100); e.set(ds1::kLevel, l * 100);
    std::vector<float> y(x.size()); for (size_t i = 0; i < x.size(); i++) y[i] = (float)e.processV(x[i] * scale);
    lat = e.latency();
    return std::vector<float>(y.begin() + lat, y.end());    // aligned with the (zero-latency) offline render
}
static void testEngine() {
    printf("\n== light engine vs the circuit (circuit at 4x) ==\n");
    {   // the omega table
        double worst = 0; for (double x = -39; x < 399; x += 0.0137) worst = std::max(worst, std::fabs(lightnet::omega()(x) - lightnet::OmegaTable::exact(x)) / std::max(1.0, lightnet::OmegaTable::exact(x)));
        printf("  Wright omega table: worst relative error %.2g\n", worst);
        if (!(worst < 1e-5)) { printf("  omega table FAIL\n"); fails++; }
    }
    const int rate = 48000;
    // small signal: 1 mV, every knob corner
    for (double d : {0.0, 1.0}) for (double t : {0.0, 0.5, 1.0}) for (double l : {0.3, 1.0}) {
        double worst = 0, wf = 0;
        for (double f : {60.0, 200.0, 700.0, 2500.0, 8000.0}) {
            int N = rate / 2; std::vector<float> x(N); for (int i = 0; i < N; i++) x[i] = (float)(1e-3 * std::sin(2 * M_PI * f * i / rate));
            int lat; auto a = renderCircuit(x, rate, 4, 1.0, d, t, l), b = renderEngine(x, rate, 1.0, d, t, l, lat);
            double db = compare(a, b, N / 2).db; if (std::fabs(db) > std::fabs(worst)) { worst = db; wf = f; }
        }
        char lbl[100]; snprintf(lbl, 100, "small signal, Dist %3.0f%% Tone %3.0f%% Level %3.0f%%: worst dB (at %.0f Hz)", d * 100, t * 100, l * 100, wf);
        checkAbs(lbl, worst, 0.5);
    }
    // sines into clipping
    for (double d : {0.0, 0.5, 1.0}) for (double amp : {0.05, 0.2, 1.0}) for (double f : {110.0, 440.0, 2000.0}) {
        int N = rate; std::vector<float> x(N); for (int i = 0; i < N; i++) x[i] = (float)(amp * std::sin(2 * M_PI * f * i / rate));
        int lat; auto a = renderCircuit(x, rate, 4, 1.0, d, 0.5, 0.5), b = renderEngine(x, rate, 1.0, d, 0.5, 0.5, lat);
        Cmp c = compare(a, b, N / 2);
        bool ok = std::fabs(c.db) <= 0.5 && c.r >= 0.95; if (!ok) fails++;
        printf("  sine %4.0f mV %5.0f Hz Dist %3.0f%%: RMS %+5.2f dB (0.5), waveform r %.3f (0.95) %s\n", amp * 1000, f, d * 100, c.db, c.r, ok ? "ok" : "FAIL");
    }
}
static void testTake(const std::vector<float> &x, int rate, double scale) {
    for (double d : {0.2, 0.7, 1.0}) {
        int lat; auto a = renderCircuit(x, rate, 4, scale, d, 0.5, 0.5), b = renderEngine(x, rate, scale, d, 0.5, 0.5, lat);
        Cmp c = compare(a, b, rate / 2); double wf, worst = bandWorst(a, b, rate, wf, 1e-4);
        bool ok = std::fabs(c.db) <= 1.0 && std::fabs(worst) <= 3.0; if (!ok) fails++;
        printf("  take, Dist %3.0f%%: RMS %+5.2f dB (1.0), worst third-octave %+5.2f dB at %.0f Hz (3.0), waveform r %.3f %s\n",
               d * 100, c.db, worst, wf, c.r, ok ? "ok" : "FAIL");
    }
}

// FL's 208-sample buffer cut into 2..208-sample calls (it does that), 60 s of the take on a loop
static double cost(const std::vector<float> &take, bool automate) {
    const double fs = 48000; ds1::Engine e; e.prepare(fs, 208);
    std::vector<float> buf(208); std::mt19937 rng(1); size_t pos = 0; long total = 0, sinceKnob = 0; int step = 0;
    struct timespec a, b; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
    while (total < (long)(fs * 60)) {
        int n = 2 + (int)(rng() % 207);
        for (int i = 0; i < n; i++) { buf[i] = take[pos]; pos = (pos + 1) % take.size(); }
        if (automate && (sinceKnob += n) >= 64) { sinceKnob = 0; step++; }
        float k[4] = {70, 50, 50, 1};
        if (automate) { k[ds1::kDist] = 50 + 40 * std::sin(step * 0.013f); k[ds1::kTone] = 50 + 40 * std::sin(step * 0.01f); }
        for (int p = 0; p < 4; p++) e.set(p, k[p]);         // the adapter pushes every knob on every call
        e.process(buf.data(), buf.data(), n); total += n;
    }
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
    double cpu = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) * 1e-9;
    return cpu / (total / fs);
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "test";
    std::string takePath = argc > 2 ? argv[2] : "";
    if (mode == "test") {
        auto t0 = std::chrono::steady_clock::now();
        ref::testCircuit();
        testEngine();
        if (!takePath.empty()) {
            auto w = audio::readWav(takePath); w.mono.resize(std::min(w.mono.size(), (size_t)(6 * w.rate)));
            double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
            printf("\n== his take (peak set to 0.5 V), engine vs circuit ==\n"); testTake(w.mono, w.rate, 0.5 / pk);
        }
        printf("\n%d failed  (%.1f s)\n", fails, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        return fails ? 1 : 0;
    }
    if (mode == "cost") {
        std::vector<float> x;
        if (!takePath.empty()) { auto w = audio::readWav(takePath); x = w.mono; double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v)); for (auto &v : x) v *= (float)(0.5 / pk); }
        else { x.resize(48000); for (int i = 0; i < 48000; i++) x[i] = (float)(0.3 * std::sin(2 * M_PI * 110 * i / 48000.0)); }
        printf("DS-1 light engine at 48 kHz, FL's 208 buffers sliced 2..208 (60 s): %.3f%% of one core\n", 100 * cost(x, false));
        printf("  with Dist and Tone automated every 64 samples:                     %.3f%% of one core\n", 100 * cost(x, true));
        return 0;
    }
    if (mode == "render" && argc >= 4) {
        std::map<std::string, double> kv{{"dist", 0.5}, {"tone", 0.5}, {"level", 0.5}, {"inpeak", 0.5}, {"engine", 1}};
        for (int i = 4; i < argc; i++) { std::string a = argv[i]; auto e = a.find('='); kv[a.substr(0, e)] = atof(a.c_str() + e + 1); }
        auto w = audio::readWav(argv[2]); double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        int lat = 0;
        auto y = kv["engine"] > 0 ? renderEngine(w.mono, w.rate, kv["inpeak"] / pk, kv["dist"], kv["tone"], kv["level"], lat)
                                  : renderCircuit(w.mono, w.rate, 4, kv["inpeak"] / pk, kv["dist"], kv["tone"], kv["level"]);
        audio::writeWav(argv[3], y, w.rate);
        printf("rendered %s (volts, 1 V = full scale)\n", kv["engine"] > 0 ? "the light engine" : "the circuit at 4x");
        return 0;
    }
    fprintf(stderr, "usage: ds1test test [take.wav] | cost [take.wav] | render in.wav out.wav [dist= tone= level= inpeak= engine=]\n");
    return 2;
}
