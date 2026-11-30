// rotarytest: the Frost Rotary Speaker (src/rotary.hpp) measured from its OUTPUT AUDIO against published numbers and
// against answers worked out by hand from the geometry, each with a control that proves the measurement can fail.
//   rotarytest test                                  every check; exit 1 on any FAIL
//   rotarytest render in.wav outL.wav outR.wav [cab=0 speed=1 accel=50 dist=90 spread=120 drive=20 switch=-1]
//                                                    files only, nothing is played (switch=<sec>: flip Speed then)
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/rotarytest.cpp -o rotarytest
//
// The instrument: a sine at f0 goes through the cabinet; each mic's output is demodulated to instantaneous frequency
// (complex baseband, two moving averages one f0 period long, phase difference). The Doppler deviation at a mic is
// -(r w / c) sin(theta - phi_mic), so two mics 90 deg apart give the rotor ANGLE theta by atan2, and its rate is the
// rotor speed -- read off the sound, never off the engine's state.
#include "rotary.hpp"
#include "audio.hpp"
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>

using cd = std::complex<double>;
static const double FS = 48000;
static int fails = 0, controls = 0, controlsBad = 0;

static bool within(double got, double want, double tolRel) { return std::fabs(got - want) <= tolRel * std::max(1e-12, std::fabs(want)); }
static void check(const char *what, double got, double want, double tolRel) {
    bool ok = within(got, want, tolRel); if (!ok) fails++;
    printf("  %-66s got %10.4g  want %10.4g  (%5.2f%%) %s\n", what, got, want, 100 * std::fabs(got - want) / std::max(1e-12, std::fabs(want)), ok ? "ok" : "FAIL");
}
static void checkRange(const char *what, double got, double lo, double hi) {
    bool ok = got >= lo && got <= hi; if (!ok) fails++;
    printf("  %-66s got %10.4g  want [%g, %g] %s\n", what, got, lo, hi, ok ? "ok" : "FAIL");
}
// a control: the SAME check on input that is wrong on purpose must fail, or the check proves nothing
static void control(const char *what, double got, double want, double tolRel) {
    bool caught = !within(got, want, tolRel); controls++; if (!caught) { controlsBad++; fails++; }
    printf("  CONTROL %-58s got %10.4g  vs %10.4g  %s\n", what, got, want, caught ? "caught (check can fail)" : "NOT CAUGHT: check cannot fail");
}

