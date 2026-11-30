// Frost EQ's offline checks and renders. Nothing here plays sound: every check is numbers measured from the engine's
// output, and every check that could pass by accident has a CONTROL beside it that must fail the same measurement.
//   ./eqtool test                 all the checks
//   ./eqtool render <outdir>      offline WAVs of a made-up beat, dry and through the starting points
//   clang++ -std=c++17 -O2 -arch arm64 tools/eqtool.cpp -framework Accelerate -o eqtool
#include "../src/eq_params.h"
#include <chrono>
#include <cstdio>
#include <random>
#include <string>

using namespace frosteq;
static int passed = 0, failed = 0;
static void check(bool ok, const char *what, double got = NAN) {
    if (ok) passed++; else failed++;
    if (std::isnan(got)) printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); else printf("  %s  %s  (%.4g)\n", ok ? "ok  " : "FAIL", what, got);
}
static double db(double x) { return 20 * std::log10(std::max(1e-15, x)); }

// ---- helpers
struct Sig { std::vector<float> L, R; explicit Sig(size_t n = 0) : L(n), R(n) {} size_t size() const { return L.size(); } };
static Sig run(Engine &e, const Sig &in, int block = 512) {
    Sig out(in.size());
    for (size_t i = 0; i < in.size(); i += block) { int n = (int)std::min<size_t>(block, in.size() - i); e.process(&in.L[i], &in.R[i], &out.L[i], &out.R[i], n); }
    return out;
}
static Sig sine(double f, double amp, double secs, double sr, bool antiphase = false) {
    Sig s((size_t)(secs * sr));
    for (size_t i = 0; i < s.size(); i++) { float v = (float)(amp * std::sin(2 * M_PI * f * i / sr)); s.L[i] = v; s.R[i] = antiphase ? -v : v; }
    return s;
}
// the level of frequency f in x[from, from+n): exact single-frequency DFT, as an amplitude
static double amplAt(const std::vector<float> &x, size_t from, size_t n, double f, double sr) {
    double re = 0, im = 0, w = 2 * M_PI * f / sr;
    for (size_t i = 0; i < n; i++) { double hw = 0.5 - 0.5 * std::cos(2 * M_PI * i / n); re += x[from + i] * hw * std::cos(w * i); im -= x[from + i] * hw * std::sin(w * i); }
    return 2 * std::sqrt(re * re + im * im) / (n * 0.5);
}
static double rms(const std::vector<float> &x, size_t from, size_t n) { double s = 0; for (size_t i = 0; i < n; i++) s += (double)x[from + i] * x[from + i]; return std::sqrt(s / n); }
static std::vector<double> logFreqs(int n, double lo = 20, double hi = 20000) { std::vector<double> f(n); for (int i = 0; i < n; i++) f[i] = lo * std::pow(hi / lo, i / (n - 1.0)); return f; }
// a measured response: an impulse through the engine, then the DFT of what came out at each frequency
static double measuredDb(const std::vector<float> &h, double f, double sr, size_t at = 0) {
    double re = 0, im = 0, w = 2 * M_PI * f / sr;
    for (size_t i = 0; i < h.size(); i++) { re += h[i] * std::cos(w * ((double)i - (double)at)); im -= h[i] * std::sin(w * ((double)i - (double)at)); }
    return 10 * std::log10(re * re + im * im + 1e-30);
}
static std::vector<float> impulse(Engine &e, size_t n = 65536, bool side = false) {
    Sig in(n); in.L[0] = 1; in.R[0] = side ? -1 : 1; Sig out = run(e, in); return out.L;
}
static Settings one(const BandSet &b) { Settings s; s.band[0] = b; return s; }

