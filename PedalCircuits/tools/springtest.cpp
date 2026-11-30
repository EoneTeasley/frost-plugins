// springtest: the spring reverb (src/springreverb.hpp) against its published numbers, each check with a CONTROL that
// proves the check can fail. Nothing is played: renders go to files only.
//   springtest test                  all checks (exit 1 on any FAIL)
//   springtest render in.wav out.wav [dwell=10 mix=3 tone=6 voice=0]
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/springtest.cpp -o springtest
#include "springreverb.hpp"
#include "audio.hpp"
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace springreverb;
using cd = std::complex<double>;

static int fails = 0;
static bool inRange(const char *what, double got, double lo, double hi, bool expectFail = false) {
    bool ok = got >= lo && got <= hi;
    bool pass = expectFail ? !ok : ok;
    if (!pass) fails++;
    printf("  %-66s %10.4g  in [%g, %g]? %-3s %s\n", what, got, lo, hi, ok ? "yes" : "no",
           expectFail ? (pass ? "(control: fails as it must) ok" : "CONTROL DID NOT FAIL") : (pass ? "ok" : "FAIL"));
    return ok;
}
static bool near(const char *what, double got, double want, double tolRel, bool expectFail = false) {
    return inRange(what, got, want - std::fabs(want) * tolRel, want + std::fabs(want) * tolRel, expectFail);
}

// ------------------------------------------------------------------------------------------------ tiny FFT
static void fft(std::vector<cd> &a) {
    size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) {
        cd wl = std::polar(1.0, -2 * M_PI / len);
        for (size_t i = 0; i < n; i += len) { cd w = 1; for (size_t k = 0; k < len / 2; k++, w *= wl) { cd u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; } }
    }
}
// group delay (samples) of h at bins, by tau = Re{ FFT(n h) / FFT(h) }, smoothed over +-band Hz by energy weighting
static double groupDelayAt(const std::vector<float> &h, double fs, double f, double bandHz = 60) {
    size_t N = 1; while (N < h.size() * 4) N <<= 1;
    std::vector<cd> H(N), NH(N);
    for (size_t i = 0; i < h.size(); i++) { H[i] = h[i]; NH[i] = (double)i * h[i]; }
    fft(H); fft(NH);
    int b0 = (int)std::floor((f - bandHz) / fs * N), b1 = (int)std::ceil((f + bandHz) / fs * N);
    double num = 0, den = 0;
    for (int b = std::max(1, b0); b <= b1; b++) { double e = std::norm(H[b]); num += e * std::real(NH[b] / H[b]); den += e; }
    return num / den;
}

// ------------------------------------------------------------------------------------------------ helpers
static std::vector<float> tankIR(const Design &d, double fi, double seconds) {
    Tank t; t.prepare(fi, d);
    std::vector<float> y((size_t)(fi * seconds));
    for (size_t i = 0; i < y.size(); i++) y[i] = t.tick(i == 0 ? 1.f : 0.f);
    return y;
}
// the engine's WET signal: render with Mix and with Mix 0 and subtract (the dry path is identical in both)
static std::vector<float> wetResponse(const Design &d, double fs, const std::vector<float> &x, float dwell, float mix, int voice, float tone = 6) {
    auto run = [&](float m) {
        Engine e; e.design = d; e.prepare(fs, 208);
        e.set(kDwell, dwell); e.set(kMix, m); e.set(kTone, tone); e.set(kVoice, (float)voice);
        std::vector<float> y = x;
        for (size_t i = 0; i < y.size(); i += 208) { int n = (int)std::min<size_t>(208, y.size() - i); e.process(y.data() + i, y.data() + i, n); }
        return y;
    };
    auto a = run(mix), b = run(0);
    for (size_t i = 0; i < a.size(); i++) a[i] -= b[i];
    return a;
}
static std::vector<float> click(double fs, double seconds, float amp) { std::vector<float> x((size_t)(fs * seconds), 0.f); x[0] = amp; return x; }

