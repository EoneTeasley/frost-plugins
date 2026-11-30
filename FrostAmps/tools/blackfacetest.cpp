// blackfacetest: checks the Frost Blackface AB763 head (src/blackface.hpp) against numbers that came from somewhere
// else -- data sheets, Fender's schematic voltages, Rob Robinette's measured Deluxe Reverb gain chain, the tone-stack
// table computed from the schematic in schematics/AB763-NOTES.md 7c, and the rated output powers -- and reports the
// rest (headroom, vibrato rate, sag, CPU). Silent: nothing is played, nothing is written but text and an optional WAV.
//
//   clang++ -std=c++17 -O2 -arch arm64 tools/blackfacetest.cpp -o build/blackfacetest && build/blackfacetest
//
// THE CONTROL: every run also repeats three checks on a deliberately WRONG circuit (the Super Reverb's .022 mid cap in
// the Deluxe stack; a 12AX7 with half its mu in the gain chain; a 6L6 load line on the 6V6 power check) and requires
// each of them to FAIL. If a control passes, the check could not tell right from wrong and the run is red.
#include "../src/blackface_circuit.hpp"
#include <chrono>
#include <complex>
#include <cstdio>
#include <random>
#include <thread>

using namespace blackface;
static int fails = 0, passes = 0;
static bool check(bool ok, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    printf("  [%s] ", ok ? "PASS" : "FAIL"); vprintf(fmt, ap); printf("\n");
    va_end(ap); (ok ? passes : fails)++; return ok;
}
// this thread's CPU seconds (not wall time: a busy machine -- twenty sessions share it -- inflates wall time)
static double cpuNow() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec + 1e-9 * t.tv_nsec; }
static double db(double x) { return 20 * std::log10(std::max(x, 1e-30)); }
static bool within(double v, double target, double frac) { return std::fabs(v - target) <= frac * std::fabs(target); }

// ------------------------------------------------------------------ 1. src/tubes.hpp (the shared curves) vs data sheets
static void tubeSheets() {
    printf("\n1. Tube models against data-sheet operating points\n");
    double ip, dg, dp;
    triodePlate(k12AX7, -2, 250, ip, dg, dp);
    check(within(ip, 1.2e-3, 0.25), "12AX7 Vp 250 Vg -2: Ip %.2f mA (RCA data 1.2 mA, +-25%%); mu %.0f", ip * 1e3, dg / dp);
    triodePlate(k12AT7, -2, 250, ip, dg, dp);
    check(within(ip, 10e-3, 0.25), "12AT7 Vp 250 Vg -2: Ip %.2f mA (RCA data 10 mA, +-25%%); mu %.0f", ip * 1e3, dg / dp);
    double i2, J[3][3];
    pentode(k6L6GC, -14, 250, 250, ip, i2, J);
    check(within(ip, 72e-3, 0.2), "6L6GC 250/250 V, Vg1 -14: Ip %.1f mA (data 72 mA, +-20%%), Ig2 %.1f mA (data 5)", ip * 1e3, i2 * 1e3);
    pentode(k6V6GT, -12.5, 250, 250, ip, i2, J);
    check(within(ip, 45e-3, 0.1) && within(i2, 4.5e-3, 0.3), "6V6GT 250/250 V, Vg1 -12.5: Ip %.1f mA (data 45), Ig2 %.2f mA (data 4.5)", ip * 1e3, i2 * 1e3);
    pentode(k6V6GT, -13, 225, 315, ip, i2, J);
    check(within(ip, 34e-3, 0.1), "6V6GT 315/225 V, Vg1 -13: Ip %.1f mA (data 34 mA); gm %.1f mA/V (data 4.1)", ip * 1e3, J[2][0] * 1e3);
}

// ------------------------------------------------------------------ 2. idle voltages vs the schematics
static void idle(CircuitEngine &e) {
    printf("\n2. Idle voltages against the schematics (Fender: 'values shown + or - 20%%')\n");
    struct Row { const char *what; double vv, sr, dr; };
    for (int a = 0; a < 3; a++) {
        Amp &A = e.amps[a];
        auto pr = [&](const char *what, double got, double want) {
            check(within(got, want, 0.2), "%-13s %-28s %7.1f V (schematic %6.1f)", A.m->name, what, got, want);
        };
        const bool dx = a == 2;
        pr("node A (rectifier)", A.dcA, dx ? 420 : 465);
        pr("node B (screens)", A.dcB, dx ? 415 : 460);
        pr("node C (phase inverter)", A.dcC, dx ? 325 : 450);
        pr("node D (preamp)", A.dcD, dx ? 280 : 410);   // Deluxe D: Robinette [R1] (not printed)
        pr("V1A plate", A.pre[0].dcNode("P1"), dx ? 180 : (a == 0 ? 280 : 270));
        pr("V1A cathode", A.pre[0].dcNode("K1"), dx ? 1.3 : (a == 0 ? 2.0 : 2.1));
        pr("2nd-stage cathode (shared)", A.pre[0].dcNode("KA"), dx ? 1.3 : (a == 0 ? 2.2 : 2.1));
        pr("V4A recovery plate", A.rec.dcNode("PA"), dx ? 170 : 270);
        pr("reverb driver cathode", A.drv.dcNode("KD"), dx ? 8.7 : (a == 0 ? 9.2 : 8.4));
        pr("PI cathodes", A.pwr.dcNode("KT"), dx ? 77 : (a == 0 ? 118 : 106));
        pr("PI lower plate", A.pwr.dcNode("PP2"), dx ? 180 : (a == 0 ? 260 : 230));
        pr("power plate", A.pwr.dcNode("PA1"), dx ? 415 : 460);
        pr("oscillator V5A cathode", A.osc.dcNode("K5"), dx ? 2.1 : (a == 0 ? 2.3 : 2.5));
    }
}

// ------------------------------------------------------------------ 3. tone stack vs the computed table (notes 7c)
// the stack alone, as addToneStack draws it, from a 38k source into the 1M volume pot, pots set as track fractions
static double stackGain(const AmpModel &m, int ch, double t, double b, double mid, double f, double T = 1.0 / 96000) {
    Net n; n.V("SRC", "0"); n.R("SRC", "IN", 38e3);
    StackIds s = addToneStack(n, m, ch, "IN", "VW");
    n.setR(s.trebTop, potR(250e3 * (1 - t))); n.setR(s.trebBot, potR(250e3 * t)); n.setR(s.bass, potR(250e3 * b));
    if (m.superMiddle && ch == 1) n.setR(s.mid, potR(10e3 * mid));
    n.setR(s.volTop, 10.0); n.setR(s.volBot, 1e6);   // output at the treble wiper, 1M to ground
    if (s.bright >= 0) n.setR(s.bright, 1e12);
    int o = n.out("TW");
    n.compile(T);
    const int N = (int)(0.25 / T) + (int)(10.0 / (f * T));   // settle 0.25 s + 10 periods measured
    const int M = (int)std::lround(10.0 / (f * T));
    std::complex<double> acc = 0;
    for (int i = 0; i < N; i++) {
        double u = std::sin(2 * M_PI * f * i * T);
        n.step(&u);
        if (i >= N - M) acc += n.y[o] * std::polar(1.0, -2 * M_PI * f * i * T);
    }
    return 2.0 * std::abs(acc) / M;
}
static void toneStack(bool control) {
    printf("\n3. Tone stack against schematics/AB763-NOTES.md 7c (same values, separate solver), +-0.3 dB%s\n", control ? "  [CONTROL: Super .022 mid cap in the Deluxe stack: must FAIL]" : "");
    AmpModel dx = kModels[2];
    if (control) dx.midCap = 0.022e-6;
    struct Row { const AmpModel *m; int ch; double tb, mid; double v[5]; const char *name; };
    const double fr[5] = {100, 400, 1000, 3000, 5000};
    const Row rows[] = {
        {&dx, 0, 0.0, 0, {-26.6, -26.5, -26.2, -25.3, -25.0}, "Deluxe/Vibroverb t=b=0"},
        {&dx, 0, 0.5, 0, {-14.7, -24.7, -18.2, -11.6, -10.3}, "Deluxe/Vibroverb t=b=0.5"},
        {&dx, 0, 1.0, 0, {-15.7, -23.2, -13.6, -6.4, -4.9}, "Deluxe/Vibroverb t=b=1"},
        {&kModels[1], 0, 0.3, 0, {-11.7, -19.2, -21.4, -15.0, -13.7}, "Super Normal t=b=0.3"},
        {&kModels[1], 1, 1.0, 1.0, {-10.5, -21.7, -13.9, -6.3, -4.8}, "Super Vibrato t=b=1 mid full"},
    };
    int bad = 0;
    for (auto &r : rows) {
        char line[256]; int p = 0; double worst = 0;
        for (int k = 0; k < 5; k++) {
            double g = db(stackGain(*r.m, r.ch, r.tb, r.tb, r.mid, fr[k]));
            worst = std::max(worst, std::fabs(g - r.v[k]));
            p += snprintf(line + p, sizeof line - p, " %5.1f", g);
        }
        bool ok = worst <= 0.3; if (!ok) bad++;
        if (!control) check(ok, "%-30s 100/400/1k/3k/5k Hz:%s dB (worst %.2f dB off)", r.name, line, worst);
        else printf("  control %-30s%s dB (worst %.2f off)\n", r.name, line, worst);
    }
    if (control) check(bad > 0, "control: the wrong mid cap is caught (%d of 5 rows off by more than 0.3 dB)", bad);
    else {
        double g = db(stackGain(kModels[2], 0, 0, 0, 0, 1000));
        check(g < -23 && g > -28, "Treble = Bass = 0 loses %.1f dB at 1 kHz (Robinette [R1]: 'about 25 dB')", g);
    }
}

