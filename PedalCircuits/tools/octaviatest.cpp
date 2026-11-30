// octaviatest: the Octavia. Two engines, and this file is where they meet:
//   src/octavia_circuit.hpp  the REFERENCE: both schematics solved part by part (mna.hpp, Newton). Offline only.
//   src/octavia.hpp          the ENGINE the plugin runs: closed-form cores built from the schematics' numbers.
// The reference is checked against answers worked out by hand (DC, the splitters); the engine is then graded against
// the reference (small signal, the octave on notes, band energies) and on its own (rate convergence, knobs, the plugin
// path, CPU). Nothing is played: renders are written as files only.
//   octaviatest test                       every check; exit code = failures
//   octaviatest lm                         the reference's sensitivity to the transformer's unpublished inductance
//   octaviatest render in.wav out.wav [voicing=0 boost=100 volume=60 ref=0]
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src -I tools tools/octaviatest.cpp -o octaviatest
#include "octavia_circuit.hpp"
#include "testkit.hpp"
#include <chrono>
#include <complex>
#include <cstdlib>
#include <random>

using namespace octavia;
using cd = std::complex<double>;

static int fails = 0;
static void check(const char *what, double got, double want, double tolRel) {
    double err = std::fabs(got - want) / std::max(1e-12, std::fabs(want));
    bool ok = err <= tolRel; if (!ok) fails++;
    printf("  %-66s got %11.5g  want %11.5g  (%5.2f%%) %s\n", what, got, want, 100 * err, ok ? "ok" : "FAIL");
}
static void claim(const char *what, bool ok, const char *detail = "") {
    if (!ok) fails++;
    printf("  %-66s %s %s\n", what, detail, ok ? "ok" : "FAIL");
}
using testkit::LockIn;                                   // the suite's one lock-in (tools/testkit.hpp)
static const char *vname(int v) { return v == Tycobrahe ? "Tyco" : "Mayer"; }

// ---------------------------------------------------------------- the shared numbers
static void testConstants() {
    printf("\n== one set of numbers ==\n");
    claim("the engine's thermal voltage is the solver's (kVT == mna::VT)", kVT == mna::VT);
    Circuit c; Diode *d = parts::diode(c, "a", "0", parts::k1N4148);
    claim("the reference's 1N4148 is built from parts.hpp (Is, n)", d->Is == parts::k1N4148.Is && d->n == parts::k1N4148.n);
    delete d;
}

// ---------------------------------------------------------------- DC: the reference against the hand walk
// The hand walks are octavia.hpp's own (tycoDC / mayerDC / darlingtonDC): bisection on one unknown through the
// transistor equations, no matrix. Checking them against the solver checks both.
static void testDC() {
    printf("\n== DC points (powered up, no signal): the reference against the walk by hand ==\n");
    const double fs = 176400;
    {
        Octavia *p = buildTycobrahe(1, 0.6); Circuit &c = p->c; powerUp(c, 1 / fs);
        TycoDC h = tycoDC();
        printf("  Tycobrahe: Q1 b %.3f e %.3f c %.3f  X %.3f  Q2 e %.3f  Q3 e %.3f c %.3f  OD %.4f OUT %.4f (%d unknowns)\n",
               c.V("B1"), c.V("E1"), c.V("C1"), c.V("X"), c.V("E2"), c.V("E3"), c.V("Y"), c.V("OD"), c.V("OUT"), c.N());
        printf("  by hand:   Q3 collector current %.3f mA\n", h.ic3 * 1e3);
        check("Tyco Q1 base (180k/820k/680k divider less base current)", c.V("B1"), -h.uB1, 0.01);
        check("Tyco Q1 emitter", c.V("E1"), -h.uE1, 0.01);
        check("Tyco Q1 collector (220k) = Q2 base", c.V("C1"), -h.uC1, 0.01);
        check("Tyco Q2 emitter (22k)", c.V("E2"), -h.uE2, 0.01);
        check("Tyco Q3 emitter (470)", c.V("E3"), -h.uE3, 0.01);
        check("Tyco Q3 collector (1k2, 47k feedback to Q1's emitter)", c.V("Y"), -h.uY, 0.01);
        claim("Tyco Q3 not saturated (|Vce| > 0.3 V)", std::fabs(c.V("Y") - c.V("E3")) > 0.3);
        claim("Tyco transformer carries no DC: rectifier output at 0 V", std::fabs(c.V("OD")) < 1e-3);
        destroy(p);
    }
    {
        Octavia *p = buildMayer(1, 0.6); Circuit &c = p->c; powerUp(c, 1 / fs);
        printf("  Mayer: Q1 b %.3f e %.3f c %.3f  Q2 c %.3f e %.3f  Q3 b %.3f c %.3f e %.3f  P %.3f P2 %.3f Q %.4f  Q4 e %.3f OUT %.4f (%d unknowns)\n",
               c.V("B1"), c.V("E1"), c.V("C1"), c.V("Y"), c.V("E2"), c.V("B3"), c.V("C3"), c.V("E3"), c.V("P"), c.V("P2"), c.V("Q"),
               c.V("E4"), c.V("OUT"), c.N());
        MayerDC m = mayerDC();
        check("Mayer Q1 base", c.V("B1"), m.vB1, 0.01);
        check("Mayer Q1 emitter", c.V("E1"), m.vE1, 0.01);
        check("Mayer Q1 collector (100k) = Q2 base", c.V("C1"), m.vC1, 0.01);
        check("Mayer Q2 emitter (39k)", c.V("E2"), m.vE2, 0.01);
        check("Mayer Q2 collector (39k to V+, 47k feedback)", c.V("Y"), m.vY, 0.01);
        check("Mayer Q3 base (330k/470k bias)", c.V("B3"), m.vB3, 0.01);
        check("Mayer Q3 emitter (10k)", c.V("E3"), m.vE3, 0.01);
        check("Mayer Q3 collector (10k)", c.V("C3"), m.vC3, 0.01);
        check("Mayer rectifier bias: R17 node (diodes held just on)", c.V("Q"), m.vQ, 0.03);
        check("Mayer Q4 follower emitter (2M2/2M2, 10k)", c.V("E4"), m.ve4, 0.01);
        claim("Mayer output jack at 0 V (C12 100n, R21 150k)", std::fabs(c.V("OUT")) < 1e-3);
        destroy(p);
    }
}