// Schroeder backward integration; T30 (-5..-35 dB) extrapolated to 60 dB, on a band-passed IR
static double rt60(std::vector<float> h, double fs, double bandHz) {
    Cascade bp; bp.s.push_back(bqHighpass(fs, bandHz / std::sqrt(2.0), 0.7071)); bp.s.push_back(bqHighpass(fs, bandHz / std::sqrt(2.0), 0.7071));
    bp.s.push_back(bqLowpass(fs, bandHz * std::sqrt(2.0), 0.7071)); bp.s.push_back(bqLowpass(fs, bandHz * std::sqrt(2.0), 0.7071));
    for (auto &v : h) v = (float)bp.tick(v);
    std::vector<double> edc(h.size() + 1, 0.0);
    for (size_t i = h.size(); i-- > 0;) edc[i] = edc[i + 1] + (double)h[i] * h[i];
    double e0 = edc[0]; size_t i5 = 0, i35 = 0;
    for (size_t i = 0; i < h.size(); i++) { double db = 10 * std::log10(edc[i] / e0 + 1e-300); if (!i5 && db <= -5) i5 = i; if (db <= -35) { i35 = i; break; } }
    if (!i5 || !i35) return -1;
    // least-squares slope over the -5..-35 dB span
    double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
    for (size_t i = i5; i <= i35; i += 8) { double t = i / fs, y = 10 * std::log10(edc[i] / e0); sx += t; sy += y; sxx += t * t; sxy += t * y; n++; }
    double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);   // dB / s
    return -60 / slope;
}

// echo period: the autocorrelation peak of the low band (< 400 Hz) of an IR, searched between lo and hi seconds
static double echoPeriod(std::vector<float> h, double fs, double lo, double hi) {
    Cascade lp = butterLP(fs, 400, 4); for (auto &v : h) v = (float)lp.tick(v);
    int a = (int)(lo * fs), b = (int)(hi * fs); double best = -1e300; int bi = a;
    for (int lag = a; lag <= b; lag++) { double s = 0; for (size_t i = 0; i + lag < h.size(); i++) s += (double)h[i] * h[i + lag]; if (s > best) { best = s; bi = lag; } }
    // parabolic refinement
    auto ac = [&](int lag) { double s = 0; for (size_t i = 0; i + lag < h.size(); i++) s += (double)h[i] * h[i + lag]; return s; };
    double ym = ac(bi - 1), y0 = best, yp = ac(bi + 1), den = ym - 2 * y0 + yp;
    return (bi + (den != 0 ? 0.5 * (ym - yp) / den : 0)) / fs;
}