// ------------------------------------------------------------------ helpers to drive the engine at circuit rate
static void setAll(CircuitEngine &e, int model, int ch, double vol, double treb, double mid, double bass, double rev, double inten, double speed = 5, bool bright = false) {
    e.set(pModel, model); e.set(pChannel, ch); e.set(pVolume, vol); e.set(pTreble, treb); e.set(pMiddle, mid); e.set(pBass, bass);
    e.set(pReverb, rev); e.set(pIntensity, inten); e.set(pSpeed, speed); e.set(pBright, bright); e.set(pVibrato, 1);
    float z = 0; e.process(&z, &z, 1);
}
struct Tap { double sum = 0, sum2 = 0; long n = 0; std::complex<double> h[11]; void add(double x, double ph) {
    sum += x; sum2 += x * x; n++; for (int k = 1; k <= 10; k++) h[k] += x * std::polar(1.0, -k * ph); }
    double rms() const { double m = sum / n; return std::sqrt(std::max(0.0, sum2 / n - m * m)); }
    double thd() const { double s = 0; for (int k = 2; k <= 10; k++) s += std::norm(h[k]); return std::sqrt(s) / std::abs(h[1]); }
};
// play a 1 kHz sine of `rms` volts into the amp for `secs`, measuring the last 0.1 s at the listed points
static void sine(CircuitEngine &e, double rmsIn, double secs, std::vector<std::pair<Net *, int>> pts, std::vector<Tap> &taps, Tap *spk = nullptr) {
    Amp &a = e.amps[e.model]; const double T = 1.0 / e.circuitRate(), f = 1000;
    taps.assign(pts.size(), Tap());
    const long N = (long)(secs / T), M = (long)std::lround(0.1 / T);
    for (long i = 0; i < N; i++) {
        double ph = 2 * M_PI * f * i * T;
        double out = e.tick(a, rmsIn * std::sqrt(2.0) * std::sin(ph));
        if (i >= N - M) {
            for (size_t k = 0; k < pts.size(); k++) taps[k].add(pts[k].first->y[pts[k].second], ph);
            if (spk) spk->add(out, ph);
        }
    }
}

// ------------------------------------------------------------------ 4. Deluxe gain chain vs Robinette's measurement
static void gainChain(CircuitEngine &e, bool control) {
    printf("\n4. Deluxe Reverb gain chain against Rob Robinette's measurement [R1] (37 mV, 1 kHz, Vibrato channel, pots at half)%s\n",
           control ? "  [CONTROL: 12AX7 mu halved: must FAIL]" : "");
    static TriodeModel half = k12AX7; half.dw.mu = 50;
    CircuitEngine *pe = &e; CircuitEngine ctl;
    if (control) {   // a second engine whose first stage is a wrong tube
        for (int i = 0; i < (int)std::size(kParams); i++) ctl.set(i, kParams[i].def);
        ctl.prepare(48000, 208); pe = &ctl;
    }
    CircuitEngine &E = *pe;
    // Reverb at zero: his V4B-grid level is exactly the dry feed (3.3M into 220k, x0.0426), so his tank added nothing
    setAll(E, 2, 1, 5.5, 5.5, 5.5, 5.5, 1, 1);
    Amp &a = E.amps[2];
    if (control) {   // rebuild the vibrato pre circuit with the wrong 12AX7 (same wiring)
        Net &n = a.pre[1]; n = Net();
        n.V("IN", "0"); n.V("D", "0"); n.R("IN", "G1", 34e3); addTriodeCaps(n, "G1", "P1", "K1");
        n.triode("G1", "P1", "K1", &half); n.R("K1", "0", 1500); n.C("K1", "0", 25e-6); n.R("P1", "D", 100e3);
        a.stack[1] = addToneStack(n, *a.m, 1, "P1", "VW"); addTriodeCaps(n, "VW", "P2", "KA");
        n.triode("VW", "P2", "KA", &half); n.R("P2", "D", 100e3); n.triode("0", "PX", "KA", &k12AX7); n.R("PX", "D", 100e3);
        n.R("KA", "0", 820); n.C("KA", "0", 25e-6);
        n.C("P2", "N", 0.02e-6); n.C("N", "GD", 500e-12); n.R("GD", "0", 1e6); n.R("N", "G4", 3.3e6); n.C("N", "G4", 10e-12);
        n.R("G4", "0", 220e3); n.R("G4", "RW", 470e3); a.preVRevTop = n.R("RT", "RW", 50e3); a.preVRevBot = n.R("RW", "0", 50e3);
        n.C("RT", "PA", 0.003e-6); n.R("PA", "0", kIdlePlateOhms);
        a.preOutP1[1] = n.out("P1"); a.preOutVW[1] = n.out("VW"); a.preOutP2[1] = n.out("P2"); n.out("N");
        setStack(n, a.stack[1], *a.m, 1, 5.5, 5.5, 5.5, 5.5, false);
        double u[2] = {0, a.dcD}; n.operatingPoint(u); n.startFromDC(1.0 / E.circuitRate());
    }
    std::vector<Tap> t;
    sine(E, 0.037, 1.5, {{&a.pre[1], a.preOutP1[1]}, {&a.pre[1], a.preOutVW[1]}, {&a.pre[1], a.preOutP2[1]}, {&a.rec, a.recG4},
                         {&a.rec, a.recPB}, {&a.pwr, a.oGrid}, {&a.pwr, a.oPP1}, {&a.pwr, a.oPP2}, {&a.pwr, a.oSpk}}, t);
    // Robinette's points, then graded STAGE BY STAGE: each stage's gain (this point over the one before it) against his.
    // A tube stage is held to +-20% (Fender's own tolerance on the schematic voltages); a passive network (tone stack
    // and volume, the dry feed, the mixer) to +-25% (pot tolerance on top, and the taper of his pots is unknown); the
    // power stage (PI plates -> speaker, closed loop) to +-25%. The absolute levels are reported beside them.
    struct { const char *what; double want; double tol; } pts[] = {
        {"V2A plate (input stage)", 1.6, 0.2}, {"V2B grid (tone stack + volume)", 0.047, 0.25}, {"V2B plate (second stage)", 2.7, 0.2},
        {"V4B grid (dry feed 3.3M/220k)", 0.115, 0.25}, {"V4B plate (recovery stage)", 3.8, 0.2}, {"PI upper grid (mixer)", 1.9, 0.25},
        {"PI upper plate (phase inverter)", 22, 0.2}, {"PI lower plate (phase inverter)", 23, 0.2}, {"speaker 8 ohm (power stage)", 11, 0.25}};
    const int from[] = {-1, 0, 1, 2, 3, 4, 5, 5, 6};
    int bad = 0;
    for (size_t k = 0; k < t.size(); k++) {
        const double v = t[k].rms();
        double got, want;
        if (k == 8) { got = v / (0.5 * (t[6].rms() + t[7].rms())); want = pts[k].want / (0.5 * (22 + 23)); }
        else if (from[k] < 0) { got = v / 0.037; want = pts[k].want / 0.037; }
        else { got = v / t[from[k]].rms(); want = pts[k].want / pts[from[k]].want; }
        const bool ok = within(got, want, pts[k].tol); if (!ok) bad++;
        if (!control) check(ok, "%-33s stage x%-8.4g (Robinette x%-8.4g %+5.1f dB, +-%.0f%%)  level %7.3f V (his %6.3f, %+5.1f dB)", pts[k].what,
                            got, want, db(got / want), pts[k].tol * 100, v, pts[k].want, db(v / pts[k].want));
        else printf("  control %-33s stage x%-8.4g (Robinette x%-8.4g)%s\n", pts[k].what, got, want, ok ? "" : "  OUTSIDE");
    }
    if (control) check(bad >= 1, "control: the wrong tube is caught (%d of 9 stages outside their tolerance)", bad);
    else printf("  (speaker %.1f V into 8 ohm = %.1f W; Robinette: 11 V = 15 W)\n", t[8].rms(), t[8].rms() * t[8].rms() / 8);
}