// ---------------------------------------------------------------- small signal: the reference's two phase splitters
static void testSplitters() {
    printf("\n== the phase splitters, small signal (reference against the formulas) ==\n");
    const double fs = 176400;
    {   // Tycobrahe: drive the pedal with a tiny sine, read the transformer. The diodes are biased at 0 V, so each
        // secondary half sees 27.5 + 50 + rd(0) to the rectifier node, and the rectifier node itself must stay still:
        // the two halves are equal and opposite, the fundamental cancels there. Primary by hand:
        //   H = V(P)/V(Y) = Zp / (Zp + 1/(sC) + sLleak + 125), Zp = sLm || Zload/(2 n^2)
        const double n = (kXfmrNs / 2) / kXfmrNp, rd = parts::k1N34A.n * kVT / parts::k1N34A.Is, gmin = 1e-12;
        for (double f : {100.0, 300.0, 1000.0, 3000.0}) {
            Octavia *p = buildTycobrahe(0.0, 0.6); Circuit &c = p->c; powerUp(c, 1 / fs);
            double w = 2 * M_PI * f, t = 0; long warm = (long)(fs * 0.3), meas = (long)(fs * std::ceil(0.1 * f) / f);
            LockIn y, pp, sa, sb, od;
            for (long i = 0; i < warm + meas; i++) {
                t += 1 / fs; p->in->Vv = 1e-4 * std::sin(w * t); c.step();
                if (i >= warm) { y.add(c.V("Y"), w * t); pp.add(c.V("P"), w * t); sa.add(c.V("SAi"), w * t); sb.add(c.V("SBi"), w * t); od.add(c.V("OD"), w * t); }
            }
            cd s(0, w), zl = kXfmrRs / 2 + parts::k1N34A.Rs + 1.0 / (1.0 / rd + gmin);
            cd zp = 1.0 / (1.0 / (s * kXfmrLm) + 2 * n * n / zl), zs = 1.0 / (s * 33e-6) + s * (kXfmrLeak * kXfmrLm) + kXfmrRp;
            cd Hh = zp / (zp + zs), H = pp.val() / y.val();
            char l[96];
            snprintf(l, 96, "Tyco primary / Q3 collector |H| at %4.0f Hz", f); check(l, std::abs(H), std::abs(Hh), 0.01);
            snprintf(l, 96, "Tyco each half = %.3f of the primary at %4.0f Hz", n, f); check(l, std::abs(sa.val() / pp.val()), n, 0.005);
            snprintf(l, 96, "Tyco halves opposite (SA + SB)/SA at %4.0f Hz", f);
            claim(l, std::abs(sa.val() + sb.val()) / std::abs(sa.val()) < 1e-3);
            snprintf(l, 96, "Tyco fundamental cancels at the rectifier, %4.0f Hz", f);
            char d[64]; snprintf(d, 64, "OD/SA %.2e", std::abs(od.val() / sa.val()));
            claim(l, std::abs(od.val() / sa.val()) < 0.01, d);
            destroy(p);
        }
    }
    {   // Mayer: Q3's collector and emitter swing equal and opposite (10k / 10k), gain -alpha of the Darlington
        Octavia *p = buildMayer(0.0, 0.6); Circuit &c = p->c; powerUp(c, 1 / fs);
        double f = 1000, w = 2 * M_PI * f, t = 0; long warm = (long)(fs * 0.2), meas = (long)(fs * 0.1);
        LockIn col, em;
        for (long i = 0; i < warm + meas; i++) {
            t += 1 / fs; p->in->Vv = 1e-5 * std::sin(w * t); c.step();
            if (i >= warm) { col.add(c.V("C3"), w * t); em.add(c.V("E3"), w * t); }
        }
        cd r = col.val() / em.val();
        double alpha = (100.0 / 101) * (100.0 / 101) + (100.0 / 101) / 101;    // both dies' collector current / Ie
        check("Mayer splitter: |collector / emitter| = alpha (10k/10k)", std::abs(r), alpha, 0.01);
        check("Mayer splitter: collector opposite the emitter (phase, deg)", std::fabs(std::arg(r)) * 180 / M_PI, 180, 0.01);
        destroy(p);
    }
}