// an independent check of the shapes: Robert Bristow-Johnson's cookbook biquads, a different implementation of the
// same analogue prototypes (direct form, evaluated as a transfer function)
static double rbjDb(int type, double f0, double g, double q, double f, double sr) {
    double A = std::pow(10, g / 40), w0 = 2 * M_PI * f0 / sr, c = std::cos(w0), s = std::sin(w0), al = s / (2 * q), b0, b1, b2, a0, a1, a2;
    if (type == Bell) { b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; }
    else if (type == LowShelf) { double r = 2 * std::sqrt(A) * al; b0 = A * ((A + 1) - (A - 1) * c + r); b1 = 2 * A * ((A - 1) - (A + 1) * c); b2 = A * ((A + 1) - (A - 1) * c - r); a0 = (A + 1) + (A - 1) * c + r; a1 = -2 * ((A - 1) + (A + 1) * c); a2 = (A + 1) + (A - 1) * c - r; }
    else if (type == HighShelf) { double r = 2 * std::sqrt(A) * al; b0 = A * ((A + 1) + (A - 1) * c + r); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - r); a0 = (A + 1) - (A - 1) * c + r; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - r; }
    else if (type == Notch) { b0 = 1; b1 = -2 * c; b2 = 1; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    else if (type == LowCut) { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    else { b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    std::complex<double> z = std::polar(1.0, -2 * M_PI * f / sr), z2 = z * z;
    return db(std::abs((b0 + b1 * z + b2 * z2) / (a0 + a1 * z + a2 * z2)));
}

// ---- 1. the measured response of every kind of band, against its settings
static void testResponse(double sr) {
    printf("\n[response at %.0f Hz] an impulse through one band, measured, against (a) the band's own formula, (b) RBJ's cookbook, (c) what the knobs say\n", sr);
    struct Case { BandSet b; const char *name; };
    std::vector<Case> cases = {
        {B(Bell, 1000, 6, 1.0), "bell 1 kHz +6 dB Q1"}, {B(Bell, 100, -12, 4.0), "bell 100 Hz -12 dB Q4"}, {B(Bell, 8000, 3, 0.5), "bell 8 kHz +3 dB Q0.5"},
        {B(LowShelf, 200, 6), "low shelf 200 Hz +6"}, {B(HighShelf, 5000, -8), "high shelf 5 kHz -8"},
        {B(Notch, 2000, 0, 6.0), "notch 2 kHz Q6"},
        {B(LowCut, 80, 0, 0.70710678, 0), "low cut 80 Hz 12 dB"}, {B(LowCut, 80, 0, 0.70710678, 1), "low cut 80 Hz 24 dB"}, {B(LowCut, 80, 0, 0.70710678, 2), "low cut 80 Hz 48 dB"},
        {B(HighCut, 6000, 0, 0.70710678, 0), "high cut 6 kHz 12 dB"}, {B(HighCut, 6000, 0, 0.70710678, 2), "high cut 6 kHz 48 dB"},
    };
    auto fs = logFreqs(48);
    for (auto &c : cases) {
        Engine e; e.prepare(sr, false); e.set(one(c.b)); e.snap(); e.reset(); e.snap();
        auto h = impulse(e);
        double worstOwn = 0, worstRbj = 0;
        BandDesign d = designBand(c.b.type, c.b.slope, c.b.freq, c.b.q, c.b.gain, sr);
        for (double f : fs) {
            double m = measuredDb(h, f, sr), a = db(std::abs(bandResponse(d, f, sr)));
            if (a > -80) worstOwn = std::max(worstOwn, std::fabs(m - a));
            if (c.b.slope == 0 || !isCut(c.b.type)) { double r = rbjDb(c.b.type, c.b.freq, c.b.gain, c.b.q, f, sr); if (r > -80) worstRbj = std::max(worstRbj, std::fabs(m - r)); }
        }
        char w[160]; snprintf(w, sizeof w, "%-26s measured = its formula (worst dB off, 20 Hz-20 kHz)", c.name); check(worstOwn < 0.01, w, worstOwn);
        if (c.b.slope == 0 || !isCut(c.b.type)) { snprintf(w, sizeof w, "%-26s measured = RBJ cookbook (worst dB off)", c.name); check(worstRbj < 0.02, w, worstRbj); }
        double at = measuredDb(h, c.b.freq, sr);
        if (c.b.type == Bell) { snprintf(w, sizeof w, "%-26s gain at its frequency = %+.1f dB", c.name, c.b.gain); check(std::fabs(at - c.b.gain) < 0.02, w, at); }
        if (c.b.type == LowShelf || c.b.type == HighShelf) {
            snprintf(w, sizeof w, "%-26s half its gain at its corner", c.name); check(std::fabs(at - c.b.gain / 2) < 0.1, w, at);
            double far = measuredDb(h, c.b.type == LowShelf ? c.b.freq / 30 : std::min(c.b.freq * 3.5, 0.45 * sr), sr);
            snprintf(w, sizeof w, "%-26s full gain far past the corner", c.name); check(std::fabs(far - c.b.gain) < 0.3, w, far);
        }
        if (c.b.type == Notch) { snprintf(w, sizeof w, "%-26s gone at its frequency (< -60 dB)", c.name); check(at < -60, w, at); }
        if (isCut(c.b.type)) {
            snprintf(w, sizeof w, "%-26s -3 dB at its corner (Butterworth)", c.name); check(std::fabs(at + 3.01) < 0.05, w, at);
            double per = c.b.slope == 0 ? 12 : c.b.slope == 1 ? 24 : 48;
            double f2 = c.b.type == LowCut ? c.b.freq / 4 : c.b.freq * 2;     // two octaves below a low cut, one above a high one (bilinear steepens near the top)
            double expect = c.b.type == LowCut ? -per * 2 : -per;
            double got = measuredDb(h, f2, sr);
            snprintf(w, sizeof w, "%-26s %s: about %.0f dB down %s", c.name, c.b.type == LowCut ? "2 oct below" : "1 oct above", -expect, c.b.type == LowCut ? "(slope)" : "(or more)");
            check(c.b.type == LowCut ? std::fabs(got - expect) < 1.0 : got < expect + 0.5, w, got);
        }
    }
    // CONTROL: the same measurement must notice a wrong setting (a +6 dB bell checked as if it were +5)
    { Engine e; e.prepare(sr, false); e.set(one(B(Bell, 1000, 6, 1.0))); e.snap(); auto h = impulse(e);
      BandDesign wrong = designBand(Bell, 0, 1000, 1.0, 5, sr); double worst = 0;
      for (double f : fs) worst = std::max(worst, std::fabs(measuredDb(h, f, sr) - db(std::abs(bandResponse(wrong, f, sr)))));
      check(worst > 0.5, "CONTROL: a +6 dB bell measured against +5 dB is caught (worst dB off)", worst); }
    // several bands at once multiply (in dB, add)
    { Settings s; s.band[0] = B(LowCut, 40, 0, 0.70710678, 2); s.band[3] = B(Bell, 300, -4, 1.4); s.band[7] = B(Bell, 2500, 3, 0.8); s.band[11] = B(HighShelf, 9000, 2.5); s.band[20] = B(Notch, 60, 0, 10);
      Engine e; e.prepare(sr, false); e.set(s); e.snap(); auto h = impulse(e); double worst = 0;
      for (double f : fs) { double a = curveDb(s, f, sr, 0); if (a > -80) worst = std::max(worst, std::fabs(measuredDb(h, f, sr) - a)); }
      check(worst < 0.01, "five bands at once (slots 1, 4, 8, 12, 21): measured = the drawn curve (worst dB off)", worst); }
}

// ---- 2. no zipper noise: knobs jumping like host automation, measured as noise above 6 kHz on a 1 kHz tone
static double hfNoise(bool smooth, int scenario, double sr) {
    Engine e; e.prepare(sr, false); e.noSmoothing = !smooth;
    Settings s; s.band[0] = B(Bell, 3000, -12, 1.0); if (scenario == 10) s.clean = true; e.set(s); e.snap();
    Sig in = sine(1000, 0.5, 2.0, sr), out(in.size());
    const int blk = 64;
    for (size_t i = 0; i < in.size(); i += blk) {
        double t = i / sr;
        Settings x = s;
        if (scenario == 1) x.band[0].gain = t >= 0.5 ? 12 : -12;                                // gain jump
        if (scenario == 2) x.band[0].freq = t >= 0.5 ? 400 : 3000;                              // frequency jump, through the tone
        if (scenario == 3) x.band[0].type = t >= 0.5 ? LowCut : Bell, x.band[0].freq = 3000;    // kind change (bell to a cut at 3 kHz)
        if (scenario == 4) x.band[0].on = t < 0.5;                                              // switched off
        if (scenario == 5) { x.band[1] = B(Bell, 1000, 0, 2.0); x.band[1].used = t >= 0.5; x.band[1].gain = t >= 0.5 ? 9 : 0; }   // a band added on the tone
        if (scenario == 6) x.band[0].q = t >= 0.5 ? 12 : 0.3;                                   // width jump
        if (scenario == 7) { x.band[0] = B(Bell, 1000, 6, 1.0); x.band[0].dyn = true; x.band[0].thr = -30; x.band[0].range = -12; }   // a dynamic band riding the tone
        if (scenario == 8) { x.band[0].freq = 1000; if (t >= 0.8) x.band[0].freq = 1500; Audition a; if (t >= 0.5 && t < 1.2) { a.mode = 1; a.band = 0; } e.shared.hold(a); }   // held solo: in, dragged, out
        if (scenario == 9) { Audition a; if (t >= 0.5 && t < 1.2) { a.mode = 2; a.freq = 600 * std::pow(3.0, std::min(1.0, (t - 0.5) / 0.5)); } e.shared.hold(a); }   // searchlight swept across the tone
        if (scenario == 10) { x.clean = true; x.band[0].gain = t >= 0.5 ? 12 : -12; }   // clean master mode, gain jump
        e.set(x);
        int n = (int)std::min<size_t>(blk, in.size() - i);
        e.process(&in.L[i], &in.R[i], &out.L[i], &out.R[i], n);
    }
    // 8th-order high-pass at 6 kHz (four SVF stages), then the loudest 10 ms after the change, against the tone
    BandDesign hp = designBand(LowCut, 2, 6000, 0.70710678, 0, sr); SvfState st[4];
    std::vector<float> y(out.size());
    for (size_t i = 0; i < out.size(); i++) { double v = out.L[i]; for (int k = 0; k < 4; k++) v = tick(hp.st[k], st[k], v); y[i] = (float)v; }
    double worst = 0; size_t win = (size_t)(0.01 * sr);
    for (size_t a = (size_t)((scenario == 10 ? 0.6 : 0.3) * sr); a + win < (size_t)(1.5 * sr); a += win / 2) worst = std::max(worst, rms(y, a, win));
    return db(worst / (0.5 / std::sqrt(2.0)));
}
static void testZipper(double sr) {
    printf("\n[no zipper noise at %.0f Hz] a 1 kHz tone while a knob jumps (64-sample blocks, like FL automation); noise above 6 kHz in dB under the tone\n", sr);
    double floor = hfNoise(true, 0, sr);
    printf("        floor with nothing moving: %.1f dB\n", floor);
    const char *names[] = {"", "gain jump -12 to +12 dB", "frequency jump 3 kHz to 400 Hz", "kind change bell to low cut", "band switched off", "band added on the tone (+9 dB)", "width jump Q 0.3 to 12", "dynamic band riding the tone", "held solo: in, dragged, out", "searchlight swept across the tone", "clean master mode: gain jump"};
    for (int sc = 1; sc <= 10; sc++) {
        double smooth = hfNoise(true, sc, sr);
        char w[160]; snprintf(w, sizeof w, "%-34s gliding: under -90 dB", names[sc]); check(smooth < -90, w, smooth);
        if (sc <= 6) { double jump = hfNoise(false, sc, sr); snprintf(w, sizeof w, "CONTROL %-26s jumping: over -75 dB (the check can see a click)", names[sc]); check(jump > -75, w, jump); }
    }
}

// ---- 3. solo
static double soloLevel(Engine &e, double f, double sr, bool anti = false) {
    Sig in = sine(f, 0.5, 0.8, sr, anti); Sig out = run(e, in);
    size_t n = (size_t)(0.3 * sr); return db(amplAt(out.L, out.size() - n, n, f, sr) / 0.5);
}
static void testSolo(double sr) {
    printf("\n[solo] what you hear while a band is held, soloed, or the searchlight is out (level match off: the filter alone)\n");
    auto mk = [&](Settings s, int listen, Audition a) { auto *e = new Engine; e->prepare(sr, false); e->soloLevelMatch = false; s.listen = listen; e->set(s); e->snap(); e->shared.hold(a); return e; };
    Settings s; s.band[2] = B(Bell, 1000, -6, 2.0);
    Audition hold; hold.mode = 1; hold.band = 2;
    { Engine *e = mk(s, ListenSlice, hold);
      double at = soloLevel(*e, 1000, sr), lo = soloLevel(*e, 250, sr), hi = soloLevel(*e, 4000, sr);
      check(std::fabs(at) < 0.1, "held bell 1 kHz: its own frequency comes through at full level (dB)", at);
      check(lo < -9 && hi < -9, "held bell 1 kHz Q2: 250 Hz and 4 kHz are more than 9 dB down (worst dB)", std::max(lo, hi));
      delete e; }
    { Settings c; c.band[0] = B(LowCut, 120, 0, 0.70710678, 2); Audition a; a.mode = 1; a.band = 0; Engine *e = mk(c, ListenSlice, a);
      double low = soloLevel(*e, 40, sr), mid = soloLevel(*e, 1000, sr);
      check(low > -1 && mid < -40, "held low cut 120 Hz: you hear what is under it (40 Hz passes, 1 kHz under -40 dB)", mid); delete e; }
    { Settings c; c.band[5] = B(HighShelf, 8000, 4); Audition a; a.mode = 1; a.band = 5; Engine *e = mk(c, ListenSlice, a);
      double top = soloLevel(*e, 15000, sr), mid = soloLevel(*e, 500, sr);
      check(top > -1 && mid < -40, "held high shelf 8 kHz: you hear what is above it (500 Hz under -40 dB)", mid); delete e; }
    { Audition a; a.mode = 2; a.freq = 3000; a.q = 2; Engine *e = mk(Settings(), ListenSlice, a);
      double at = soloLevel(*e, 3000, sr), off = soloLevel(*e, 750, sr);
      check(std::fabs(at) < 0.1 && off < -9, "searchlight at 3 kHz, no band there: 3 kHz passes, 750 Hz more than 9 dB down", off); delete e; }
    { Settings c; c.band[1] = B(Bell, 200, 3, 2.0); c.band[1].solo = true; c.band[9] = B(Bell, 5000, -3, 2.0); c.band[9].solo = true;
      Engine *e = mk(c, ListenSlice, Audition());
      double a = soloLevel(*e, 200, sr), b = soloLevel(*e, 5000, sr), between = soloLevel(*e, 1000, sr);
      check(a > -0.5 && b > -0.5 && between < -9, "two stay-on solos (200 Hz, 5 kHz): both heard, 1 kHz between them more than 9 dB down", between); delete e; }
    { Settings c; c.band[0] = B(Bell, 1000, -6, 2.0); c.band[0].chan = Side; Audition a; a.mode = 1; a.band = 0; Engine *e = mk(c, ListenSlice, a);
      double mono = soloLevel(*e, 1000, sr), wide = soloLevel(*e, 1000, sr, true);
      check(mono < -60 && std::fabs(wide) < 0.1, "held SIDE-only band: a centred tone is silent in it, a wide one comes through", mono); delete e; }
    // what it changes: the input minus what the band alone makes of it; the solo plus the normal output = the input
    {
        Settings c; c.band[4] = B(Bell, 1000, -9, 1.5);
        std::mt19937 rng(7); std::normal_distribution<float> nd(0, 0.15f); Sig noise((size_t)sr); for (size_t i = 0; i < noise.size(); i++) noise.L[i] = noise.R[i] = nd(rng);
        Engine plain; plain.prepare(sr, false); plain.set(c); plain.snap(); Sig normal = run(plain, noise);
        Audition a; a.mode = 1; a.band = 4;
        for (int listen : {ListenChange, ListenSlice}) {
            Engine *e = mk(c, listen, a); Sig solo = run(*e, noise); double worst = 0;
            for (size_t i = (size_t)(0.1 * sr); i < noise.size(); i++) worst = std::max(worst, (double)std::fabs(solo.L[i] + normal.L[i] - noise.L[i]));
            if (listen == ListenChange) check(worst < 1e-4, "WHAT IT CHANGES on a -9 dB bell: the solo + the normal output = the input (worst sample off)", worst);
            else check(worst > 0.01, "CONTROL: the same sum with THE SLICE instead does not add up (worst sample off)", worst);
            delete e;
        }
    }
    // with level match on: never louder than the input, a quiet slice brought up
    {
        Settings c; c.band[0] = B(LowCut, 100, 0, 0.70710678, 1); Audition a; a.mode = 1; a.band = 0;
        Engine e; e.prepare(sr, false); c.listen = ListenSlice; e.set(c); e.snap(); e.shared.hold(a);
        std::mt19937 rng(3); std::normal_distribution<float> nd(0, 0.2f); Sig noise((size_t)(3 * sr)); float lp = 0;
        for (size_t i = 0; i < noise.size(); i++) { lp += 0.02f * (nd(rng) - lp); noise.L[i] = noise.R[i] = lp * 4 + nd(rng) * 0.3f; }   // heavy low end
        Sig out = run(e, noise); size_t n = (size_t)sr;
        double rin = rms(noise.L, noise.size() - n, n), rout = rms(out.L, out.size() - n, n), peak = 0;
        for (float v : out.L) peak = std::max(peak, (double)std::fabs(v));
        check(rout <= rin * 1.001, "level match: the held slice is no louder than the input (out/in dB)", db(rout / rin));
        check(peak < 1.0, "level match: the solo never passes full scale (peak)", peak);
        Engine q; q.prepare(sr, false); Settings qs; qs.band[0] = B(Bell, 12000, 0, 6.0); q.set(qs); q.snap(); Audition qa; qa.mode = 1; qa.band = 0; q.shared.hold(qa);
        Sig qo = run(q, noise); double rq = rms(qo.L, qo.size() - n, n);
        Engine raw; raw.prepare(sr, false); raw.soloLevelMatch = false; raw.set(qs); raw.snap(); raw.shared.hold(qa); Sig ro = run(raw, noise); double rr = rms(ro.L, ro.size() - n, n);
        check(rq > rr * 2 && std::fabs(db(rq / rin) + 6) < 1.5, "level match: a quiet slice (12 kHz on a dark sound) is brought up to about 6 dB under the input (dB under)", db(rq / rin));
    }
}

// ---- 4. dynamic bands
static void testDynamic(double sr) {
    printf("\n[dynamic bands] a bell at 1 kHz, threshold -30 dB, range -9 dB\n");
    auto gainFor = [&](double amp, bool dyn) {
        Settings s; s.band[0] = B(Bell, 1000, 0, 1.5); s.band[0].dyn = dyn; s.band[0].thr = -30; s.band[0].range = -9;
        Engine e; e.prepare(sr, false); e.set(s); e.snap();
        Sig in = sine(1000, amp, 1.0, sr), out = run(e, in); size_t n = (size_t)(0.2 * sr);
        return db(amplAt(out.L, out.size() - n, n, 1000, sr) / amp);
    };
    double loud = gainFor(0.5, true), quiet = gainFor(0.003, true), ctl = gainFor(0.5, false);
    check(std::fabs(loud + 9) < 0.3, "a loud tone (-6 dBFS, 24 dB over) is cut by the full range, -9 dB", loud);
    check(std::fabs(quiet) < 0.3, "a quiet tone (-50 dBFS, under the threshold) is left alone", quiet);
    check(std::fabs(ctl) < 0.05, "CONTROL: the same loud tone with Dynamic off is left alone", ctl);
    double mid = gainFor(std::pow(10, -26 / 20.0), true);
    check(std::fabs(mid + 3) < 0.6, "a tone 4 dB over the threshold is cut about 3 dB (0.75 dB a dB)", mid);
}

// ---- 5. mid / side
static void testMidSide(double sr) {
    printf("\n[mid / side] a -12 dB bell at 1 kHz on one part of the stereo picture\n");
    for (int chan : {Mid, Side}) {
        Settings s; s.band[0] = B(Bell, 1000, -12, 1.0); s.band[0].chan = chan;
        Engine e; e.prepare(sr, false); e.set(s); e.snap();
        double centre = soloLevel(e, 1000, sr), wide = 0; Engine e2; e2.prepare(sr, false); e2.set(s); e2.snap(); wide = soloLevel(e2, 1000, sr, true);
        if (chan == Side) check(std::fabs(centre) < 0.01 && std::fabs(wide + 12) < 0.05, "SIDE band: a centred tone untouched, a wide (out of phase) one cut 12 dB", wide);
        else check(std::fabs(wide) < 0.01 && std::fabs(centre + 12) < 0.05, "MID band: a wide tone untouched, a centred one cut 12 dB", centre);
    }
}

// ---- 6. clean master mode
static void testClean(double sr) {
    printf("\n[clean master mode at %.0f Hz] the static bands as one linear-phase filter\n", sr);
    Settings s; s.band[0] = B(LowCut, 30, 0, 0.70710678, 1); s.band[1] = B(Bell, 300, -4, 1.4); s.band[2] = B(Bell, 2500, 3, 0.8); s.band[3] = B(HighShelf, 9000, 2.5); s.clean = true;
    Engine e; e.prepare(sr, false); e.set(s); e.snap();
    int lat = e.latency();
    auto h = impulse(e, (size_t)lat * 2 + 4096);
    size_t peak = 0; for (size_t i = 0; i < h.size(); i++) if (std::fabs(h[i]) > std::fabs(h[peak])) peak = i;
    check((int)peak == lat, "the impulse's peak lands exactly where the plugin says its delay is (samples)", (double)peak);
    double sym = 0, en = 0; for (int k = 1; k < lat - 600; k++) { sym += std::pow(h[lat + k] - h[lat - k], 2); en += std::pow(h[lat + k], 2) + std::pow(h[lat - k], 2); }
    check(sym / en < 1e-6, "its impulse is symmetric (linear phase: no smearing) (asymmetry share)", sym / en);
    double worst = 0, worstLow = 0;
    for (double f : logFreqs(60)) { double m = measuredDb(h, f, sr, lat) , a = curveDb(s, f, sr, 0); if (a < -60) continue; (f >= 40 ? worst : worstLow) = std::max(f >= 40 ? worst : worstLow, std::fabs(m - a)); }
    check(worst < 0.3, "its curve = the drawn curve from 40 Hz to 20 kHz (worst dB off)", worst);
    printf("        (20-40 Hz, under the 30 Hz low cut, worst %.2f dB off: the filter's length limits the lowest notes)\n", worstLow);
    Engine n; n.prepare(sr, false); Settings ns = s; ns.clean = false; n.set(ns); n.snap(); auto hn = impulse(n, h.size());
    double sym2 = 0, en2 = 0; for (int k = 1; k < 2000; k++) { sym2 += std::pow(hn[2000 + k] - hn[2000 - k], 2); en2 += std::pow(hn[2000 + k], 2) + std::pow(hn[2000 - k], 2) + 1e-30; }
    check(sym2 / en2 > 0.1, "CONTROL: the same bands in normal mode are not symmetric about any point", sym2 / en2);
    // a dynamic band rides on top in normal mode, and the reported delay adds colour's 31 samples
    Settings c = s; c.colour = 0.3; Engine ec; ec.prepare(sr, false); ec.set(c); ec.snap();
    check(ec.latency() == lat + Colour::kLatency, "clean mode + colour: the delay told to FL adds colour's 31 samples", ec.latency());
}

// ---- 7. auto level
static void testAutoLevel(double sr) {
    printf("\n[auto level] pink noise (20 Hz - 20 kHz) through a curve with Auto level on: as loud out as in\n");
    std::mt19937 rng(11); std::normal_distribution<double> nd(0, 1); size_t N = (size_t)(12 * sr);
    Sig pink(N); double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    BandDesign hp = designBand(LowCut, 2, 20, 0.70710678, 0, sr), lp = designBand(HighCut, 2, 20000, 0.70710678, 0, sr); SvfState s1[4], s2[4];
    for (size_t i = 0; i < N; i++) {
        double w = nd(rng); b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520; b3 = 0.86650 * b3 + w * 0.3104856;
        b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980; double v = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362) * 0.02; b6 = w * 0.115926;
        for (int k = 0; k < 4; k++) v = tick(hp.st[k], s1[k], v); for (int k = 0; k < 4; k++) v = tick(lp.st[k], s2[k], v);
        pink.L[i] = pink.R[i] = (float)v;
    }
    size_t from = (size_t)(2 * sr), n = N - from; double rin = rms(pink.L, from, n);
    struct C { const char *name; std::vector<BandSet> b; };
    std::vector<C> cs = {{"low shelf 100 Hz +6", {B(LowShelf, 100, 6)}}, {"high shelf 5 kHz -6", {B(HighShelf, 5000, -6)}}, {"bell 1 kHz +4 Q1", {B(Bell, 1000, 4, 1.0)}},
                         {"KICK KNOCK starting point", std::vector<BandSet>(kStarts[2].bands, kStarts[2].bands + kStarts[2].n)}, {"VOCAL AIR starting point", std::vector<BandSet>(kStarts[4].bands, kStarts[4].bands + kStarts[4].n)}};
    for (auto &c : cs) {
        Settings s; for (size_t i = 0; i < c.b.size(); i++) s.band[i] = c.b[i]; s.autoLevel = true;
        Engine e; e.prepare(sr, false); e.set(s); e.snap(); Sig out = run(e, pink); double d = db(rms(out.L, from, n) / rin);
        char w[160]; snprintf(w, sizeof w, "%-28s out vs in within 0.5 dB", c.name); check(std::fabs(d) < 0.5, w, d);
        if (&c == &cs[0]) { s.autoLevel = false; Engine o; o.prepare(sr, false); o.set(s); o.snap(); Sig oo = run(o, pink); double d2 = db(rms(oo.L, from, n) / rin);
            check(d2 > 1.5, "CONTROL: the same shelf with Auto level off is louder (dB)", d2); }
    }
}

// ---- 8. colour
static void testColour(double sr) {
    printf("\n[colour] off is the input; on adds low harmonics; at twice the rate it makes no aliasing\n");
    {   std::mt19937 rng(5); std::uniform_real_distribution<float> u(-0.9f, 0.9f); Sig in((size_t)sr); for (size_t i = 0; i < in.size(); i++) { in.L[i] = u(rng); in.R[i] = u(rng); }
        Engine e; e.prepare(sr, false); e.snap(); Sig out = run(e, in); double worst = 0;
        for (size_t i = 0; i < in.size(); i++) worst = std::max({worst, (double)std::fabs(out.L[i] - in.L[i]), (double)std::fabs(out.R[i] - in.R[i])});
        check(worst < 2e-7, "nothing on (no bands, colour 0): out = in, to the float's last bit or so (worst sample off)", worst); }
    auto harm = [&](double c, double f, double amp, double at, bool os) {
        Settings s; s.colour = c; Engine e; e.prepare(sr, false); e.colourOversample = os; e.set(s); e.snap();
        Sig out = run(e, sine(f, amp, 1.0, sr)); size_t n = (size_t)(0.5 * sr); return db(amplAt(out.L, out.size() - n, n, at, sr) / amp);
    };
    double h2 = harm(0.5, 100, 0.5, 200, true), h3 = harm(0.5, 100, 0.5, 300, true);
    check(h2 > -60 && h2 < -20 && h3 > -60 && h3 < -15, "colour 50% on a 100 Hz tone at -6 dBFS: 2nd and 3rd harmonics between -60 and -15 dB (3rd)", h3);
    printf("        (2nd harmonic %.1f dB, 3rd %.1f dB under the tone)\n", h2, h3);
    double alias = harm(1.0, 15000, 0.7, sr - 45000, true), aliasCtl = harm(1.0, 15000, 0.7, sr - 45000, false);
    char w[160]; snprintf(w, sizeof w, "colour 100%% on a 15 kHz tone: its 3rd harmonic's mirror at %.0f Hz is under -90 dB", sr - 45000); check(alias < -90, w, alias);
    snprintf(w, sizeof w, "CONTROL: without twice-the-rate it is over -70 dB there"); check(aliasCtl > -70, w, aliasCtl);
    double top = harm(0.01, 18000, 0.1, 18000, true);
    printf("        (colour's own top end: an 18 kHz tone comes out %.2f dB)\n", top);
}

// ---- 9. the board and the 808 / kick helper
static void testBoard() {
    printf("\n[instances see each other] two Frost EQs on the shared board, and where a kick and an 808 fight\n");
    float kick[kBins], eight[kBins], hats[kBins];
    for (int i = 0; i < kBins; i++) {
        double f = binFreq(i), lf = std::log2(f);
        kick[i] = (float)(-12 - 60 * std::pow(lf - std::log2(58), 2) / 4 + (f > 2000 ? 10 : 0) - 20);
        eight[i] = (float)(-8 - 60 * std::pow(lf - std::log2(50), 2) / 3);
        hats[i] = (float)(f > 5000 ? -20 : -90);
    }
    Board a(0xA11CE01ull), b(0xB0B0002ull);
    a.publish(1, "KICK", kick); b.publish(2, "808", eight);
    Peer p[32]; int na = a.peers(p, 32), seen = 0, self = 0;
    for (int i = 0; i < na; i++) { if (p[i].id == b.myId() && std::string(p[i].name) == "808" && p[i].label == 2) seen++; if (p[i].id == a.myId()) self++; }
    check(seen == 1, "the kick's Frost EQ sees the 808's (name, label, spectrum)");
    check(self == 0, "CONTROL: it does not list itself");
    b.leave(); na = a.peers(p, 32); seen = 0; for (int i = 0; i < na; i++) if (p[i].id == b.myId()) seen++;
    check(seen == 0, "when the 808's Frost EQ goes away, it is gone from the board");
    Clash c = findClash(eight, kick);
    check(c.found && c.centre > 45 && c.centre < 65, "kick (58 Hz) against 808 (50 Hz): the fight is found between them (Hz)", c.centre);
    BandSet cut = carveBand(c);
    printf("        (zone %.0f-%.0f Hz; the carve: a bell at %.0f Hz, %.1f dB, Q %.2f)\n", c.lo, c.hi, cut.freq, cut.gain, cut.q);
    Clash n = findClash(eight, hats);
    check(!n.found, "CONTROL: an 808 against hi-hats (no low end): no fight found");
}

// ---- 10. the whole thing, everything on, for numbers on the audio thread
static void testLoad(double sr) {
    printf("\n[load] 24 bands, half of them dynamic, mid/side, colour, a held solo: time on this Mac's CPU per 512 samples\n");
    Settings s; for (int b = 0; b < kMaxBands; b++) { s.band[b] = B(b % 6, 40 * std::pow(1.3, b), (b % 3) - 1.0, 1.2, 2, b % 3, b % 2 == 0, -30, -4); } s.colour = 0.4;
    Engine e; e.prepare(sr, false); e.set(s); e.snap(); Audition a; a.mode = 1; a.band = 7; e.shared.hold(a);
    Sig in = sine(220, 0.3, 4.0, sr); Sig out(in.size());
    auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i + 512 <= in.size(); i += 512) e.process(&in.L[i], &in.R[i], &out.L[i], &out.R[i], 512);
    double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / (in.size() / 512);
    bool finite = true; for (float v : out.L) if (!std::isfinite(v)) finite = false;
    check(finite, "everything on: no broken numbers in the output");
    printf("        %.1f us per 512 samples (a 512-sample buffer lasts %.0f us): %.1f%% of one core\n", us, 512e6 / sr, 100 * us / (512e6 / sr));
    s.clean = true; Engine c; c.prepare(sr, true); c.set(s); c.snap();
    auto t1 = std::chrono::steady_clock::now();
    for (size_t i = 0; i + 512 <= in.size(); i += 512) { if (i % (512 * 8) == 0) { s.band[3].gain = (i / 4096) % 2 ? 3 : -3; c.set(s); } c.process(&in.L[i], &in.R[i], &out.L[i], &out.R[i], 512); }
    us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t1).count() / (in.size() / 512);
    printf("        clean master mode, a knob moving all the time (helper thread rebuilding): %.1f us per 512 samples\n", us);
}