// ------------------------------------------------------------------ 5. power at 5% THD vs the rated power
static double powerAt(CircuitEngine &e, int model, int ch, double vol, double thdLimit, double &inAt) {
    setAll(e, model, ch, vol, 5.5, 5.5, 5.5, 1, 1);
    double lo = 0.001, hi = 3.0, p = 0;
    for (int it = 0; it < 14; it++) {
        double mid = std::sqrt(lo * hi);
        e.reset(); std::vector<Tap> t; Tap s; sine(e, mid, 0.6, {}, t, &s);
        if (s.thd() < thdLimit) { lo = mid; p = s.rms() * s.rms() / e.amps[model].m->load; } else hi = mid;
    }
    inAt = lo; return p;
}
static double compressionPower(CircuitEngine &e, int model, double &inAt) {
    setAll(e, model, 0, 10, 5.5, 5.5, 5.5, 1, 1);
    auto gainAt = [&](double in, double &p) { e.reset(); std::vector<Tap> t; Tap s; sine(e, in, 0.5, {}, t, &s);
        p = s.rms() * s.rms() / e.amps[model].m->load; return s.rms() / in; };
    double p0, lo = 1e-4, hi = 3.0, p = 0;
    for (int it = 0; it < 30; it++) { double m = std::sqrt(lo * hi); double pp; gainAt(m, pp); if (pp < 0.1) lo = m; else hi = m; if (hi / lo < 1.02) break; }
    const double g0 = gainAt(lo, p0);
    lo = std::sqrt(lo * hi); hi = 3.0;
    for (int it = 0; it < 14; it++) { double m = std::sqrt(lo * hi), pp; double g = gainAt(m, pp); if (db(g / g0) > -1.0) { lo = m; p = pp; } else hi = m; }
    inAt = lo; return p;
}
static void power(CircuitEngine &e, bool control) {
    printf("\n5. Output power (1 kHz, Normal volume 10) against the rated power%s\n", control ? "  [CONTROL: Deluxe on half its high voltage: must FAIL]" : "");
    if (control) {
        // the Deluxe with its power transformer's high-voltage winding at half (165 VAC): far less swing, must miss 22 W
        double in; AmpModel wrong = kModels[2]; wrong.hvAC *= 0.5;
        CircuitEngine ctl; for (int i = 0; i < (int)std::size(kParams); i++) ctl.set(i, kParams[i].def);
        ctl.prepare(48000, 208);
        Amp &a = ctl.amps[2]; a.m = &wrong; a.hvNoLoad = wrong.hvAC * std::sqrt(2.0) - kGZ34Drop;
        a.pwr = Net(); a.buildPwr();
        double u[3] = {0, a.hvNoLoad, wrong.bias}; a.pwr.setR(a.pwrLoadB, 1e6); a.pwr.setR(a.pwrLoadD, 0.5 * a.dcD / 6e-3);
        a.pwr.operatingPoint(u); a.pwr.startFromDC(1.0 / ctl.circuitRate()); a.pwr.snapshot();
        double p = powerAt(ctl, 2, 0, 10, 0.05, in);
        check(!within(p, 22, 0.2), "control: Deluxe on half its high voltage makes %.1f W at 5%% THD (outside 22 W +-20%%)", p);
        return;
    }
    // Deluxe: Robinette gives the condition -- "22 watts with 5% total harmonic distortion with the Normal channel volume
    // pot at max" [R1] -- so it is graded there, +-20%. The 6L6 amps' "about 40 W" / "40 watts" [R2] carries no
    // condition. At the schematic's -55 / -52 V grid bias Koren's 6L6GC idles cold (23 / 31 mA a tube), so a few % of
    // crossover distortion arrives at a few watts and a THD threshold measures the bias, not the power the amp can
    // deliver. They are measured at the 1 dB compression point instead (gain 1 dB under its 100 mW value: where the
    // output stops following the input) and REPORTED, not graded: the output transformer here is ideal plus 90 ohm of
    // primary copper (no published winding resistance or core loss for the 125A7A / 125A9A was found), so the reading
    // is an upper bound and the README says so.
    for (int m = 0; m < 3; m++) {
        double in5, in10; double p5 = powerAt(e, m, 0, 10, 0.05, in5), p10 = powerAt(e, m, 0, 10, 0.10, in10);
        if (m == 2) { check(within(p5, 22, 0.2), "%-13s %.1f W into %.0f ohm at 5%% THD (%.0f mV in); %.1f W at 10%% (rated 22 W at 5%% [R1], +-20%%)", kModels[m].name, p5, kModels[m].load, in5 * 1e3, p10); continue; }
        double pc, inc; pc = compressionPower(e, m, inc);
        printf("  [REPORT] %-13s %.1f W into %.0f ohm at 1 dB compression (%.0f mV in); %.1f W at 5%% THD, %.1f W at 10%%  (\"about 40 W\" [R2], %+.0f%%)\n",
               kModels[m].name, pc, kModels[m].load, inc * 1e3, p5, p10, (pc / 40 - 1) * 100);
    }
}

// ------------------------------------------------------------------ 6. clean headroom (reported: no published figure)
static void headroom(CircuitEngine &e) {
    printf("\n6. Clean headroom (no published figure: REPORTED, not graded). Input that gives 3%% THD at the speaker, 1 kHz, tone at 5.5\n");
    for (int m = 0; m < 3; m++) for (int ch = 0; ch < 2; ch++) {
        printf("  %-13s %-7s", kModels[m].name, kChannelNames[ch]);
        for (double vol : {3.0, 5.0, 7.0, 10.0}) {
            setAll(e, m, ch, vol, 5.5, 5.5, 5.5, 1, 1);
            double lo = 0.0005, hi = 3.0;
            for (int it = 0; it < 12; it++) {
                double mid = std::sqrt(lo * hi); e.reset(); std::vector<Tap> t; Tap s; sine(e, mid, 0.5, {}, t, &s);
                (s.thd() < 0.03 ? lo : hi) = mid;
            }
            printf("  vol %2.0f: %6.0f mV", vol, lo * 1e3);
        }
        printf("\n");
    }
}

