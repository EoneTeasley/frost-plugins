// Grades the LIGHT Blue Box + Phase 90 (src/bluebox90.hpp) against the circuit simulations it replaces (src/circuits.hpp,
// src/octaves.hpp solved by src/mna.hpp, streamed by src/engine.hpp / src/rig.hpp: the plugin as it was until
// 2026-11-22). Nothing here plays sound: every result is a number from a silent offline render.
//   bbp90test test [take.wav]     the checks (exit 1 on any FAIL)
//   bbp90test cost [take.wav]     CPU at 48 kHz in FL's 208-sample buffers sliced 2..208
//   bbp90test render in.wav out.wav [engine=1 fuzz=1 phase=1 oct=1 out=70 speed=40 inpeak=0.5]
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/bbp90test.cpp -o bbp90test
// Controls: -DBBP_PLANT_VB (VB held at 4.5 V) and -DBBP_PLANT_JFET (the JFETs never saturate) must each fail checks.
#include "rig.hpp"
#include "bluebox90.hpp"
#include "lighttest.hpp"
#include "../tools/octaver_ref.hpp"
#include "audio.hpp"
#include <chrono>
#include <ctime>
#include <map>
#include <random>
#include <string>

using namespace pedals;

// ---------------------------------------------------------------------------------------------------- the fuzz
static std::vector<float> fuzzRef(const std::vector<float> &x, int rate, double scale, double out, double rateHz = 0) {
    Engine e(Kind::Fuzz); e.rateHz = rateHz; e.prepare(rate, out, 0);
    std::vector<float> y(x.size()); for (size_t i = 0; i < x.size(); i++) y[i] = (float)e.processV(x[i] * scale);
    return y;   // latency (L-1)/R: 64 at 2x, as the light engine's
}
static std::vector<float> fuzzLight(const std::vector<float> &x, int rate, double scale, double out) {
    bluebox90::Fuzz f; f.prepare(rate); f.setOutput(out); f.reset();
    std::vector<float> y(x.size()); for (size_t i = 0; i < x.size(); i++) y[i] = (float)f.processV(x[i] * scale);
    return y;
}
static void testFuzz(const std::vector<float> *take, int takeRate, double takeScale) {
    printf("\n== the FUZZ (Blue Box at Blend 0): light engine vs the circuit as the plugin ran it (2x) ==\n");
    const int rate = 44100;
    for (double out : {0.3, 0.7, 1.0}) for (double amp : {0.02, 0.1, 0.5}) for (double f : {82.4, 220.0, 660.0}) {
        int N = rate * 3 / 2; std::vector<float> x(N);
        for (int i = 0; i < N; i++) x[i] = (float)(amp * std::sin(2 * M_PI * f * i / rate) * std::min(1.0, i / (0.01 * rate)));
        auto a = fuzzRef(x, rate, 1, out), b = fuzzLight(x, rate, 1, out);
        Cmp c = compare(a, b, rate / 2); double wf, worst = bandWorst(std::vector<float>(a.begin() + rate / 2, a.end()), std::vector<float>(b.begin() + rate / 2, b.end()), rate, wf, 1e-3);
        bool ok = std::fabs(c.db) <= 0.5 && std::fabs(worst) <= 2.0; if (!ok) fails++;
        printf("  sine %3.0f mV %5.1f Hz, Output %3.0f%%: RMS %+5.2f dB (0.5), worst third-octave %+5.2f dB at %5.0f Hz (2.0), r %.3f %s\n",
               amp * 1000, f, out * 100, c.db, worst, wf, c.r, ok ? "ok" : "FAIL");
    }
    {   // a note stopping: the envelope's release (the 47 uF reservoir) must let go the same way
        int N = rate * 3; std::vector<float> x(N);
        for (int i = 0; i < N; i++) x[i] = i < rate ? (float)(0.3 * std::sin(2 * M_PI * 110 * i / rate) * std::exp(-2.0 * i / rate)) : 0.f;
        auto a = fuzzRef(x, rate, 1, 0.7), b = fuzzLight(x, rate, 1, 0.7);
        for (double t0 : {0.2, 0.6, 0.9}) {
            Cmp c = compare(std::vector<float>(a.begin() + (int)(t0 * rate), a.begin() + (int)((t0 + 0.1) * rate)),
                            std::vector<float>(b.begin() + (int)(t0 * rate), b.begin() + (int)((t0 + 0.1) * rate)), 0);
            char l[100]; snprintf(l, 100, "decaying note, RMS at %.1f s (dB)", t0); checkAbs(l, c.db, 0.5);
        }
    }
    if (take) {
        auto a = fuzzRef(*take, takeRate, takeScale, 0.7), b = fuzzLight(*take, takeRate, takeScale, 0.7);
        Cmp c = compare(a, b, takeRate / 2); double wf, worst = bandWorst(a, b, takeRate, wf, 1e-4);
        bool ok = std::fabs(c.db) <= 0.5 && std::fabs(worst) <= 1.5; if (!ok) fails++;
        printf("  his take, Output 70%%: RMS %+5.2f dB (0.5), worst third-octave %+5.2f dB at %.0f Hz (1.5), waveform r %.3f %s\n",
               c.db, worst, wf, c.r, ok ? "ok" : "FAIL");
        {   // VB, the 4.5 V bias node: the fuzz's own current pumps it about +-20 mV on his take (it moves the
            // Schmitt's thresholds). Graded on its own: its effect on the output is under the tolerances above
            Engine e(Kind::Fuzz); e.prepare(takeRate, 0.7, 0);
            bluebox90::Fuzz f; f.prepare(takeRate); f.setOutput(0.7); f.reset();
            std::vector<double> va, vb; for (float x : *take) { e.processV(x * takeScale); f.processV(x * takeScale); va.push_back(e.p->c.V("VB")); vb.push_back(f.vbNow()); }
            auto swing = [&](const std::vector<double> &v) { double m = 0, s = 0; size_t n = 0; for (size_t i = takeRate / 2; i < v.size(); i++) { m += v[i]; n++; } m /= n;
                for (size_t i = takeRate / 2; i < v.size(); i++) s += (v[i] - m) * (v[i] - m); return std::sqrt(s / n); };
            check("VB's swing on his take (rms, V)", swing(vb), swing(va), 0.10);
        }
        // context, not a grade: how far the plugin's own 2x circuit was from the circuit at 16x, on the same take
        auto t = fuzzRef(*take, takeRate, takeScale, 0.7, 16.0 * takeRate);
        Cmp c1 = compare(t, a, takeRate / 2), c2 = compare(t, b, takeRate / 2); double w1f, w2f;
        double w1 = bandWorst(t, a, takeRate, w1f, 1e-4), w2 = bandWorst(t, b, takeRate, w2f, 1e-4);
        printf("  (context) vs the circuit at 16x: the old plugin %+5.2f dB, worst band %+5.2f dB at %.0f Hz, r %.3f;"
               " the light engine %+5.2f dB, worst band %+5.2f dB at %.0f Hz, r %.3f\n", c1.db, w1, w1f, c1.r, c2.db, w2, w2f, c2.r);
    }
}