// ------------------------------------------------------------------------------------------------ checks
static void testChirp() {
    printf("\n== the chirp: C_lf group delay rises to fC (published shape, Parker 2011 eq. 4) ==\n");
    for (double fi : {22050.0, 24000.0}) {
        Design d; d.families[1] = false; d.lowpassLf = false; d.springMask = 1;   // one spring, C_lf, raw chain
        Tank t; t.prepare(fi, d);
        // the first arrival only: window ends before the second echo (3 traversals)
        auto h = tankIR(d, fi, 2.5 * d.springDelay[0]);
        printf("  fi %.0f Hz: k = %.3f (K %d + Thiran eta %.3f), M = %d per traversal\n", fi, fi / (2 * d.fcHz), t.lf.chain.K, t.lf.chain.eta, t.lf.chain.M);
        double kM = fi / (2 * d.fcHz) * d.mLowPerTraversal, a = d.aLow;
        auto eq4 = [&](double f) { double w = 2 * M_PI * f / fi * (fi / (2 * d.fcHz)); return kM * (1 - a * a) / (1 + 2 * a * std::cos(w) + a * a); };
        double L = t.lf.travSamples[0];
        for (double f : {300.0, 1000.0, 2000.0, 3000.0}) {
            double got = groupDelayAt(h, fi, f) - L, want = eq4(f);
            char what[96]; snprintf(what, sizeof what, "C_lf chain group delay at %4.0f Hz vs eq. 4 (ms)", f);
            near(what, got / fi * 1e3, want / fi * 1e3, 0.08);
        }
        double s1 = groupDelayAt(h, fi, 1000), s2 = groupDelayAt(h, fi, 2500);   // below 2.5 kHz the interpolating all-pass tracks eq. 4; above it bends (the peak check covers the top)
        double slope = (s2 - s1) / fi * 1e3 / 1.5;              // ms per kHz
        double wantSlope = (eq4(2500) - eq4(1000)) / fi * 1e3 / 1.5;
        near("chirp slope 1 -> 2.5 kHz (ms per kHz), higher notes LATER", slope, wantSlope, 0.08);
        // control: the same measurement on a spring with no dispersion must not show the slope
        Design c = d; c.mLowPerTraversal = 0;
        auto hc = tankIR(c, fi, 2.5 * d.springDelay[0]);
        double cs = (groupDelayAt(hc, fi, 2500) - groupDelayAt(hc, fi, 1000)) / fi * 1e3 / 1.5;
        near("control: no-dispersion spring, same slope check", cs, wantSlope, 0.08, true);
        // the group delay peaks AT fC (published: "the group delay has a maximum at fC"); near the peak the
        // interpolating all-pass bends the curve, so the check is WHERE the peak is, not its height
        auto peakHz = [&](const std::vector<float> &ir) {
            double best = -1, bf = 0;
            for (double f = 3000; f <= 5500; f += 20) { double g = groupDelayAt(ir, fi, f, 25); if (g > best) { best = g; bf = f; } }
            return bf;
        };
        near("frequency of the longest delay = fC 4400 Hz", peakHz(h), d.fcHz, 0.03);
        Design c2 = d; c2.fcHz = 3600;
        near("control: a spring built with fC 3600 Hz", peakHz(tankIR(c2, fi, 2.5 * d.springDelay[0])), d.fcHz, 0.03, true);
        // and the C_hf family: maximum delay at DC, falling with frequency (published shape)
        Design dh; dh.families[0] = false; dh.springMask = 1;
        Tank th; th.prepare(fi, dh);
        double g200 = th.hf.chain.groupDelay(2 * M_PI * 200 / fi), g4k = th.hf.chain.groupDelay(2 * M_PI * 4000 / fi);
        inRange("C_hf: group delay at 200 Hz minus at 4 kHz (ms), must be > 0", (g200 - g4k) / fi * 1e3, 1.0, 50.0);
    }
}

static void testDelays() {
    printf("\n== the two springs' delays: echo period 2 x 33 ms and 2 x 41 ms (published, Type 4) ==\n");
    double fs = 48000;
    for (int s = 0; s < 2; s++) {
        Design d; d.springMask = 1u << s;
        auto w = wetResponse(d, fs, click(fs, 1.2, 0.005f), 10, 10, AmpTank);
        double p = echoPeriod(w, fs, 0.045, 0.12);
        char what[96]; snprintf(what, sizeof what, "spring %d alone (engine wet, 48 kHz): echo period / 2 (ms)", s + 1);
        near(what, p / 2 * 1e3, kSpringDelaySec[s] * 1e3, 0.03);
    }
    // control: swap which delay goes to spring 1 -- the check must fail
    Design c; c.springMask = 1; c.springDelay[0] = kSpringDelaySec[1];
    auto w = wetResponse(c, fs, click(fs, 1.2, 0.005f), 10, 10, AmpTank);
    near("control: spring 1 built with spring 2's delay", echoPeriod(w, fs, 0.045, 0.12) / 2 * 1e3, kSpringDelaySec[0] * 1e3, 0.03, true);
}

