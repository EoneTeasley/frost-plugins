// bassbreaker15test: the Bassbreaker 15 engine (src/bassbreaker15.hpp) checked by numbers, never by ear. Silent: it
// renders offline and plays nothing. Graded against two things: Fender's service manual (the voltages printed on the
// schematic, its test-signal chain, its sensitivity and power figures) and 13 recordings of HIS amp's line out
// (measure/README.md). Build and run from the FrostAmps folder:
//   clang++ -std=c++17 -O3 -fno-math-errno -I../FrostSuite/kit tools/bassbreaker15test.cpp -o build/bassbreaker15test && build/bassbreaker15test
//   1 the four 12AX7s idle where the schematic prints their plate voltages
//   2 the manual's test chain: 5 mV in, the AC volts it prints at each test point (it allows +-20 %)
//   3 the manual's sensitivity: input for a clipped 15 W on each STRUCTURE
//   4 power: 15 W at 15 % distortion, more flat out, with a control; the bias shifts and comes back
//   5 HIS AMP: the test file through the engine against his recordings, read by the same code, with a control
//   6 reverb, 7 reset / block size / silence, 8 turning STRUCTURE, 9 aliasing and rates, 10 CPU
#include "bb15_reverb.hpp"
#include <chrono>
#include <complex>
#include <cstdio>
#include <random>
#include <sys/stat.h>

