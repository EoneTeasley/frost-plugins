// pedalsim: run the real Blue Box / Phase 90 circuits.
//   pedalsim test                      the checks against known answers
//   pedalsim render <bluebox|phase90> in.wav out.wav [knob=value ...] [os=8] [inpeak=0.5]
#include "rig.hpp"
#include "audio.hpp"
#include "../tools/testkit.hpp"
#include "../tools/lighttest.hpp"
#include <complex>
#include <chrono>
#include <algorithm>

using namespace pedals;
using cd = std::complex<double>;

static void settle(Circuit &c, double fineDt) {        // power-up: backward Euler, coarse, then the real step
    c.be = true; c.dt = 2e-5; c.settle(4.0);
    c.be = false; c.dt = fineDt; c.settle(0.05);
}

// amplitude + phase of node at frequency f over n whole cycles (lock-in)
using testkit::LockIn;   // tools/testkit.hpp, the pedal tests' one copy

// fails / check / bands / bandWorst: tools/lighttest.hpp, the pedal tests' one copy (check prints 2 columns wider)

static void testBlueBox() {
    printf("\n== MXR Blue Box ==\n");
    double fs = 44100 * 8.0;
    auto *p = BlueBox(0.5, 0.7); Circuit &c = p->c;
    settle(c, 1 / fs);
    printf("  DC: VB %.3f  Z1A out %.3f  Z1B out %.3f  Q1 col %.3f  N11 %.3f  QA %.2f QB %.2f  (%d unknowns)\n",
           c.V("VB"), c.V("N5"), c.V("N7o"), c.V("N9"), c.V("N11"), c.V("QA"), c.V("QB"), c.N());
    {   // VB is the 56k/56k divider loaded by the Schmitt's 1M + 10k feedback from Z1B's output
        double vo = c.V("N7o"), want = (9 / 56e3 + vo / 1.01e6) / (2 / 56e3 + 1 / 1.01e6);
        check("bias VB = 56k/56k divider loaded by Z1B's 1M+10k", c.V("VB"), want, 0.002);
    }
    check("Z1A output sits at VB (DC gain 1 through 10 uF)", c.V("N5"), c.V("VB"), 0.005);

    // Z1A closed-loop gain vs the analytic one (incl. the op-amp's own finite gain-bandwidth)
    for (double f : {100.0, 400.0, 1000.0, 3000.0}) {
        auto *q = BlueBox(0.5, 0.7); Circuit &k = q->c; settle(k, 1 / fs);
        double amp = 2e-5, w = 2 * M_PI * f; long per = lround(fs / f * 1) ; (void)per;
        long warm = (long)(fs * 0.08), meas = (long)(fs * std::ceil(0.05 * f) / f);
        LockIn a, b; double t = 0;
        for (long i = 0; i < warm + meas; i++) {
            t += 1 / fs; q->in->Vv = amp * std::sin(w * t); k.step();
            if (i >= warm) { a.add(k.V("N1") - k.V("VB"), w * t); b.add(k.V("N5") - k.V("VB"), w * t); }
        }
        cd s(0, w), Zf = 1.0 / (1.0 / 470e3 + s * 330e-12), Zg = 1e3 + 1.0 / (s * 10e-6);
        cd H = 1.0 + Zf / Zg, A = 2e5 / (1.0 + s / (2 * M_PI * 3e6 / 2e5)), Hc = H / (1.0 + H / A);
        char lbl[80]; snprintf(lbl, 80, "Z1A gain |N5/N1| at %.0f Hz", f);
        check(lbl, std::abs(b.val() / a.val()), std::abs(Hc), 0.01);
        delete q;
    }
    printf("  (the ideal 1 + 470k/1k = 471; the 330 pF puts a pole at %.0f Hz)\n", 1 / (2 * M_PI * 470e3 * 330e-12));

    // the Schmitt trigger alone: thresholds = VB + (Vout - VB) * 10k / (10k + 1M)
    {
        Circuit k; std::vector<Element *> &P = k.parts;
        P.push_back(new VSrc(k, "VB", "0", 4.5)); auto *drv = new VSrc(k, "N6", "0", 4.5); P.push_back(drv);
        P.push_back(parts::opamp(k, "N7", "N6", "O", "Z", parts::kRC4558)); P.push_back(new Res(k, "N7", "VB", 10e3)); P.push_back(new Res(k, "O", "N7", 1e6));
        P.push_back(new Res(k, "O", "0", 66e3));                    // Q1's base divider load
        k.finalize(); k.dt = 1 / fs;
        double up = NAN, dn = NAN, voHi = 0, voLo = 0, prevO = 0; long n = (long)(fs * 0.04);
        for (long i = 0; i < n; i++) {
            double ph = (double)i / n;                                // hold 4.4, then 4.4 -> 4.6 -> 4.4 V
            double tri = ph < 0.1 ? -1 : ph < 0.55 ? -1 + 2 * (ph - 0.1) / 0.45 : 1 - 2 * (ph - 0.55) / 0.45;
            drv->Vv = 4.5 + 0.1 * tri;
            k.step(); double o = k.V("O"); bool live = ph > 0.1;
            if (live && prevO > 4.5 && o < 4.5 && std::isnan(up)) { up = drv->Vv; }
            if (live && prevO < 4.5 && o > 4.5 && std::isnan(dn)) { dn = drv->Vv; }
            if (o > voHi) voHi = o; if (i == 0 || o < voLo) voLo = o;
            prevO = o;
        }
        double want = (voHi - 4.5) * 10e3 / 1.01e6, wantLo = (voLo - 4.5) * 10e3 / 1.01e6;
        printf("  Schmitt output swing %.3f .. %.3f V\n", voLo, voHi);
        check("Schmitt upper threshold above VB (V)", up - 4.5, want, 0.05);
        check("Schmitt lower threshold below VB (V)", dn - 4.5, wantLo, 0.05);
    }

    // the CD4013 divider: 110 Hz in -> Q1 110, FF-A 55, FF-B 27.5
    {
        auto *q = BlueBox(0.5, 0.7); Circuit &k = q->c; settle(k, 1 / fs);
        double f = 110, t = 0; long warm = (long)(fs * 0.3), meas = (long)(fs * 1.0);
        int e9 = 0, eA = 0, eB = 0; double p9 = 0, pA = 0, pB = 0, envMax = 0;
        for (long i = 0; i < warm + meas; i++) {
            t += 1 / fs; q->in->Vv = 0.1 * std::sin(2 * M_PI * f * t); k.step();
            double v9 = k.V("N9"), vA = k.V("QA"), vB = k.V("QB");
            if (i >= warm) { e9 += p9 < 4.5 && v9 >= 4.5; eA += pA < 4.5 && vA >= 4.5; eB += pB < 4.5 && vB >= 4.5; envMax = std::max(envMax, k.V("N11")); }
            p9 = v9; pA = vA; pB = vB;
        }
        check("Q1 squarer edges per second (110 Hz in)", e9, 110, 0.01);
        check("CD4013 FF-A edges per second (one octave down)", eA, 55, 0.02);
        check("CD4013 FF-B edges per second (two octaves down)", eB, 27.5, 0.04);
        printf("  envelope supply N11 while playing: %.2f V   unconverged steps %ld, halved %ld\n", envMax, k.failures, k.substeps);
        if (k.failures) fails++;
        delete q;
    }
    delete p;
}