// ---------------------------------------------------------------------------------------------------- the Phase 90
// the reference circuit at the host rate, optionally with its gate rail driven from outside (to compare the audio path
// with the light engine's own LFO, sample for sample)
struct PhaseRef {
    Pedal *p; VSrc *g = nullptr;
    PhaseRef(double speed, bool forceGate, int rate) {
        p = Phase90(speed);
        if (forceGate) { g = new VSrc(p->c, "GR", "0", 0); p->c.parts.push_back(g); p->c.finalize(); }
        Circuit &c = p->c; c.be = true; c.dt = 2e-5; c.settle(4.0); c.be = false; c.dt = 1.0 / rate; c.settle(0.05);
    }
    ~PhaseRef() { for (auto *e : p->c.parts) delete e; delete p; }
    double step(double v, double gate) { p->in->Vv = v; if (g) g->Vv = p->c.V("VZ") + gate; p->c.step(); return p->vout(); }
};
static void lfoRate(bool light, double speed, int rate, double &hz, double &lo, double &hi) {
    double secs = speed < 0.1 ? 30 : 12; long n = (long)(secs * rate);
    std::vector<double> g(n);
    if (light) { bluebox90::Phase90 ph; ph.prepare(rate); ph.setSpeed(speed); ph.reset(); for (long i = 0; i < n; i++) { ph.processV(0); g[i] = ph.gate(); } }
    else { PhaseRef r(speed, false, rate); for (long i = 0; i < n; i++) { r.step(0, 0); g[i] = r.p->c.V("GR") - r.p->c.V("VZ"); } }
    long s0 = 3 * rate; lo = 1e9; hi = -1e9; for (long i = s0; i < n; i++) { lo = std::min(lo, g[i]); hi = std::max(hi, g[i]); }
    double mid = 0.5 * (lo + hi), first = -1, last = -1; int k = 0;
    for (long i = s0 + 1; i < n; i++) if (g[i - 1] < mid && g[i] >= mid) {
        double t = i - 1 + (mid - g[i - 1]) / (g[i] - g[i - 1]); if (first < 0) first = t; last = t; k++;
    }
    hz = k > 1 ? (k - 1) / ((last - first) / rate) : 0;
}
static void testPhase(const std::vector<float> *take, int takeRate, double takeScale) {
    printf("\n== the PHASE 90: light engine vs the circuit (both at the host rate, as the plugin ran it) ==\n");
    const int rate = 44100;
    {   PhaseRef r(0.4, false, rate);
        check("the 5.1 V reference as loaded (light engine's constant)", bluebox90::Phase90::VZ, r.p->c.V("VZ"), 2e-4); }
    for (double sp : {0.0, 0.4, 1.0}) {
        double h1, l1, u1, h2, l2, u2; lfoRate(false, sp, rate, h1, l1, u1); lfoRate(true, sp, rate, h2, l2, u2);
        char l[120];
        snprintf(l, 120, "LFO rate at Speed %3.0f%% (Hz)", sp * 100); check(l, h2, h1, 0.005);
        snprintf(l, 120, "gates' Vgs, bottom of the sweep at Speed %3.0f%% (V, light - circuit)", sp * 100); checkAbs(l, l2 - l1, 0.005);
        snprintf(l, 120, "gates' Vgs, top of the sweep at Speed %3.0f%% (V, light - circuit)", sp * 100); checkAbs(l, u2 - u1, 0.005);
    }
    // the audio path with the same gate: the reference's gate rail is driven by the light engine's own LFO
    // OS > 1: both run at rate * OS on the input interpolated linearly, compared at the base-rate points. Used where the
    // circuit's own solver at 1x is not a stable answer (loud full-band noise: its Newton fails and it halves the step on
    // ~10% of samples, which damps the op-amps' trapezoidal Nyquist ringing that the JFETs then rectify). Reports the
    // circuit's split steps so that is visible.
    auto pathCmp = [&](const std::vector<float> &x, double scale, double speed, const char *what, double tolDb, double tolBand, double minR, int OS = 1) {
        bluebox90::Phase90 ph; ph.prepare(rate * OS); ph.setSpeed(speed); ph.reset();
        PhaseRef r(speed, true, rate * OS); long s0 = r.p->c.substeps;
        std::vector<float> a(x.size()), b(x.size()); double xp = 0;
        for (size_t i = 0; i < x.size(); i++) {
            double xi = x[i] * scale;
            for (int k = 1; k <= OS; k++) { double v = xp + (xi - xp) * k / OS; double gl = ph.gate(); double yb = ph.processV(v), ya = r.step(v, gl);
                if (k == OS) { a[i] = (float)ya; b[i] = (float)yb; } }
            xp = xi;
        }
        Cmp c = compare(a, b, rate / 2); double wf, worst = bandWorst(std::vector<float>(a.begin() + rate / 2, a.end()), std::vector<float>(b.begin() + rate / 2, b.end()), rate, wf, 1e-4);
        bool ok = std::fabs(c.db) <= tolDb && std::fabs(worst) <= tolBand && c.r >= minR; if (minR > 0 && !ok) fails++;
        double split = 100.0 * (r.p->c.substeps - s0) / (double)(x.size() * OS);
        printf("  %-44s RMS %+5.2f dB (%.1f), worst third-octave %+5.2f dB at %5.0f Hz (%.1f), r %.4f (%.3f)%s %s\n",
               what, c.db, tolDb, worst, wf, tolBand, c.r, minR, split >= 0.5 ? (" [circuit split " + std::to_string((int)(split + 0.5)) + "% of its steps]").c_str() : "",
               minR > 0 ? (ok ? "ok" : "FAIL") : "(context)");
    };
    for (double amp : {0.05, 0.5, 1.5}) for (double f : {110.0, 440.0, 1760.0}) {
        int N = rate * 2; std::vector<float> x(N); for (int i = 0; i < N; i++) x[i] = (float)(amp * std::sin(2 * M_PI * f * i / rate));
        char l[80]; snprintf(l, 80, "sine %4.0f mV %5.0f Hz, Speed 40%%, same gate:", amp * 1000, f);
        bool loudHigh = amp > 1 && f > 1000;          // the circuit splits its own steps here at 1x: graded at 2x
        pathCmp(x, 1, 0.4, l, 0.2, 0.5, loudHigh ? 0 : 0.995);
        if (loudHigh) { snprintf(l, 80, "sine %4.0f mV %5.0f Hz, Speed 40%%, same gate, 2x:", amp * 1000, f); pathCmp(x, 1, 0.4, l, 0.2, 0.5, 0.995, 2); }
    }
    {   std::vector<float> x(rate * 4); std::mt19937 rng(3); std::normal_distribution<double> nd(0, 0.2);
        for (auto &v : x) v = (float)nd(rng);
        pathCmp(x, 1, 1.0, "noise 200 mV rms, Speed 100%, same gate, 1x:", 0.2, 0.5, 0);
        pathCmp(x, 1, 1.0, "noise 200 mV rms, Speed 100%, same gate, 2x:", 0.2, 0.5, 0.995, 2); }
    if (take) {
        std::vector<float> t(take->begin(), take->begin() + std::min(take->size(), (size_t)(12 * takeRate)));
        pathCmp(t, takeScale, 0.4, "his take, Speed 40%, same gate:", 0.2, 0.5, 0.995);
        // free running, each with its own LFO (different start phase): only the long-term spectrum can agree
        Engine e(Kind::Phase90); e.prepare(takeRate, 0.4, 0); e.knobs(0.4, 0);
        bluebox90::Phase90 ph; ph.prepare(takeRate); ph.setSpeed(0.4); ph.reset();
        int lat = e.latency(); std::vector<float> a, b;
        for (size_t i = 0; i < take->size(); i++) { float ya = (float)e.processV((*take)[i] * takeScale), yb = (float)ph.processV((*take)[i] * takeScale);
            if ((int)i >= lat) a.push_back(ya); b.push_back(yb); }
        b.resize(a.size());
        Cmp c = compare(a, b, takeRate); double wf, worst = bandWorst(a, b, takeRate, wf, 1e-4);
        bool ok = std::fabs(c.db) <= 0.3 && std::fabs(worst) <= 1.5; if (!ok) fails++;
        printf("  his take, Speed 40%%, each its own LFO: RMS %+5.2f dB (0.3), worst third-octave %+5.2f dB at %.0f Hz (1.5) %s\n",
               c.db, worst, wf, ok ? "ok" : "FAIL");
    }
}