// ---------------------------------------------------------------- the engine's cores against the reference, small signal
// The fuzz stage's gain (input jack -> Q3 / Q2 collector, node Y in both) at three Boost settings and four
// frequencies, 1 mV in: the engine's core and the reference's node, both at 176.4 kHz.
static void testCoresSmallSignal() {
    printf("\n== the engine's cores against the reference: fuzz-stage gain, 1 mV in (house rule: within 1 dB) ==\n");
    const double fs = 176400;
    for (int v = 0; v < kVoicings; v++) {
        double worst = 0, wf = 0, wb = 0;
        for (double boost : {0.0, 0.5, 1.0}) for (double f : {40.0, 200.0, 1000.0, 5000.0}) {
            Octavia *p = build((Voicing)v, boost, 0.6); powerUp(p->c, 1 / fs);
            TycoCore tc; MayerCore mc; tc.prepare(fs); mc.prepare(fs); tc.setKnobs(boost, 0.6); mc.setKnobs(boost, 0.6);
            double w = 2 * M_PI * f; long warm = (long)(fs * 0.5), meas = (long)(fs * std::ceil(0.1 * f) / f);
            LockIn r, e; double y0r = p->c.V("Y"), y0e = v == Tycobrahe ? tc.Yq : mc.dc.vY;
            for (long i = 0; i < warm + meas; i++) {
                double ph = w * i / fs, x = 1e-3 * std::sin(ph);
                p->in->Vv = x; p->c.step();
                if (v == Tycobrahe) tc.step(x); else mc.step(x);
                if (i >= warm) { r.add(p->c.V("Y") - y0r, ph); e.add((v == Tycobrahe ? tc.probeY : mc.probeY) - y0e, ph); }
            }
            double gr = 20 * std::log10(std::abs(r.val()) / 1e-3), ge = 20 * std::log10(std::abs(e.val()) / 1e-3);
            printf("    %s Boost %3.0f%% %5.0f Hz: reference %+6.2f dB, engine %+6.2f dB\n", vname(v), boost * 100, f, gr, ge);
            if (std::fabs(ge - gr) > std::fabs(worst)) { worst = ge - gr; wf = f; wb = boost; }
            destroy(p);
        }
        char l[96], d[96]; snprintf(l, 96, "%s: engine's fuzz-stage gain = the reference's", vname(v));
        snprintf(d, 96, "worst %+.2f dB (Boost %.0f%%, %.0f Hz)", worst, wb * 100, wf);
        claim(l, std::fabs(worst) <= 1.0, d);
    }
}

// ---------------------------------------------------------------- notes, and the octave
// A plucked note on the neck pickup with the tone rolled back: harmonics 1/k^2, then a 2-pole low-pass at 800 Hz
// (Q 0.707), decaying with tau 1.2 s, peak 0.2 V.
static std::vector<float> note(double f, double fs, double secs, double peak = 0.2) {
    long n = (long)(fs * secs); std::vector<double> x(n, 0.0);
    for (int k = 1; k * f < 0.45 * fs; k++) { double a = 1.0 / (k * k); for (long i = 0; i < n; i++) x[i] += a * std::sin(2 * M_PI * k * f * i / fs); }
    double wc = std::tan(M_PI * 800 / fs), q = 0.7071, nrm = 1 / (1 + wc / q + wc * wc);   // bilinear 2-pole LP
    double b0 = wc * wc * nrm, b1 = 2 * b0, b2 = b0, a1 = 2 * (wc * wc - 1) * nrm, a2 = (1 - wc / q + wc * wc) * nrm;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0, pk = 0; std::vector<float> y(n);
    for (long i = 0; i < n; i++) {
        double v = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x[i]; y2 = y1; y1 = v;
        double env = std::exp(-(double)i / (fs * 1.2)) * std::min(1.0, i / (fs * 0.002));
        y[i] = (float)(v * env); pk = std::max(pk, std::fabs((double)y[i]));
    }
    for (auto &v : y) v = (float)(v * peak / pk);
    return y;
}
static double goertzel(const std::vector<float> &x, long a, long b, double f, double fs) {   // amplitude, Hann window
    double re = 0, im = 0, ws = 0;
    for (long i = a; i < b; i++) { double w = 0.5 - 0.5 * std::cos(2 * M_PI * (i - a) / (b - a)); ws += w;
        re += w * x[i] * std::cos(2 * M_PI * f * i / fs); im -= w * x[i] * std::sin(2 * M_PI * f * i / fs); }
    return 2 * std::hypot(re, im) / ws;
}
template <class E> static std::vector<float> runEngine(E &e, std::vector<float> x, int block = 208) {
    for (size_t i = 0; i < x.size(); i += block) { int n = (int)std::min<size_t>(block, x.size() - i); e.process(&x[i], &x[i], n); }
    return x;
}
// OCTAVE PURITY = 10 log10(energy in the even harmonics / energy in the odd ones), harmonics below 6 kHz, on
// 0.1 .. 0.6 s of the note. A note heard an octave up is one whose odd harmonics are gone (its waveform repeats twice
// per period), so > 0 dB means the octave is the stronger pitch. Not H2/H1 alone: a low note's own harmonics put
// energy at 2f without any octave effect.
static double purity(const std::vector<float> &y, double f, double fs) {
    long a = (long)(0.1 * fs), b = (long)(0.6 * fs); double ev = 0, od = 0;
    for (int k = 1; k * f < 6000; k++) { double m = goertzel(y, a, b, k * f, fs); (k % 2 ? od : ev) += m * m; }
    return 10 * std::log10(ev / std::max(1e-30, od));
}