// ---- renders
static void writeWav(const std::string &path, const Sig &s, double sr) {
    FILE *f = fopen(path.c_str(), "wb"); if (!f) { perror(path.c_str()); return; }
    uint32_t n = (uint32_t)s.size(), bytes = n * 8, rate = (uint32_t)sr, br = rate * 8; uint16_t fmt = 3, ch = 2, ba = 8, bits = 32; uint32_t sz = 36 + bytes, fl = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&sz, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fl, 4, 1, f); fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (uint32_t i = 0; i < n; i++) { fwrite(&s.L[i], 4, 1, f); fwrite(&s.R[i], 4, 1, f); }
    fclose(f);
}
static Sig beat(double sr, double secs) {      // a made-up beat: kick, an 808 gliding, a hat, a clap (no real song)
    Sig s((size_t)(secs * sr)); std::mt19937 rng(9); std::uniform_real_distribution<float> u(-1, 1);
    double beatLen = 60.0 / 140, ph = 0;
    for (size_t i = 0; i < s.size(); i++) {
        double t = i / sr, inBar = std::fmod(t, beatLen * 4), b = std::fmod(t, beatLen), v = 0;
        double tk = std::fmod(t, beatLen * 2); v += 0.6 * std::sin(2 * M_PI * (55 * tk + 120 * (1 - std::exp(-tk * 30)) / 30)) * std::exp(-tk * 9);
        double f808 = inBar < beatLen * 2 ? 49 : 49 * std::pow(2, -2 / 12.0) + 10 * std::exp(-(inBar - beatLen * 2) * 8); ph += 2 * M_PI * f808 / sr;
        v += 0.45 * std::tanh(1.6 * std::sin(ph)) * std::exp(-std::fmod(inBar, beatLen * 2) * 0.8);
        double th = std::fmod(t, beatLen / 2); v += 0.08 * u(rng) * std::exp(-th * 60) * (th < 0.05);
        double tc = std::fmod(t + beatLen, beatLen * 2); v += 0.25 * u(rng) * std::exp(-tc * 25) * (tc < 0.2);
        s.L[i] = s.R[i] = (float)v; (void)b;
    }
    return s;
}
static int render(const std::string &dir) {
    double sr = 48000; Sig dry = beat(sr, 8); writeWav(dir + "/beat-dry.wav", dry, sr);
    for (int p = 1; p < kNumStarts; p++) {
        Settings s; for (int i = 0; i < kStarts[p].n; i++) s.band[i] = kStarts[p].bands[i];
        Engine e; e.prepare(sr, false); e.set(s); e.snap(); Sig out = run(e, dry);
        std::string name = kStarts[p].name; for (char &c : name) c = c == ' ' ? '-' : (char)std::tolower(c);
        writeWav(dir + "/beat-" + name + ".wav", out, sr); printf("wrote %s/beat-%s.wav\n", dir.c_str(), name.c_str());
    }
    { Settings s; s.colour = 0.6; Engine e; e.prepare(sr, false); e.set(s); e.snap(); writeWav(dir + "/beat-colour-60.wav", run(e, dry), sr); }
    { Settings s; s.band[0] = B(Bell, 50, 0, 2); Engine e; e.prepare(sr, false); e.set(s); e.snap(); Audition a; a.mode = 2; a.freq = 50; a.q = 2; e.shared.hold(a);
      Sig out(dry.size()); for (size_t i = 0; i < dry.size(); i += 256) { a.freq = 40 * std::pow(250.0, (double)i / dry.size()); e.shared.hold(a); int n = (int)std::min<size_t>(256, dry.size() - i); e.process(&dry.L[i], &dry.R[i], &out.L[i], &out.R[i], n); }
      writeWav(dir + "/beat-searchlight-sweep.wav", out, sr); }
    printf("wrote %s/beat-dry.wav, beat-colour-60.wav, beat-searchlight-sweep.wav (nobody has listened to them)\n", dir.c_str());
    return 0;
}

