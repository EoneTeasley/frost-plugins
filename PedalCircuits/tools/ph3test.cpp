// ph3test: the BOSS PH-3 Phase Shifter (src/ph3.hpp) against published facts, phaser theory and its own stated
// model numbers, each with a control that proves the check can go red. Nothing is played.
//   ph3test test                                         all checks; exit 1 on any FAIL
//   ph3test render in.wav out.wav [mode=0 rate=30 depth=100 res=30]   files only
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/ph3test.cpp -o ph3test
#include "ph3.hpp"
#include "audio.hpp"
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <vector>

using namespace ph3;
using cd = std::complex<double>;

static int fails = 0, controls = 0, controlFails = 0;
static bool near(double got, double want, double tolRel) { return std::fabs(got - want) <= tolRel * std::max(1e-12, std::fabs(want)); }
static void check(const char *what, double got, double want, double tolRel) {
    bool ok = near(got, want, tolRel); if (!ok) fails++;
    printf("  %-66s got %10.5g  want %10.5g  %s\n", what, got, want, ok ? "ok" : "FAIL");
}
static void checkTrue(const char *what, bool ok, double shown) {
    if (!ok) fails++;
    printf("  %-66s %10.5g             %s\n", what, shown, ok ? "ok" : "FAIL");
}
// a control: the same comparison fed a wrong answer MUST fail, or the check above it proves nothing
static void control(const char *what, bool checkWouldPass) {
    controls++; if (checkWouldPass) controlFails++;
    printf("  CONTROL %-58s %s\n", what, checkWouldPass ? "DID NOT GO RED (broken check)" : "goes red, as it must");
}

static const double FS = 48000;

static Engine make(int mode, double rate, double depth, double res) {
    Engine e; e.set(kMode, mode); e.set(kRate, rate); e.set(kDepth, depth); e.set(kRes, res);
    e.prepare(FS, 208);              // reset after set(): the knob smoothers start AT the knobs
    return e;
}
static std::vector<double> impulse(Engine &e, int n) {
    std::vector<float> b(n, 0.f); b[0] = 1.f; e.process(b.data(), b.data(), n);
    return std::vector<double>(b.begin(), b.end());
}
static std::vector<double> logFreqs(double f0, double f1, int n) {
    std::vector<double> f(n); for (int i = 0; i < n; i++) f[i] = f0 * std::pow(f1 / f0, (double)i / (n - 1)); return f;
}
static std::vector<double> magDb(const std::vector<double> &h, const std::vector<double> &f) {
    std::vector<double> m(f.size());
    for (size_t j = 0; j < f.size(); j++) {
        cd s = 0, w = std::polar(1.0, -2 * M_PI * f[j] / FS), z = 1;
        for (double v : h) { s += v * z; z *= w; }
        m[j] = 20 * std::log10(std::abs(s) + 1e-15);
    }
    return m;
}
// notches = local minima at least 20 dB under the response's peak
static std::vector<double> notches(const std::vector<double> &db, const std::vector<double> &f) {
    double top = *std::max_element(db.begin(), db.end());
    std::vector<double> out;
    for (size_t j = 1; j + 1 < db.size(); j++)
        if (db[j] < db[j - 1] && db[j] <= db[j + 1] && db[j] < top - 20) out.push_back(f[j]);
    return out;
}
// where theory puts notch m of an N-stage bilinear all-pass chain with its 90-degree point at fc, mixed 1:1 dry
static double notchHz(double fc, int N, int m) {
    double t = std::tan(M_PI * fc / FS) * std::tan((2 * m + 1) * M_PI / (2 * N));
    return std::atan(t) * FS / M_PI;
}
// the modelled numbers typed again HERE, so a slip in the engine's own mapping functions cannot grade itself
static double wantRate(double knob) { return 0.1 * std::pow(100.0, knob / 100.0); }      // 0.1 .. 10 Hz
static double wantHz(double pos) { return 80.0 * std::pow(40.0, pos); }                  // 80 Hz .. 3.2 kHz
static double posOf(double hz) { return std::log(hz / kSweepLoHz) / std::log(kSweepHiHz / kSweepLoHz); }