static void testPhase90() {
    printf("\n== MXR Phase 90 (script) ==\n");
    double fs = 44100 * 4.0;
    auto *p = Phase90(0.4); Circuit &c = p->c;
    settle(c, 1 / fs);
    printf("  DC: VZ %.3f  A0 %.3f  O5 %.3f  gate rail %.3f (Vgs %.3f)  TW %.3f  Q5 col %.3f  (%d unknowns)\n",
           c.V("VZ"), c.V("A0"), c.V("O5"), c.V("GR"), c.V("GR") - c.V("VZ"), c.V("TW"), c.V("C5"), c.N());
    check("5.1 V zener reference", c.V("VZ"), 5.1, 0.02);
    check("buffer IC1 sits at VZ", c.V("A0"), c.V("VZ"), 0.01);

    // LFO rate at the speed knob's ends and middle
    for (double sp : {0.0, 0.5, 1.0}) {
        auto *q = Phase90(sp); Circuit &k = q->c; double lf = 44100; settle(k, 1 / lf);
        long n = (long)(lf * (sp == 0 ? 40 : 10)); int edges = 0; double pv = 0, lo = 1e9, hi = -1e9, glo = 1e9, ghi = -1e9; long first = -1, last = -1;
        for (long i = 0; i < n; i++) {
            k.step(); double o = k.V("O6");
            if (i > lf * 2 && pv < 4.5 && o >= 4.5) { edges++; if (first < 0) first = i; last = i; }
            if (i > lf * 2) { lo = std::min(lo, k.V("X")); hi = std::max(hi, k.V("X")); glo = std::min(glo, k.V("GR") - k.V("VZ")); ghi = std::max(ghi, k.V("GR") - k.V("VZ")); }
            pv = o;
        }
        double rate = edges > 1 ? (edges - 1) / ((last - first) / lf) : 0;
        if (k.failures) { printf("  %ld unconverged steps FAIL\n", k.failures); fails++; }
        auto notch = [](double vgs) { double r = vgs <= -1.8 ? 22e3 : 1 / (1 / 22e3 + 2 * 1.3e-3 * (vgs + 1.8)); return std::tan(M_PI / 8) / (2 * M_PI * r * 47e-9); };
        printf("  speed %.1f: rheostat %6.0f ohm  LFO %.3f Hz  C7 %.2f..%.2f V  gates Vgs %.2f..%.2f V -> first notch %.0f..%.0f Hz\n",
               sp, 500e3 * std::max(0.002, revLog(sp)), rate, lo, hi, glo, ghi, notch(glo), notch(ghi));
        delete q;
    }

    // notches with the LFO frozen: drive the gate rail from a fixed source, compare the sweep's notches with
    // the all-pass math: notch where w * R * C = tan(22.5 deg) and tan(67.5 deg), R = 22k || Rds(Vgs)
    for (double vgs : {-1.6, -1.7}) {
        double lfs = 44100 * 4.0; auto *q = Phase90(0.4); Circuit &k = q->c;
        auto *g = new VSrc(k, "GR", "0", 0); k.parts.push_back(g); k.finalize();
        settle(k, 1 / lfs); g->Vv = k.V("VZ") + vgs; settle(k, 1 / lfs);
        double rds = 1 / (2 * 1.3e-3 * (vgs + 1.8)), R = 1 / (1 / 22e3 + 1 / rds);
        double n1 = std::tan(M_PI / 8) / (2 * M_PI * R * 47e-9), n2 = std::tan(3 * M_PI / 8) / (2 * M_PI * R * 47e-9);
        std::vector<double> fr, mag;
        for (double f = 60; f < 9000; f *= 1.03) {
            double w = 2 * M_PI * f, t = 0; long warm = (long)(lfs * 0.02), meas = (long)(lfs * std::ceil(0.02 * f) / f);
            LockIn a, b;
            for (long i = 0; i < warm + meas; i++) { t += 1 / lfs; q->in->Vv = 0.01 * std::sin(w * t); k.step();
                if (i >= warm) { a.add(q->in->Vv, w * t); b.add(k.V("OUT"), w * t); } }
            fr.push_back(f); mag.push_back(std::abs(b.val() / a.val()));
        }
        std::vector<double> found;
        for (size_t i = 1; i + 1 < mag.size(); i++) if (mag[i] < mag[i - 1] && mag[i] < mag[i + 1] && mag[i] < 0.5 * mag[0] + 0.2 * mag.back()) found.push_back(fr[i]);
        printf("  Vgs %.1f V: Rds %.0f ohm, R %.0f ohm, notches found:", vgs, rds, R);
        for (double f : found) printf(" %.0f Hz", f); printf("  (passband gain %.2f)\n", mag[mag.size() / 2]);
        char l1[80], l2[80]; snprintf(l1, 80, "first notch at Vgs %.1f (Hz)", vgs); snprintf(l2, 80, "second notch at Vgs %.1f (Hz)", vgs);
        if (found.size() >= 1) check(l1, found[0], n1, 0.06); else { printf("  no first notch FAIL\n"); fails++; }
        if (found.size() >= 2) check(l2, found[1], n2, 0.06); else { printf("  no second notch FAIL\n"); fails++; }
        delete q;
    }
    delete p;
}