struct Setup { int cab = 0, speed = 1; double accel = 50, dist = 90, spread = 90, drive = 0; rotary::Probe probe; };
static void apply(rotary::Engine &e, const Setup &s) {
    using namespace rotary;
    e.set(kCabinet, s.cab); e.set(kSpeed, s.speed); e.set(kAccel, s.accel); e.set(kMicDist, s.dist);
    e.set(kMicSpread, s.spread); e.set(kDrive, s.drive); e.probe = s.probe;
}
// render a sine at f0 (amplitude a) for secs; at switchAt (s) the Speed flips to newSpeed
static void renderSine(const Setup &s, double f0, double a, double secs, std::vector<double> &L, std::vector<double> &R,
                       double switchAt = -1, int newSpeed = 0) {
    rotary::Engine e; apply(e, s); e.prepare(FS, 512); apply(e, s); e.reset();
    size_t N = (size_t)(secs * FS), sw = switchAt >= 0 ? (size_t)(switchAt * FS) : N + 1;
    L.assign(N, 0); R.assign(N, 0);
    std::vector<float> l(256), r(256);
    for (size_t i = 0; i < N;) {
        size_t n = std::min<size_t>(208, N - i); if (i < sw && i + n > sw) n = sw - i;
        if (i == sw) e.set(rotary::kSpeed, newSpeed);
        for (size_t k = 0; k < n; k++) l[k] = r[k] = (float)(a * std::sin(2 * M_PI * f0 * (double)(i + k) / FS));
        e.process(l.data(), r.data(), (int)n);
        for (size_t k = 0; k < n; k++) { L[i + k] = l[k]; R[i + k] = r[k]; }
        i += n;
    }
}
// instantaneous frequency ratio (f/f0) and envelope of y around f0 (f0 must divide FS)
static void demod(const std::vector<double> &y, double f0, std::vector<double> &ratio, std::vector<double> &env) {
    int P = (int)std::lround(FS / f0);
    size_t N = y.size(); std::vector<cd> z(N), m1(N), m2(N);
    for (size_t i = 0; i < N; i++) z[i] = y[i] * std::polar(1.0, -2 * M_PI * f0 * (double)i / FS);
    cd acc = 0; for (size_t i = 0; i < N; i++) { acc += z[i]; if (i >= (size_t)P) acc -= z[i - P]; m1[i] = acc / (double)P; }
    acc = 0; for (size_t i = 0; i < N; i++) { acc += m1[i]; if (i >= (size_t)P) acc -= m1[i - P]; m2[i] = acc / (double)P; }
    ratio.assign(N, 1); env.assign(N, 0);
    for (size_t i = 1; i < N; i++) {
        double d = std::arg(m2[i] * std::conj(m2[i - 1]));
        ratio[i] = 1 + d * FS / (2 * M_PI) / f0; env[i] = std::abs(m2[i]);
    }
    ratio[0] = ratio[1];
}
// rotor speed (rad/s) over time from two mics 90 deg apart: theta = atan2(-devL, -devR) + const, rate by centred
// difference over 0.2 s: longer than one fast rotation, so the near-field ripple of the angle estimate (r/D ~ 5%, at
// twice the rotation rate) averages out; with 25 ms the ripple crossed the 90% line early and spin-ups read 10% short
static std::vector<double> rotorRate(const std::vector<double> &rl, const std::vector<double> &rr, double W = 0.1) {
    size_t N = rl.size(); std::vector<double> th(N), w(N, 0);
    double prev = 0, unw = 0;
    for (size_t i = 0; i < N; i++) {
        double a = std::atan2(-(rl[i] - 1), -(rr[i] - 1));
        if (i) { double d = a - prev; while (d > M_PI) d -= 2 * M_PI; while (d < -M_PI) d += 2 * M_PI; unw += d; }
        prev = a; th[i] = unw;
    }
    size_t h = (size_t)(W * FS);
    for (size_t i = h; i + h < N; i++) w[i] = std::fabs(th[i + h] - th[i - h]) / (2.0 * h / FS);
    return w;
}
static double meanOver(const std::vector<double> &v, double t0, double t1) {
    size_t a = (size_t)(t0 * FS), b = std::min(v.size(), (size_t)(t1 * FS)); double s = 0; for (size_t i = a; i < b; i++) s += v[i]; return s / (b - a);
}
static double rpm(double w) { return w * 60 / (2 * M_PI); }
// time from the switch until the measured rate first covers 90% of the change
static double time90(const std::vector<double> &w, double tSwitch, double wFrom, double wTo) {
    double goal = wFrom + 0.9 * (wTo - wFrom); size_t s = (size_t)(tSwitch * FS);
    for (size_t i = s; i < w.size(); i++) if ((wTo > wFrom) ? (w[i] >= goal) : (w[i] <= goal)) return (double)(i - s) / FS;
    return 1e9;
}

// ---- 1. rotor speeds and spin times, from the sound ----
struct Spec { const char *name; int cab, rotor; double f0, slowRpm, fastRpm, upSec, downSec; const char *src; };
// Published numbers typed here on their own (not read from rotary.hpp), so a drifted engine table goes red.
static const Spec kSpecs[] = {
    {"Vibratone drum", 0, 0, 1000, 40, 340, 1.5, 2.5, "speeds: Guitar Player / Premier Guitar ~40 & 340 rpm; times CHOSEN (none published)"},
    {"Leslie 122 horn", 1, 0, 3000, 48, 400, 1.0, 1.5, "speeds: J. Fisher's 147 (HammondWiki) 400/48; times: mantor.info ~1 s up, ~1.5 s down"},
    {"Leslie 122 drum", 1, 1, 400, 40, 342, 5.0, 7.5, "speeds: J. Fisher's 147 342/40; times: organforum/mantor.info 5 s up, 7-8 s down"},
};