// ------------------------------------------------------------------ 7. vibrato
static void vibrato(CircuitEngine &e) {
    printf("\n7. Vibrato (tremolo): oscillator rate over the Speed knob, and depth at the speaker\n");
    for (int m = 0; m < 3; m++) {
        double rates[2];
        for (int k = 0; k < 2; k++) {
            setAll(e, m, 1, 5, 5.5, 5.5, 5.5, 1, 10, k == 0 ? 1 : 10); e.reset();
            Amp &a = e.amps[m]; const double T = 1.0 / e.circuitRate();
            // let it start (the oscillator grows from the operating point), then count rising zero crossings of V5A's plate
            long N = (long)(8.0 / T); double mean = 0, prev = 0; long cnt = 0, first = -1, last = -1; 
            std::vector<double> pl;
            for (long i = 0; i < N; i++) { e.tick(a, 0); if (i % 32 == 0) pl.push_back(a.osc.y[a.oscPlate]); }
            size_t s0 = pl.size() / 2; for (size_t i = s0; i < pl.size(); i++) mean += pl[i]; mean /= (pl.size() - s0);
            for (size_t i = s0; i < pl.size(); i++) { double v = pl[i] - mean; if (prev < 0 && v >= 0) { if (first < 0) first = i; last = i; cnt++; } prev = v; }
            rates[k] = cnt > 1 ? (cnt - 1) / ((last - first) * 32 * T) : 0;
        }
        check(rates[0] > 0.5 && rates[1] > rates[0] && rates[1] < 20, "%-13s Speed 1: %.2f Hz, Speed 10: %.2f Hz (no published stock range; a builder's AB763-style one measured ~3.8 Hz slowest [F1])",
              kModels[m].name, rates[0], rates[1]);
    }
    // depth: Deluxe, Speed 5, Intensity 10, a steady 1 kHz tone at a clean level
    for (int inten : {1, 5, 10}) {
        setAll(e, 2, 1, 4, 5.5, 5.5, 5.5, 1, inten, 5); e.reset();
        Amp &a = e.amps[2]; const double T = 1.0 / e.circuitRate();
        long N = (long)(6.0 / T); double env = 0, mx = 0, mn = 1e9; const double k = 1 - std::exp(-T / 0.004);
        double lampMax = 0;
        for (long i = 0; i < N; i++) {
            double o = e.tick(a, 0.05 * std::sin(2 * M_PI * 1000 * i * T));
            env += (std::fabs(o) - env) * k;
            if (i > N / 2) { mx = std::max(mx, env); mn = std::min(mn, env); lampMax = std::max(lampMax, e.lampI); }
        }
        printf("  Deluxe Vibrato ch, Intensity %2d: speaker level swings %.1f dB (lamp current peaks %.3f mA)\n", inten, db(mx / mn), lampMax * 1e3);
        if (inten == 1) check(db(mx / mn) < 0.5, "Intensity 1 leaves the level steady (%.2f dB)", db(mx / mn));
        if (inten == 10) check(db(mx / mn) > 6, "Intensity 10 makes a deep tremolo (%.1f dB swing)", db(mx / mn));
    }
    // V5B cathode while it runs: the schematic's +17 V is a running figure (the static point is lower)
    { setAll(e, 2, 1, 4, 5.5, 5.5, 5.5, 1, 10, 5); e.reset(); Amp &a = e.amps[2]; const double T = 1.0 / e.circuitRate();
      // the osc Net exposes only its outputs; average V5B's cathode through a temporary output is not possible after
      // compile, so read the lamp current instead (schematic: 17 V / 100k = 0.17 mA through V5B on average)
      double s = 0; long n = 0; long N = (long)(6.0 / T);
      for (long i = 0; i < N; i++) { e.tick(a, 0); if (i > N / 2) { s += e.lampI; n++; } }
      check(within(s / n, 0.17e-3, 0.6), "Deluxe V5B average current while running %.3f mA (schematic: +17 V on 100k = 0.17 mA, +-60%%)", s / n * 1e3); }
}

// the reference oscillator's rate at one Speed rotation (0..1): rising zero crossings of V5A's plate, 5-11 s in (it takes seconds to settle at the slow end)
static double refRate(CircuitEngine &e, int m, double rotation, double *lampPeak = nullptr, double *lit = nullptr) {
    setAll(e, m, 1, 5, 5.5, 5.5, 5.5, 1, 10, 1 + 9 * rotation); e.reset();
    Amp &a = e.amps[m]; const double T = 1.0 / e.circuitRate();
    long N = (long)(11.0 / T); double mean = 0, prev = 0, lp = 0, on = 0, n = 0; long cnt = 0, first = -1, last = -1;
    std::vector<double> pl;
    for (long i = 0; i < N; i++) {
        e.tick(a, 0);
        if (i * T > 5.0) { if (i * T > 8.0) { lp = std::max(lp, e.lampI); on += e.lampI > 0.02e-3; n++; } if (i % 32 == 0) pl.push_back(a.osc.y[a.oscPlate]); }
    }
    if (lampPeak) *lampPeak = lp; if (lit) *lit = on / n;
    for (double v : pl) mean += v; mean /= pl.size();
    for (size_t i = 0; i < pl.size(); i++) { double v = pl[i] - mean; if (prev < 0 && v >= 0) { if (first < 0) first = i; last = i; cnt++; } prev = v; }
    return cnt > 1 ? (cnt - 1) / ((last - first) * 32 * T) : 0;
}
// --speed-table: prints blackface.hpp's kSpeedHz and kLampPeakMA (the shipping engine's LFO rate and neon peak current
// per Speed position, per model), one thread per model; and the lamp's lit share of each cycle, for kLampStrike
static void speedTable() {
    double hz[3][33], pk[3][33], lit[3][33];
    std::vector<std::thread> th;
    for (int m = 0; m < 3; m++) th.emplace_back([&, m] {
        CircuitEngine e; for (int i = 0; i < (int)std::size(kParams); i++) e.set(i, kParams[i].def); e.prepare(48000, 208);
        for (int k = 0; k <= 32; k++) hz[m][k] = refRate(e, m, k / 32.0, &pk[m][k], &lit[m][k]);
    });
    for (auto &t : th) t.join();
    auto table = [&](const char *name, double (*v)[33], double scale, const char *note) {
        printf("inline constexpr double %s[3][33] = {   // tools/blackfacetest --speed-table (%s)\n", name, note);
        for (int m = 0; m < 3; m++) {
            printf("    {");
            for (int k = 0; k <= 32; k++) { printf("%.3f%s", v[m][k] * scale, k < 32 ? ", " : ""); if (k % 11 == 10 && k < 32) printf("\n     "); }
            printf("},   // %s\n", kModels[m].name);
        }
        printf("};\n");
    };
    table("kSpeedHz", hz, 1, "the circuit's oscillator rate, Hz");
    table("kLampPeakMA", pk, 1e3, "the circuit's neon peak current, mA");
    double sum = 0; for (int m = 0; m < 3; m++) for (int k = 0; k <= 32; k++) sum += lit[m][k];
    printf("// the neon is lit (> 0.02 mA) %.1f%% of each cycle on average\n", 100 * sum / 99);
}

// ------------------------------------------------------------------ 8b. the reference stays bounded when driven hard
// (2026-11-22: the reverb driver cut off on a hard note and its transformer rang at Nyquist until the solve blew up,
// +234 dB on the Deluxe Vibrato channel at volume 10 and 55 mV; fixed by the transformer's core loss)
static void bounded(CircuitEngine &e) {
    printf("\n8b. The circuit reference stays bounded driven hard (volume 10, 55 mV and 1 V at 1 kHz, 0.5 s): speaker under 100 V\n");
    for (int m = 0; m < 3; m++) for (int ch = 0; ch < 2; ch++) {
        double peak = 0; bool finite = true;
        for (double in : {0.055, 1.0}) {
            setAll(e, m, ch, 10, 5.5, 5.5, 5.5, 5.5, 1); e.reset(); Amp &a = e.amps[m]; const double T = 1.0 / e.circuitRate();
            for (long i = 0; i < (long)(0.5 / T); i++) {
                const double o = e.tick(a, in * std::sqrt(2.0) * std::sin(2 * M_PI * 1000 * i * T));
                finite &= std::isfinite(o); peak = std::max(peak, std::fabs(o));
            }
        }
        check(finite && peak < 100, "%-13s %-7s speaker peak %.1f V (finite: %s)", kModels[m].name, kChannelNames[ch], peak, finite ? "yes" : "NO");
    }
}

// ------------------------------------------------------------------ 8. sag
static void sag(CircuitEngine &e) {
    printf("\n8. Sag: node A (rectifier) and B (screens) at idle and while the amp is driven hard (1 kHz, Normal volume 10)\n");
    for (int m = 0; m < 3; m++) {
        setAll(e, m, 0, 10, 5.5, 5.5, 5.5, 1, 1); e.reset();
        Amp &a = e.amps[m]; const double T = 1.0 / e.circuitRate();
        long N = (long)(1.5 / T); double minA = 1e9, minB = 1e9; double t90 = -1;
        const double a0 = a.dcA, b0 = a.dcB;
        for (long i = 0; i < N; i++) {
            e.tick(a, 1.0 * std::sin(2 * M_PI * 1000 * i * T));
            const double vA = a.pwr.y[a.oA];
            minA = std::min(minA, vA); minB = std::min(minB, a.pwr.y[a.oB]);
        }
        const double drop = a0 - minA;
        // recovery after the note stops: time to win back 90% of the drop
        for (long i = 0; i < (long)(2.0 / T); i++) { e.tick(a, 0); if (t90 < 0 && a0 - a.pwr.y[a.oA] < 0.1 * drop) t90 = i * T; }
        check(drop > 5 && drop < 0.2 * a0, "%-13s A %.0f -> %.0f V (-%.1f%%), B %.0f -> %.0f V; recovers 90%% in %.0f ms",
              kModels[m].name, a0, minA, 100 * drop / a0, b0, minB, t90 * 1e3);
    }
}