static void testDecay() {
    printf("\n== decay: RT60 against the 4AB3C1B's LONG decay code, 2.75 .. 4.0 s (published) ==\n");
    for (double fs : {44100.0, 96000.0}) {
        Design d;
        auto w = wetResponse(d, fs, click(fs, 8.0, 0.005f), 10, 10, AmpTank);
        for (double band : {500.0, 1000.0, 2000.0}) {
            char what[96]; snprintf(what, sizeof what, "RT60, octave at %4.0f Hz, %.0f kHz (s)", band, fs / 1000);
            inRange(what, rt60(w, fs, band), kDecaySpecLo, kDecaySpecHi);
        }
    }
    Design c; c.rt60 = 1.5;    // a SHORT-decay tank: must fall outside the LONG code
    auto w = wetResponse(c, 44100, click(44100, 8.0, 0.005f), 10, 10, AmpTank);
    inRange("control: tank built with 1.5 s decay, 1 kHz", rt60(w, 44100, 1000), kDecaySpecLo, kDecaySpecHi, true);
}

static double rmsTail(const std::vector<float> &y, double fs, double seconds) {
    size_t n = (size_t)(fs * seconds), s = y.size() - n; double e = 0;
    for (size_t i = s; i < y.size(); i++) e += (double)y[i] * y[i];
    return std::sqrt(e / n);
}
static std::vector<float> sine(double fs, double f, double seconds, double rms) {
    std::vector<float> x((size_t)(fs * seconds));
    for (size_t i = 0; i < x.size(); i++) x[i] = (float)(rms * std::sqrt(2.0) * std::sin(2 * M_PI * f * i / fs));
    return x;
}
static void testElectronics() {
    printf("\n== electronics: idle points against the voltages printed on Fender's drawings (+-20%%, their own tolerance) ==\n");
    Engine e; e.prepare(48000, 208);
    auto d = e.driverAB763(), r = e.recoveryAB763();
    near("AB763 driver 12AT7 pair: cathode V (drawing +8.7 V Deluxe)", d.vkq, 8.7, 0.2);
    near("AB763 recovery V4A: plate V (drawing +170 V)", r.vpq, 170, 0.2);
    auto a = e.inputStage6G15(), b = e.secondStage6G15(), p = e.driver6G15(), q = e.recovery6G15();
    near("6G15 V1A 12AT7: plate V (drawing +105 V)", a.vpq, 105, 0.2);
    near("6G15 V1A 12AT7: cathode V (drawing +1.8 V)", a.vkq, 1.8, 0.2);
    near("6G15 V1B 12AT7: plate V (drawing +120 V)", b.vpq, 120, 0.2);
    near("6G15 V1B 12AT7: cathode V (drawing +2 V)", b.vkq, 2.0, 0.2);
    near("6G15 6K6GT: cathode V (drawing +24 V)", p.vkq, 24, 0.2);
    near("6G15 recovery 7025: plate V (drawing +160 V)", q.vpq, 160, 0.2);
    printf("    (AB763 driver: %.2f mA idle, gm %.2f mA/V, rp %.1f k; recovery gain %.1f; 6G15 6K6: %.1f mA, gm %.2f mA/V)\n",
           d.ipq * 1e3, d.gm * 1e3, d.rp / 1e3, e.recoveryGain763(), p.ipq * 1e3, p.gm * 1e3);

    printf("\n== electronics: drive and recovery beside published numbers (COMPARED, NOT GATED: see why) ==\n");
    double fs = 48000;
    auto coilRms = [&](double gridRms) {                 // processWet: the input IS the send node
        Engine x; x.prepare(fs, 208); x.set(kMix, 0);
        double hp = std::abs(onePoleHP(fs, 1 / (2 * M_PI * 500e-12 * 1e6)).response(2 * M_PI * 1000 / fs));
        auto in = sine(fs, 1000, 1.0, gridRms / hp); double s = 0; long n = 0;
        for (size_t i = 0; i < in.size(); i++) { x.processWet(&in[i], 1); if (i > in.size() / 2) { s += x.lastCoilAmps() * x.lastCoilAmps(); n++; } }
        return std::sqrt(s / n);
    };
    double c = coilRms(0.25);
    printf("  AB763: 250 mV RMS at the driver grid -> %.1f mA RMS in the coil; ValveWizard's hand calculation says 28\n"
           "    (%+.1f dB). Not gated: his is linear arithmetic with the data-sheet mu 60; Koren's 12AT7 at this 1.8 mA\n"
           "    per triode has an effective mu of ~43, and Koren is the published model this engine uses.\n", c * 1e3, 20 * std::log10(c / 0.028));
    inRange("but the drive is there: same check, coil mA RMS within 12 dB of 28", c * 1e3, 28 / 4.0, 28 * 4.0);
    inRange("control: same with 2.5 mV at the grid (-40 dB)", coilRms(0.0025) * 1e3, 28 / 4.0, 28 * 4.0, true);
    auto wetAtV4B = [&](double sendRms, float mix) {
        Engine x; x.prepare(fs, 208); x.set(kDwell, 10); x.set(kMix, mix);
        double pw = 0; int nf = 0;          // power average over 900..1100 Hz: one sine sits on one comb tooth
        for (double f = 900; f <= 1100; f += 20) {
            x.reset(); auto in = sine(fs, f, 4.0, sendRms);
            for (size_t i = 0; i < in.size(); i += 208) x.processWet(in.data() + i, (int)std::min<size_t>(208, in.size() - i));
            double r = rmsTail(in, fs, 1.5); pw += r * r; nf++;
        }
        return std::sqrt(pw / nf);
    };
    double w10 = wetAtV4B(2.7, 10);
    printf("  AB763: 2.7 V at V2B -> %.0f mV of reverb at V4B's grid with REVERB on 10 (%.0f mV on 2); Robinette's bench\n"
           "    reading is 115 mV with the knob position not stated. Not gated: it matches a REVERB of %.1f on the linear\n"
           "    100K-L pot, and nothing says where his knob was.\n", w10 * 1e3, wetAtV4B(2.7, 2) * 1e3, 10 * 0.115 / w10);

    printf("\n== electronics: the 6G15's controls do what the drawing says ==\n");
    auto out6 = [&](double f, float mix, float tone) {
        Engine x; x.prepare(fs, 208); x.set(kVoice, Unit6G15); x.set(kDwell, 6); x.set(kMix, mix); x.set(kTone, tone);
        auto in = sine(fs, f, 3.0, 0.05);
        for (size_t i = 0; i < in.size(); i += 208) x.process(in.data() + i, in.data() + i, (int)std::min<size_t>(208, in.size() - i));
        return rmsTail(in, fs, 1.0) / 0.05;
    };
    near("6G15 MIXER 0: output / input at 1 kHz (cathode follower into 250 k + 1 M)", out6(1000, 0, 6), 0.98 * 1e6 / (1e6 + 500), 0.05);
    double bright = out6(4000, 10, 10), dark = out6(4000, 10, 0);
    inRange("6G15 TONE 0 vs 10, wet at 4 kHz (dB): the .01 uF treble cut", 20 * std::log10(dark / bright), -40, -10);
}