static void testSpeeds(double measuredUp[3]) {
    printf("\n== rotor speeds and spin times, read off the output audio (mics 90 deg apart, 3 m) ==\n");
    int idx = 0;
    for (const Spec &sp : kSpecs) {
        printf("  -- %s  (%s)\n", sp.name, sp.src);
        Setup s; s.cab = sp.cab; s.dist = 300; s.spread = 90; s.probe.solo = sp.rotor; s.probe.noReflect = true; s.probe.noDirectivity = true;
        std::vector<double> L, R, rl, rr, el, er;
        char buf[160];
        for (int fast = 0; fast < 2; fast++) {
            s.speed = fast; renderSine(s, sp.f0, 0.3, 4.0, L, R);
            demod(L, sp.f0, rl, el); demod(R, sp.f0, rr, er);
            double m = rpm(meanOver(rotorRate(rl, rr), 1.0, 3.9));
            snprintf(buf, sizeof buf, "%s %s speed (rpm)", sp.name, fast ? "fast" : "slow");
            check(buf, m, fast ? sp.fastRpm : sp.slowRpm, 0.02);
        }
        double ws = sp.slowRpm * 2 * M_PI / 60, wf = sp.fastRpm * 2 * M_PI / 60;
        double secs = 2 + 2.5 * std::max(sp.upSec, sp.downSec);
        s.speed = 0; renderSine(s, sp.f0, 0.3, secs, L, R, 2.0, 1);
        demod(L, sp.f0, rl, el); demod(R, sp.f0, rr, er);
        double up = time90(rotorRate(rl, rr), 2.0, ws, wf);
        snprintf(buf, sizeof buf, "%s spin-up slow->fast, 0-90%% (s)", sp.name); check(buf, up, sp.upSec, 0.06);
        measuredUp[idx++] = up;
        s.speed = 1; renderSine(s, sp.f0, 0.3, secs, L, R, 2.0, 0);
        demod(L, sp.f0, rl, el); demod(R, sp.f0, rr, er);
        double dn = time90(rotorRate(rl, rr), 2.0, wf, ws);
        snprintf(buf, sizeof buf, "%s spin-down fast->slow, 0-90%% (s)", sp.name); check(buf, dn, sp.downSec, 0.06);
        if (sp.cab == 1 && sp.rotor == 0) {   // control: Acceleration at 100 must NOT read as the stock horn
            Setup c = s; c.accel = 100; c.speed = 0; renderSine(c, sp.f0, 0.3, 4, L, R, 2.0, 1);
            demod(L, sp.f0, rl, el); demod(R, sp.f0, rr, er);
            double t = time90(rotorRate(rl, rr), 2.0, ws, wf);
            control("Acceleration 100 horn spin-up read as stock 1.0 s", t, sp.upSec, 0.06);
            check("Acceleration 100 = 4x faster: horn spin-up (s)", t, sp.upSec / 4, 0.12);
        }
    }
    check("the drum is slower to change than the horn: drum up / horn up >= 3", measuredUp[2] / measuredUp[1] >= 3 ? 1 : 0, 1, 0);
    {   // control: a dry sine (no cabinet) through the same instrument reads no rotation
        std::vector<double> y((size_t)(3 * FS)), r1, e1;
        for (size_t i = 0; i < y.size(); i++) y[i] = 0.3 * std::sin(2 * M_PI * 3000 * (double)i / FS);
        demod(y, 3000, r1, e1);
        double m = rpm(meanOver(rotorRate(r1, r1), 1.0, 2.9));
        control("dry sine read as a 400 rpm horn", m, 400, 0.02);
    }
}