struct Note { const char *name; double f; bool high; };
static const Note kNotes[] = {
    {"low E open (E2)", 82.41, false}, {"A open (A2)", 110.0, false}, {"D open (D3)", 146.83, false},
    {"G 12th fret (G4)", 392.0, true}, {"B 12th fret (B4)", 493.88, true}, {"E 12th fret (E5)", 659.26, true},
};
// the level a single note picked on the neck pickup with the tone rolled back puts out: 50 mV peak (a pick attack on
// a Strat neck single coil is 100-300 mV; rolling the tone back and picking lightly, as the Octavia wants, is less)
inline constexpr double kNeckPeak = 0.05;

// one render of a note: the reference, or the engine (with the guitar model off, so it sees what the reference sees)
static std::vector<float> renderNote(bool ref, int v, const std::vector<float> &x, bool oneDiode = false, double fs = 44100,
                                     double boost = 100, double vol = 60) {
    if (ref) {
        RefEngine e; e.octaveOffMod = oneDiode; e.prepare(fs, 208);
        e.set(kBoost, (float)boost); e.set(kVolume, (float)vol); e.set(kVoicing, (float)v); e.reset();
        return runEngine(e, x);
    }
    Engine e; e.octaveOffMod = oneDiode; e.noGuitar = true; e.prepare(fs, 208);
    e.set(kBoost, (float)boost); e.set(kVolume, (float)vol); e.set(kVoicing, (float)v); e.reset();
    return runEngine(e, x);
}

struct OctaveRow { double in, ref, eng, engOne; };
static OctaveRow octaveRow(int v, const Note &nt, double peak, double fs = 44100) {
    auto x = note(nt.f, fs, 0.7, peak);
    return {purity(x, nt.f, fs), purity(renderNote(true, v, x), nt.f, fs), purity(renderNote(false, v, x), nt.f, fs),
            purity(renderNote(false, v, x, true), nt.f, fs)};
}

static void testOctave() {
    printf("\n== the octave: purity (even / odd harmonics, dB) on single notes, Boost 100%% ==\n");
    for (int v = 0; v < kVoicings; v++) {
        printf("  %s, %.0f mV peak notes\n    %-20s %8s %10s %8s %15s\n", kVoicingNames[v], kNeckPeak * 1e3, "note", "input", "reference", "engine", "engine 1 diode");
        double lo[3] = {}, hi[3] = {}; int nl = 0, nh = 0; double worst = 0;
        for (const Note &nt : kNotes) {
            OctaveRow r = octaveRow(v, nt, kNeckPeak);
            printf("    %-20s %+8.1f %+10.1f %+8.1f %+15.1f\n", nt.name, r.in, r.ref, r.eng, r.engOne);
            double *acc = nt.high ? hi : lo; acc[0] += r.ref; acc[1] += r.eng; acc[2] += r.engOne; (nt.high ? nh : nl)++;
            worst = std::max(worst, std::fabs(r.eng - r.ref));
        }
        for (int k = 0; k < 3; k++) { lo[k] /= nl; hi[k] /= nh; }
        char l[96], d[96];
        snprintf(l, 96, "%s: engine's octave = the reference's, every note", vname(v));
        snprintf(d, 96, "worst note %.1f dB apart", worst); claim(l, worst <= 3.0, d);
        if (v == Tycobrahe) {
            snprintf(d, 96, "high %+.1f dB vs open %+.1f dB (reference %+.1f / %+.1f)", hi[1], lo[1], hi[0], lo[0]);
            claim("Tyco: octave purer above the 12th fret than on open strings", hi[1] > lo[1] + 3 && hi[0] > lo[0] + 3, d);
            snprintf(d, 96, "high notes %+.1f dB (reference %+.1f)", hi[1], hi[0]);
            claim("Tyco: above the 12th fret the octave is the stronger pitch", hi[1] > 0 && hi[0] > 0, d);
            // CONTROL: the same notes with one rectifier diode cut (the octave-off mod) must lose the octave. If this
            // did not happen, the two claims above would be measuring the fuzz, not the rectifier.
            snprintf(d, 96, "high notes %+.1f dB with one diode, %+.1f with two", hi[2], hi[1]);
            claim("Tyco CONTROL: one diode cut -> octave gone (>= 10 dB less)", hi[2] < hi[1] - 10, d);
        } else {
            // The Divos drawing of Mayer's later pedal does the OPPOSITE of the Octavia lore in the reference: its octave
            // is clearest on the open strings and nearly gone above the 12th fret. The cause is in the drawn values,
            // not a device model: Q2's collector can rise only ~1 V before Q2 cuts off (39k to 9 V against 47k to the
            // ~4.3 V held at Q1's emitter by C5) but fall ~2.9 V, so the squared note has an uneven duty cycle and a
            // full-wave rectifier passes its fundamental. Measured, printed, NOT asserted as the real pedal's sound;
            // what is asserted is that the rectifier is what makes the octave where there is one.
            snprintf(d, 96, "open strings %+.1f dB with two diodes, %+.1f with one", lo[1], lo[2]);
            claim("Mayer CONTROL: one diode cut -> open strings lose the octave (>= 5 dB)", lo[2] < lo[1] - 5, d);
            printf("  Mayer MEASURED: above the 12th fret %+.1f dB (reference %+.1f), open strings %+.1f dB (reference %+.1f)\n",
                   hi[1], hi[0], lo[1], lo[0]);
        }
    }
    printf("  levels (Tycobrahe, engine, purity above the 12th fret / open strings, dB):");
    for (double pk : {0.02, 0.1, 0.2}) {
        double h = 0, o = 0;
        for (const Note &nt : kNotes) { auto x = note(nt.f, 44100, 0.7, pk); (nt.high ? h : o) += purity(renderNote(false, Tycobrahe, x), nt.f, 44100) / 3; }
        printf("  %.0f mV %+.1f / %+.1f", pk * 1e3, h, o);
    }
    printf("\n");
}