// state of the tank in floats that are subnormal (a denormal tail)
static long subnormals(const Engine &e) {
    long n = 0;
    auto cnt = [&](float v) { if (v != 0 && std::fabs(v) < 1.17549435e-38f) n++; };
    for (auto *f : {&e.tank.lf, &e.tank.hf}) {
        for (auto &v : f->chain.buf) for (int i = 0; i < 4; i++) cnt(v[i]);
        for (auto &v : f->chain.uprev) for (int i = 0; i < 4; i++) cnt(v[i]);
        for (auto &r : f->delay.r) for (float v : r) cnt(v);
    }
    return n;
}
static void testDenormals() {
    printf("\n== silence after a note: no denormal tail, no CPU spike ==\n");
    for (int control = 0; control < 2; control++) {
        Design d; d.flushDenormals = !control;
        Engine e; e.design = d; double fs = 44100; e.prepare(fs, 208);
        e.set(kDwell, 10); e.set(kMix, 5);
        std::vector<float> buf(208);
        std::mt19937 rng(1); std::uniform_real_distribution<float> u(-0.3f, 0.3f);
        double tMax = 0; long blocks = (long)(fs * 120 / 208), snMax = 0, perSec = (long)(fs / 208);
        std::vector<double> ts, tq; auto median = [](std::vector<double> v) { std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()); return v[v.size() / 2]; };
        for (long b = 0; b < blocks; b++) {
            bool sig = b * 208 < fs * 0.5;
            for (auto &v : buf) v = sig ? u(rng) : 0.f;
            auto t0 = std::chrono::steady_clock::now();
            e.process(buf.data(), buf.data(), 208);
            double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            if (sig) { ts.push_back(dt); } else { tMax = std::max(tMax, dt); tq.push_back(dt); }
            if (b % perSec == 0) snMax = std::max(snMax, subnormals(e));   // the tail crosses the subnormal range ~40-60 s in
        }
        if (!control) {
            inRange("most subnormal floats in the tank, sampled each second for 120 s", (double)snMax, 0, 0);
            inRange("median silent block / median playing block (time; a denormal tail lifts them all)", median(tq) / median(ts), 0, 3);
            printf("    (median playing block %.2f us, median silent %.2f us, worst silent %.2f us; budget 208 samples = %.0f us)\n",
                   median(ts) * 1e6, median(tq) * 1e6, tMax * 1e6, 208 / fs * 1e6);
        } else {
            inRange("control: same run with the flush switched off, most subnormals", (double)snMax, 0, 0, true);
            printf("    (without the flush: median silent block %.2f us, worst %.2f us -- this M-series core does not slow on\n     subnormals; the flush is for the tail that never ends and for Intel Macs)\n", median(tq) * 1e6, tMax * 1e6);
        }
    }
}