static std::vector<float> run(Pedal *p, const std::vector<float> &x, int rate, int os, double inScale, double &secs) {
    audio::Oversampler O(os);
    auto up = O.up(x); Circuit &c = p->c;
    settle(c, 1.0 / (rate * os));
    std::vector<double> y(up.size());
    auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < up.size(); i++) { p->in->Vv = up[i] * inScale; c.step(); y[i] = p->vout(); }
    secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    double dc = 0; for (double v : y) dc += v; dc /= y.size();
    for (double &v : y) v -= dc;                                   // the output coupling is AC; remove float DC of the load
    return O.down(y);
}

static std::vector<float> run(Pedal *p, const std::vector<float> &x, int rate, int os, double inScale, double &secs);
static void compareSolvers(const std::string &which, const std::vector<float> &x, int rate, int os, double scale) {
    audio::Oversampler O(os); auto up = O.up(x); double dt = 1.0 / (rate * os);
    std::vector<double> out[2]; double took[2]; long reord = 0;
    for (int sp = 0; sp < 2; sp++) {
        Pedal *p = which == "bluebox" ? BlueBox(0.5, 0.7) : Phase90(0.4); p->c.sparse = sp; settle(p->c, dt);
        out[sp].resize(up.size()); auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < up.size(); i++) { p->in->Vv = up[i] * scale; p->c.step(); out[sp][i] = p->c.V(p->out); }
        took[sp] = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (sp) { reord = p->c.reorders; printf("  %s: %.2f Newton iterations per step\n", which.c_str(), (double)p->c.iters / p->c.steps); }
    }
    double sig = 0, err = 0, mean = 0; for (double v : out[0]) mean += v; mean /= out[0].size();
    for (size_t i = 0; i < out[0].size(); i++) { sig += (out[0][i] - mean) * (out[0][i] - mean); err += (out[0][i] - out[1][i]) * (out[0][i] - out[1][i]); }
    double secs = x.size() / (double)rate, snr = 10 * std::log10(sig / std::max(1e-300, err));
    printf("  %s at %dx: dense %.2fx real time, sparse %.3fx real time (orders picked %ld); sparse differs %.0f dB below the signal\n",
           which.c_str(), os, took[0] / secs, took[1] / secs, reord, snr);
    if (!(snr >= 100)) {
        // The Blue Box's octave divider is a flip-flop: a rounding-level difference can move one toggle by a step,
        // and from then on the two waveforms are shifted copies. That is a timing flip, not a wrong solve, if the two
        // agree to 100 dB up to the first divergence and the sound (third-octave bands) matches. Anything else fails.
        // (0.5 dB below: the tone check's own limit)
        size_t k = 0; while (k < out[0].size() && std::fabs(out[0][k] - out[1][k]) < 1e-6) k++;
        double s0 = 0, e0 = 0; size_t n0 = k > 1000 ? k - 1000 : 0;
        for (size_t i = 0; i < n0; i++) { s0 += (out[0][i] - mean) * (out[0][i] - mean); e0 += (out[0][i] - out[1][i]) * (out[0][i] - out[1][i]); }
        double snr0 = 10 * std::log10(s0 / std::max(1e-300, e0));
        std::vector<float> a(out[0].begin(), out[0].end()), b(out[1].begin(), out[1].end());
        double wf, worst = bandWorst(a, b, rate * os, wf, 1e-4);
        printf("    first divergence at %.3f s; before it they agree %.0f dB; whole-take sound differs %+.3f dB at worst (%.0f Hz)\n",
               k / (double)(rate * os), snr0, worst, wf);
        if (!(snr0 >= 100 && std::fabs(worst) <= 0.5)) { printf("  sparse solve does not match the dense one FAIL\n"); fails++; }
        else printf("    a divider timing flip, not a wrong solve: ok\n");
    }
    if (!(took[1] / secs <= 0.6)) { printf("  sparse solve too slow for FL (over 0.6 of a core) FAIL\n"); fails++; }
}