// third-octave band energies 25 Hz .. 16 kHz (2-pole band-passes), and the worst band difference between two renders
static std::vector<double> bands(const std::vector<float> &x, double rate) {
    std::vector<double> out;
    for (double fc = 25; fc < 16500; fc *= std::pow(2.0, 1.0 / 3)) {
        double w = 2 * M_PI * fc / rate, al = std::sin(w) / (2 * 4.32), a0 = 1 + al;
        double b0 = al / a0, b2 = -al / a0, a1 = -2 * std::cos(w) / a0, a2 = (1 - al) / a0, z1 = 0, z2 = 0, e = 0;
        for (float v : x) { double y = b0 * v + z1; z1 = -a1 * y + z2; z2 = b2 * v - a2 * y; e += y * y; }
        out.push_back(e);
    }
    return out;
}
// worst band difference (dB, b against a) over the bands holding at least `floor` of a's total energy
static double bandWorst(const std::vector<float> &a, const std::vector<float> &b, double rate, double &worstF, double floor = 1e-6) {
    auto ba = bands(a, rate), bb = bands(b, rate); double tot = 0; for (double v : ba) tot += v;
    double worst = 0, fc = 25; worstF = 0;
    for (size_t k = 0; k < ba.size(); k++, fc *= std::pow(2.0, 1.0 / 3)) {
        if (ba[k] < tot * floor) continue;
        double d = 10 * std::log10(bb[k] / ba[k]); if (!std::isfinite(d)) d = 999;
        if (std::fabs(d) > std::fabs(worst)) { worst = d; worstF = fc; }
    }
    return worst;
}
static double level(const std::vector<float> &y) { double s = 0; for (float v : y) s += (double)v * v; return 10 * std::log10(s / y.size() + 1e-30); }

// The engine against the reference on whole notes, third-octave bands. A light model of a circuit that switches hard
// is not sample-exact, so the bar is the house rule for a model graded against its reference: the overall level within
// 1 dB, and every band that holds at least 1% of the energy within 3 dB.
static void testBands() {
    printf("\n== the engine against the reference on notes: level within 1 dB, bands holding >= 1%% within 3 dB ==\n");
    const double fs = 44100;
    for (int v = 0; v < kVoicings; v++) for (double f : {82.41, 196.0, 659.26}) for (double pk : {kNeckPeak, 0.3}) for (double boost : {30.0, 100.0}) {
        auto x = note(f, fs, 1.0, pk);
        auto yr = renderNote(true, v, x, false, fs, boost), ye = renderNote(false, v, x, false, fs, boost);
        int lr = [] { RefEngine e; e.prepare(44100, 208); return e.latency(); }(), le = [] { Engine e; e.prepare(44100, 208); return e.latency(); }();
        yr.erase(yr.begin(), yr.begin() + lr); ye.erase(ye.begin(), ye.begin() + le);
        size_t n = std::min(yr.size(), ye.size()); yr.resize(n); ye.resize(n);
        double wf, w = bandWorst(yr, ye, fs, wf, 0.01), dl = level(ye) - level(yr);
        char l[96], d[96]; snprintf(l, 96, "%s, %.0f Hz note at %.0f mV, Boost %.0f%%", vname(v), f, pk * 1e3, boost);
        snprintf(d, 96, "level %+.2f dB, worst band %+.2f dB at %.0f Hz", dl, w, wf);
        claim(l, std::fabs(dl) <= 1.0 && std::fabs(w) <= 3.0, d);
    }
}

// the engine's own rate: its cores at 176.4 kHz against the same cores at 705.6 kHz (house rule: within 0.5 dB)
static void testOversampling() {
    printf("\n== the engine's core rate: 176.4 kHz against 705.6 kHz, third-octave bands (within 0.5 dB) ==\n");
    const double fs = 44100;
    for (int v = 0; v < kVoicings; v++) for (double f : {82.41, 659.26}) for (double pk : {kNeckPeak, 0.3}) {
        auto x = note(f, fs, 1.0, pk); std::vector<float> y[2];
        for (int k = 0; k < 2; k++) {
            Engine e; e.coreRate = k ? 705600.0 : kCoreRate; e.prepare(fs, 208); e.set(kVoicing, (float)v); e.reset();
            y[k] = runEngine(e, x); y[k].erase(y[k].begin(), y[k].begin() + e.latency());
        }
        size_t n = std::min(y[0].size(), y[1].size()); y[0].resize(n); y[1].resize(n);
        double wf, w = bandWorst(y[1], y[0], fs, wf);
        char l[96], d[64]; snprintf(l, 96, "%s, %.0f Hz note at %.0f mV", vname(v), f, pk * 1e3);
        snprintf(d, 64, "worst band %+.2f dB at %.0f Hz", w, wf); claim(l, std::fabs(w) <= 0.5, d);
    }
}