static void testNotches() {
    printf("\n== notches per mode (Depth 0, Res 0: the sweep parked at its centre) ==\n");
    auto f = logFreqs(20, 20000, 8000);
    // controls on the counter itself: a flat response has none, an independent 6-stage formula has 3
    {
        std::vector<double> flat(f.size(), 0.0);
        checkTrue("counter control: a flat response has 0 notches", notches(flat, f).empty(), (double)notches(flat, f).size());
        std::vector<double> ref(f.size());
        double t0 = std::tan(M_PI * 506.0 / FS);
        for (size_t j = 0; j < f.size(); j++) {
            double ph = -2 * std::atan(std::tan(M_PI * f[j] / FS) / t0);          // one stage's phase
            ref[j] = 20 * std::log10(std::abs(0.5 * (1.0 + std::polar(1.0, 6 * ph))) + 1e-15);
        }
        checkTrue("counter control: a 6-stage reference formula has 3 notches", notches(ref, f).size() == 3, (double)notches(ref, f).size());
    }
    // the published counts, typed here from boss.info -- never read from the engine's own table (that would grade
    // the engine against itself: a 6-stage "4 Stage" passed that way, 2026-11-22)
    static const int kPublished[4] = {4, 8, 10, 12};
    for (int m = Stage4; m <= Stage12; m++) {
        Engine e = make(m, 30, 0, 0);
        auto h = impulse(e, 16384);
        double fc = e.stageHz(0);
        auto db = magDb(h, f); auto nz = notches(db, f);
        int N = kPublished[m];
        char what[96];
        snprintf(what, sizeof what, "%s: notch count = stages / 2 (boss.info: %d stages)", kModeNames[m], N);
        check(what, (double)nz.size(), N / 2.0, 0);
        if (m == Stage4) control("4 Stage notch count compared with 3 (a 6-stage answer)", near((double)nz.size(), 3, 0));
        for (size_t k = 0; k < nz.size() && (int)k < N / 2; k++) {
            snprintf(what, sizeof what, "  %s notch %zu at the theory's frequency (Hz)", kModeNames[m], k + 1);
            check(what, nz[k], notchHz(fc, N, (int)k), 0.003);
        }
        double deepest = -1e9; for (double fn : nz) { size_t j = std::lower_bound(f.begin(), f.end(), fn) - f.begin(); deepest = std::max(deepest, db[j]); }
        snprintf(what, sizeof what, "  %s every notch at least 40 dB deep (shallowest, dB)", kModeNames[m]);
        checkTrue(what, deepest < -40, deepest);
        double top = *std::max_element(db.begin(), db.end());
        snprintf(what, sizeof what, "  %s peaks between notches at unity (-20 dBu in = out), dB", kModeNames[m]);
        checkTrue(what, std::fabs(top) < 0.05, top);
    }
}

static void testSweep() {
    printf("\n== sweep range (modelled: %.0f Hz .. %.0f Hz at full Depth) ==\n", kSweepLoHz, kSweepHiHz);
    for (double depth : {100.0, 50.0}) {
        Engine e = make(Stage4, 50, depth, 0);
        double lo = 1e9, hi = 0; std::vector<float> b(208, 0.f);
        for (int blk = 0; blk < (int)(3 * FS / 208); blk++) { e.process(b.data(), b.data(), 208); lo = std::min(lo, e.stageHz(0)); hi = std::max(hi, e.stageHz(0)); }
        double wantLo = wantHz(0.5 - 0.5 * depth / 100), wantHi = wantHz(0.5 + 0.5 * depth / 100);
        char what[96];
        snprintf(what, sizeof what, "Depth %.0f: lowest 90-degree point (Hz)", depth); check(what, lo, wantLo, 0.002);
        snprintf(what, sizeof what, "Depth %.0f: highest 90-degree point (Hz)", depth); check(what, hi, wantHi, 0.002);
        if (depth == 100) control("Depth 100 top compared with Depth 50's top", near(hi, wantHz(0.75), 0.002));
    }
    // the notch the ear hears: 12 Stage at full depth moves its lowest notch from ~f(80) to ~f(3200)
    printf("  12 Stage notch span at full Depth: lowest notch %.1f Hz .. %.1f Hz, highest %.0f Hz .. %.0f Hz\n",
           notchHz(kSweepLoHz, 12, 0), notchHz(kSweepHiHz, 12, 0), notchHz(kSweepLoHz, 12, 5), notchHz(kSweepHiHz, 12, 5));
}