// does accepting a step after one Newton iteration (when it barely moved) change the output?
static void compareOneIter(const std::string &which, const std::vector<float> &x, int rate, int os, double scale) {
    audio::Oversampler O(os); auto up = O.up(x); double dt = 1.0 / (rate * os);
    std::vector<double> out[2]; double took[2], its[2];
    for (int k = 0; k < 2; k++) {
        Pedal *p = which == "bluebox" ? BlueBox(0.5, 0.7) : Phase90(0.4); p->c.oneIterOk = k; settle(p->c, dt);
        p->c.iters = p->c.steps = 0; out[k].resize(up.size()); auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < up.size(); i++) { p->in->Vv = up[i] * scale; p->c.step(); out[k][i] = p->c.V(p->out); }
        took[k] = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); its[k] = (double)p->c.iters / p->c.steps;
    }
    double sig = 0, err = 0, mean = 0; for (double v : out[0]) mean += v; mean /= out[0].size();
    for (size_t i = 0; i < out[0].size(); i++) { sig += (out[0][i] - mean) * (out[0][i] - mean); err += (out[0][i] - out[1][i]) * (out[0][i] - out[1][i]); }
    double secs = x.size() / (double)rate, snr = 10 * std::log10(sig / std::max(1e-300, err));
    printf("  %s at %dx: two-iteration minimum %.2f it/step %.3fx real time; one allowed %.2f it/step %.3fx real time; differs %.0f dB below the signal\n",
           which.c_str(), os, its[0], took[0] / secs, its[1], took[1] / secs, snr);
    if (!(snr >= 90)) { printf("  accepting one iteration changes the output FAIL\n"); fails++; }
}