using namespace bassbreaker15;
static int fails = 0;
static void check(bool ok, const char *what) { printf("  %s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }
static double dB(double x) { return 20 * std::log10(std::max(x, 1e-300)); }
static std::complex<double> tone(const std::vector<double> &s, double f, double fs) {
    std::complex<double> a = 0; for (size_t k = 0; k < s.size(); k++) a += s[k] * std::polar(1.0, -2 * M_PI * f * k / fs);
    return a * (2.0 / s.size());
}
static double thd(const std::vector<double> &s, double f, double fs) {
    double h1 = std::abs(tone(s, f, fs)), e = 0;
    for (int h = 2; h < 20 && h * f < 0.45 * fs; h++) e += std::norm(tone(s, h * f, fs));
    return std::sqrt(e) / h1;
}
static void knobs(Engine &e, std::initializer_list<std::pair<int, float>> ks) { for (auto &k : ks) e.set(k.first, k.second); }
static void arm(Engine &e) { e.reset(); float z = 0; e.process(&z, &z, 1); }
template <class F> static std::vector<double> render(Engine &e, int n, F f, int block = 208) {
    std::vector<float> b(n); for (int i = 0; i < n; i++) b[i] = (float)f(i);
    for (int o = 0; o < n; o += block) e.process(&b[o], &b[o], std::min(block, n - o));
    return std::vector<double>(b.begin(), b.end());
}

static void idleCheck() {
    printf("1. the 12AX7s' idle plate voltages against the schematic's\n");
    Engine e; e.prepare(48000, 512); const char *nm[] = {"V5-A", "V5-B", "V4-A", "V4-B"}; const double want[] = {158, 186, 154, 157}; int k = 0; double worst = 0;
    for (auto *s : {&e.stA, &e.stB, &e.stC, &e.stD}) { printf("  %s: %.0f V (schematic +%.0f)\n", nm[k], s->Vp0, want[k]); worst = std::max(worst, std::fabs(s->Vp0 - want[k])); k++; }
    check(worst < 12, "all four within 12 V of the voltages printed on the drawing");
}
static void chainCheck() {
    printf("2. the manual's test chain: 5 mV 1 kHz, GAIN 12:00, BRIGHT out, LOW, others at max, REVERB at min\n");
    Engine e; e.prepare(48000, 512); knobs(e, {{pBass, 10}, {pMid, 10}, {pTreb, 10}, {pMaster, 10}, {pReverb, 0}, {pOutput, (float)kHeadOut}}); arm(e);
    const double fc = e.fc; const int n = (int)(0.2 * fc); double a = 0, d = 0, m = 0, o = 0; int cnt = 0;
    for (int i = 0; i < n; i++) { const double y = e.power(e.pre(0.005 * M_SQRT2 * std::sin(2 * M_PI * 1000 * i / fc)));
        if (i > n / 2) { a += e.plateA() * e.plateA(); d += e.plateD() * e.plateD(); m += e.masterTop() * e.masterTop(); o += y * y; cnt++; } }
    const double got[] = {1e3 * std::sqrt(a / cnt), 1e3 * std::sqrt(d / cnt), 1e3 * std::sqrt(m / cnt), 1e3 * std::sqrt(o / cnt)}, want[] = {272, 1140, 87, 1980};
    const char *nm[] = {"V5-A's plate (TP23)", "V4-B's plate (TP26)", "top of MASTER (TP27)", "speaker, 8 ohm (TP30)"}; bool ok = true;
    for (int k = 0; k < 4; k++) { printf("  %-22s %.0f mV (manual %.0f)\n", nm[k], got[k], want[k]); ok = ok && std::fabs(got[k] / want[k] - 1) < 0.25; }
    check(ok, "every test point within 25 % of the manual's (which allows itself 20 %)");
}
struct Pw { double watts, thd; };
static Pw outAt(Engine &e, double rmsIn) {              // through the whole amp, head only: 1 kHz, the last 0.1 s of 0.5 s
    arm(e); const int n = 24000; auto y = render(e, n, [&](int i) { return rmsIn * M_SQRT2 * std::sin(2 * M_PI * 1000 * i / 48000.0); });
    std::vector<double> t(y.begin() + 19200, y.end()); double r = 0; for (double v : t) r += v * v;
    return {r / t.size() * kOutVolts * kOutVolts / 8, thd(t, 1000, 48000)};
}
static void levelsCheck() {
    // The manual's max-output test: TREBLE 12:00, BRIGHT out, GAIN and everything else at max, and 15 / 3 / 0.3 mV in on
    // LOW / MEDIUM / HIGH must give "a clipped 15 W +-20 %". Those are DRIVE levels that put the amp into clipping, not
    // thresholds (by its own test chain the amp is linear to about 4 mV on LOW with GAIN at max).
    printf("3. the manual's max-output test: 15 / 3 / 0.3 mV in on LOW / MEDIUM / HIGH, GAIN and everything else at max\n");
    const double drive[3] = {0.015, 0.003, 0.0003}; const char *nm[3] = {"LOW", "MEDIUM", "HIGH"}; bool ok = true, clipped = true;
    for (int s = 0; s < 3; s++) {
        Engine e; e.prepare(48000, 512); knobs(e, {{pStructure, (float)s}, {pGain, 10}, {pBass, 10}, {pMid, 10}, {pTreb, 5}, {pMaster, 10}, {pReverb, 0}, {pOutput, (float)kHeadOut}});
        const Pw p = outAt(e, drive[s]); printf("  %-6s %.1f mV in: %.1f W, %.0f %% distortion (manual: a clipped 15 W)\n", nm[s], drive[s] * 1e3, p.watts, 100 * p.thd);
        ok = ok && std::fabs(p.watts / 15 - 1) < 0.35; clipped = clipped && p.thd > 0.05;
    }
    check(clipped, "at the manual's drive levels the output is clipped on all three");
    check(ok, "and it is 15 W within 35 % (the manual allows itself 20 %)");
    printf("4. power into 8 ohms at 1 kHz\n");
    Engine e; e.prepare(48000, 512); knobs(e, {{pGain, 10}, {pBass, 10}, {pMid, 10}, {pMaster, 10}, {pReverb, 0}, {pOutput, (float)kHeadOut}});
    double lo = 1e-4, up = 0.3; for (int k = 0; k < 22; k++) { const double m = std::sqrt(lo * up); if (outAt(e, m).thd > 0.15) up = m; else lo = m; }
    const Pw p = outAt(e, std::sqrt(lo * up)), flat = outAt(e, 0.3);
    printf("  at 15 %% distortion: %.1f W (manual: 15 W at about 15 %%); driven flat out: %.1f W\n", p.watts, flat.watts);
    check(std::fabs(p.watts / 15 - 1) < 0.25, "15 W at 15 % distortion, within 25 %");
    check(flat.watts > p.watts && flat.watts < 32, "flat out it makes more, and under about twice that");
    Engine big; big.c.unitVolts *= 1.5; big.prepare(48000, 512); knobs(big, {{pGain, 10}, {pBass, 10}, {pMid, 10}, {pMaster, 10}, {pReverb, 0}, {pOutput, (float)kHeadOut}});
    check(std::fabs(outAt(big, std::sqrt(lo * up)).watts / 15 - 1) > 0.5, "CONTROL: an output stage 50 % too tall is caught");
    arm(e); for (int i = 0; i < (int)(0.5 * e.fc); i++) e.power(5 * std::sin(2 * M_PI * 200 * i / e.fc));
    const double shift = e.biasShift(), sag = e.sagNow(); for (int i = 0; i < (int)(1.0 * e.fc); i++) e.power(0);
    printf("  after half a second flat out: bias %.2f of itself colder, supply down %.1f %%; a second later: %.3f, %.2f %%\n", shift, 100 * sag, e.biasShift(), 100 * e.sagNow());
    check(shift > 0.3 && sag > 0.02 && e.biasShift() < 0.01 && e.sagNow() < 0.002, "the bias shifts and the supply sags when pushed, and both recover");
}

// ---- 5: his amp. The test file through the engine on its line out, read exactly as his recordings are read.
static const double kFileVolts = 3.27;                 // the file's full scale at the amp's INPUT: +9.5 dBu peak (Scarlett Solo 3rd Gen,
                                                       // big knob full, a guitar lead: the unbalanced half of its +15.5 dBu)
static bbmeasure::Reading engineReads(const bb15takes::Take &t, const bbmeasure::Signal &s, const Circuit &c) {
    Engine e; e.c = c; e.prepare(48000, 512); bb15takes::dial(e, t);
    std::vector<float> y(s.x.size()); for (size_t i = 0; i < y.size(); i++) y[i] = (float)(s.x[i] * kFileVolts);
    for (size_t o = 0; o < y.size(); o += 256) e.process(&y[o], &y[o], (int)std::min<size_t>(256, y.size() - o));
    return bbmeasure::read(y, s, e.latency());
}
static void hisAmpCheck() {
    printf("5. HIS AMP: 13 recordings of its line out against the engine playing the same file (one level set at take 1's 1 kHz)\n");
    struct stat st; if (stat(bb15takes::path(bb15takes::takes()[0]).c_str(), &st)) { printf("  his recordings are not on this machine (%s)\n", bb15takes::path(bb15takes::takes()[0]).c_str()); check(false, "the recordings are there to grade against"); return; }
    const bbmeasure::Signal s = bbmeasure::make(); const auto &T = bb15takes::takes();
    std::vector<bbmeasure::Reading> amp; for (auto &t : T) { audio::Wav w = audio::readWav(bb15takes::path(t)); amp.push_back(bbmeasure::read(w.mono, s, t.quiet ? 20800 : -1)); }
    auto grade = [&](const Circuit &c, bool print, double &worstNoon, double &worstStep, double &worstLevel) {
        std::vector<bbmeasure::Reading> eng; for (auto &t : T) eng.push_back(engineReads(t, s, c));
        const double off = amp[0].sweepHigh[14] - eng[0].sweepHigh[14]; worstNoon = worstStep = worstLevel = 0;
        for (size_t k = 0; k < T.size(); k++) {
            double sw = 0, st2 = 0; int n = 0, m = 0;
            for (size_t i = 4; i <= 24; i++) { sw += std::fabs(amp[k].sweepHigh[i] - eng[k].sweepHigh[i] - off); n++; }               // 100 Hz .. 10 kHz
            for (size_t i = 3; i < amp[k].s440.size(); i++) { st2 += std::fabs(amp[k].s440[i].outDb - eng[k].s440[i].outDb - off); m++; }   // -66 .. -6 dBFS in
            const double lvA = amp[k].s440[5].outDb - amp[0].s440[5].outDb, lvE = eng[k].s440[5].outDb - eng[0].s440[5].outDb;         // the -54 step: clean on every take
            if (print) printf("  %-24s response %.1f dB apart on average | 440 Hz staircase %.1f dB | level re take 1: amp %+.1f, engine %+.1f\n", T[k].what, T[k].quiet ? NAN : sw / n, st2 / m, lvA, lvE);
            const bool byEye = T[k].gain != .5 || T[k].master != .5;      // a dial set by eye off noon: its level is his hand as much as the amp
            if (!T[k].quiet && !byEye) { worstNoon = std::max(worstNoon, sw / n); worstStep = std::max(worstStep, st2 / m); worstLevel = std::max(worstLevel, std::fabs(lvA - lvE)); }
        }
    };
    double a, b, c2; Circuit c; grade(c, true, a, b, c2);
    printf("  takes with GAIN and MASTER at noon (LOW, BRIGHT, tones up, reverb, MEDIUM, HIGH): response worst %.1f dB, staircase worst %.1f dB, level worst %.1f dB\n", a, b, c2);
    check(a < 1.5, "the response of every noon take within 1.5 dB of his amp on average, 100 Hz to 10 kHz");
    check(b < 1.5, "where each STRUCTURE stops being clean: the 440 Hz staircase within 1.5 dB of his amp on average");
    check(c2 < 2.0, "LOW, MEDIUM and HIGH sit at his amp's levels against each other within 2 dB");
    Circuit wrong; wrong.r121 = 100e3; double wa, wb, wc; grade(wrong, false, wa, wb, wc);      // a blackface's slope resistor
    printf("  with a 100k slope resistor in the tone stack instead of its 47k: response worst %.1f dB\n", wa);
    check(wa > 1.5, "CONTROL: a wrong tone-stack part is caught by the same comparison");
}

static void reverbCheck() {
    printf("6. the reverb\n");
    const double fs = 48000; const int n = (int)(4 * fs);
    auto pluck = [&](int i) { return i < 4800 ? 0.02 * std::sin(2 * M_PI * 330 * i / fs) * std::exp(-i / 1500.0) : 0.0; };
    auto mk = [&](float rv) { auto e = std::make_unique<Engine>(); e->prepare(fs, 512); knobs(*e, {{pReverb, rv}, {pOutput, (float)kHeadOut}}); arm(*e); return e; };
    auto d = render(*mk(0), n, pluck), w = render(*mk(7), n, pluck), w2 = render(*mk(7), n, pluck);
    auto rmsOf = [&](const std::vector<double> &y, double t0, double t1) { double q = 0; int a = (int)(t0 * fs), b = (int)(t1 * fs); for (int i = a; i < b; i++) q += y[i] * y[i]; return std::sqrt(q / (b - a)); };
    const double note = rmsOf(w, 0, 0.1), dryTail = rmsOf(d, 0.4, 0.6), wetTail = rmsOf(w, 0.4, 0.6), gone = rmsOf(w, 3.6, 3.95);
    printf("  note %.1f dB; 0.4-0.6 s after: dry %.1f dB, Reverb on 7 %.1f dB; after tail() (3.5 s) %.1f dB\n", dB(note), dB(dryTail), dB(wetTail), dB(gone));
    check(dB(wetTail) > dB(dryTail) + 30 && dB(wetTail) > dB(note) - 50, "Reverb leaves a tail the dry amp does not have");
    check(dB(gone) < dB(note) - 60, "the tail is 60 dB down by tail()");
    check(w == w2, "two renders of the same reverb are the same to the bit");
    auto off = mk(7); render(*off, 4800, pluck); off->set(pReverb, 0); arm(*off);
    check(render(*off, n, pluck) == d, "Reverb on 0 is the dry amp to the bit");
    // HIS AMP's reverb: take 13, REVERB all the way up, the ring after the test file's last chug, three bands 800 Hz-5 kHz
    // and 350-800 Hz while it stands 8 dB clear of his amp's hiss
    const std::string t13 = std::string(getenv("HOME")) + "/Music/FL Samples/6 My Recordings/Bassbreaker 15 measurement/Takes/Take 13 - reverb all the way up, interface gain at noon - direct out.wav";
    struct stat st; if (stat(t13.c_str(), &st)) { printf("  his reverb take is not on this machine\n"); check(false, "the reverb take is there to grade against"); return; }
    const bbmeasure::Signal s = bbmeasure::make(); audio::Wav wv = audio::readWav(t13); const bb15reverb::EndRing amp = bb15reverb::endRing(wv.mono, s, -1);
    auto apart = [&](const Circuit &c) { const bb15reverb::EndRing e = bb15reverb::engineEndRing(s, c, 1.0); double sum = 0; int cnt = 0;
        for (int b = 1; b < bb15reverb::kEndBands; b++) for (size_t k = 0; k < amp.steps[b].size() && k < e.steps[b].size(); k++) if (amp.steps[b][k] > amp.floorDb[b] + 8) { sum += std::fabs(amp.steps[b][k] - e.steps[b][k]); cnt++; }
        return sum / cnt; };
    Circuit guess; guess.revDecay = 2.1; guess.revDampHz = 3800; guess.revHiHz = 5200;
    const double fit = apart(Circuit()), was = apart(guess);
    printf("  his amp's ring after the last chug against the engine's, 0.1 s steps: %.1f dB apart on average (the first guess at the room: %.1f dB)\n", fit, was);
    check(fit < 2.0, "the reverb's ring falls as his amp's does, within 2 dB on average");
    check(was > 6.0, "CONTROL: a room that is too short and too dark is caught");
}
static std::vector<float> guitarish(int n, unsigned seed) {
    std::mt19937 rng(seed); std::uniform_real_distribution<float> u(-1, 1); std::vector<float> x(n);
    for (int i = 0; i < n; i++) { const double t = i / 48000.0, env = std::exp(-std::fmod(t, 0.5) * 5);
        x[i] = (float)(env * (0.15 * std::sin(2 * M_PI * 110 * t) + 0.1 * std::sin(2 * M_PI * 220.7 * t) + 0.06 * std::sin(2 * M_PI * 331 * t) + 0.04 * std::sin(2 * M_PI * 1320 * t)) + 0.002 * u(rng)); }
    return x;
}
static void promisesCheck() {
    printf("7. reset, block size, silence\n");
    const int n = 48000; bool same = true, blocks = true, finite = true, quiet = true; double loudest = 0;
    for (int mode = 0; mode < 6; mode++) {
        auto setup = [&](Engine &e) { e.prepare(48000, 512); knobs(e, {{pStructure, (float)(mode % 3)}, {pGain, 8}, {pMaster, 6}, {pReverb, 6}, {pBright, 1}, {pOutput, mode < 3 ? (float)kSpeakerOut : (float)kLineCab}}); };
        Engine fresh; setup(fresh); auto x = guitarish(n, 7); auto a = x; for (int o = 0; o < n; o += 208) fresh.process(&a[o], &a[o], std::min(208, n - o));
        Engine used; setup(used); auto junk = guitarish(n, 99); for (int o = 0; o < n; o += 64) used.process(&junk[o], &junk[o], 64);
        used.reset(); auto b = x; for (int o = 0; o < n; o += 208) used.process(&b[o], &b[o], std::min(208, n - o));
        same = same && a == b;
        Engine sl; setup(sl); auto c2 = x; std::mt19937 rng(3); for (int o = 0; o < n;) { int m = std::min(n - o, 2 + (int)(rng() % 207)); sl.process(&c2[o], &c2[o], m); o += m; }
        blocks = blocks && a == c2;
        for (float v : a) finite = finite && std::isfinite(v);
        Engine si; setup(si); std::vector<float> z(n, 0.f); for (int o = 0; o < n; o += 208) si.process(&z[o], &z[o], std::min(208, n - o));
        for (float v : z) { quiet = quiet && std::fabs(v) < 1e-6f; loudest = std::max(loudest, (double)std::fabs(v)); }
    }
    printf("  silence in: the largest output sample is %.1e (1.0 = full scale)\n", loudest);
    check(same, "after reset() it renders exactly as a fresh engine with the same knobs (three structures, speaker and line out)");
    check(blocks, "random 2..208 slices give the same samples as 208-sample blocks");
    check(finite, "every output sample is a number");
    check(quiet, "silence in is silence out: under -120 dB (it makes no hiss or hum)");
}
static void switchCheck() {
    printf("8. turning STRUCTURE while a note rings\n");
    const double fs = 48000; const int n = 24000; auto sine = [&](int i) { return 0.02 * std::sin(2 * M_PI * 220 * i / fs); };
    auto maxStep = [](const std::vector<double> &y, int a, int b) { double m = 0; for (int i = a; i < b; i++) m = std::max(m, std::fabs(y[i] - y[i - 1])); return m; };
    Engine e; e.prepare(fs, 512); knobs(e, {{pOutput, (float)kHeadOut}, {pReverb, 0}, {pGain, 4}, {pMaster, 3}}); arm(e);
    auto y = render(e, n / 2, sine, 64); e.set(pStructure, 1);
    std::vector<float> b(n / 2); for (int i = 0; i < n / 2; i++) b[i] = (float)sine(i + n / 2);
    for (int o = 0; o < n / 2; o += 64) e.process(&b[o], &b[o], 64);
    y.insert(y.end(), b.begin(), b.end());
    const double before = maxStep(y, 2000, n / 2), at = maxStep(y, n / 2, n / 2 + 2000), after = maxStep(y, n - 4000, n);
    printf("  largest step: before %.4f, across the switch %.4f, after %.4f\n", before, at, after);
    check(at <= 1.5 * std::max(before, after), "no step at the switch larger than the waves either side make");
    check(after > 1.5 * before, "and MEDIUM is louder than LOW after it (the switch did switch)");
}
static void ratesCheck() {
    printf("9. aliasing and the other sample rates\n");
    {   const double fs = 48000; Engine e; e.prepare(fs, 512);
        knobs(e, {{pStructure, 2}, {pGain, 10}, {pMaster, 10}, {pOutput, (float)kHeadOut}, {pReverb, 0}}); arm(e);
        const int n = 96000; auto y = render(e, n, [&](int i) { return 0.1 * std::sin(2 * M_PI * 3137 * i / fs); });
        std::vector<double> t(y.begin() + 48000, y.end()); double total = 0; for (double v : t) total += v * v; total /= t.size();
        double harm = 0; for (int h = 1; h * 3137 < 24000; h++) harm += std::norm(tone(t, 3137.0 * h, fs)) / 2;
        const double below = 10 * std::log10(total / std::max(total - harm, 1e-30));
        printf("  HIGH, everything on 10, 3137 Hz: what is not a harmonic is %.1f dB below the sound\n", below);
        check(below > 35, "aliasing at least 35 dB under the sound at full gain");
    }
    double w48 = 0; bool ok = true;
    for (double fs : {48000.0, 44100.0, 96000.0}) {
        Engine e; e.prepare(fs, 512); knobs(e, {{pOutput, (float)kHeadOut}, {pReverb, 0}, {pGain, 6}, {pMaster, 6}}); arm(e);
        const int n = (int)fs; auto y = render(e, n, [&](int i) { return 0.02 * std::sin(2 * M_PI * 1000 * i / fs); });
        double r = 0; for (int i = n / 2; i < n; i++) r += y[i] * y[i]; const double w = r / (n / 2) * 1600 / 8;
        printf("  %.0f Hz (x%d): %.2f W\n", fs, e.R, w);
        if (fs == 48000) w48 = w; else ok = ok && std::fabs(dB(w / w48) / 2) < 0.3;
    }
    check(ok, "the same level at 44.1 and 96 kHz as at 48 kHz, within 0.3 dB");
}
static void cpuCheck() {
    printf("10. CPU at 48 kHz, reverb and speaker on\n");
    double worst = 0;
    for (int s = 0; s < 3; s++) {
        Engine e; e.prepare(48000, 512); knobs(e, {{pStructure, (float)s}, {pReverb, 5}});
        const int n = 48000 * 10; auto x = guitarish(n, 5); double best = 1e9;
        for (int rep = 0; rep < 3; rep++) {                       // the best of three: other sessions load this Mac
            auto y = x; e.reset(); std::mt19937 rng(11);
            auto t0 = std::chrono::steady_clock::now();
            for (int o = 0; o < n;) { int m = rep == 2 ? std::min(n - o, 2 + (int)(rng() % 207)) : std::min(208, n - o); e.process(&y[o], &y[o], m); o += m; }
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 10.0);
        }
        printf("  %s: %.2f %% of one core\n", kStructureNames[s], 100 * best); worst = std::max(worst, best);
    }
    check(worst < 0.03, "under 3 % of one core (SUITE.md's budget for an amp head)");
}
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    idleCheck(); chainCheck(); levelsCheck(); hisAmpCheck(); reverbCheck(); promisesCheck(); switchCheck(); ratesCheck(); cpuCheck();
    printf(fails ? "\nRED: %d failure%s\n" : "\nGREEN\n", fails, fails == 1 ? "" : "s");
    return fails;
}