// RATE, read off the OUTPUT AUDIO: a steady 1 kHz sine through 4 Stage dips each time a notch passes it; the
// dips repeat once per LFO cycle. Envelope -> autocorrelation -> the first lag that repeats as well as any.
static double measuredRateHz(double knob) {
    double want = rateHz(knob), secs = std::max(4.0, 3.2 / want);
    Engine e = make(Stage4, knob, 100, 0);
    int n = (int)(secs * FS), dec = 48; std::vector<double> env; env.reserve(n / dec + 1);
    double ph = 0, lp = 0, a = 1 - std::exp(-2 * M_PI * 30 / FS);
    std::vector<float> b(208);
    for (int i = 0; i < n;) {
        int m = std::min(208, n - i);
        for (int j = 0; j < m; j++) { b[j] = (float)(0.25 * std::sin(ph)); ph += 2 * M_PI * 1000 / FS; }
        e.process(b.data(), b.data(), m);
        for (int j = 0; j < m; j++, i++) { lp += a * (std::fabs(b[j]) - lp); if (i % dec == 0) env.push_back(lp); }
    }
    size_t skip = env.size() / 10; std::vector<double> x(env.begin() + skip, env.end());
    double mu = 0; for (double v : x) mu += v; mu /= x.size(); for (double &v : x) v -= mu;
    double fsE = FS / dec; size_t maxLag = x.size() / 2;
    std::vector<double> r(maxLag, 0);
    for (size_t L = 0; L < maxLag; L++) { double s = 0, s0 = 0; for (size_t i = 0; i + L < x.size(); i++) { s += x[i] * x[i + L]; s0 += x[i] * x[i]; } r[L] = s / s0; }
    size_t L0 = 1; while (L0 < maxLag && r[L0] > 0) L0++;                  // past the zero-lag lobe
    double best = 0; for (size_t L = L0; L < maxLag; L++) best = std::max(best, r[L]);
    size_t Lp = L0; while (Lp < maxLag && r[Lp] < 0.95 * best) Lp++;
    while (Lp + 1 < maxLag && r[Lp + 1] > r[Lp]) Lp++;                      // climb to that peak
    double y0 = r[Lp - 1], y1 = r[Lp], y2 = r[Lp + 1], d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2);
    return fsE / (Lp + d);
}
static void testRate() {
    printf("\n== rate range (modelled: %.1f Hz .. %.0f Hz, exponential), measured from the output audio ==\n", kRateLoHz, kRateHiHz);
    for (double knob : {0.0, 50.0, 100.0}) {
        char what[96]; snprintf(what, sizeof what, "Rate %3.0f: sweep cycles per second, from the audio", knob);
        double got = measuredRateHz(knob);
        check(what, got, wantRate(knob), 0.02);
        if (knob == 50) control("Rate 50 compared with Rate 100's 10 Hz", near(got, wantRate(100), 0.02));
    }
}