// does a lower oversampling rate change the sound? third-octave bands, and the energy above 5 kHz (aliasing lives there)
static void compareOversampling(const std::string &which, const std::vector<float> &x, int rate, int osHi, int osLo, double scale) {
    std::vector<float> out[2]; int oss[2] = {osHi, osLo}; double took[2];
    for (int k = 0; k < 2; k++) {
        Pedal *p = which == "bluebox" ? BlueBox(0.5, 0.7) : Phase90(0.4); double s; out[k] = run(p, x, rate, oss[k], scale, s); took[k] = s;
    }
    auto ba = bands(out[0], rate), bb = bands(out[1], rate); double tot = 0; for (double e : ba) tot += e;
    double worst = 0, worstF = 0, fc = 25;
    for (size_t k = 0; k < ba.size(); k++, fc *= std::pow(2.0, 1.0 / 3)) {
        if (ba[k] < tot * 1e-6) continue;                                       // bands holding at least -60 dB of the total
        double d = 10 * std::log10(bb[k] / ba[k]); if (!std::isfinite(d)) d = 999;
        if (std::fabs(d) > std::fabs(worst)) { worst = d; worstF = fc; }
    }
    double secs = x.size() / (double)rate;
    printf("  %s %dx vs %dx: %.3fx vs %.3fx real time; worst third-octave band %+.2f dB at %.0f Hz (bands down to -60 dB)\n",
           which.c_str(), osLo, osHi, took[1] / secs, took[0] / secs, worst, worstF);
    if (!(std::fabs(worst) <= 0.5)) { printf("  %dx changes the tone FAIL\n", osLo); fails++; }
}