// ------------------------------------------------------------------ 9. CPU, and that every buffer size works
static void cpu(CircuitEngine &e) {
    printf("\n9. The OFFLINE reference's CPU at 48 kHz (reported, not graded: it never ships, his ruling 2026-11-22); graded: finite output\n");
    for (int ch = 0; ch < 2; ch++) for (int m : {0, 2}) {
        setAll(e, m, ch, 6, 5.5, 5.5, 5.5, 4, 6, 6); e.reset();
        const int fsr = 48000, secs = 10; std::vector<float> buf(208);
        std::mt19937 rng(7); std::uniform_int_distribution<int> sz(2, 208);
        double ph = 0; long done = 0; bool finite = true; double peak = 0;
        const double t0 = cpuNow();
        for (int pass = 0; pass < 2; pass++) {
            done = 0;
            while (done < (long)fsr * secs / 2) {
                int n = pass == 0 ? 208 : sz(rng);
                for (int i = 0; i < n; i++) { ph += 2 * M_PI * 196.0 / fsr; buf[i] = (float)(0.15 * std::sin(ph) * std::exp(-((done + i) % 24000) / 9000.0)); }
                e.process(buf.data(), buf.data(), n);
                for (int i = 0; i < n; i++) { if (!std::isfinite(buf[i])) finite = false; peak = std::max(peak, (double)std::fabs(buf[i])); }
                done += n;
            }
        }
        double secsCpu = cpuNow() - t0;
        double share = 100 * secsCpu / secs;
        check(finite, "%-13s %-7s %.1f%% of one core (peak %.2f dBFS, all samples finite: %s)", kModels[m].name, kChannelNames[ch], share, db(peak), finite ? "yes" : "NO");
    }
}

// ------------------------------------------------------------------ 5b. reverb send -> tank -> return
// The tank is springreverb.hpp's. Its own AB763 path (processWet: send volts -> its driver, coil, tank, recovery ->
// wet volts at V4B's grid) was written by another session from the same schematic; this amp runs the same tank
// between its OWN simulated driver and recovery. Same send in, the wet at V4B's grid must agree within 3 dB.
static void reverb(CircuitEngine &e, bool control) {
    // Volume 1.5 puts ~20 mA rms in the coil, near the tank's rated 28 mA, where both drivers are linear: at volume 5.5
    // both drive it ~10x over (160 vs 290 mA), where the comparison is of two clipping models (reported below).
    printf("\n5b. Reverb (Deluxe, Vibrato channel, 37 mV 1 kHz, Volume 1.5, tone at half, Reverb 5.5)%s\n",
           control ? "  [CONTROL: tank leads pulled: must FAIL]" : "");
    Amp &a = e.amps[2]; const double T = 1.0 / e.circuitRate();
    const long N = (long)(3.0 / T), M = (long)(0.2 / T);
    std::vector<float> send(N); std::vector<double> g4on(N), g4dry(N); double c2 = 0;
    for (int pass = 0; pass < 2; pass++) {
        setAll(e, 2, 1, 1.5, 5.5, 5.5, 5.5, pass == 0 ? 5.5 : 1, 1); e.reset();
        e.tankPlugged = !control || pass == 1;
        for (long i = 0; i < N; i++) {
            e.tick(a, 0.037 * std::sqrt(2.0) * std::sin(2 * M_PI * 1000 * i * T));
            if (pass == 0) { send[i] = (float)a.pre[1].y[3]; g4on[i] = a.rec.y[a.recG4]; if (i >= N - M) c2 += std::pow(a.drv.y[a.drvCoilI] / kTankCoilOhms, 2); }
            else g4dry[i] = a.rec.y[a.recG4];
        }
    }
    e.tankPlugged = true;
    springreverb::Engine ref; ref.prepare(e.circuitRate(), 1); ref.set(springreverb::kMix, 5.0f); ref.reset();
    std::vector<float> w = send; ref.processWet(w.data(), (int)N);
    double s2 = 0, r2 = 0, sd = 0, ss = 0;
    for (long i = N - M; i < N; i++) { double wet = g4on[i] - g4dry[i]; s2 += wet * wet; r2 += (double)w[i] * w[i]; sd += g4dry[i] * g4dry[i]; ss += (double)send[i] * send[i]; }
    const double ours = std::sqrt(s2 / M), theirs = std::sqrt(r2 / M);
    const bool ok = std::fabs(db(ours / theirs)) <= 3.0;
    if (control) { check(!ok, "control: with the tank unplugged the wet is %.4f V against springreverb's %.4f V (%+.1f dB)", ours, theirs, db(ours / theirs)); return; }
    printf("  send %.2f V rms; coil %.1f mA rms (rated 28); dry at V4B grid %.3f V rms\n", std::sqrt(ss / M), std::sqrt(c2 / M) * 1e3, std::sqrt(sd / M));
    check(ok, "wet at V4B grid %.4f V rms, springreverb processWet on the same send %.4f V rms (%+.1f dB, +-3 dB)", ours, theirs, db(ours / theirs));
    // the tail: a 50 ms burst, then silence; the speaker 0.3-0.6 s later, Reverb 10 against Reverb 1
    double tail[2];
    for (int k = 0; k < 2; k++) {
        setAll(e, 2, 1, 5.5, 5.5, 5.5, 5.5, k == 0 ? 10 : 1, 1); e.reset();
        double t2 = 0, b2 = 0; long nt = 0, nb = 0; const long n = (long)(0.6 / T);
        for (long i = 0; i < n; i++) {
            const double x = i * T < 0.05 ? 0.1 * std::sin(2 * M_PI * 440 * i * T) : 0.0;
            const double o = e.tick(a, x);
            if (i * T > 0.02 && i * T < 0.05) { b2 += o * o; nb++; }
            if (i * T > 0.3) { t2 += o * o; nt++; }
        }
        tail[k] = db(std::sqrt(t2 / nt) / std::sqrt(b2 / nb));
    }
    check(tail[0] > -40 && tail[0] - tail[1] > 20, "tail 0.3-0.6 s after a 50 ms burst: Reverb 10 %.1f dB, Reverb 1 %.1f dB (re the burst; want > -40 dB and 20 dB apart)", tail[0], tail[1]);
}