// ---- the new look's parts: trims, dry / wet, power, meters, tracking the note, the outside side chain, attack / release
static double toneDb(const Settings &s, double f, double amp, double sr, Engine **keep = nullptr) {
    Engine *e = new Engine; e->prepare(sr, false); e->set(s); e->snap();
    Sig in = sine(f, amp, 0.6, sr), out = run(*e, in); size_t n = (size_t)(0.2 * sr);
    double r = db(amplAt(out.L, out.size() - n, n, f, sr) / amp);
    if (keep) *keep = e; else delete e;
    return r;
}
static void testTrimMixPower(double sr) {
    printf("\n[trims, dry / wet, power, meters] a 1 kHz tone\n");
    { Settings s; s.inDb = 6; double d = toneDb(s, 1000, 0.1, sr); check(std::fabs(d - 6) < 0.05, "input trim +6 dB: the tone comes out 6 dB louder", d); }
    { Settings s; double d = toneDb(s, 1000, 0.1, sr); check(std::fabs(d) < 0.05, "CONTROL: trims at 0: the tone comes out as it went in (dB)", d); }
    { Settings s; s.outDb = -6; double d = toneDb(s, 1000, 0.1, sr); check(std::fabs(d + 6) < 0.05, "output -6 dB: the tone comes out 6 dB quieter", d); }
    Settings cut; cut.band[0] = B(Bell, 1000, -12, 1.0);
    { Settings s = cut; s.mix = 1; double d = toneDb(s, 1000, 0.1, sr); check(std::fabs(d + 12) < 0.05, "dry/wet all wet: the -12 dB bell cuts 12 dB", d); }
    { Settings s = cut; s.mix = 0; double d = toneDb(s, 1000, 0.1, sr); check(std::fabs(d) < 0.05, "dry/wet all dry: the bell is not heard (dB)", d); }
    { Settings s = cut; s.mix = 0.5; double d = toneDb(s, 1000, 0.1, sr), want = db(0.5 + 0.5 * std::pow(10, -12 / 20.0));
      check(std::fabs(d - want) < 0.1, "dry/wet half: half the input plus half the cut sound (dB)", d); }
    { Settings s = cut; s.inDb = 6; s.outDb = -9; s.power = false; double d = toneDb(s, 1000, 0.1, sr);
      check(std::fabs(d) < 0.05, "power off: the bell, both trims and the output knob all go, the sound passes as it came (dB)", d); }
    { Settings s = cut; s.inDb = 6; s.outDb = -9; double d = toneDb(s, 1000, 0.1, sr);
      check(std::fabs(d + 15) < 0.1, "CONTROL: the same settings with power on: +6 -12 -9 = -15 dB", d); }
    { Settings s = cut; s.mix = 0; Engine *e; toneDb(s, 1000, 0.1, sr, &e); Sig in = sine(1000, 0.1, 0.5, sr), out = run(*e, in); size_t n = 4800, worst = 0; double w = 0;
      for (size_t i = out.size() - n; i < out.size(); i++) w = std::max(w, (double)std::fabs(out.L[i] - in.L[i])); (void)worst;
      check(w < 1e-5, "all dry: the dry is the input sample for sample, not late (worst sample off)", w); delete e; }
    { Settings s = cut; Engine *e; toneDb(s, 1000, 0.5, sr, &e); e->shared.inPk[0].store(0); e->shared.outPk[0].store(0); run(*e, sine(1000, 0.5, 0.3, sr));   // the window reads and clears the meters, like this
      double ip = e->shared.inPk[0].load(), op = e->shared.outPk[0].load();
      check(std::fabs(ip - 0.5) < 0.005, "the input meter reads the input's peak, 0.5", ip);
      check(std::fabs(op - 0.5 * std::pow(10, -12 / 20.0)) < 0.01, "the output meter reads the cut peak, 0.126", op); delete e; }
}
static void testTrack(double sr) {
    printf("\n[track the note] a bell that follows the singer's note\n");
    auto harm = [&](double f0, double secs) { Sig s((size_t)(secs * sr)); for (size_t i = 0; i < s.size(); i++) { double t = i / sr; float v = (float)(0.3 * std::sin(2 * M_PI * f0 * t) + 0.15 * std::sin(2 * M_PI * 2 * f0 * t)); s.L[i] = s.R[i] = v; } return s; };
    auto levels = [&](bool track, double mul, double &fund, double &h2, double *hz = nullptr) {
        Settings s; s.band[0] = B(Bell, 3000, -12, 4); s.band[0].track = track; s.band[0].trackMul = mul;
        Engine e; e.prepare(sr, false); e.set(s); e.snap(); Sig in = harm(220, 1.0), out = run(e, in); size_t n = (size_t)(0.3 * sr);
        fund = db(amplAt(out.L, out.size() - n, n, 220, sr) / 0.3); h2 = db(amplAt(out.L, out.size() - n, n, 440, sr) / 0.15);
        if (hz) *hz = e.shared.pitchHz.load();
    };
    double f, h, hz; levels(true, 1, f, h, &hz);
    check(std::fabs(hz - 220) < 2, "it hears the note: 220 Hz (Hz read)", hz);
    check(std::fabs(f + 12) < 0.5 && h > -2, "TRACK x1, bell set at 3 kHz: the 220 Hz note is cut 12 dB, its 440 Hz octave is left", f);
    levels(true, 2, f, h); check(std::fabs(h + 12) < 0.5 && f > -2, "TRACK x2: the octave (440 Hz) is cut 12 dB, the note is left", h);
    levels(false, 1, f, h); check(std::fabs(f) < 0.3 && std::fabs(h) < 0.3, "CONTROL: TRACK off: the bell stays at 3 kHz, neither is cut (worst dB)", std::max(std::fabs(f), std::fabs(h)));
    // a sliding note: the bell keeps up
    { Settings s; s.band[0] = B(Bell, 3000, -12, 4); s.band[0].track = true; Engine e; e.prepare(sr, false); e.set(s); e.snap();
      Sig in((size_t)(1.5 * sr)); double ph = 0; for (size_t i = 0; i < in.size(); i++) { double t = i / sr, fr = t < 0.5 ? 200 : 200 * std::pow(1.5, std::min(1.0, (t - 0.5) / 0.5)); ph += 2 * M_PI * fr / sr; in.L[i] = in.R[i] = (float)(0.3 * std::sin(ph)); }
      run(e, in); double th = e.shared.trackHz[0].load(); check(std::fabs(th - 300) < 4, "a note sliding 200 -> 300 Hz: the bell ends on 300 Hz (Hz)", th); }
    { Settings s; s.band[0] = B(Bell, 3000, -12, 4); s.band[0].track = true; Engine e; e.prepare(sr, false); e.set(s); e.snap();
      Sig in((size_t)(0.5 * sr)); std::mt19937 rng(3); std::uniform_real_distribution<float> u(-0.3f, 0.3f); for (size_t i = 0; i < in.size(); i++) in.L[i] = in.R[i] = u(rng);
      run(e, in); double th = e.shared.trackHz[0].load(); check(std::fabs(th - 3000) < 30, "noise (no note): the bell stays where its knob is, 3 kHz (Hz)", th); }
}
static void testSideAndTimes(double sr) {
    printf("\n[outside side chain, attack / release] a dynamic bell at 1 kHz, threshold -30, range -9\n");
    auto with = [&](bool ext, bool feed) {
        Settings s; s.band[0] = B(Bell, 1000, 0, 1.5); s.band[0].dyn = true; s.band[0].thr = -30; s.band[0].range = -9; s.band[0].sideExt = ext;
        Engine e; e.prepare(sr, false); e.set(s); e.snap();
        Sig in = sine(1000, 0.003, 1.0, sr), sc = sine(1000, 0.5, 1.0, sr), out(in.size());
        for (size_t i = 0; i < in.size(); i += 512) { int n = (int)std::min<size_t>(512, in.size() - i); e.process(&in.L[i], &in.R[i], &out.L[i], &out.R[i], n, feed ? &sc.L[i] : nullptr, feed ? &sc.R[i] : nullptr); }
        size_t n = (size_t)(0.2 * sr); return db(amplAt(out.L, out.size() - n, n, 1000, sr) / 0.003);
    };
    double a = with(true, true), b = with(false, true), c = with(true, false);
    check(std::fabs(a + 9) < 0.3, "EXTERNAL: a quiet tone, a loud kick in the side chain: the band cuts the full -9 dB", a);
    check(std::fabs(b) < 0.3, "CONTROL: INTERNAL with the same side chain: the quiet tone is left alone (dB)", b);
    check(std::fabs(c) < 0.3, "EXTERNAL with nothing plugged in: it listens to its own input, left alone (dB)", c);
    auto timed = [&](double att, double rel, double &early, double &after) {
        Settings s; s.band[0] = B(Bell, 1000, 0, 1.5); s.band[0].dyn = true; s.band[0].thr = -15; s.band[0].range = -9; s.band[0].att = att; s.band[0].rel = rel;
        Engine e; e.prepare(sr, false); e.set(s); e.snap();
        Sig on = sine(1000, 0.5, 0.6, sr), off(size_t(0.3 * sr)); Sig o1(512);
        run(e, Sig((size_t)(0.1 * sr)));
        Sig first(on.size()); size_t k = (size_t)(0.012 * sr); k -= k % 512;
        for (size_t i = 0; i < on.size(); i += 512) { e.process(&on.L[i], &on.R[i], &first.L[i], &first.R[i], 512); if (i + 512 == k) early = e.shared.dynDb[0].load(); }
        run(e, off); after = e.shared.dynDb[0].load(); (void)o1;
    };
    double e1, a1, e2, a2; timed(1, 30, e1, a1); timed(200, 2000, e2, a2);
    check(e1 < -4 && e2 > -1, "6 dB over a -15 threshold: attack 1 ms cuts 4.5 dB within 11 ms; attack 200 ms has not started (fast, slow dB)", e2 - e1);
    check(a1 > -0.5 && a2 < -3, "release 30 ms lets go within 300 ms; release 2000 ms still holds (fast, slow dB)", a1 - a2);
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "render") return render(argc > 2 ? argv[2] : "renders");
    testResponse(48000); testResponse(44100);
    testZipper(48000);
    testSolo(48000); testDynamic(48000); testMidSide(48000);
    testClean(48000); testClean(96000);
    testAutoLevel(48000); testColour(48000); testBoard(); testLoad(48000);
    testTrimMixPower(48000); testTrack(48000); testSideAndTimes(48000);
    printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