// the plugin's own streaming engine against the offline render of the same take: the same sound, delayed by the latency
static void comparePluginPath(Kind kind, const std::vector<float> &x, int rate, double scale) {
    std::string name = kind == Kind::BlueBox ? "bluebox" : "phase90";
    Pedal *p = kind == Kind::BlueBox ? BlueBox(0.5, 0.7) : Phase90(0.4); double secs;
    auto ref = run(p, x, rate, kind == Kind::BlueBox ? 2 : 1, scale, secs);
    Engine e(kind); e.prepare(rate, kind == Kind::BlueBox ? 0.5 : 0.4, 0.7); e.voltsPerFS = scale; e.fsPerVolt = 1.0;
    std::vector<float> y(x.size()); auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < x.size(); i++) y[i] = e.process(x[i]);
    double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    int lat = e.latency(); std::vector<float> a(ref.begin(), ref.end() - lat), b(y.begin() + lat, y.end());
    double ma = 0; for (float v : a) ma += v; ma /= a.size(); for (auto &v : a) v -= ma;
    double sig = 0, err = 0; for (size_t i = 0; i < a.size(); i++) { sig += a[i] * a[i]; err += (a[i] - b[i]) * (a[i] - b[i]); }
    auto ba = bands(a, rate), bb = bands(b, rate); double tot = 0; for (double v : ba) tot += v;
    double worst = 0, worstF = 0, fc = 25;
    for (size_t k = 0; k < ba.size(); k++, fc *= std::pow(2.0, 1.0 / 3)) {
        if (ba[k] < tot * 1e-4) continue;
        double d = 10 * std::log10(bb[k] / ba[k]); if (!std::isfinite(d)) d = 999;
        if (std::fabs(d) > std::fabs(worst)) { worst = d; worstF = fc; }
    }
    double dur = x.size() / (double)rate;
    printf("  %s: plugin path %.3fx real time, latency %d samples; vs offline: %.1f dB difference, worst band %+.2f dB at %.0f Hz\n",
           name.c_str(), took / dur, lat, 10 * std::log10(sig / std::max(1e-30, err)), worst, worstF);
    double lim = kind == Kind::BlueBox ? 0.5 : 0.1;   // the Blue Box's divider can flip timing (see compareSolvers)
    if (!(std::fabs(worst) <= lim)) { printf("  plugin path does not sound like the offline render FAIL\n"); fails++; }
}