// ---------------------------------------------------------------------------------------------------- the whole pedal
static void testRig(const std::vector<float> &x, int rate, double peakVolts) {
    printf("\n== the whole pedal (octaves -> fuzz -> phase, his default knobs): light vs the old plugin path ==\n");
    struct M { const char *name; bool o, f, p; } modes[] = {{"octaves", 1, 0, 0}, {"fuzz", 0, 1, 0}, {"phase", 0, 0, 1}, {"all on", 1, 1, 1}, {"all off", 0, 0, 0}};
    const double inV = 5.5; double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v));
    std::vector<float> in(x.size()); for (size_t i = 0; i < x.size(); i++) in[i] = (float)(x[i] * peakVolts / pk / inV);   // full scale = 5.5 V
    for (auto &m : modes) {
        Rig r; r.inputVolts = inV; r.oct.on = m.o; r.fuzz.on = m.f; r.phase.on = m.p;
        double lv[kVoices] = {0.7, 0, 0.7, 0, 0}; r.prepare(rate, lv, 0.7, 0.4, false);
        bluebox90::Engine e; e.prepare(rate, 512);
        e.set(bluebox90::kOctOn, m.o); e.set(bluebox90::kFuzzOn, m.f); e.set(bluebox90::kPhaseOn, m.p);
        std::vector<float> a(in.size()), b = in;
        for (size_t i = 0; i < in.size(); i++) a[i] = r.process(in[i]);
        for (size_t i = 0; i < b.size(); i += 208) e.process(&b[i], &b[i], (int)std::min((size_t)208, b.size() - i));
        int la = r.latency(), lb = e.latency(); size_t n = in.size() - std::max(la, lb);
        std::vector<float> A(a.begin() + la, a.begin() + la + n), B(b.begin() + lb, b.begin() + lb + n);
        if (!m.o && !m.f && !m.p) {   // true bypass: the input, only delayed
            double worst = 0; for (size_t i = 0; i < n; i++) worst = std::max(worst, (double)std::fabs(B[i] - in[i]));
            checkAbs("all off = the guitar, delayed by the latency (worst difference)", worst, 1e-6);
            continue;
        }
        Cmp c = compare(A, B, rate); double wf, worst = bandWorst(A, B, rate, wf, 1e-4);
        double tolBand = m.p ? 1.5 : 1.0;
        bool ok = std::fabs(c.db) <= 0.5 && std::fabs(worst) <= tolBand; if (!ok) fails++;
        printf("  %-8s RMS %+5.2f dB (0.5), worst third-octave %+5.2f dB at %5.0f Hz (%.1f), waveform r %.3f%s %s\n", m.name, c.db, worst, wf, tolBand,
               c.r, m.p ? " (the two LFOs start at different points)" : "", ok ? "ok" : "FAIL");
    }
    {   bluebox90::Engine e; e.prepare(rate, 512); check("latency (samples): the fuzz's 2x filters only", e.latency(), 64, 0); }
    // the octaver against the old one (tools/octaver_ref.hpp), voice by voice: the line above runs the new octaver on both sides
    for (int mono = 0; mono < 2; mono++) {
        octref::Octaver A; A.prepare(rate); A.mono = mono; pedals::Octaver B; B.prepare(rate); B.mono = mono;
        std::vector<float> va[4], vb[4]; for (auto &v : va) v.resize(in.size()); for (auto &v : vb) v.resize(in.size());
        for (size_t i = 0; i < in.size(); i++) { double o[4], q[4]; A.process(in[i] * inV, &o[0], &o[1], &o[2], &o[3]); B.process(in[i] * inV, &q[0], &q[1], &q[2], &q[3]);
            for (int j = 0; j < 4; j++) { va[j][i] = (float)o[j]; vb[j][i] = (float)q[j]; } }
        const char *nm[4] = {"-2", "-1", "+1", "+2"};
        for (int j = 0; j < 4; j++) { double rms = 0, d = 0; for (size_t i = 0; i < in.size(); i++) { rms += (double)va[j][i] * va[j][i]; d = std::max(d, (double)std::fabs(va[j][i] - vb[j][i])); }
            rms = std::sqrt(rms / in.size()); if (rms == 0) continue;   // MONO's octave-ups are silent in both
            char what[128]; snprintf(what, sizeof what, "octaver %s voice %s vs the old octaver, worst sample difference / its RMS", mono ? "MONO" : "POLY", nm[j]);
            bool ok = d / rms <= 1e-5; if (!ok) fails++; printf("  %-88s %.1e (limit 1e-5) %s\n", what, d / rms, ok ? "ok" : "FAIL"); }
    }
}