// ---- 2. Doppler depth in cents, against the geometry worked out by hand ----
// dist(theta) = sqrt(D^2 + r^2 - 2 D r cos(theta - phi)); the read is x(t - dist/c), so f/f0 = 1 - dist'/c with
// dist' = w D r sin(theta - phi) / dist. Extremes over theta by brute force.
static void dopplerByHand(double D, double r, double w, double &up, double &dn) {
    double mx = -1e9, mn = 1e9;
    for (int i = 0; i < 100000; i++) {
        double a = 2 * M_PI * i / 100000, d = std::sqrt(D * D + r * r - 2 * D * r * std::cos(a)), v = w * D * r * std::sin(a) / d;
        mx = std::max(mx, 1 - v / rotary::kC); mn = std::min(mn, 1 - v / rotary::kC);
    }
    up = 1200 * std::log2(mx); dn = 1200 * std::log2(mn);
}
static void testDoppler() {
    printf("\n== Doppler depth (cents), measured vs worked out from the geometry ==\n");
    struct Case { const char *name; int cab, rotor; double f0, rpmFast, r; } cs[] = {
        {"Vibratone drum fast", 0, 0, 1000, 340, 0.15}, {"Leslie horn fast", 1, 0, 3000, 400, 0.18}, {"Leslie drum fast", 1, 1, 400, 342, 0.15}};
    char buf[160];
    for (auto &c : cs) for (double D : {0.9, 3.0}) {
        Setup s; s.cab = c.cab; s.dist = D * 100; s.probe.solo = c.rotor; s.probe.noReflect = true; s.probe.noDirectivity = true;
        std::vector<double> L, R, rl, el;
        renderSine(s, c.f0, 0.3, 3.0, L, R); demod(L, c.f0, rl, el);
        {   // the demod leaves a small ripple near 2 f0 that a peak-pick would add to the depth: one more f0-period average
            int P = (int)std::lround(FS / c.f0); std::vector<double> sm(rl.size(), 1); double a = 0;
            for (size_t i = 0; i < rl.size(); i++) { a += rl[i]; if (i >= (size_t)P) a -= rl[i - P]; if (i >= (size_t)P) sm[i] = a / P; }
            rl.swap(sm);
        }
        double mx = -1e9, mn = 1e9; for (size_t i = (size_t)FS; i < rl.size(); i++) { mx = std::max(mx, rl[i]); mn = std::min(mn, rl[i]); }
        double up, dn; dopplerByHand(D, c.r, c.rpmFast * 2 * M_PI / 60, up, dn);
        snprintf(buf, sizeof buf, "%s, mic %.1f m: peak up (cents)", c.name, D); check(buf, 1200 * std::log2(mx), up, 0.01);
        snprintf(buf, sizeof buf, "%s, mic %.1f m: peak down (cents)", c.name, D); check(buf, 1200 * std::log2(mn), dn, 0.01);
    }
    printf("  far-field reference 1200*log2(1 + r w / c): horn fast %.1f c, horn slow %.1f c, drums fast %.1f c\n",
           1200 * std::log2(1 + 0.18 * 400 * 2 * M_PI / 60 / rotary::kC), 1200 * std::log2(1 + 0.18 * 48 * 2 * M_PI / 60 / rotary::kC),
           1200 * std::log2(1 + 0.15 * 340 * 2 * M_PI / 60 / rotary::kC));
}

// ---- 3. stereo phase between the mics = Mic spread ----
static double lockPhase(const std::vector<double> &v, double w, size_t a, size_t b) {
    cd s = 0; for (size_t i = a; i < b; i++) s += (v[i] - 1) * std::polar(1.0, -w * (double)i / FS); return std::arg(s);
}
static double stereoPhaseDeg(double spread) {
    Setup s; s.cab = 1; s.dist = 300; s.spread = spread; s.probe.solo = 0; s.probe.noReflect = true; s.probe.noDirectivity = true;
    std::vector<double> L, R, rl, rr, e;
    renderSine(s, 3000, 0.3, 4.0, L, R); demod(L, 3000, rl, e); demod(R, 3000, rr, e);
    double w = 400 * 2 * M_PI / 60; size_t a = (size_t)FS, n = (size_t)(std::floor(2.5 * w / (2 * M_PI)) * 2 * M_PI / w * FS);
    double d = (lockPhase(rr, w, a, a + n) - lockPhase(rl, w, a, a + n)) * 180 / M_PI;
    while (d > 180.0001) d -= 360; while (d < -180) d += 360;
    return std::fabs(d);
}
static void testStereo() {
    printf("\n== stereo: phase of the rotation between the two mics (Leslie horn fast, 3 m) ==\n");
    check("Mic spread 90: L/R rotation phase (deg)", stereoPhaseDeg(90), 90, 0.03);
    check("Mic spread 180: L/R rotation phase (deg)", stereoPhaseDeg(180), 180, 0.03);
    check("Mic spread 45: L/R rotation phase (deg)", stereoPhaseDeg(45), 45, 0.04);
    control("Mic spread 0 read as 90 deg apart", stereoPhaseDeg(0) + 1e-9, 90, 0.03);
}