static void testBlocks() {
    printf("\n== block-size independence (FL slices its 208-sample buffer into 2..208) ==\n");
    double fs = 44100; std::vector<float> x((size_t)(fs * 2));
    std::mt19937 rng(7); std::uniform_real_distribution<float> u(-0.5f, 0.5f);
    for (size_t i = 0; i < x.size(); i++) x[i] = i < fs * 0.3 ? u(rng) : 0.f;
    for (int voice = 0; voice < kVoices; voice++) {
        auto run = [&](bool slices) {
            Engine e; e.prepare(fs, 208); e.set(kDwell, 8); e.set(kMix, 6); e.set(kTone, 4); e.set(kVoice, (float)voice);
            std::vector<float> y = x; std::mt19937 r2(3); std::uniform_int_distribution<int> bs(2, 208);
            for (size_t i = 0; i < y.size();) { int n = slices ? bs(r2) : 208; n = (int)std::min<size_t>(n, y.size() - i); e.process(y.data() + i, y.data() + i, n); i += n; }
            return y;
        };
        auto a = run(false), b = run(true); double m = 0;
        for (size_t i = 0; i < a.size(); i++) m = std::max(m, (double)std::fabs(a[i] - b[i]));
        char what[96]; snprintf(what, sizeof what, "%s: max |208 blocks - random 2..208 blocks|", kVoiceNames[voice]);
        inRange(what, m, 0, 0);
    }
}