// The one plugin (src/rig.hpp) against the offline render: each switch pattern = those sections rendered in a row
// (octaves -> fuzz -> phase); every switch off = the guitar itself, only delayed (true bypass).
static void compareRig(const std::vector<float> &x, int rate, double scale) {
    const double lv[kVoices] = {0.7, 0.5, 0.7, 0.5, 0.3};
    struct M { const char *name; bool o, f, p; } modes[] = {{"all on", 1, 1, 1}, {"octaves", 1, 0, 0}, {"fuzz", 0, 1, 0},
                                                             {"phase", 0, 0, 1}, {"all off", 0, 0, 0}};
    for (auto &m : modes) {
        Rig r; r.inputVolts = scale; r.oct.on = m.o; r.fuzz.on = m.f; r.phase.on = m.p;
        r.prepare(rate, lv, 0.7, 0.4);
        std::vector<float> y(x.size()); for (size_t i = 0; i < x.size(); i++) y[i] = r.process(x[i]);
        int lat = r.latency();
        std::vector<float> ref(x.size()); double secs;
        for (size_t i = 0; i < x.size(); i++) ref[i] = (float)(x[i] * scale);
        bool any = m.o || m.f || m.p;
        if (m.o) {                                                          // the digital octaver (src/octaver.hpp), its sliders
            Octaver o; o.prepare(rate); double g[kVoices]; for (int v = 0; v < kVoices; v++) g[v] = audioTaper(lv[v]);
            for (auto &v : ref) { double s2, s1, u1, u2; o.process(v, &s2, &s1, &u1, &u2);
                v = (float)(g[kDryV] * v + g[kSub2V] * s2 + g[kSub1V] * s1 + g[kUp1V] * u1 + g[kUp2V] * u2); }
        }
        if (m.f) ref = run(BlueBoxFuzz(0.7), ref, rate, 4, 1.0, secs);
        if (m.p) ref = run(Phase90(0.4), ref, rate, 1, 1.0, secs);
        // reference = the circuits at 4x/4x/1x (the phase as before) and the solver's fine tolerance; the plugin runs cheaper (src/engine.hpp
        // defaultRate, tol 1e-3, 2026-11-18 after he heard it lag), so this measures what that costs in sound
        std::vector<float> a(ref.begin(), ref.end() - lat), b(y.begin() + lat, y.end());
        for (auto &v : b) v = (float)(v * scale);                           // back to volts
        if (any) { double ma = 0, mb = 0; for (float v : a) ma += v; for (float v : b) mb += v; ma /= a.size(); mb /= b.size();
                   for (auto &v : a) v -= ma; for (auto &v : b) v -= mb; }
        double sig = 0, err = 0, mx = 0;
        for (size_t i = 0; i < a.size(); i++) { sig += a[i] * a[i]; err += (a[i] - b[i]) * (a[i] - b[i]); mx = std::max(mx, (double)std::fabs(a[i] - b[i])); }
        double wf, worst = bandWorst(a, b, rate, wf, 1e-4);
        printf("  %-8s latency %d: %.1f dB under the signal, worst band %+.3f dB at %.0f Hz, largest sample error %.2g V\n",
               m.name, lat, 10 * std::log10(sig / std::max(1e-30, err)), worst, wf, mx);
        // the fuzz circuit holds a Schmitt whose timing can flip on a rounding-level difference
        // (see compareSolvers): judge it by sound bands, 0.5 dB; the octaves and the phase without it 0.1 dB
        bool ok = !any ? mx < 1e-5 : std::fabs(worst) <= (m.f ? 0.5 : 0.1);
        if (!ok) { printf("  %s does not match FAIL\n", m.name); fails++; }
    }
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "test";
    if (mode == "test") {
        auto t0 = std::chrono::steady_clock::now();
        testBlueBox(); testPhase90();
        printf("\n%d failed  (%.1f s)\n", fails, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        return fails ? 1 : 0;
    }
    if (mode == "plugin-path" && argc >= 3) {
        auto w = audio::readWav(argv[2]); w.mono.resize(std::min(w.mono.size(), (size_t)(10 * w.rate)));
        double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        printf("\n== the plugin's streaming engine vs the offline render, his take ==\n");
        comparePluginPath(Kind::BlueBox, w.mono, w.rate, 0.5 / pk); comparePluginPath(Kind::Phase90, w.mono, w.rate, 0.5 / pk);
        printf("%d failed\n", fails); return fails ? 1 : 0;
    }
    if (mode == "rig" && argc >= 3) {
        auto w = audio::readWav(argv[2]); w.mono.resize(std::min(w.mono.size(), (size_t)(8 * w.rate)));
        double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        printf("\n== the one plugin (octaves, fuzz, phase; three footswitches) vs the offline render, his take ==\n");
        compareRig(w.mono, w.rate, 0.5 / pk);
        printf("%d failed\n", fails); return fails ? 1 : 0;
    }
    if (mode == "osrate" && argc >= 6) {         // pedalsim osrate take.wav <bluebox|phase90> <lo> <seconds>
        auto w = audio::readWav(argv[2]); w.mono.resize(std::min(w.mono.size(), (size_t)(atof(argv[5]) * w.rate)));
        double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        compareOversampling(argv[3], w.mono, w.rate, 16, atoi(argv[4]), 0.5 / pk);
        printf("%d failed\n", fails); return fails ? 1 : 0;
    }
    if (mode == "oneiter" && argc >= 3) {
        auto w = audio::readWav(argv[2]); w.mono.resize(std::min(w.mono.size(), (size_t)(6 * w.rate)));
        double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        compareOneIter("bluebox", w.mono, w.rate, 2, 0.5 / pk); compareOneIter("phase90", w.mono, w.rate, 1, 0.5 / pk);
        printf("%d failed\n", fails); return fails ? 1 : 0;
    }
    if (mode == "oscontrol" && argc >= 3) {      // control: a rate that must alias must show up in the same comparison
        auto w = audio::readWav(argv[2]); w.mono.resize(std::min(w.mono.size(), (size_t)(6 * w.rate)));
        double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        compareOversampling("bluebox", w.mono, w.rate, 16, 1, 0.5 / pk); compareOversampling("bluebox", w.mono, w.rate, 16, 2, 0.5 / pk);
        compareOversampling("phase90", w.mono, w.rate, 16, 1, 0.5 / pk);
        return 0;
    }
    if (mode == "speed" && argc >= 3) {          // pedalsim speed take.wav [seconds]
        auto w = audio::readWav(argv[2]); double sec = argc > 3 ? atof(argv[3]) : 4;
        w.mono.resize(std::min(w.mono.size(), (size_t)(sec * w.rate)));
        double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        printf("\n== sparse vs dense solve, his take, 0.5 V peak ==\n");
        compareSolvers("bluebox", w.mono, w.rate, 2, 0.5 / pk); compareSolvers("phase90", w.mono, w.rate, 1, 0.5 / pk);
        compareOneIter("bluebox", w.mono, w.rate, 2, 0.5 / pk); compareOneIter("phase90", w.mono, w.rate, 1, 0.5 / pk);
        printf("  the rates the plugin uses, against 16x:\n");
        compareOversampling("bluebox", w.mono, w.rate, 16, 2, 0.5 / pk); compareOversampling("phase90", w.mono, w.rate, 16, 1, 0.5 / pk);
        printf("  control, no oversampling (must be flagged, or the check above cannot see aliasing):\n");
        int before = fails; compareOversampling("bluebox", w.mono, w.rate, 16, 1, 0.5 / pk);
        if (fails > before) { fails = before; printf("  control flagged as it must: ok\n"); } else { printf("  control NOT flagged: the aliasing check is blind FAIL\n"); fails++; }
        printf("\n%d failed\n", fails); return fails ? 1 : 0;
    }
    if (mode == "render" && argc >= 5) {
        std::string which = argv[2]; std::map<std::string, double> kv{{"os", 0}, {"inpeak", 0.5}, {"blend", 0.5}, {"output", 0.7}, {"speed", 0.4}, {"bias", -1}, {"seconds", 0}};
        for (int i = 5; i < argc; i++) { std::string a = argv[i]; auto e = a.find('='); kv[a.substr(0, e)] = atof(a.c_str() + e + 1); }
        auto w = audio::readWav(argv[3]);
        if (kv["seconds"] > 0) w.mono.resize(std::min(w.mono.size(), (size_t)(kv["seconds"] * w.rate)));
        double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        double scale = kv.count("inscale") ? kv["inscale"] : kv["inpeak"] / std::max(1e-9, pk);   // volts per full scale
        Pedal *p = which == "bluebox" ? BlueBox(kv["blend"], kv["output"]) : Phase90(kv["speed"], kv["bias"]);
        if (kv["os"] == 0) kv["os"] = which == "bluebox" ? 2 : 1;            // the plugin's rates (pedalsim speed checks them)
        double secs; auto y = run(p, w.mono, w.rate, (int)kv["os"], scale, secs);
        double opk = 0, rms = 0; for (float v : y) { opk = std::max(opk, (double)std::fabs(v)); rms += v * v; } rms = std::sqrt(rms / y.size());
        for (auto &v : y) v = (float)(v * 0.5);                     // 2 V peak = full scale
        audio::writeWav(argv[4], y, w.rate);
        printf("%s: %.1f s of audio, input peak %.3f FS -> %.2f V, output peak %.3f V rms %.3f V, %ld unconverged steps (%ld halved), %.1f s to run (%.2fx real time)\n",
               which.c_str(), w.mono.size() / (double)w.rate, pk, pk * scale, opk, rms, p->c.failures, p->c.substeps, secs, secs / (w.mono.size() / (double)w.rate));
        return 0;
    }
    fprintf(stderr, "usage: pedalsim test | render <bluebox|phase90> in.wav out.wav [k=v ...]\n");
    return 2;
}