// =====================================================================================================================
// 10. THE SHIPPING ENGINE. blackface::Engine (src/blackface.hpp) is what the plugin runs: tables and filters built
// from the same parts, no circuit solved per sample (his ruling of 2026-11-22, FrostSuite/SUITE.md). Everything below
// grades it against the published numbers where they exist and against the circuit reference above (CircuitEngine)
// where they do not. Same knobs, same input, both engines at the same internal rate.
// =====================================================================================================================
static double tickOf(CircuitEngine &e, double x) { return e.tick(e.amps[e.model], x); }
static double tickOf(Engine &e, double x) { return e.tick(x); }
static double nodeAOf(CircuitEngine &e) { Amp &a = e.amps[e.model]; return a.pwr.y[a.oA]; }
static double nodeAOf(Engine &e) { return e.tap.A; }
template <class E> static void knobs(E &e, int model, int ch, double vol, double treb, double mid, double bass, double rev, double inten,
                                     double speed = 5, bool bright = false, bool pedal = true) {
    e.set(pModel, model); e.set(pChannel, ch); e.set(pVolume, vol); e.set(pTreble, treb); e.set(pMiddle, mid); e.set(pBass, bass);
    e.set(pReverb, rev); e.set(pIntensity, inten); e.set(pSpeed, speed); e.set(pBright, bright); e.set(pVibrato, pedal);
    float z = 0; e.process(&z, &z, 1); e.reset();
}
// a sine of `rms` volts at f for `secs`; the speaker over the last 0.1 s
template <class E> static Tap toneAt(E &e, double rms, double f, double secs) {
    e.reset(); Tap s; const double T = 1.0 / e.circuitRate();
    const long N = (long)(secs / T), M = (long)std::lround(0.1 / T);
    for (long i = 0; i < N; i++) { const double ph = 2 * M_PI * f * i * T; const double o = tickOf(e, rms * std::sqrt(2.0) * std::sin(ph)); if (i >= N - M) s.add(o, ph); }
    return s;
}
template <class E> static double headroomOf(E &e, int m, int ch, double vol) {   // input for 3% THD at the speaker
    knobs(e, m, ch, vol, 5.5, 5.5, 5.5, 1, 1);
    double lo = 0.0005, hi = 3.0;
    for (int it = 0; it < 12; it++) { const double mid = std::sqrt(lo * hi); (toneAt(e, mid, 1000, 0.5).thd() < 0.03 ? lo : hi) = mid; }
    return lo;
}
template <class E> static double powerOf(E &e, int m, double thdLimit, double &inAt) {   // Normal volume 10
    knobs(e, m, 0, 10, 5.5, 5.5, 5.5, 1, 1);
    double lo = 0.001, hi = 3.0, p = 0;
    for (int it = 0; it < 14; it++) { const double mid = std::sqrt(lo * hi); Tap s = toneAt(e, mid, 1000, 0.6);
        if (s.thd() < thdLimit) { lo = mid; p = s.rms() * s.rms() / kModels[m].load; } else hi = mid; }
    inAt = lo; return p;
}
template <class E> static double compressionOf(E &e, int m, double &inAt) {   // gain 1 dB under its 100 mW value
    knobs(e, m, 0, 10, 5.5, 5.5, 5.5, 1, 1);
    auto gainAt = [&](double in, double &p) { Tap s = toneAt(e, in, 1000, 0.5); p = s.rms() * s.rms() / kModels[m].load; return s.rms() / in; };
    double p0, lo = 1e-4, hi = 3.0, p = 0;
    for (int it = 0; it < 30; it++) { double mm = std::sqrt(lo * hi), pp; gainAt(mm, pp); (pp < 0.1 ? lo : hi) = mm; if (hi / lo < 1.02) break; }
    const double g0 = gainAt(lo, p0);
    lo = std::sqrt(lo * hi); hi = 3.0;
    for (int it = 0; it < 14; it++) { double mm = std::sqrt(lo * hi), pp; double g = gainAt(mm, pp); if (db(g / g0) > -1.0) { lo = mm; p = pp; } else hi = mm; }
    inAt = lo; return p;
}
// tremolo at the speaker: a steady 1 kHz tone, its level averaged over each 1 ms (one cycle); returns the swing in dB
// and the rate (cycles of the level, counted with hysteresis), over seconds 3-7
template <class E> static double tremoloOf(E &e, int m, double speed, double inten, double &rate) {
    knobs(e, m, 1, 4, 5.5, 5.5, 5.5, 1, inten, speed);
    const double T = 1.0 / e.circuitRate(); const int blk = (int)std::lround(0.001 / T);
    std::vector<double> lv; double acc = 0;
    const long N = (long)(10.0 / T);   // the oscillator settles for ~6 s from cold (its first swings run the neon harder)
    for (long i = 0; i < N; i++) {
        acc += std::fabs(tickOf(e, 0.05 * std::sin(2 * M_PI * 1000 * i * T)));
        if ((i + 1) % blk == 0) { if (i * T > 6.0) lv.push_back(acc / blk); acc = 0; }
    }
    double mx = 0, mn = 1e9, mean = 0; for (double v : lv) { mx = std::max(mx, v); mn = std::min(mn, v); mean += v; } mean /= lv.size();
    const double hy = 0.2 * (mx - mn); int state = 0; long first = -1, last = -1, cnt = 0;
    for (size_t i = 0; i < lv.size(); i++) {
        if (state <= 0 && lv[i] > mean + hy) { if (state < 0) { if (first < 0) first = i; last = i; cnt++; } state = 1; }
        else if (state >= 0 && lv[i] < mean - hy) state = -1;
    }
    rate = cnt > 1 ? (cnt - 1) / ((last - first) * 1e-3) : 0;
    return db(mx / std::max(mn, 1e-12));
}
template <class E> static double sagOf(E &e, int m, double &a0, double &t90) {   // A's drop under a hard 1 V note
    knobs(e, m, 0, 10, 5.5, 5.5, 5.5, 1, 1);
    const double T = 1.0 / e.circuitRate();
    for (long i = 0; i < (long)(0.2 / T); i++) tickOf(e, 0);
    a0 = nodeAOf(e); double minA = 1e9;
    for (long i = 0; i < (long)(1.5 / T); i++) { tickOf(e, 1.0 * std::sin(2 * M_PI * 1000 * i * T)); minA = std::min(minA, nodeAOf(e)); }
    const double drop = a0 - minA; t90 = -1;
    for (long i = 0; i < (long)(2.0 / T); i++) { tickOf(e, 0); if (t90 < 0 && a0 - nodeAOf(e) < 0.1 * drop) t90 = i * T; }
    return drop;
}

static void lightIdle(Engine &L) {
    printf("\n10a. Shipping engine: idle points of its tables against the schematics (+-20%%)\n");
    for (int m = 0; m < 3; m++) {
        LightAmp &a = L.amps[m]; const bool dx = m == 2;
        auto pr = [&](const char *what, double got, double want) { check(within(got, want, 0.2), "%-13s %-24s %7.1f V (schematic %6.1f)", kModels[m].name, what, got, want); };
        pr("V1A plate", a.v1.vp0, dx ? 180 : (m == 0 ? 280 : 270));
        pr("V1A cathode", a.v1.vk, dx ? 1.3 : (m == 0 ? 2.0 : 2.1));
        pr("2nd-stage cathode", a.v2.vk, dx ? 1.3 : (m == 0 ? 2.2 : 2.1));
        pr("PI cathodes", a.pwr.pi.vkt, dx ? 77 : (m == 0 ? 118 : 106));
        pr("PI lower plate", a.pwr.pi.vp2, dx ? 180 : (m == 0 ? 260 : 230));
    }
}

// small-signal response, speaker volts, shipping engine against the circuit at the same knobs: +-1.5 dB everywhere
static void lightResponse(CircuitEngine &e, Engine &L, bool control) {
    printf("\n10b. Shipping engine: frequency response against the circuit (3 mV in, speaker volts, +-1.5 dB)%s\n",
           control ? "  [CONTROL: the circuit at Treble 10 / Bass 1, the shipping engine at Treble 1 / Bass 10: must FAIL]" : "");
    struct S { double vol, treb, mid, bass; bool bright; } sets[] = {{5.5, 5.5, 5.5, 5.5, false}, {3, 10, 1, 1, true}, {8, 2, 10, 10, false}};
    const double fr[] = {80, 200, 500, 1000, 2000, 5000, 10000};
    double worstAll = 0;
    for (int m = 0; m < 3; m++) for (int ch = 0; ch < 2; ch++) for (const S &s : sets) {
        if (control && !(m == 2 && ch == 1 && s.vol == 5.5)) continue;
        double worst = 0, wf = 0; char line[256]; int n = 0;
        for (double f : fr) {
            knobs(e, m, ch, s.vol, control ? 10 : s.treb, s.mid, control ? 1 : s.bass, 1, 1, 5, s.bright, false);
            const double r = toneAt(e, 0.003, f, 0.4).rms();
            knobs(L, m, ch, s.vol, control ? 1 : s.treb, s.mid, control ? 10 : s.bass, 1, 1, 5, s.bright, false);
            const double l = toneAt(L, 0.003, f, 0.4).rms();
            const double d = db(l / r); if (std::fabs(d) > std::fabs(worst)) { worst = d; wf = f; }
            n += snprintf(line + n, sizeof line - n, " %+.1f", d);
        }
        worstAll = std::max(worstAll, std::fabs(worst));
        if (control) { check(std::fabs(worst) > 1.5, "control: the wrong tone setting is caught (%+.1f dB at %.0f Hz)", worst, wf); return; }
        check(std::fabs(worst) <= 1.5, "%-13s %-7s vol %4.1f T%4.1f M%4.1f B%4.1f%s dB at 80..10k:%s (worst %+.1f at %.0f Hz)",
              kModels[m].name, kChannelNames[ch], s.vol, s.treb, s.mid, s.bass, s.bright ? " bright" : "", line, worst, wf);
    }
}