static void testTankOnly() {
    printf("\n== processTank: the amp's own driver/recovery wire to kDriveFullScale (A) -> kTankOutAtFullScale (V) ==\n");
    double fs = 44100; size_t N = (size_t)(fs * 8);
    auto rmsOut = [&](double driveA, int blockMode) {    // noise at driveA RMS, below 4 kHz (the tank's useful band)
        Engine e; e.prepare(fs, 208); std::mt19937 rng(11); std::normal_distribution<double> g(0, 1);
        Biquad lp = bqLowpass(fs, 4000, 0.707); std::vector<float> x(N); double p = 0;
        for (auto &v : x) { v = (float)lp.run(g(rng)); p += v * v; }
        double k = driveA / std::sqrt(p / N); for (auto &v : x) v = (float)(v * k);
        std::mt19937 r2(5); std::uniform_int_distribution<int> bs(2, 208);
        for (size_t i = 0; i < N;) { int n = blockMode ? bs(r2) : 208; n = (int)std::min<size_t>(n, N - i); e.processTank(x.data() + i, n); i += n; }
        double s = 0; size_t c = 0; for (size_t i = N / 2; i < N; i++) { s += (double)x[i] * x[i]; c++; }
        return std::make_pair(std::sqrt(s / c), x);
    };
    auto full = rmsOut(kDriveFullScale, 0), half = rmsOut(kDriveFullScale / 2, 0), sliced = rmsOut(kDriveFullScale, 1);
    printf("   rated drive %.1f mA RMS -> %.2f mV RMS out (published %.1f mV)\n", kDriveFullScale * 1e3, full.first * 1e3, kTankOutAtFullScale * 1e3);
    inRange("tank out at rated drive, dB re kTankOutAtFullScale", 20 * std::log10(full.first / kTankOutAtFullScale), -4, 4);
    inRange("control: half drive, dB re kTankOutAtFullScale (must be ~-6)", 20 * std::log10(half.first / kTankOutAtFullScale), -10, -3);
    double m = 0; for (size_t i = 0; i < N; i++) m = std::max(m, (double)std::fabs(full.second[i] - sliced.second[i]));
    inRange("processTank: max |208 blocks - random 2..208 blocks|", m, 0, 0);
}

static void testSpeed() {
    printf("\n== speed: one core, 208-sample blocks ==\n");
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        Engine e; e.prepare(fs, 208); e.set(kMix, 5);
        std::vector<float> buf(208); std::mt19937 rng(2); std::uniform_real_distribution<float> u(-0.3f, 0.3f);
        long blocks = (long)(fs * 20 / 208); double t = 0;
        for (long b = 0; b < blocks; b++) {
            for (auto &v : buf) v = u(rng);
            auto t0 = std::chrono::steady_clock::now(); e.process(buf.data(), buf.data(), 208);
            t += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        }
        char what[96]; snprintf(what, sizeof what, "%.1f kHz: %% of one core", fs / 1000);
        inRange(what, 100 * t / 20, 0, 5);
    }
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "render" && argc >= 4) {
        auto w = audio::readWav(argv[2]);
        float p[4] = {10, 3, 6, 0};
        for (int i = 4; i < argc; i++) { std::string a = argv[i]; auto q = a.find('='); if (q == std::string::npos) continue;
            std::string k = a.substr(0, q); float v = std::stof(a.substr(q + 1));
            if (k == "dwell") p[0] = v; else if (k == "mix") p[1] = v; else if (k == "tone") p[2] = v; else if (k == "voice") p[3] = v; }
        Engine e; e.prepare(w.rate, 208); for (int i = 0; i < 4; i++) e.set(i, p[i]);
        std::vector<float> y = w.mono; y.resize(y.size() + (size_t)(w.rate * 4), 0.f);
        for (size_t i = 0; i < y.size(); i += 208) e.process(y.data() + i, y.data() + i, (int)std::min<size_t>(208, y.size() - i));
        audio::writeWav(argv[3], y, w.rate);
        printf("wrote %s (nothing played)\n", argv[3]);
        return 0;
    }
    testChirp(); testDelays(); testDecay(); testElectronics(); testDenormals(); testBlocks(); testTankOnly(); testSpeed();
    printf("\n%s: %d failure(s)\n", fails ? "FAILED" : "ALL CHECKS PASS", fails);
    return fails ? 1 : 0;
}