// ---- 4. amplitude modulation, against the directivity worked out by hand ----
// Facing the mic both bands have gain 1; facing away, bright gets floorHi and dark floorLo, dark = the TPT one-pole
// (bilinear) lowpass at the split. Spreading adds (D + r)/(D - r) between the same two angles.
static void testAM() {
    printf("\n== amplitude modulation (Leslie horn fast, 4 kHz) ==\n");
    const double f = 4000, fc = 2500, fl = 0.15, flo = 0.45, r = 0.18;
    cd z = std::polar(1.0, -2 * M_PI * f / FS); double g = std::tan(M_PI * fc / FS);
    cd Hd = g * (1.0 + z) / ((1 + g) + (g - 1) * z), Hb = 1.0 - Hd;
    double away = std::abs(fl * Hb + flo * Hd), want = -20 * std::log10(away);
    for (int spreading = 0; spreading < 2; spreading++) {
        double D = 0.9;
        Setup s; s.cab = 1; s.dist = D * 100; s.probe.solo = 0; s.probe.noReflect = true; s.probe.noSpreading = !spreading;
        std::vector<double> L, R, rl, el;
        renderSine(s, f, 0.3, 3.0, L, R); demod(L, f, rl, el);
        double mx = 0, mn = 1e9; for (size_t i = (size_t)FS; i < el.size(); i++) { mx = std::max(mx, el[i]); mn = std::min(mn, el[i]); }
        double w = want + (spreading ? 20 * std::log10((D + r) / (D - r)) : 0);
        check(spreading ? "AM depth, directivity + 1/distance, mic 0.9 m (dB)" : "AM depth, directivity alone (dB)", 20 * std::log10(mx / mn), w, 0.05);
        if (!spreading) {
            Setup c = s; c.probe.noDirectivity = true; renderSine(c, f, 0.3, 3.0, L, R); demod(L, f, rl, el);
            mx = 0; mn = 1e9; for (size_t i = (size_t)FS; i < el.size(); i++) { mx = std::max(mx, el[i]); mn = std::min(mn, el[i]); }
            control("directivity off read as the horn's AM depth", 20 * std::log10(mx / mn) + 1e-9, want, 0.05);
        }
    }
    {   // the whole cabinet as shipped (reflection on): report, and it must swirl in both cabinets
        for (int cab = 0; cab < 2; cab++) {
            Setup s; s.cab = cab; s.spread = 120;
            std::vector<double> L, R, rl, el;
            double f0 = cab ? 3000 : 1000;
            renderSine(s, f0, 0.3, 4.0, L, R); demod(L, f0, rl, el);
            double mx = 0, mn = 1e9; for (size_t i = (size_t)FS; i < el.size(); i++) { mx = std::max(mx, el[i]); mn = std::min(mn, el[i]); }
            char buf[120]; snprintf(buf, sizeof buf, "%s, defaults, %g Hz: AM depth with the wall reflection (dB)", rotary::kCabinets[cab], f0);
            checkRange(buf, 20 * std::log10(mx / mn), 4, 30);
        }
    }
}