// `octaviatest lm`: how much the transformer's unpublished magnetising inductance matters (reference, 50 mV notes)
static void lmSensitivity() {
    const double fs = 176400;
    for (double Lm : {0.4, 1.0, 1.6}) {
        printf("Lm %.1f H:", Lm);
        for (const Note &nt : kNotes) {
            Octavia *p = buildTycobrahe(1.0, 0.6); Circuit &c = p->c;
            for (auto *e : c.parts) if (auto *l = dynamic_cast<Ind *>(e)) l->L = l->L == kXfmrLm ? Lm : kXfmrLeak * Lm;
            c.invalidate(); powerUp(c, 1 / fs);
            auto x = note(nt.f, fs, 0.7, kNeckPeak); std::vector<float> y(x.size());
            for (size_t i = 0; i < x.size(); i++) { p->in->Vv = x[i]; c.step(); y[i] = (float)c.V("OUT"); }
            printf("  %s %+.1f", nt.name, purity(y, nt.f, fs));
            destroy(p);
        }
        printf("\n");
    }
}

// ---------------------------------------------------------------- the plugin: knobs, path, speed (the engine)
static double rmsOf(const std::vector<float> &y, long a, long b) { double s = 0; for (long i = a; i < b; i++) s += (double)y[i] * y[i]; return std::sqrt(s / (b - a)); }

// THE GUITAR'S VOLUME CLEANS IT UP (his ask, 2026-11-22). One G3 pluck (196 Hz, 0.2 V) through the guitar at each
// volume, default knobs: the output level, and how hard the fuzz stage squares the note -- the THD (harmonics 2.. below
// 10 kHz against the fundamental) at Q2's collector, the node the octave rectifier is fed from (read once per host
// sample). driveMin: the Drive pot's end stop (0 = the Mayer as drawn, which is how it was before the fix).
struct Cleanup { double gv, out, thd; };
static std::vector<Cleanup> cleanupCurve(int v, double driveMin, double fs = 44100) {
    const double f0 = 196.0; auto x = note(f0, fs, 0.6); std::vector<Cleanup> r;
    for (double gv : {100.0, 85.0, 70.0, 55.0, 40.0}) {
        Engine e; e.mayerDriveMin = driveMin; e.prepare(fs, 208); e.set(kVoicing, (float)v); e.set(kGuitarVolume, (float)gv); e.reset();
        std::vector<float> y = x, yn(x.size());
        for (size_t i = 0; i < y.size(); i++) { e.process(&y[i], &y[i], 1); yn[i] = (float)(v == Tycobrahe ? e.tyco().probeY : e.mayer().probeY); }
        double m = 0; for (float s : yn) m += s; m /= yn.size(); for (auto &s : yn) s = (float)(s - m);
        long a = (long)(0.1 * fs), b = (long)(0.5 * fs); double h1 = goertzel(yn, a, b, f0, fs), hh = 0;
        for (int k = 2; k * f0 < 10000; k++) { double q = goertzel(yn, a, b, k * f0, fs); hh += q * q; }
        r.push_back({gv, 20 * std::log10(rmsOf(y, a, b)), 10 * std::log10(hh / (h1 * h1))});
    }
    return r;
}
// the bar: every step back on the guitar at least 1 dB quieter, and at 70 % the fuzz squares the note at least 6 dB less
static bool cleansUp(const std::vector<Cleanup> &c, char *d, int n) {
    bool ok = c[2].thd <= c[0].thd - 6; int len = 0;
    for (size_t i = 0; i < c.size(); i++) {
        if (i && c[i].out > c[i - 1].out - 1) ok = false;
        len += snprintf(d + len, n - len, "%.0f%%: %.1f/%.0f  ", c[i].gv, c[i].out, c[i].thd);
    }
    return ok;
}