// Robinette's chain on the shipping engine, stage by stage (as section 4)
static void lightChain(Engine &L, bool control) {
    printf("\n10c. Shipping engine: Deluxe Reverb gain chain against Robinette [R1], stage by stage%s\n", control ? "  [CONTROL: 12AX7 mu halved in V1A/V2B: must FAIL]" : "");
    static TriodeModel half = k12AX7; half.dw.mu = 50;
    Engine ctl; Engine *pe = &L;
    if (control) {
        for (int i = 0; i < (int)std::size(kParams); i++) ctl.set(i, kParams[i].def);
        ctl.prepare(48000, 208);
        LightAmp &a = ctl.amps[2];
        for (TriodeStage *st : {&a.v1, &a.v2}) { st->t = &half; st->solveDC(); }
        a.v1.build(a.t1, 40); a.v2.build(a.t2, 60);
        pe = &ctl;
    }
    Engine &E = *pe;
    knobs(E, 2, 1, 5.5, 5.5, 5.5, 5.5, 1, 1, 5, false, false);
    const double T = 1.0 / E.circuitRate(); const long N = (long)(1.5 / T), M = (long)std::lround(0.1 / T);
    Tap t[7];
    for (long i = 0; i < N; i++) {
        const double ph = 2 * M_PI * 1000 * i * T; E.tick(0.037 * std::sqrt(2.0) * std::sin(ph));
        if (i >= N - M) { const double v[7] = {E.tap.v1p, E.tap.v2g, E.tap.v2p, E.tap.g4, E.tap.v4p, E.tap.pig, E.tap.spk}; for (int k = 0; k < 7; k++) t[k].add(v[k], ph); }
    }
    struct { const char *what; double want; double tol; } pts[] = {
        {"V2A plate (input stage)", 1.6, 0.2}, {"V2B grid (tone stack + volume)", 0.047, 0.25}, {"V2B plate (second stage)", 2.7, 0.2},
        {"V4B grid (dry feed 3.3M/220k)", 0.115, 0.25}, {"V4B plate (recovery stage)", 3.8, 0.2}, {"PI upper grid (mixer)", 1.9, 0.25},
        {"speaker 8 ohm (PI + power)", 11, 0.25}};
    int bad = 0;
    for (int k = 0; k < 7; k++) {
        const double v = t[k].rms(), got = v / (k ? t[k - 1].rms() : 0.037), want = pts[k].want / (k ? pts[k - 1].want : 0.037);
        const bool ok = within(got, want, pts[k].tol); if (!ok) bad++;
        if (!control) check(ok, "%-31s stage x%-8.4g (Robinette x%-8.4g %+5.1f dB, +-%.0f%%)  level %7.3f V (his %6.3f)", pts[k].what, got, want, db(got / want), pts[k].tol * 100, v, pts[k].want);
    }
    if (control) check(bad >= 1, "control: the wrong tube is caught (%d of 7 stages outside their tolerance)", bad);
}

static void lightPower(CircuitEngine &e, Engine &L, bool control) {
    printf("\n10d. Shipping engine: output power (1 kHz, Normal volume 10)%s\n", control ? "  [CONTROL: Deluxe built on half its supply: must FAIL]" : "");
    if (control) {
        static AmpModel wrong = kModels[2];
        wrong.hvAC *= 0.5; wrong.nodeA *= 0.5; wrong.nodeB *= 0.5; wrong.nodeC *= 0.5; wrong.nodeD *= 0.5;
        Engine ctl; for (int i = 0; i < (int)std::size(kParams); i++) ctl.set(i, kParams[i].def);
        ctl.prepare(48000, 208); ctl.amps[2].build(wrong);
        double in, rin; const double p = powerOf(ctl, 2, 0.05, in), r = powerOf(e, 2, 0.05, rin);
        check(std::fabs(10 * std::log10(std::max(p, 1e-6) / r)) > 1.0, "control: Deluxe on half its supply makes %.1f W at 5%% THD (the circuit %.1f W: outside +-1 dB)", p, r);
        return;
    }
    for (int m = 0; m < 3; m++) {
        double in, rin;
        if (m == 2) {
            // graded against the circuit (which section 5 grades against Robinette's 22 W); the rated figure reported
            const double p = powerOf(L, m, 0.05, in), r = powerOf(e, m, 0.05, rin);
            check(std::fabs(10 * std::log10(p / r)) <= 1.0, "%-13s %.1f W into 8 ohm at 5%% THD (%.0f mV in); the circuit %.1f W at %.0f mV (%+.1f dB, +-1 dB). Rated 22 W at 5%% [R1]: %+.0f%%",
                  kModels[m].name, p, in * 1e3, r, rin * 1e3, 10 * std::log10(p / r), (p / 22 - 1) * 100);
            continue;
        }
        const double p = compressionOf(L, m, in), r = compressionOf(e, m, rin);
        check(std::fabs(10 * std::log10(p / r)) <= 1.5, "%-13s %.1f W into %.0f ohm at 1 dB compression (%.0f mV in); the circuit %.1f W (%.0f mV) (%+.1f dB, +-1.5 dB)",
              kModels[m].name, p, kModels[m].load, in * 1e3, r, rin * 1e3, 10 * std::log10(p / r));
    }
}

// Headroom is graded where the amp stops getting louder (gain 1 dB under its small-signal value), not at a THD figure:
// between the 6L6 amps' crossover distortion (a few % at a few watts) and clipping their THD sits on a plateau, so the
// input for "3% THD" swings by many dB on a 1% difference in crossover (measured: Super Normal vol 3, 72 vs 176 mV).
// THD at a fixed clean level is reported beside it.
template <class E> static double compressAt(E &e, int m, int ch, double vol) {
    knobs(e, m, ch, vol, 5.5, 5.5, 5.5, 1, 1);
    const double g0 = toneAt(e, 0.001, 1000, 0.4).rms() / 0.001;
    double lo = 0.001, hi = 3.0;
    for (int it = 0; it < 14; it++) { const double mid = std::sqrt(lo * hi); (db(toneAt(e, mid, 1000, 0.5).rms() / mid / g0) > -1.0 ? lo : hi) = mid; }
    return lo;
}
static void lightHeadroom(CircuitEngine &e, Engine &L) {
    printf("\n10e. Shipping engine: clean headroom (input where the gain is 1 dB down, 1 kHz) against the circuit, +-3 dB; THD at a third of it reported\n");
    for (int m = 0; m < 3; m++) for (int ch = 0; ch < 2; ch++) for (double vol : {3.0, 10.0}) {
        const double l = compressAt(L, m, ch, vol), r = compressAt(e, m, ch, vol);
        knobs(L, m, ch, vol, 5.5, 5.5, 5.5, 1, 1); const double tl = toneAt(L, r / 3, 1000, 0.5).thd();
        knobs(e, m, ch, vol, 5.5, 5.5, 5.5, 1, 1); const double tr = toneAt(e, r / 3, 1000, 0.5).thd();
        check(std::fabs(db(l / r)) <= 3, "%-13s %-7s vol %2.0f: %5.0f mV (the circuit %5.0f mV, %+.1f dB); THD at %.0f mV %.1f%% (the circuit %.1f%%)",
              kModels[m].name, kChannelNames[ch], vol, l * 1e3, r * 1e3, db(l / r), r / 3 * 1e3, tl * 100, tr * 100);
    }
}

static void lightTremolo(CircuitEngine &e, Engine &L, bool control) {
    printf("\n10f. Shipping engine: tremolo rate (+-10%%) and depth (+-3 dB) at the speaker against the circuit (Deluxe, Vibrato ch)%s\n",
           control ? "  [CONTROL: the shipping engine's rate table halved: must FAIL]" : "");
    if (control) {
        Engine ctl; for (int i = 0; i < (int)std::size(kParams); i++) ctl.set(i, kParams[i].def);
        ctl.prepare(48000, 208); for (double &f : ctl.amps[2].speedHz) f *= 0.5;
        double rl, rr; tremoloOf(ctl, 2, 5.5, 10, rl); tremoloOf(e, 2, 5.5, 10, rr);
        check(!within(rl, rr, 0.1), "control: a halved rate table is caught (%.2f Hz against the circuit's %.2f Hz)", rl, rr);
        return;
    }
    for (double sp : {1.0, 5.5, 10.0}) {
        double rl, rr; const double dl = tremoloOf(L, 2, sp, 10, rl), dr = tremoloOf(e, 2, sp, 10, rr);
        check(within(rl, rr, 0.1) && std::fabs(dl - dr) <= 3, "Speed %4.1f Intensity 10: %.2f Hz, swing %.1f dB (the circuit %.2f Hz, %.1f dB)", sp, rl, dl, rr, dr);
    }
    for (double in : {1.0, 5.0}) {
        double rl, rr; const double dl = tremoloOf(L, 2, 5.5, in, rl), dr = tremoloOf(e, 2, 5.5, in, rr);
        if (in == 1) check(dl < 0.5, "Speed 5.5 Intensity 1: swing %.2f dB (the circuit %.2f dB; must stay under 0.5 dB)", dl, dr);
        else check(std::fabs(dl - dr) <= 3, "Speed 5.5 Intensity %.0f: swing %.1f dB (the circuit %.1f dB)", in, dl, dr);
    }
}