// ---- 5. the amp in front, levels, FL's sliced buffers, speed ----
static double thd(double drive, double a) {
    rotary::Engine e; apply(e, Setup{}); e.prepare(FS, 512); e.set(rotary::kDrive, drive); e.reset();
    const double f = 375; size_t N = (size_t)FS, P = (size_t)(FS / f); std::vector<double> y(N);
    for (size_t i = 0; i < N; i++) y[i] = e.driveStage(a * std::sin(2 * M_PI * f * (double)i / FS));
    double h[6] = {0};
    for (int k = 1; k <= 5; k++) { cd s = 0; for (size_t i = N / 2; i < N / 2 + 64 * P; i++) s += y[i] * std::polar(1.0, -2 * M_PI * k * f * (double)i / FS); h[k] = std::abs(s); }
    return std::sqrt(h[2] * h[2] + h[3] * h[3] + h[4] * h[4] + h[5] * h[5]) / h[1];
}
static void testAmpAndPath() {
    printf("\n== the amp in front (Drive) ==\n");
    double t0 = thd(0, 0.05), t100 = thd(100, 0.3);
    checkRange("Drive 0, 0.05 peak: THD (clean)", t0, 0, 0.01);
    checkRange("Drive 100, 0.3 peak: THD (breaking up)", t100, 0.05, 1.0);
    control("Drive 100 read as clean (THD within 1% of 0.005)", t100, 0.005, 1.0);

    printf("\n== the whole path ==\n");
    std::mt19937 rng(7); std::normal_distribution<double> nd(0, 1);
    size_t N = (size_t)(6 * FS); std::vector<float> in(N); double lp = 0;
    for (auto &v : in) { lp += 0.15 * (nd(rng) - lp); v = (float)(0.25 * lp); }   // dark noise, guitar-like level
    for (int cab = 0; cab < 2; cab++) {
        Setup s; s.cab = cab; s.drive = 0; s.spread = 120;
        auto run = [&](bool sliced, std::vector<float> &L, std::vector<float> &R) {
            rotary::Engine e; apply(e, s); e.prepare(FS, 4096); apply(e, s); e.reset();
            L = in; R = in; std::mt19937 rr(3); std::uniform_int_distribution<int> u(2, 208);
            for (size_t i = 0; i < N;) { int n = sliced ? u(rr) : 4096; n = (int)std::min<size_t>(n, N - i); e.process(&L[i], &R[i], n); i += n; }
        };
        std::vector<float> L1, R1, L2, R2; run(false, L1, R1); run(true, L2, R2);
        double diff = 0, ei = 0, el = 0, er = 0, lr = 0; bool finite = true;
        for (size_t i = 0; i < N; i++) { diff = std::max(diff, (double)std::fabs(L1[i] - L2[i]) + std::fabs(R1[i] - R2[i]));
            if (!std::isfinite(L1[i]) || !std::isfinite(R1[i])) finite = false;
            if (i > FS) { ei += in[i] * in[i]; el += L1[i] * L1[i]; er += R1[i] * R1[i]; lr += L1[i] * R1[i]; } }
        char buf[140];
        snprintf(buf, sizeof buf, "%s: FL slices of 2-208 samples == one 4096 block (max diff)", rotary::kCabinets[cab]);
        checkRange(buf, diff, 0, 0);
        snprintf(buf, sizeof buf, "%s: output finite", rotary::kCabinets[cab]); checkRange(buf, finite, 1, 1);
        snprintf(buf, sizeof buf, "%s: level out/in, Drive 0, dark noise (dB)", rotary::kCabinets[cab]);
        checkRange(buf, 10 * std::log10(0.5 * (el + er) / ei), -3, 3);
        snprintf(buf, sizeof buf, "%s: L/R correlation (stereo, not mono)", rotary::kCabinets[cab]);
        checkRange(buf, lr / std::sqrt(el * er), -0.2, 0.97);
    }
    for (int cab = 0; cab < 2; cab++) {   // suite contract: after reset() it renders exactly like a fresh engine, same knobs
        Setup s; s.cab = cab; s.speed = 0; s.dist = 140; s.spread = 75; s.drive = 30;
        size_t M = (size_t)(2 * FS);
        auto pluck = [&](rotary::Engine &e, std::vector<float> &L, std::vector<float> &R) {
            L.assign(M, 0); R.assign(M, 0);
            for (size_t i = 0; i < M; i++) L[i] = R[i] = (float)(0.4 * std::exp(-3.0 * i / FS) * std::sin(2 * M_PI * 196 * i / FS));
            for (size_t i = 0; i < M; i += 128) e.process(&L[i], &R[i], (int)std::min<size_t>(128, M - i));
        };
        rotary::Engine fresh; fresh.prepare(FS, 512); apply(fresh, s);
        std::vector<float> fl, fr; pluck(fresh, fl, fr);
        auto used = [&](bool doReset, double &d) {
            rotary::Engine e; e.prepare(FS, 512); apply(e, s);
            e.set(rotary::kSpeed, 1);                                    // play noise on Fast, then back to the knobs
            std::vector<float> nl(in.begin(), in.begin() + (size_t)(3 * FS)), nr = nl;
            for (size_t i = 0; i < nl.size(); i += 200) e.process(&nl[i], &nr[i], (int)std::min<size_t>(200, nl.size() - i));
            apply(e, s); if (doReset) e.reset();
            std::vector<float> l, r; pluck(e, l, r);
            d = 0; for (size_t i = 0; i < M; i++) d = std::max(d, (double)std::fabs(l[i] - fl[i]) + std::fabs(r[i] - fr[i]));
        };
        double d, dc; used(true, d); used(false, dc);
        char buf[140]; snprintf(buf, sizeof buf, "%s: noise, reset(), pluck == fresh engine, pluck (max diff)", rotary::kCabinets[cab]);
        checkRange(buf, d, 0, 0);
        snprintf(buf, sizeof buf, "%s: same without reset() read as fresh", rotary::kCabinets[cab]);
        control(buf, dc + 1e-12, 1e-12, 0.5);
    }
    {   // speed: 20 s at 48 kHz in FL-sized random slices, Leslie (the heavier cabinet)
        Setup s; s.cab = 1; rotary::Engine e; apply(e, s); e.prepare(FS, 208); apply(e, s);
        size_t M = (size_t)(20 * FS); std::vector<float> L(M), R(M);
        for (size_t i = 0; i < M; i++) L[i] = R[i] = in[i % N];
        std::mt19937 rr(5); std::uniform_int_distribution<int> u(2, 208);
        auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < M;) { int n = (int)std::min<size_t>(u(rr), M - i); e.process(&L[i], &R[i], n); i += n; }
        double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        checkRange("Leslie 122, 48 kHz, FL slices: % of one core", 100 * sec / 20, 0, 5);
    }
}