static void testBarberPole() {
    for (int m : {Rise, Fall}) {
        printf("\n== %s (modelled barber pole: 3 chains, a third of a cycle apart) ==\n", kModeNames[m]);
        Engine e = make(m, 50, 100, 30);
        std::vector<float> b(1, 0.f);
        double prev[kVoices], sumErr = 0, wAtJump = 0, lo = 1e9, hi = 0; int jumps = 0, wrongWay = 0;
        e.process(b.data(), b.data(), 1);
        for (int k = 0; k < kVoices; k++) prev[k] = e.stageHz(k);
        for (int i = 0; i < (int)(2.5 * FS); i++) {
            e.process(b.data(), b.data(), 1);
            double s = 0;
            for (int k = 0; k < kVoices; k++) {
                double hz = e.stageHz(k), w = e.weight(k); s += w;
                lo = std::min(lo, hz); hi = std::max(hi, hz);
                double step = posOf(hz) - posOf(prev[k]);
                bool up = m == Rise;
                if (std::fabs(step) > 0.5) { jumps++; wAtJump = std::max(wAtJump, w); }       // the wrap back
                else if (up ? step < 0 : step > 0) wrongWay++;
                prev[k] = hz;
            }
            sumErr = std::max(sumErr, std::fabs(s - 1));
        }
        checkTrue(m == Rise ? "every chain only ever moves UP between wraps (wrong-way samples)" : "every chain only ever moves DOWN between wraps (wrong-way samples)", wrongWay == 0, wrongWay);
        check("wraps in 2.5 s at 1 Hz, 3 chains (expect 2 or 3 each)", jumps, 7.5, 0.2);
        checkTrue("a chain is silent when it wraps (largest weight at a wrap)", wAtJump < 1e-3, wAtJump);
        checkTrue("chain weights always sum to 1 (largest error)", sumErr < 1e-9, sumErr);
        check("covers the whole range: lowest (Hz)", lo, wantHz(0), 0.002);
        check("covers the whole range: highest (Hz)", hi, wantHz(1), 0.002);
        if (m == Rise) control("Rise wrong-way count compared with 5 (a sweep that turns back)", near(wrongWay, 5, 0));
    }
}

static void testStep() {
    printf("\n== Step (modelled: random jumps, %.0f per LFO cycle, %.0f ms slew) ==\n", kStepsPerCycle, kStepSlewSec * 1000);
    Engine e = make(Step, 50, 100, 30);                 // 1 Hz -> 4 jumps a second
    std::vector<float> b(1, 0.f);
    e.process(b.data(), b.data(), 1);
    double prev = posOf(e.stageHz(0)), maxStep = 0; int moves = 0, turns = 0, lastDir = 0; bool moving = false;
    std::vector<double> plateaus;
    for (int i = 0; i < (int)(10 * FS); i++) {
        e.process(b.data(), b.data(), 1);
        double p = posOf(e.stageHz(0)), d = p - prev; prev = p;
        maxStep = std::max(maxStep, std::fabs(d));
        if (std::fabs(d) > 1e-4) {
            if (!moving) { moves++; int dir = d > 0 ? 1 : -1; if (lastDir && dir != lastDir) turns++; lastDir = dir; plateaus.push_back(p); }
            moving = true;
        } else moving = false;
    }
    check("jumps in 10 s at Rate 50 (1 Hz x 4)", moves, 40, 0.05);
    checkTrue("jumps are not a sweep: direction turns (of ~40)", turns >= 10, turns);
    double slewMax = 1 - std::exp(-1.0 / (kStepSlewSec * FS));
    checkTrue("no jump lands in one sample: largest per-sample move (of the range)", maxStep <= slewMax * 1.0001, maxStep);
    control("Step jump count compared with 20 (2 per cycle)", near(moves, 20, 0.05));
}