// ---------------------------------------------------------------------------------------------------- cost
static double cost(const std::vector<float> &take, int which, bool automate) {
    const double fs = 48000; bluebox90::Engine e; e.prepare(fs, 208);
    std::vector<float> buf(208); std::mt19937 rng(1); size_t pos = 0; long total = 0, since = 0; int step = 0;
    float k[bluebox90::kNumParams]; for (int p = 0; p < bluebox90::kNumParams; p++) k[p] = bluebox90::kParams[p].def;
    if (which >= 0) { k[bluebox90::kOctOn] = which == 0; k[bluebox90::kFuzzOn] = which == 1; k[bluebox90::kPhaseOn] = which == 2; }
    if (which == 3) { k[bluebox90::kOctOn] = 1; k[bluebox90::kMono] = 1; }
    struct timespec a, b; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
    while (total < (long)(fs * 60)) {
        int n = 2 + (int)(rng() % 207);
        for (int i = 0; i < n; i++) { buf[i] = take[pos]; pos = (pos + 1) % take.size(); }
        if (automate && (since += n) >= 64) { since = 0; step++; k[bluebox90::kSpeed] = 50 + 40 * std::sin(step * 0.01f); k[bluebox90::kFuzzOut] = 60 + 30 * std::sin(step * 0.013f); }
        for (int p = 0; p < bluebox90::kNumParams; p++) e.set(p, k[p]);
        e.process(buf.data(), buf.data(), n); total += n;
    }
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
    return ((b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) * 1e-9) / (total / fs);
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "test", takePath = argc > 2 ? argv[2] : "";
    if (mode == "test") {
        auto t0 = std::chrono::steady_clock::now();
        std::vector<float> take; int rate = 44100; double scale = 1;
        if (!takePath.empty()) { auto w = audio::readWav(takePath); rate = w.rate; take = w.mono; take.resize(std::min(take.size(), (size_t)(20 * rate)));
            double pk = 0; for (float v : take) pk = std::max(pk, (double)std::fabs(v)); scale = 0.5 / pk; }
        printf("(his take: peak set to 0.5 V; the circuit settles 4 s before each run, as the plugin did)\n");
        testFuzz(take.empty() ? nullptr : &take, rate, scale);
        testPhase(take.empty() ? nullptr : &take, rate, scale);
        if (!take.empty()) testRig(take, rate, 2.75);   // 2.75 V peak = half of the plugin's 5.5 V full scale
        printf("\n%d failed  (%.1f s)\n", fails, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        return fails ? 1 : 0;
    }
    if (mode == "cost") {
        std::vector<float> x;
        if (!takePath.empty()) { auto w = audio::readWav(takePath); x = w.mono; double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v)); for (auto &v : x) v *= (float)(0.5 / pk); }
        else { x.resize(48000); for (int i = 0; i < 48000; i++) x[i] = (float)(0.3 * std::sin(2 * M_PI * 110 * i / 48000.0)); }
        printf("Blue Box + Phase 90 light engine at 48 kHz, FL's 208 buffers sliced 2..208 (60 s), %% of one core:\n");
        printf("  his defaults (octaves POLY -2 70 dry 70, fuzz, phase): %.3f%%   with Speed + Output automated: %.3f%%\n", 100 * cost(x, -1, false), 100 * cost(x, -1, true));
        printf("  octaves alone POLY: %.3f%%   MONO: %.3f%%   fuzz alone: %.3f%%   phase alone: %.3f%%\n",
               100 * cost(x, 0, false), 100 * cost(x, 3, false), 100 * cost(x, 1, false), 100 * cost(x, 2, false));
        return 0;
    }
    if (mode == "render" && argc >= 4) {
        std::map<std::string, double> kv{{"engine", 1}, {"oct", 1}, {"fuzz", 1}, {"phase", 1}, {"out", 70}, {"speed", 40}, {"inpeak", 0.5}};
        for (int i = 4; i < argc; i++) { std::string a = argv[i]; auto e = a.find('='); kv[a.substr(0, e)] = atof(a.c_str() + e + 1); }
        auto w = audio::readWav(argv[2]); double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        std::vector<float> y(w.mono.size());
        for (size_t i = 0; i < y.size(); i++) y[i] = (float)(w.mono[i] * kv["inpeak"] / pk / 5.5);
        if (kv["engine"] > 0) {
            bluebox90::Engine e; e.prepare(w.rate, 512);
            e.set(bluebox90::kOctOn, kv["oct"]); e.set(bluebox90::kFuzzOn, kv["fuzz"]); e.set(bluebox90::kPhaseOn, kv["phase"]);
            e.set(bluebox90::kFuzzOut, kv["out"]); e.set(bluebox90::kSpeed, kv["speed"]);
            for (size_t i = 0; i < y.size(); i += 512) e.process(&y[i], &y[i], (int)std::min((size_t)512, y.size() - i));
        } else {
            Rig r; r.inputVolts = 5.5; r.oct.on = kv["oct"] > 0; r.fuzz.on = kv["fuzz"] > 0; r.phase.on = kv["phase"] > 0;
            double lv[kVoices] = {0.7, 0, 0.7, 0, 0}; r.prepare(w.rate, lv, kv["out"] / 100, kv["speed"] / 100, false);
            for (auto &v : y) v = r.process(v);
        }
        audio::writeWav(argv[3], y, w.rate);
        printf("rendered %s (full scale = 5.5 V)\n", kv["engine"] > 0 ? "the light engine" : "the old circuit plugin path");
        return 0;
    }
    fprintf(stderr, "usage: bbp90test test [take.wav] | cost [take.wav] | render in.wav out.wav [k=v ...]\n");
    return 2;
}