static int doRender(int argc, char **argv) {
    auto w = audio::readWav(argv[2]);
    Setup s; double sw = -1;
    for (int i = 5; i < argc; i++) { std::string a = argv[i]; auto p = a.find('='); if (p == std::string::npos) continue;
        std::string k = a.substr(0, p); double v = atof(a.c_str() + p + 1);
        if (k == "cab") s.cab = (int)v; else if (k == "speed") s.speed = (int)v; else if (k == "accel") s.accel = v;
        else if (k == "dist") s.dist = v; else if (k == "spread") s.spread = v; else if (k == "drive") s.drive = v; else if (k == "switch") sw = v; }
    rotary::Engine e; apply(e, s); e.prepare(w.rate, 208); apply(e, s);
    std::vector<float> L = w.mono, R = w.mono; size_t swi = sw >= 0 ? (size_t)(sw * w.rate) : L.size() + 1;
    for (size_t i = 0; i < L.size();) { size_t n = std::min<size_t>(208, L.size() - i); if (i < swi && i + n > swi) n = swi - i;
        if (i == swi) e.set(rotary::kSpeed, 1 - s.speed); e.process(&L[i], &R[i], (int)n); i += n; }
    audio::writeWav(argv[3], L, w.rate); audio::writeWav(argv[4], R, w.rate);
    printf("wrote %s %s (%zu samples, not played)\n", argv[3], argv[4], L.size());
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 5 && std::string(argv[1]) == "render") return doRender(argc, argv);
    if (argc < 2 || std::string(argv[1]) != "test") { printf("usage: rotarytest test | rotarytest render in.wav outL.wav outR.wav [k=v ...]\n"); return 2; }
    printf("Frost: %s  (subtype %s, %zu knobs)\n", rotary::kInfo.name, rotary::kInfo.subtype, rotary::kInfo.paramCount);
    double ups[3];
    testSpeeds(ups); testDoppler(); testStereo(); testAM(); testAmpAndPath();
    printf("\n%d controls, %d failed to catch.  %s (%d FAIL)\n", controls, controlsBad, fails ? "RED" : "GREEN", fails);
    return fails ? 1 : 0;
}