static void testResonance() {
    printf("\n== Res (modelled feedback 0 .. %.1f) ==\n", kResMax);
    auto f = logFreqs(20, 20000, 4000);
    for (int m : {Stage4, Stage12}) {
        Engine e0 = make(m, 30, 0, 0), e1 = make(m, 30, 0, 100);
        auto h0 = impulse(e0, 16384), h1 = impulse(e1, (int)FS);
        auto d0 = magDb(h0, f), d1 = magDb(std::vector<double>(h1.begin(), h1.begin() + 16384), f);
        double p0 = *std::max_element(d0.begin(), d0.end()), p1 = *std::max_element(d1.begin(), d1.end());
        auto energy = [&](size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += h1[i] * h1[i]; return s; };
        double total = energy(0, h1.size()), afterTail = energy((size_t)(e1.tail() * FS), h1.size());
        double early = energy(4800, 7200), late = energy(45600, 48000);
        char what[96];
        snprintf(what, sizeof what, "%s Res 100 raises a resonant peak (dB above Res 0)", kModeNames[m]);
        checkTrue(what, p1 - p0 > 6, p1 - p0);
        snprintf(what, sizeof what, "%s Res 100 decays, not rings: dB from 0.1 s to 0.95 s", kModeNames[m]);
        checkTrue(what, late < 1e-6 * early, 10 * std::log10((late + 1e-300) / early));
        snprintf(what, sizeof what, "%s Res 100 energy left after tail() = %.2f s, dB", kModeNames[m], e1.tail());
        checkTrue(what, afterTail < 1e-6 * total, 10 * std::log10((afterTail + 1e-300) / total));
    }
    // the control: the same peak check on Res 0 against itself must not report a peak
    Engine a = make(Stage4, 30, 0, 0), c = make(Stage4, 30, 0, 0);
    auto da = magDb(impulse(a, 16384), f), dc = magDb(impulse(c, 16384), f);
    control("peak check fed Res 0 against Res 0", *std::max_element(dc.begin(), dc.end()) - *std::max_element(da.begin(), da.end()) > 6);
}

static void testRealtime() {
    printf("\n== real time: FL's 208-sample buffer sliced 2..208, 60 s of guitar-level noise per mode ==\n");
    uint64_t r = 12345; auto rnd = [&] { r ^= r << 13; r ^= r >> 7; r ^= r << 17; return (r >> 11) * (1.0 / 9007199254740992.0); };
    for (int m = 0; m < kModes; m++) {
        Engine e = make(m, 60, 100, 70);
        std::vector<float> b(208); double secs = 60, worstAbs = 0; bool finite = true;
        int n = (int)(secs * FS); auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n;) {
            int len = std::min(n - i, 2 + (int)(rnd() * 207));
            for (int j = 0; j < len; j++) b[j] = (float)(0.3 * (rnd() * 2 - 1));
            if (i / 48000 % 7 == 3) e.set(kMode, (float)((m + (i / 48000)) % kModes)), e.set(kMode, (float)m);   // flick the switch
            e.process(b.data(), b.data(), len);
            for (int j = 0; j < len; j++) { finite &= std::isfinite(b[j]); worstAbs = std::max(worstAbs, (double)std::fabs(b[j])); }
            i += len;
        }
        double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / secs * 100;
        char what[96]; snprintf(what, sizeof what, "%-8s %% of one core (and finite, peak %.2f)", kModeNames[m], worstAbs);
        checkTrue(what, finite && cpu < 3.0 && worstAbs < 4, cpu);
    }
}

static int render(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "render in.wav out.wav [mode rate depth res]\n"); return 2; }
    audio::Wav w = audio::readWav(argv[2]);
    Engine e; e.set(kMode, argc > 4 ? atof(argv[4]) : 0); e.set(kRate, argc > 5 ? atof(argv[5]) : 30);
    e.set(kDepth, argc > 6 ? atof(argv[6]) : 100); e.set(kRes, argc > 7 ? atof(argv[7]) : 30);
    e.prepare(w.rate, 208);
    std::vector<float> x = w.mono;
    for (size_t i = 0; i < x.size(); i += 208) e.process(x.data() + i, x.data() + i, (int)std::min<size_t>(208, x.size() - i));
    audio::writeWav(argv[3], x, w.rate);
    printf("wrote %s (%zu samples, nothing played)\n", argv[3], x.size());
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "render") return render(argc, argv);
    printf("%s  (Frost: %s, subtype %s, %zu params)\n", kInfo.shortName, kInfo.name, kInfo.subtype, kInfo.paramCount);
    testNotches(); testSweep(); testRate(); testBarberPole(); testStep(); testResonance(); testRealtime();
    printf("\n%s: %d FAIL, %d of %d controls went red as they must\n", fails || controlFails ? "RED" : "GREEN", fails, controls - controlFails, controls);
    return fails || controlFails ? 1 : 0;
}