static void testKnobsAndPath() {
    printf("\n== knobs (the engine, guitar model in) ==\n");
    const double fs = 44100;
    auto x = note(196.0, fs, 0.6, 0.05);                                    // a quiet G3: the boost has room to act
    for (int v = 0; v < kVoicings; v++) {
        double prev = -1; bool mono = true; char d[200] = ""; int len = 0;
        for (double b : {0.0, 50.0, 100.0}) {
            Engine e; e.prepare(fs, 208); e.set(kVoicing, (float)v); e.set(kBoost, (float)b); e.set(kVolume, 100); e.reset();
            double r = rmsOf(runEngine(e, x), (long)(0.1 * fs), (long)(0.5 * fs));
            len += snprintf(d + len, sizeof d - len, "%.0f%%: %.1f dB  ", b, 20 * std::log10(r));
            if (r <= prev) mono = false; prev = r;
        }
        char l[96]; snprintf(l, 96, "%s: more Boost = louder, more fuzz (quiet note)", vname(v)); claim(l, mono, d);
        prev = -1; mono = true; len = 0; double r0 = 0, r100 = 0;
        auto xl = note(392.0, fs, 0.6);
        for (double vol : {0.0, 25.0, 50.0, 75.0, 100.0}) {
            Engine e; e.prepare(fs, 208); e.set(kVoicing, (float)v); e.set(kVolume, (float)vol); e.reset();
            double r = rmsOf(runEngine(e, xl), (long)(0.1 * fs), (long)(0.5 * fs));
            if (vol == 0) r0 = r; if (vol == 100) r100 = r;
            if (vol > 0 && r <= prev) mono = false; prev = r;
            len += snprintf(d + len, sizeof d - len, "%.0f%%: %.1f  ", vol, 20 * std::log10(std::max(r, 1e-12)));
        }
        snprintf(l, 96, "%s: Volume rises with the knob (dB)", vname(v)); claim(l, mono, d);
        snprintf(l, 96, "%s: Volume 0 is (nearly) silent: 0%% vs 100%%", vname(v));
        snprintf(d, 160, "%.1f dB down", 20 * std::log10(r100 / std::max(r0, 1e-15)));
        claim(l, r0 < r100 * 1e-3, d);
        // the guitar's own volume knob: rolling it back cleans the fuzz up (less level into the pedal, less out)
        prev = 1e9; mono = true; len = 0;
        for (double gv : {100.0, 70.0, 40.0}) {
            Engine e; e.prepare(fs, 208); e.set(kVoicing, (float)v); e.set(kGuitarVolume, (float)gv); e.reset();
            double r = rmsOf(runEngine(e, xl), (long)(0.1 * fs), (long)(0.5 * fs));
            if (r >= prev) mono = false; prev = r;
            len += snprintf(d + len, sizeof d - len, "%.0f%%: %.1f dB  ", gv, 20 * std::log10(r));
        }
        snprintf(l, 96, "%s: Guitar volume back = quieter out", vname(v)); claim(l, mono, d);
        // ... and cleaner, step by step (printed: out dB / fuzz-stage THD dB at each guitar volume)
        char dd[200];
        if (v == Mayer) {
            bool fixed = cleansUp(cleanupCurve(v, kMayerDriveMin), dd, sizeof dd);
            claim("Mayer: each step back on the guitar >= 1 dB quieter, THD -6 dB at 70%", fixed, dd);
            bool drawn = cleansUp(cleanupCurve(v, 0), dd, sizeof dd);
            claim("Mayer CONTROL: the Drive as drawn (no end stop) fails that bar", !drawn, dd);
        } else { cleansUp(cleanupCurve(v, kMayerDriveMin), dd, sizeof dd); printf("  %-66s %s\n", "Tyco (measured, no bar: unchanged by the fix)", dd); }
        // default knobs: how loud the pedal is against the guitar
        Engine e; e.prepare(fs, 208); e.set(kVoicing, (float)v); e.reset();
        auto y = runEngine(e, xl);
        printf("  %s at default knobs (Boost %.0f, Volume %.0f): G4 note in %.1f dBFS rms, out %.1f dBFS rms, out peak %.2f\n",
               kVoicingNames[v], kParams[kBoost].def, kParams[kVolume].def, 20 * std::log10(rmsOf(xl, 4410, 22050)),
               20 * std::log10(rmsOf(y, 4410, 22050)), [&] { double m = 0; for (float s : y) m = std::max(m, (double)std::fabs(s)); return m; }());
    }

    printf("\n== plugin path (the engine) ==\n");
    auto xs = note(329.63, fs, 2.0);
    for (int v = 0; v < kVoicings; v++) {
        // FL slices its 208-sample buffer into 2..208-sample calls: the output must not depend on the slicing
        Engine a, b; a.prepare(fs, 208); b.prepare(fs, 208); a.set(kVoicing, (float)v); b.set(kVoicing, (float)v); a.reset(); b.reset();
        auto ya = runEngine(a, xs, 208);
        std::vector<float> yb = xs; std::mt19937 rng(7);
        for (size_t i = 0; i < yb.size();) { int n = 2 + (int)(rng() % 207); n = (int)std::min<size_t>(n, yb.size() - i); b.process(&yb[i], &yb[i], n); i += n; }
        double worst = 0; for (size_t i = 0; i < ya.size(); i++) worst = std::max(worst, (double)std::fabs(ya[i] - yb[i]));
        char l[96], d[64]; snprintf(l, 96, "%s: random 2..208 slices = whole 208 blocks", vname(v));
        snprintf(d, 64, "worst diff %.1e", worst); claim(l, worst == 0, d);
        // reset() returns to the powered-up rest point: silence after reset matches a fresh engine's silence
        std::vector<float> z(4410, 0.f), z2 = z;
        a.reset(); a.process(z.data(), z.data(), (int)z.size());
        Engine f; f.prepare(fs, 208); f.set(kVoicing, (float)v); f.reset(); f.process(z2.data(), z2.data(), (int)z2.size());
        worst = 0; for (size_t i = 0; i < z.size(); i++) worst = std::max(worst, (double)std::fabs(z[i] - z2[i]));
        snprintf(l, 96, "%s: reset() = a fresh power-up", vname(v)); snprintf(d, 64, "worst diff %.1e", worst); claim(l, worst < 1e-6, d);
        double mx = 0; for (float s : z2) mx = std::max(mx, (double)std::fabs(s));
        snprintf(l, 96, "%s: silence in -> silence out (no hum, no DC thump)", vname(v)); snprintf(d, 64, "peak %.1e", mx); claim(l, mx < 1e-5, d);
        // a full-scale hit after silence stays finite and the stereo copy matches
        std::vector<float> L = note(82.41, fs, 0.5, 1.0), R(L.size());
        a.reset(); a.process(L.data(), R.data(), (int)L.size());
        bool fin = true; for (size_t i = 0; i < L.size(); i++) fin = fin && std::isfinite(L[i]) && L[i] == R[i];
        snprintf(l, 96, "%s: 1 V low E stays finite, R = L", vname(v)); claim(l, fin);
        // switching the voicing mid-note neither blows up nor clicks past full scale
        Engine s; s.prepare(fs, 208); s.set(kVoicing, (float)v); s.reset();
        std::vector<float> y = xs; double pk = 0;
        for (size_t i = 0; i < y.size(); i += 208) {
            if (i == 44100) s.set(kVoicing, (float)(1 - v));
            int n = (int)std::min<size_t>(208, y.size() - i); s.process(&y[i], &y[i], n);
        }
        for (float u : y) pk = std::max(pk, (double)std::fabs(u));
        snprintf(l, 96, "%s: voicing switched mid-note stays finite, under full scale", vname(v)); snprintf(d, 64, "peak %.2f", pk);
        claim(l, std::isfinite(pk) && pk < 1.0, d);
    }
    printf("  latency %d samples at 44.1 kHz, %d at 48 kHz\n", [] { Engine e; e.prepare(44100, 208); return e.latency(); }(),
           [] { Engine e; e.prepare(48000, 208); return e.latency(); }());

    printf("\n== speed (the engine, one core, FL's 208-sample buffer sliced 2..208; suite budget 1%%) ==\n");
    for (double rate : {44100.0, 48000.0, 96000.0}) for (int v = 0; v < kVoicings; v++) {
        Engine e; e.prepare(rate, 208); e.set(kVoicing, (float)v); e.reset();
        std::vector<float> xx; for (int k = 0; k < 4; k++) { auto n1 = note(kNotes[k * 5 % 6].f, rate, 1.5, 0.2); xx.insert(xx.end(), n1.begin(), n1.end()); }
        std::mt19937 rng(11); double best = 1e9;
        for (int rep = 0; rep < 3; rep++) {
            std::vector<float> y = xx;
            auto t0 = std::chrono::steady_clock::now();
            for (size_t i = 0; i < y.size();) { int n = 2 + (int)(rng() % 207); n = (int)std::min<size_t>(n, y.size() - i); e.process(&y[i], &y[i], n); i += n; }
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        }
        double share = best / (xx.size() / rate);
        char l[96], d[64]; snprintf(l, 96, "%s at %.0f Hz (cores x%d): share of one core", vname(v), rate, e.oversample());
        snprintf(d, 64, "%.2f %%", 100 * share);
        if (rate == 48000.0) claim(l, share <= 0.01, d); else printf("  %-66s %s\n", l, d);
    }
}