static void lightSag(CircuitEngine &e, Engine &L) {
    printf("\n10g. Shipping engine: sag (node A under a hard 1 V note, Normal volume 10) against the circuit, drop +-30%%\n");
    for (int m = 0; m < 3; m++) {
        double la0, lt, ra0, rt; const double ld = sagOf(L, m, la0, lt), rd = sagOf(e, m, ra0, rt);
        check(within(ld, rd, 0.3), "%-13s A %.0f V drops %.1f V, recovers 90%% in %.0f ms (the circuit: %.0f V drops %.1f V, %.0f ms)", kModels[m].name, la0, ld, lt * 1e3, ra0, rd, rt * 1e3);
    }
}

static void lightReverb(Engine &L, bool control) {
    printf("\n10h. Shipping engine: reverb tail (Deluxe, Vibrato ch, 50 ms burst, speaker 0.3-0.6 s later)%s\n", control ? "  [CONTROL: tank silenced: must FAIL]" : "");
    double tail[2];
    for (int k = 0; k < 2; k++) {
        knobs(L, 2, 1, 5.5, 5.5, 5.5, 5.5, k == 0 ? 10 : 1, 1, 5, false, false);
        if (control) L.spring.set(springreverb::kMix, 0.0f);
        const double T = 1.0 / L.circuitRate(); double t2 = 0, b2 = 0; long nt = 0, nb = 0;
        for (long i = 0; i < (long)(0.6 / T); i++) {
            const double o = L.tick(i * T < 0.05 ? 0.1 * std::sin(2 * M_PI * 440 * i * T) : 0.0);
            if (i * T > 0.02 && i * T < 0.05) { b2 += o * o; nb++; }
            if (i * T > 0.3) { t2 += o * o; nt++; }
        }
        tail[k] = db(std::sqrt(t2 / nt) / std::sqrt(b2 / nb));
    }
    const bool ok = tail[0] > -40 && tail[0] - tail[1] > 20;
    if (control) { check(!ok, "control: with the tank silenced Reverb 10 leaves %.1f dB, Reverb 1 %.1f dB", tail[0], tail[1]); knobs(L, 2, 1, 5, 5, 5, 5, 2, 1); return; }
    check(ok, "Reverb 10 %.1f dB, Reverb 1 %.1f dB re the burst (want > -40 dB and 20 dB apart)", tail[0], tail[1]);
}

// THE BUDGET: SUITE.md, "3% or less for an amp head", 48 kHz, FL's 208-sample buffers and random 2..208 slices
// the plugin runs whole host blocks (the tank called once per block); the probe above runs one sample at a time. Same
// input, same knobs, FL-like random slices against one-sample calls: must be identical. CONTROL: one Reverb step apart.
static void lightBlocks(bool control) {
    printf("\n10j. Shipping engine: whole blocks (random 2..208) against one sample at a time%s\n", control ? "  [CONTROL: Reverb 7 against 6: must FAIL]" : "");
    double worst = 0;
    for (int ch = 0; ch < 2; ch++) {
        Engine A, B; for (int i = 0; i < (int)std::size(kParams); i++) { A.set(i, kParams[i].def); B.set(i, kParams[i].def); }
        for (Engine *x : {&A, &B}) { x->set(pChannel, ch); x->set(pReverb, 7); x->set(pIntensity, 7); }
        if (control) B.set(pReverb, 6);
        A.prepare(48000, 208); B.prepare(48000, 1);
        std::mt19937 rng(3); std::uniform_int_distribution<int> sz(2, 208);
        std::vector<float> ya(48000), yb;
        for (int i = 0; i < 48000; i++) ya[i] = 0.2f * std::sin(i * 0.05f) * (i % 9000 < 3000);
        yb = ya;
        for (int at = 0; at < 48000;) { const int n = std::min(sz(rng), 48000 - at); A.process(ya.data() + at, ya.data() + at, n); at += n; }
        for (int at = 0; at < 48000; at++) B.process(yb.data() + at, yb.data() + at, 1);
        for (int i = 0; i < 48000; i++) worst = std::max(worst, (double)std::fabs(ya[i] - yb[i]));
    }
    if (control) check(worst > 1e-3, "control: one Reverb step apart differs by %.3g", worst);
    else check(worst < 1e-6, "both channels, 1 s: worst difference %.3g of full scale", worst);
}

static void lightCpu(Engine &L) {
    printf("\n10i. Shipping engine: CPU at 48 kHz (budget 3%% of one core: this thread's CPU time), 208-sample buffers and random 2..208 slices\n");
    { auto t0 = std::chrono::steady_clock::now(); Engine p; for (int i = 0; i < (int)std::size(kParams); i++) p.set(i, kParams[i].def); p.prepare(48000, 208);
      printf("  prepare() builds all three amps' tables in %.0f ms (once, off the audio thread)\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()); }
    for (int ch = 0; ch < 2; ch++) for (int m = 0; m < 3; m++) {
        knobs(L, m, ch, 6, 5.5, 5.5, 5.5, 4, 6, 6);
        const int fsr = 48000, secs = 10; std::vector<float> buf(208);
        std::mt19937 rng(7); std::uniform_int_distribution<int> sz(2, 208);
        double ph = 0; bool finite = true; double peak = 0, share[2];
        for (int pass = 0; pass < 2; pass++) {
            long done = 0; const double t0 = cpuNow();
            while (done < (long)fsr * secs) {
                const int n = pass == 0 ? 208 : sz(rng);
                for (int i = 0; i < n; i++) { ph += 2 * M_PI * 196.0 / fsr; buf[i] = (float)(0.15 * std::sin(ph) * std::exp(-((done + i) % 24000) / 9000.0)); }
                L.process(buf.data(), buf.data(), n);
                for (int i = 0; i < n; i++) { if (!std::isfinite(buf[i])) finite = false; peak = std::max(peak, (double)std::fabs(buf[i])); }
                done += n;
            }
            share[pass] = 100 * (cpuNow() - t0) / secs;
        }
        check(finite && share[0] <= 3 && share[1] <= 3, "%-13s %-7s %.2f%% of one core at 208, %.2f%% at 2..208 (peak %.1f dBFS, finite: %s)",
              kModels[m].name, kChannelNames[ch], share[0], share[1], db(peak), finite ? "yes" : "NO");
    }
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);   // a log file shows each line as it is written
    bool quick = argc > 1 && std::string(argv[1]) == "--quick";
    if (argc > 1 && std::string(argv[1]) == "--speed-table") { speedTable(); return 0; }
    CircuitEngine e; for (int i = 0; i < (int)std::size(kParams); i++) e.set(i, kParams[i].def);
    e.prepare(48000, 208);
    printf("Frost Blackface AB763 head: circuit rate %d Hz, latency %d samples at 48 kHz\n", e.circuitRate(), e.latency());
    tubeSheets();
    idle(e);
    toneStack(false);
    gainChain(e, false);
    power(e, false);
    reverb(e, false);
    if (!quick) { headroom(e); vibrato(e); sag(e); bounded(e); cpu(e); }
    printf("\nCONTROLS (each must fail on a deliberately wrong circuit)\n");
    toneStack(true);
    gainChain(e, true);
    power(e, true);
    reverb(e, true);
    // the shipping engine
    Engine L; for (int i = 0; i < (int)std::size(kParams); i++) L.set(i, kParams[i].def);
    L.prepare(48000, 208);
    printf("\n=== THE SHIPPING ENGINE (src/blackface.hpp, blackface::Engine) ===\n");
    lightIdle(L); lightResponse(e, L, false); lightChain(L, false); lightPower(e, L, false); lightReverb(L, false);
    if (!quick) { lightHeadroom(e, L); lightTremolo(e, L, false); lightSag(e, L); }
    lightBlocks(false); lightCpu(L);
    printf("\nCONTROLS on the shipping engine (each must fail)\n");
    lightResponse(e, L, true); lightChain(L, true); lightBlocks(true); lightPower(e, L, true); lightReverb(L, true);
    if (!quick) lightTremolo(e, L, true);
    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