// the engine's lookup tables against what they stand for (octavia.hpp "small pieces")
static void testTables() {
    printf("\n== the rectifier's tables against the functions they stand for ==\n");
    double wo = 0, ws = 0, wg = 0;
    for (double x = -20; x < 200; x += 1.0 / 1024) wo = std::max(wo, std::fabs(wrightOmega(x) - omegaNewton(x)) / std::max(1.0, omegaNewton(x)));
    for (double t = 0; t < 60; t += 1.0 / 2048) {
        ws = std::max(ws, std::fabs(softTail(t) - std::log1p(std::exp(-t))));
        wg = std::max(wg, std::fabs(sigmoid(t) - 1 / (1 + std::exp(-t))));
    }
    char d[64]; snprintf(d, 64, "worst %.1e relative", wo); claim("Wright omega, -20..200 every 1/1024 (Newton): within 1e-9", wo < 1e-9, d);
    snprintf(d, 64, "worst %.1e", ws); claim("ln(1 + e^-t), 0..60: within 1e-8", ws < 1e-8, d);
    snprintf(d, 64, "worst %.1e", wg); claim("1 / (1 + e^-t), 0..60: within 1e-8", wg < 1e-8, d);
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "test") {
        auto t0 = std::chrono::steady_clock::now();
        testConstants(); testTables(); testDC(); testSplitters(); testCoresSmallSignal(); testOctave(); testBands(); testOversampling(); testKnobsAndPath();
        printf("\n%d failed  (%.1f s)\n", fails, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        return fails;
    }
    if (cmd == "lm") { lmSensitivity(); return 0; }
    if (cmd == "render" && argc >= 4) {
        audio::Wav w = audio::readWav(argv[2]);
        float vo = argc > 4 ? (float)atof(argv[4]) : 0, bo = argc > 5 ? (float)atof(argv[5]) : 100, vl = argc > 6 ? (float)atof(argv[6]) : 60;
        bool ref = argc > 7 && atoi(argv[7]);
        std::vector<float> y;
        if (ref) { RefEngine e; e.prepare(w.rate, 208); e.set(kVoicing, vo); e.set(kBoost, bo); e.set(kVolume, vl); e.reset(); y = runEngine(e, w.mono); }
        else { Engine e; e.prepare(w.rate, 208); e.set(kVoicing, vo); e.set(kBoost, bo); e.set(kVolume, vl); e.reset(); y = runEngine(e, w.mono); }
        audio::writeWav(argv[3], y, w.rate);
        printf("rendered %s with the %s (files only, nothing played)\n", argv[3], ref ? "reference" : "engine");
        return 0;
    }
    fprintf(stderr, "usage: octaviatest test | lm | render in.wav out.wav [voicing boost volume ref]\n");
    return 2;
}
