// lamtool: LOOK AT ME offline checks and renders. Nothing here plays sound; it writes WAV files and numbers.
//   ./lamtool test                         every check, each with a control that must FAIL its check
//   ./lamtool one "<preset>" out.wav [note] [hold seconds]
//   ./lamtool reel out.wav                 every 808 preset in turn (C1, a slide, a short pair)
//   ./lamtool list
#include "../src/frost808.hpp"
#include "../src/frostsynth.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <functional>

using namespace f808;
static const double SR = 48000;

struct Ev { double t; int on; int note; float vel; };   // on: 1 on, 0 off, 2 bend (vel = semitones)
static std::vector<float> run(const float *params, std::vector<Ev> ev, double secs, int oversample = 4) {
    Engine e; e.oversample = oversample; e.prepare(SR);
    std::memcpy(e.p, params, sizeof(e.p));
    std::vector<float> out((size_t)(secs * SR), 0.0f);
    std::sort(ev.begin(), ev.end(), [](const Ev &a, const Ev &b) { return a.t < b.t; });
    size_t k = 0;
    for (size_t i = 0; i < out.size(); i++) {
        while (k < ev.size() && ev[k].t * SR <= i) {
            if (ev[k].on == 1) e.noteOn(ev[k].note, ev[k].vel); else if (ev[k].on == 0) e.noteOff(ev[k].note); else e.setBend(ev[k].vel);
            k++;
        }
        out[i] = e.next();
    }
    return out;
}
static void writeWav(const char *path, const std::vector<float> &x) {
    FILE *f = fopen(path, "wb"); if (!f) { perror(path); return; }
    uint32_t n = (uint32_t)x.size(), bytes = n * 2, sr = (uint32_t)SR, br = sr * 2, sz = 36 + bytes; uint16_t fmt = 1, ch = 1, ba = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&sz, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); uint32_t s16 = 16; fwrite(&s16, 4, 1, f);
    fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (float v : x) { int s = (int)std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767); int16_t q = (int16_t)s; fwrite(&q, 2, 1, f); }
    fclose(f);
}
// measurements
static double rms(const std::vector<float> &x, double t0, double t1) {
    size_t a = (size_t)(t0 * SR), b = std::min(x.size(), (size_t)(t1 * SR)); double s = 0; if (b <= a) return 0;
    for (size_t i = a; i < b; i++) s += (double)x[i] * x[i]; return std::sqrt(s / (b - a));
}
static double db(double v) { return 20 * std::log10(std::max(1e-12, v)); }
static double peak(const std::vector<float> &x) { double m = 0; for (float v : x) m = std::max(m, (double)std::fabs(v)); return m; }
// pitch over a window: rising zero crossings of the signal low-passed hard (finds the fundamental of a driven wave)
static double pitchHz(const std::vector<float> &x, double t0, double t1) {
    size_t a = (size_t)(t0 * SR), b = std::min(x.size(), (size_t)(t1 * SR));
    double l1 = 0, l2 = 0, k = 1 - std::exp(-2 * kPi * 150.0 / SR), prev = 0; std::vector<double> cross;
    for (size_t i = (a > 4800 ? a - 4800 : 0); i < b; i++) {
        l1 += k * (x[i] - l1); l2 += k * (l1 - l2);
        if (i >= a && prev < 0 && l2 >= 0) cross.push_back(i - 1 + (-prev) / (l2 - prev));
        prev = l2;
    }
    if (cross.size() < 3) return 0;
    return SR * (cross.size() - 1) / (cross.back() - cross.front());
}
// the phase of R behind L at one frequency, in degrees (negative = R late)
static double phaseRL(const std::vector<float> &L, const std::vector<float> &R, double t0, double t1, double hz) {
    size_t a = (size_t)(t0 * SR), b = std::min(L.size(), (size_t)(t1 * SR)); double lr = 0, li = 0, rr = 0, ri = 0;
    for (size_t i = a; i < b; i++) { double w = 2 * kPi * hz * i / SR, c = std::cos(w), s = std::sin(w); lr += L[i] * c; li -= L[i] * s; rr += R[i] * c; ri -= R[i] * s; }
    return std::atan2(ri * lr - rr * li, rr * lr + ri * li) * 180 / kPi;
}
// level of one frequency (Goertzel, Hann window), relative to full scale
static double tone(const std::vector<float> &x, double t0, double t1, double hz) {
    size_t a = (size_t)(t0 * SR), b = std::min(x.size(), (size_t)(t1 * SR)), n = b - a;
    double w = 2 * kPi * hz / SR, c = 2 * std::cos(w), s1 = 0, s2 = 0, wsum = 0;
    for (size_t i = 0; i < n; i++) { double h = 0.5 - 0.5 * std::cos(2 * kPi * i / (n - 1)); wsum += h; double s0 = x[a + i] * h + c * s1 - s2; s2 = s1; s1 = s0; }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) * 2 / wsum;
}
// energy above a frequency (a 4-pole high-pass), as rms
static double above(const std::vector<float> &x, double t0, double t1, double hz) {
    size_t a = (size_t)(t0 * SR), b = std::min(x.size(), (size_t)(t1 * SR));
    double k = 1 - std::exp(-2 * kPi * hz / SR), l[4] = {0, 0, 0, 0}, s = 0;
    for (size_t i = 0; i < b; i++) { double y = x[i]; for (int j = 0; j < 4; j++) { l[j] += k * (y - l[j]); y -= l[j]; } if (i >= a) s += y * y; }
    return std::sqrt(s / std::max<size_t>(1, b - a));
}
// the share of energy more than 25 Hz away from every harmonic of f0 (whistles folded back by aliasing), as a ratio
static double offHarmonic(const std::vector<float> &x, double t0, double t1, double f0) {
    size_t a = (size_t)(t0 * SR), n = std::min(x.size(), (size_t)(t1 * SR)) - a; std::vector<double> w(n);
    for (size_t i = 0; i < n; i++) w[i] = x[a + i] * (0.5 - 0.5 * std::cos(2 * kPi * i / (n - 1)));
    double off = 0, all = 0;
    for (double f = 20; f < 20000; f += 4) {
        double om = 2 * kPi * f / SR, c = 2 * std::cos(om), s1 = 0, s2 = 0;
        for (size_t i = 0; i < n; i++) { double s0 = w[i] + c * s1 - s2; s2 = s1; s1 = s0; }
        double pw = s1 * s1 + s2 * s2 - c * s1 * s2; all += pw;
        double h = f / f0, d = std::fabs(h - std::round(h)) * f0; if (d > 25) off += pw;
    }
    return std::sqrt(off / std::max(1e-30, all));
}
static double noteHz(double n) { return 440.0 * std::pow(2.0, (n - 69) / 12.0); }

static int fails = 0, passes = 0;
// a check: `measure` gives a number from a render, `ok` judges it; the same check on the control's render must NOT pass
static void check(const char *what, std::function<double(bool control)> measure, std::function<bool(double)> ok) {
    double v = measure(false), c = measure(true);
    bool good = ok(v), controlFails = !ok(c);
    if (good && controlFails) passes++; else fails++;
    printf("%s %-62s value %10.4f   control %10.4f%s\n", good && controlFails ? "ok  " : "FAIL", what, v, c,
           !good ? "   <- value fails" : (!controlFails ? "   <- CONTROL PASSES TOO (check cannot fail)" : ""));
}
static void base(float *p) { defaults(p); p[kDrive] = 0; p[kClick] = 0; p[kDrop] = 0; p[kGrowl] = 0; p[kTone] = 18000; p[kVelocity] = 0; }

// ---- the trap sounds engine (fsyn), stereo ----
struct St { std::vector<float> L, R, M; };
static St srun(const float *params, std::vector<Ev> ev, double secs, bool naive = false) {
    fsyn::Engine e; e.naive = naive; e.prepare(SR);
    std::memcpy(e.p, params, sizeof(e.p));
    St o; size_t n = (size_t)(secs * SR); o.L.assign(n, 0); o.R.assign(n, 0); o.M.assign(n, 0);
    std::sort(ev.begin(), ev.end(), [](const Ev &a, const Ev &b) { return a.t < b.t; });
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        while (k < ev.size() && ev[k].t * SR <= i) {
            if (ev[k].on == 1) e.noteOn(ev[k].note, ev[k].vel); else if (ev[k].on == 0) e.noteOff(ev[k].note); else e.setBend(ev[k].vel);
            k++;
        }
        e.next(o.L[i], o.R[i]); o.M[i] = 0.5f * (o.L[i] + o.R[i]);
    }
    return o;
}
static void writeWav2(const char *path, const std::vector<float> &l, const std::vector<float> &r) {
    FILE *f = fopen(path, "wb"); if (!f) { perror(path); return; }
    uint32_t n = (uint32_t)l.size(), bytes = n * 4, sr = (uint32_t)SR, br = sr * 4, sz = 36 + bytes; uint16_t fmt = 1, ch = 2, ba = 4, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&sz, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); uint32_t s16 = 16; fwrite(&s16, 4, 1, f);
    fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (uint32_t i = 0; i < n; i++) for (float v : {l[i], r[i]}) { int16_t q = (int16_t)std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767); fwrite(&q, 2, 1, f); }
    fclose(f);
}
static void sbase(float *p) { fsyn::defaults(p); p[fsyn::kCutoff] = 18000; p[fsyn::kKeyTrack] = 0; p[fsyn::kASus] = 1; p[fsyn::kAAtt] = 0; p[fsyn::kWidth] = 0; p[fsyn::kVolume] = 0; }
static void synthChecks() {
    using namespace fsyn;
    float P[fsyn::kNumParams];
    check("synth pitch: SINE C4 plays 261.63 Hz (control: A semitone +1)", [&](bool c) { sbase(P); P[kAWave] = 0; if (c) P[kASemi] = 1;
          return pitchHz(srun(P, {{0, 1, 60, 1}}, 0.6).M, 0.2, 0.55); }, [](double v) { return std::fabs(v - 261.63) < 0.5; });
    check("synth octave: B octave +1 on its own plays 2x (control: B octave 0)", [&](bool c) { sbase(P); P[kALevel] = 0; P[kBLevel] = 0.8f; P[kBOct] = c ? 0 : 1;
          return tone(srun(P, {{0, 1, 48, 1}}, 0.6).M, 0.2, 0.55, noteHz(60)) / std::max(1e-9, tone(srun(P, {{0, 1, 48, 1}}, 0.6).M, 0.2, 0.55, noteHz(48))); },
          [](double v) { return v > 10; });
    for (int w = 2; w < 6; w++) {   // (TRIANGLE left out: at 4x even its plain form folds back under -60 dB, so no control could fail. SUPERSAW with its stack lined up: detuned copies would read as off-harmonic on purpose)
        char name[110]; snprintf(name, sizeof name, "synth no whistles: %s at C7, off-harmonic energy (dB) (control: plain stepped wave)", kWaves[w]);
        check(name, [&](bool c) { sbase(P); P[kAWave] = (float)w; P[kUnison] = 1; P[kDetune] = 0;
              return db(offHarmonic(srun(P, {{0, 1, 96, 1}}, 0.5, c).M, 0.15, 0.45, noteHz(96))); }, [](double v) { return v < -45; });
    }
    check("synth low filter: cutoff 300 Hz, energy above 2 kHz on a saw (dB re total) (control: cutoff 18 kHz)", [&](bool c) { sbase(P); P[kAWave] = 2; P[kCutoff] = c ? 18000 : 300;
          auto x = srun(P, {{0, 1, 48, 1}}, 0.6).M; return db(above(x, 0.2, 0.55, 2000) / rms(x, 0.2, 0.55)); }, [](double v) { return v < -35; });
    check("synth high filter: cutoff 2 kHz takes out a C3 saw's root (dB re total) (control: LOW filter)", [&](bool c) { sbase(P); P[kAWave] = 2; P[kFiltType] = c ? 0 : 2; P[kCutoff] = 2000;
          auto x = srun(P, {{0, 1, 48, 1}}, 0.6).M; return db(tone(x, 0.2, 0.55, noteHz(48)) / rms(x, 0.2, 0.55)); }, [](double v) { return v < -25; });
    check("synth band filter: 1 kHz band, sines 3 octaves either side are down (louder of the two, dB re 1 kHz) (control: LOW filter)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kFiltType] = c ? 0 : 1; P[kCutoff] = 1046.5f; P[kReso] = 0.5f;
          double mid = rms(srun(P, {{0, 1, 84, 1}}, 0.5).M, 0.2, 0.45), lo = rms(srun(P, {{0, 1, 48, 1}}, 0.5).M, 0.2, 0.45), hi = rms(srun(P, {{0, 1, 120, 1}}, 0.5).M, 0.2, 0.45);
          return db(std::max(lo, hi) / mid); }, [](double v) { return v < -12; });
    check("synth filter envelope: bright at the hit, dark later (dB change above 2 kHz) (control: filter env 0)", [&](bool c) { sbase(P); P[kAWave] = 2; P[kCutoff] = 300; P[kFiltEnv] = c ? 0 : 0.8f; P[kFDec] = 150;
          auto x = srun(P, {{0, 1, 48, 1}}, 1.0).M; return db(above(x, 0.6, 0.9, 2000) / above(x, 0.01, 0.05, 2000)); }, [](double v) { return v < -15; });
    check("synth vowel: EE puts more at 2.3 kHz than at 1.1 kHz (dB) (control: AH)", [&](bool c) { sbase(P); P[kAWave] = 2; P[kFiltType] = 3; P[kVowel] = c ? 0.6667f : 1;
          auto x = srun(P, {{0, 1, 45, 1}}, 0.8).M; return db(tone(x, 0.2, 0.7, 2310) / tone(x, 0.2, 0.7, 1100)); }, [](double v) { return v > 6; });
    check("synth attack: 500 ms attack is quiet at 30 ms (dB re 1 s) (control: attack 0)", [&](bool c) { sbase(P); P[kAAtt] = c ? 0 : 500;
          auto x = srun(P, {{0, 1, 60, 1}}, 1.2).M; return db(rms(x, 0.02, 0.04) / rms(x, 0.9, 1.1)); }, [](double v) { return v < -12; });
    check("synth decay: sustain 0 dies away while held (dB at 1.5 s re start) (control: sustain 1)", [&](bool c) { sbase(P); P[kASus] = c ? 1 : 0; P[kADec] = 300;
          auto x = srun(P, {{0, 1, 60, 1}}, 1.6).M; return db(rms(x, 1.4, 1.5) / rms(x, 0.01, 0.05)); }, [](double v) { return v < -60; });
    check("synth release: silent 0.4 s after letting go, 100 ms release (control: key held)", [&](bool c) { sbase(P); P[kARel] = 100;
          std::vector<Ev> ev = {{0, 1, 60, 1}}; if (!c) ev.push_back({0.3, 0, 60, 0}); return db(rms(srun(P, ev, 0.9).M, 0.7, 0.8)); }, [](double v) { return v < -80; });
    check("synth pitch env TO: +12 over 1 s lands an octave up (ratio) (control: amount 0)", [&](bool c) { sbase(P); P[kPEnvMode] = 2; P[kPEnvAmt] = c ? 0 : 12; P[kPEnvTime] = 1000;
          return pitchHz(srun(P, {{0, 1, 48, 1}}, 1.6).M, 1.1, 1.5) / noteHz(48); }, [](double v) { return std::fabs(v - 2) < 0.02; });
    check("synth pitch env TO: halfway it is half way (ratio at 0.5 s) (control: FROM curve)", [&](bool c) { sbase(P); P[kPEnvMode] = c ? 0 : 2; P[kPEnvAmt] = 12; P[kPEnvTime] = 1000;
          return pitchHz(srun(P, {{0, 1, 48, 1}}, 1.0).M, 0.45, 0.55) / noteHz(48); }, [](double v) { return v > 1.35 && v < 1.48; });
    check("synth pitch env FROM: starts 2 octaves up and lands (early/late) (control: amount 0)", [&](bool c) { sbase(P); P[kPEnvAmt] = c ? 0 : 24; P[kPEnvTime] = 200;
          auto x = srun(P, {{0, 1, 48, 1}}, 1.0).M; return pitchHz(x, 0.0, 0.03) / pitchHz(x, 0.5, 0.9); }, [](double v) { return v > 2.0; });
    check("synth FM: B bending A puts energy above the note (dB re total) (control: FM 0)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kBWave] = 0; P[kBOct] = 1; P[kBSemi] = 7; P[kFM] = c ? 0 : 3;
          auto x = srun(P, {{0, 1, 48, 1}}, 0.6).M; return db(above(x, 0.05, 0.3, 400) / rms(x, 0.05, 0.3)); }, [](double v) { return v > -15; });
    check("synth LFO pitch: siren swings 7 st each way (high/low pitch ratio) (control: LFO pitch 0)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kLfoPitch] = c ? 0 : 7; P[kLfoRate] = 0.5f;
          auto x = srun(P, {{0, 1, 60, 1}}, 2.2).M; double hi = 0, lo = 1e9; for (double t = 0.1; t < 2.1; t += 0.1) { double h = pitchHz(x, t, t + 0.1); if (h > 0) { hi = std::max(hi, h); lo = std::min(lo, h); } } return hi / lo; },
          [](double v) { return v > 2.0 && v < 2.6; });
    check("synth LFO volume: square stutter (dB swing, 20 ms windows) (control: LFO volume 0)", [&](bool c) { sbase(P); P[kLfoShape] = 1; P[kLfoRate] = 7; P[kLfoAmp] = c ? 0 : 1;
          auto x = srun(P, {{0, 1, 60, 1}}, 1.0).M; double lo = 1e9, hi = -1e9; for (double t = 0.1; t < 0.9; t += 0.02) { double v = db(rms(x, t, t + 0.02)); lo = std::min(lo, v); hi = std::max(hi, v); } return hi - lo; },
          [](double v) { return v > 30; });
    check("synth width: unison spreads left from right (side/mid dB) (control: width 0)", [&](bool c) { sbase(P); P[kAWave] = 5; P[kUnison] = 7; P[kDetune] = 20; P[kWidth] = c ? 0 : 1;
          auto x = srun(P, {{0, 1, 60, 1}}, 0.8); std::vector<float> s(x.L.size()); for (size_t i = 0; i < s.size(); i++) s[i] = 0.5f * (x.L[i] - x.R[i]); return db(rms(s, 0.2, 0.7) / rms(x.M, 0.2, 0.7)); },
          [](double v) { return v > -12; });
    check("synth unison: 7 detuned saws beat (dB swing, 20 ms windows) (control: unison 1)", [&](bool c) { sbase(P); P[kAWave] = 2; P[kUnison] = c ? 1 : 7; P[kDetune] = 30;
          auto x = srun(P, {{0, 1, 48, 1}}, 2.0).M; double lo = 1e9, hi = -1e9; for (double t = 0.1; t < 1.9; t += 0.02) { double v = db(rms(x, t, t + 0.02)); lo = std::min(lo, v); hi = std::max(hi, v); } return hi - lo; },
          [](double v) { return v > 3; });
    check("synth echo: a 50 ms blip comes back at 330 ms (dB re blip) (control: echo mix 0)", [&](bool c) { sbase(P); P[kEchoMix] = c ? 0 : 0.5f; P[kEchoTime] = 330; P[kARel] = 5;
          auto x = srun(P, {{0, 1, 72, 1}, {0.05, 0, 72, 0}}, 0.6).M; return db(rms(x, 0.335, 0.375) / rms(x, 0.005, 0.045)); }, [](double v) { return v > -12; });
    check("synth glide: second note starts at the first's pitch (ratio at 20 ms) (control: glide 0)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kGlide] = c ? 0 : 400;
          auto x = srun(P, {{0, 1, 48, 1}, {0.3, 0, 48, 0}, {0.3, 1, 60, 1}}, 1.0).M; return pitchHz(x, 0.3, 0.36) / noteHz(60); }, [](double v) { return v < 0.65; });
    check("synth chords: C3, E3 and G3 all sound (weakest, dBFS) (control: only C3)", [&](bool c) { sbase(P); P[kAWave] = 0;
          std::vector<Ev> ev = {{0, 1, 48, 1}}; if (!c) { ev.push_back({0, 1, 52, 1}); ev.push_back({0, 1, 55, 1}); }
          auto x = srun(P, ev, 0.6).M; return db(std::min({tone(x, 0.2, 0.55, noteHz(48)), tone(x, 0.2, 0.55, noteHz(52)), tone(x, 0.2, 0.55, noteHz(55))})); },
          [](double v) { return v > -30; });
    check("synth voices: a 9th key steals the oldest (C2 level, dBFS) (control: 8 keys)", [&](bool c) { sbase(P); P[kAWave] = 0;
          std::vector<Ev> ev; int keys[9] = {36, 50, 53, 57, 60, 64, 67, 71, 74}; for (int i = 0; i < (c ? 8 : 9); i++) ev.push_back({0.01 * i, 1, keys[i], 1});
          auto x = srun(P, ev, 0.6).M; return db(tone(x, 0.3, 0.55, noteHz(36))); }, [](double v) { return v < -60; });
    check("synth noise: noise level adds top (dB above 5 kHz re total) (control: noise 0)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kNoise] = c ? 0 : 0.3f;
          auto x = srun(P, {{0, 1, 48, 1}}, 0.6).M; return db(above(x, 0.2, 0.55, 5000) / rms(x, 0.2, 0.55)); }, [](double v) { return v > -35; });
    check("synth velocity: soft key is quieter (dB) (control: same velocity)", [&](bool c) { sbase(P);
          auto a = srun(P, {{0, 1, 60, 1.0f}}, 0.5).M, b = srun(P, {{0, 1, 60, c ? 1.0f : 0.2f}}, 0.5).M; return db(rms(b, 0.1, 0.4) / rms(a, 0.1, 0.4)); },
          [](double v) { return v < -6; });
    check("synth bend: +12 st doubles the pitch (ratio) (control: no bend)", [&](bool c) { sbase(P); P[kAWave] = 0;
          std::vector<Ev> ev = {{0, 1, 48, 1}}; if (!c) ev.push_back({0.02, 2, 0, 12}); return pitchHz(srun(P, ev, 0.6).M, 0.2, 0.55) / noteHz(48); },
          [](double v) { return std::fabs(v - 2) < 0.01; });
    // STEREO DELAY and SWELL (appended for DEAD CENTER BASS, 2026-11-20)
    check("synth stereo delay: 3.2 ms puts R 63 deg behind L on A1 (deg) (control: 0 ms)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kStereoDelay] = c ? 0 : 3.2f;
          auto x = srun(P, {{0, 1, 33, 1}}, 1.2); return phaseRL(x.L, x.R, 0.3, 1.1, noteHz(33)); }, [](double v) { return std::fabs(v + 63.4) < 3; });
    check("synth stereo delay: still one note in mono, L+R at A1 only 1.4 dB under L (cos 31.7 deg) (dB) (control: 9.1 ms, a half cycle)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kStereoDelay] = c ? 9.09f : 3.2f;
          auto x = srun(P, {{0, 1, 33, 1}}, 1.2); return db(tone(x.M, 0.3, 1.1, noteHz(33)) / tone(x.L, 0.3, 1.1, noteHz(33))); }, [](double v) { return std::fabs(v + 1.40) < 0.3; });
    check("synth swell: 11 s from -8 dB, level at 1 s re 12 s (dB) (control: swell 0)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kSwell] = c ? 0 : 11000; P[kSwellFrom] = -8;
          auto x = srun(P, {{0, 1, 45, 1}}, 12.6); return db(tone(x.M, 0.8, 1.2, noteHz(45)) / tone(x.M, 12.0, 12.4, noteHz(45))); }, [](double v) { return v < -6 && v > -8; });
    check("DEAD CENTER BASS: in at ~-7 dB, full by 11 s, R 63 deg late (swell dB at 1 s) (control: BELL PAD)", [&](bool c) {
          float Q[fsyn::kNumParams]; for (int i = 0; i < fsyn::kNumPresets; i++) if (!strcmp(fsyn::kPresets[i].name, c ? "BELL PAD" : "DEAD CENTER BASS")) fsyn::presetValues(i, Q);
          Q[kLfoAmp] = 0; auto x = srun(Q, {{0, 1, 33, 1}}, 12.6);
          const double ph = phaseRL(x.L, x.R, 11.0, 12.4, noteHz(33)), sw = db(tone(x.M, 0.8, 1.2, noteHz(33)) / tone(x.M, 12.0, 12.4, noteHz(33)));
          return std::fabs(ph + 63.4) < 3 ? sw : 99.0; }, [](double v) { return v < -5.5 && v > -8.5; });
    // REED (the bagpipe layer, appended for DEAD CENTER BASS V2, 2026-11-20)
    check("synth reed: REED 0.4 at +1 oct adds A2 over an A1 sine (A2 re A1, dB) (control: REED 0)", [&](bool c) { sbase(P); P[kAWave] = 0; P[kReed] = c ? 0 : 0.4f; P[kReedOct] = 1;
          auto x = srun(P, {{0, 1, 33, 1}}, 1.2).M; return db(tone(x, 0.3, 1.1, noteHz(45)) / tone(x, 0.3, 1.1, noteHz(33))); }, [](double v) { return v > -20; });
    check("synth reed: it skips the main filter, buzz above 2 kHz with cutoff 100 Hz (dB re total) (control: REED 0)", [&](bool c) { sbase(P); P[kAWave] = 2; P[kCutoff] = 100; P[kKeyTrack] = 0; P[kReed] = c ? 0 : 0.4f;
          auto x = srun(P, {{0, 1, 33, 1}}, 1.2).M; return db(above(x, 0.3, 1.1, 2000) / rms(x, 0.3, 1.1)); }, [](double v) { return v > -40; });
    check("synth reed: REED TONE moves the nasal hump, 3 kHz vs 600 Hz (dB more above 1.5 kHz) (control: same tone)", [&](bool c) { sbase(P); P[kALevel] = 0; P[kReed] = 0.5f; P[kReedOct] = 1;
          P[kReedTone] = 600; auto a = srun(P, {{0, 1, 45, 1}}, 1.0).M; P[kReedTone] = c ? 600 : 3000; auto b = srun(P, {{0, 1, 45, 1}}, 1.0).M;
          return db((above(b, 0.3, 0.9, 1500) / rms(b, 0.3, 0.9)) / (above(a, 0.3, 0.9, 1500) / rms(a, 0.3, 0.9))); }, [](double v) { return v > 6; });
    check("DEAD CENTER BASS V2: the original's sub plus the reed (A1 within 1.5 dB of V1 x vol, reed A2 dB re A1) (control: V1)", [&](bool c) {
          float A[fsyn::kNumParams], B[fsyn::kNumParams];
          for (int i = 0; i < fsyn::kNumPresets; i++) { if (!strcmp(fsyn::kPresets[i].name, "DEAD CENTER BASS")) fsyn::presetValues(i, A); if (!strcmp(fsyn::kPresets[i].name, c ? "DEAD CENTER BASS" : "DEAD CENTER BASS V2")) fsyn::presetValues(i, B); }
          A[kLfoAmp] = B[kLfoAmp] = 0; auto a = srun(A, {{0, 1, 33, 1}}, 12.6).M, b = srun(B, {{0, 1, 33, 1}}, 12.6).M;
          const double sub = db(tone(b, 12.0, 12.4, noteHz(33)) / tone(a, 12.0, 12.4, noteHz(33))) - (B[fsyn::kVolume] - A[fsyn::kVolume]);
          return std::fabs(sub) < 1.5 ? db(tone(b, 12.0, 12.4, noteHz(45)) / tone(b, 12.0, 12.4, noteHz(33))) : -999.0; }, [](double v) { return v > -25 && v < -3; });
    // every trap sound: sounds, under full scale, stops after letting go, finite, centred
    for (int i = 0; i < fsyn::kNumPresets; i++) {
        char name[110]; snprintf(name, sizeof name, "sound %-16s sounds, peak < 0 dBFS (control: silence)", fsyn::kPresets[i].name);
        float Q[fsyn::kNumParams]; fsyn::presetValues(i, Q);
        const bool fx = fsyn::kPresets[i].group == fsyn::gRisers || fsyn::kPresets[i].group == fsyn::gDJ;
        auto x = srun(Q, fx ? std::vector<Ev>{{0, 1, 60, 1}, {2.0, 0, 60, 0}} : std::vector<Ev>{{0, 1, 60, 1}, {0.3, 1, 64, 1}, {0.3, 1, 67, 1}, {2.0, 0, 60, 0}, {2.0, 0, 64, 0}, {2.0, 0, 67, 0}}, fx ? 8.0 : 9.0);
        bool finite = true; double mean = 0; for (float v : x.L) { if (!std::isfinite(v)) finite = false; mean += v; } mean /= x.L.size();
        double pk = db(std::max(peak(x.L), peak(x.R))), level = db(rms(x.M, 0.0, 2.0)), tail = db(std::max(rms(x.L, x.L.size() / SR - 0.3, x.L.size() / SR), rms(x.R, x.R.size() / SR - 0.3, x.R.size() / SR)));
        check(name, [&](bool c) { return c ? -200.0 : (finite && std::fabs(mean) < 2e-3 && tail < -70 ? level : -999.0); },
              [&](double v) { return v > -40 && pk < -0.1; });
        if (pk >= -0.1 || !finite || tail >= -70 || std::fabs(mean) >= 2e-3) printf("      %s: peak %.2f dBFS, level %.1f, tail %.1f dBFS, mean %.5f, finite %d\n", fsyn::kPresets[i].name, pk, level, tail, mean, finite);
    }
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "list") { for (int i = 0; i < kNumPresets; i++) printf("%2d %-12s %s\n", i, kGroupNames[kPresets[i].group], kPresets[i].name); return 0; }
    if (cmd == "one" && argc >= 4) {
        int idx = -1; for (int i = 0; i < kNumPresets; i++) if (std::string(kPresets[i].name) == argv[2]) idx = i;
        if (idx < 0) { fprintf(stderr, "no preset %s\n", argv[2]); return 1; }
        float p[kNumParams]; presetValues(idx, p);
        int note = argc > 4 ? atoi(argv[4]) : 36; double hold = argc > 5 ? atof(argv[5]) : 1.5;
        auto x = run(p, {{0, 1, note, 1}, {hold, 0, note, 0}}, hold + 2.0);
        writeWav(argv[3], x); printf("%s: peak %.2f dBFS, rms %.1f dBFS\n", argv[3], db(peak(x)), db(rms(x, 0, hold))); return 0;
    }
    if (cmd == "slist") { for (int i = 0; i < fsyn::kNumPresets; i++) printf("%2d %-14s %s\n", i, fsyn::kGroupNames[fsyn::kPresets[i].group], fsyn::kPresets[i].name); return 0; }
    if (cmd == "sreel" && argc >= 3) {
        std::vector<float> L, R;
        for (int i = 0; i < fsyn::kNumPresets; i++) {
            float q[fsyn::kNumParams]; fsyn::presetValues(i, q);
            const int g = fsyn::kPresets[i].group; const bool one = g == fsyn::gRisers || g == fsyn::gDJ;
            std::vector<Ev> ev = one ? std::vector<Ev>{{0, 1, 60, 1}, {2.5, 0, 60, 0}} : std::vector<Ev>{{0, 1, 60, 1}, {0.5, 0, 60, 0}, {0.5, 1, 63, 0.8f}, {1.0, 0, 63, 0}, {1.0, 1, 67, 0.9f}, {1.5, 0, 67, 0}, {1.5, 1, 60, 1}, {1.5, 1, 63, 1}, {1.5, 1, 67, 1}, {3.0, 0, 60, 0}, {3.0, 0, 63, 0}, {3.0, 0, 67, 0}};
            auto x = srun(q, ev, one ? 5.0 : 6.0);
            printf("%5.1f s  %s\n", L.size() / SR, fsyn::kPresets[i].name);
            L.insert(L.end(), x.L.begin(), x.L.end()); R.insert(R.end(), x.R.begin(), x.R.end());
        }
        { double pk = std::max(peak(L), peak(R)); if (pk > 0.89) { for (auto &v : L) v *= 0.89 / pk; for (auto &v : R) v *= 0.89 / pk; } }   // a listening reel: kept under -1 dBFS
        writeWav2(argv[2], L, R); printf("%s: %.1f s, peak %.2f dBFS\n", argv[2], L.size() / SR, db(std::max(peak(L), peak(R)))); return 0;
    }
    if (cmd == "reel" && argc >= 3) {
        std::vector<float> all;
        for (int i = 0; i < kNumPresets; i++) {
            float p[kNumParams]; presetValues(i, p);
            // C1 held 1.2 s, then two short hits, then a slide F1 -> C2 overlapping
            auto x = run(p, {{0, 1, 24, 1}, {1.2, 0, 24, 0}, {1.6, 1, 31, 0.9f}, {1.8, 0, 31, 0}, {2.0, 1, 29, 1}, {2.5, 1, 36, 1}, {2.6, 0, 29, 0}, {3.4, 0, 36, 0}}, 4.2);
            printf("%5.1f s  %s\n", all.size() / SR, kPresets[i].name);
            all.insert(all.end(), x.begin(), x.end());
        }
        writeWav(argv[2], all); printf("%s: %.1f s, peak %.2f dBFS\n", argv[2], all.size() / SR, db(peak(all))); return 0;
    }

    // ---------------- the checks ----------------
    float P[kNumParams];
    // 1 the note: A1 (33) plays 55 Hz once the drop is over
    check("pitch: A1 plays 55.0 Hz (control: TUNE +1)", [&](bool c) { base(P); if (c) P[kTune] = 1; return pitchHz(run(P, {{0, 1, 33, 1}}, 1.0), 0.3, 0.9); },
          [](double v) { return std::fabs(v - 55.0) < 0.3; });
    check("pitch: C1 plays 32.70 Hz (control: TUNE -1)", [&](bool c) { base(P); if (c) P[kTune] = -1; return pitchHz(run(P, {{0, 1, 24, 1}}, 1.5), 0.4, 1.4); },
          [](double v) { return std::fabs(v - 32.703) < 0.25; });
    // 2 the drop: early pitch is DROP semitones up (decaying), late pitch is the note
    check("drop: 12 st drop starts near 2x the note (control: DROP 0)", [&](bool c) { base(P); P[kDrop] = c ? 0 : 12; P[kDropTime] = 60;
          auto x = run(P, {{0, 1, 33, 1}}, 1.0); return pitchHz(x, 0.0, 0.035) / pitchHz(x, 0.5, 0.9); },
          [](double v) { return v > 1.5; });
    check("drop: gone by 6 drop-times (ratio late/note) (control: drop time 400 ms)", [&](bool c) { base(P); P[kDrop] = 12; P[kDropTime] = c ? 400 : 30;
          auto x = run(P, {{0, 1, 33, 1}}, 1.0); return pitchHz(x, 0.2, 0.5) / 55.0; },
          [](double v) { return std::fabs(v - 1.0) < 0.01; });
    // 3 length: the tail falls 60 dB over LENGTH while held
    check("length: 1.0 s tail is ~ -30 dB at 0.5 s (control: length 4 s)", [&](bool c) { base(P); P[kLength] = c ? 4 : 1;
          auto x = run(P, {{0, 1, 36, 1}}, 1.0); return db(rms(x, 0.48, 0.52) / rms(x, 0.03, 0.07)); },
          [](double v) { return v < -26 && v > -32; });
    // 4 release: letting go silences it within RELEASE
    check("release: silent 0.2 s after letting go with 60 ms release (control: key held)", [&](bool c) { base(P); P[kLength] = 5; P[kRelease] = 60;
          std::vector<Ev> ev = {{0, 1, 36, 1}}; if (!c) ev.push_back({0.3, 0, 36, 0}); return db(rms(run(P, ev, 0.7), 0.5, 0.6)); },
          [](double v) { return v < -80; });
    // 5 OVERLAP slide: second key while the first is held bends to it, with no new hit (level does not jump up)
    check("overlap: held A1 then E2 bends to E2 (Hz at end) (control: TUNE +1)", [&](bool c) { base(P); P[kSlideMode] = 0; P[kSlideTime] = 100; P[kLength] = 6; if (c) P[kTune] = 1;
          auto x = run(P, {{0, 1, 33, 1}, {0.5, 1, 40, 1}}, 1.2); return pitchHz(x, 0.8, 1.15); },
          [](double v) { return std::fabs(v - noteHz(40)) < 0.6; });
    check("overlap: one 808, A1 gone once E2 lands with A1 held (dBFS at 55 Hz) (control: CHORDS)", [&](bool c) { base(P); P[kSlideMode] = c ? 2 : 0; P[kSlideTime] = 100; P[kLength] = 6;
          auto x = run(P, {{0, 1, 33, 1}, {0.5, 1, 40, 1}}, 1.2); return db(tone(x, 0.8, 1.15, 55.0)); },
          [](double v) { return v < -50; });
    check("overlap: bend is not a new hit (level after / before, dB) (control: gap between keys)", [&](bool c) { base(P); P[kSlideMode] = 0; P[kSlideTime] = 100; P[kLength] = 1.0;
          std::vector<Ev> ev = c ? std::vector<Ev>{{0, 1, 33, 1}, {0.45, 0, 33, 0}, {0.5, 1, 33, 1}} : std::vector<Ev>{{0, 1, 33, 1}, {0.5, 1, 33 + 0, 1}};
          if (!c) { ev = {{0, 1, 33, 1}, {0.5, 1, 35, 1}, {0.52, 0, 33, 0}}; }
          auto x = run(P, ev, 0.8); return db(rms(x, 0.55, 0.6) / rms(x, 0.40, 0.45)); },
          [](double v) { return v < 0; });
    check("overlap: bend takes SLIDE TIME (Hz halfway through a 200 ms slide) (control: 10 ms)", [&](bool c) { base(P); P[kSlideMode] = 0; P[kSlideTime] = c ? 10 : 200; P[kLength] = 6;
          auto x = run(P, {{0, 1, 33, 1}, {0.5, 1, 45, 1}}, 1.0); return pitchHz(x, 0.56, 0.64) / 55.0; },
          [](double v) { return v > 1.25 && v < 1.75; });
    // 6 ALWAYS: after a gap the new hit still starts at the old pitch and bends
    check("always: a re-hit after a gap starts from the last note (control: OVERLAP)", [&](bool c) { base(P); P[kSlideMode] = c ? 0 : 1; P[kSlideTime] = 300; P[kLength] = 6;
          auto x = run(P, {{0, 1, 45, 1}, {0.4, 0, 45, 0}, {0.6, 1, 33, 1}}, 1.4); return pitchHz(x, 0.6, 0.66) / 55.0; },
          [](double v) { return v > 1.4; });
    // 7 CHORDS: two keys sound together
    check("chords: A1 and E2 both sound (weaker of the two, dBFS) (control: OVERLAP)", [&](bool c) { base(P); P[kSlideMode] = c ? 0 : 2; P[kLength] = 6;
          auto x = run(P, {{0, 1, 33, 1}, {0.05, 1, 40, 1}}, 1.0); return db(std::min(tone(x, 0.3, 0.9, 55.0), tone(x, 0.3, 0.9, noteHz(40)))); },
          [](double v) { return v > -20; });
    // 8 click: energy above 1.5 kHz in the first 8 ms
    check("click: knock above 1.5 kHz in the first 8 ms (dBFS) (control: CLICK 0)", [&](bool c) { base(P); P[kClick] = c ? 0 : 1;
          return db(above(run(P, {{0.01, 1, 36, 1}}, 0.2), 0.01, 0.018, 1500)); },
          [](double v) { return v > -40; });
    // 9 drive: the third harmonic rises
    check("drive: 3rd harmonic vs fundamental (dB) (control: DRIVE 0)", [&](bool c) { base(P); P[kDrive] = c ? 0 : 0.6f; P[kLength] = 6;
          auto x = run(P, {{0, 1, 33, 1}}, 1.0); return db(tone(x, 0.3, 0.9, 165) / tone(x, 0.3, 0.9, 55)); },
          [](double v) { return v > -20; });
    for (int shape = 0; shape < 3; shape++) {
        char name[96]; snprintf(name, sizeof name, "drive shape %s: makes harmonics (control: drive 0)", kParams[kDriveShape].choices[shape]);
        check(name, [&](bool c) { base(P); P[kDriveShape] = (float)shape; P[kDrive] = c ? 0 : 0.7f; P[kLength] = 6;
              auto x = run(P, {{0, 1, 33, 1}}, 1.0); return db(above(x, 0.3, 0.9, 400) / rms(x, 0.3, 0.9)); },
              [](double v) { return v > -30; });
    }
    // 10 tone: a low TONE takes the top off a driven 808
    check("tone: energy above 1 kHz with TONE 300 Hz (dB re total) (control: TONE 18 kHz)", [&](bool c) { base(P); P[kDrive] = 1; P[kDriveShape] = 1; P[kTone] = c ? 18000 : 300; P[kLength] = 6;
          auto x = run(P, {{0, 1, 36, 1}}, 1.0); return db(above(x, 0.3, 0.9, 1000) / rms(x, 0.3, 0.9)); },
          [](double v) { return v < -40; });
    // 11 no whistles: heavy HARD drive on a high note (C5, 523 Hz) leaves little energy away from its harmonics
    check("oversampling: off-harmonic energy, C5 hard drive (dB re total) (control: oversampling off)", [&](bool c) { base(P); P[kDrive] = 1; P[kDriveShape] = 1; P[kLength] = 6;
          auto x = run(P, {{0, 1, 72, 1}}, 1.0, c ? 1 : 4); return db(offHarmonic(x, 0.3, 0.6, noteHz(72))); },
          [](double v) { return v < -50; });
    // 12 LAYERED: the layer adds energy above 200 Hz
    for (int lw = 0; lw < 3; lw++) {
        char name[96]; snprintf(name, sizeof name, "layer %s: adds top above 200 Hz (dB re total) (control: LAYER 0)", kParams[kLayerWave].choices[lw]);
        check(name, [&](bool c) { base(P); P[kMode] = 1; P[kLayerWave] = (float)lw; P[kLayer] = c ? 0 : 0.8f; P[kLength] = 6;
              auto x = run(P, {{0, 1, 33, 1}}, 1.0); return db(above(x, 0.3, 0.9, 200) / rms(x, 0.3, 0.9)); },
              [](double v) { return v > -25; });
    }
    // 13 CHIP: the 32-step triangle is a different, stepped wave (odd harmonics of a triangle, 3rd at about -19 dB)
    check("chip: triangle's 3rd harmonic vs fundamental (dB) (control: REAL)", [&](bool c) { base(P); P[kMode] = c ? 0 : 2; P[kCrunch] = 0; P[kLength] = 6;
          auto x = run(P, {{0, 1, 33, 1}}, 1.0); return db(tone(x, 0.3, 0.9, 165) / tone(x, 0.3, 0.9, 55)); },
          [](double v) { return v > -22 && v < -16; });
    check("chip crunch: drop holds its pitch in steps (share of equal cycles) (control: CRUNCH 0)", [&](bool c) { base(P); P[kMode] = 2; P[kCrunch] = c ? 0 : 1; P[kDrop] = 24; P[kDropTime] = 200; P[kLength] = 6;
          // share of cycles whose length equals the one before (within 0.25 sample): steps hold the pitch, a smooth drop never does
          auto x = run(P, {{0, 1, 45, 1}}, 0.4);
          std::vector<double> cr; for (size_t i = 1; i < x.size(); i++) if (x[i - 1] < 0 && x[i] >= 0) cr.push_back(i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]));
          int same = 0; for (size_t i = 2; i < cr.size(); i++) { double a = cr[i] - cr[i - 1], b = cr[i - 1] - cr[i - 2]; if (std::fabs(a - b) < 0.25) same++; }
          return (double)same / std::max<size_t>(1, cr.size() - 2); },
          [](double v) { return v > 0.3; });
    // 14 growl: the level of the body wobbles at GROWL RATE
    check("growl: level wobble at 4 Hz (dB swing in 50 ms windows) (control: GROWL 0)", [&](bool c) { base(P); P[kGrowl] = c ? 0 : 0.9f; P[kGrowlRate] = 4; P[kDrive] = 0.3f; P[kLength] = 20; P[kTone] = 800;
          auto x = run(P, {{0, 1, 33, 1}}, 2.0); double lo = 1e9, hi = -1e9;
          for (double t = 0.5; t < 1.5; t += 0.05) { double v = db(rms(x, t, t + 0.05)); lo = std::min(lo, v); hi = std::max(hi, v); } return hi - lo; },
          [](double v) { return v > 1.5; });
    // 15 velocity
    check("velocity: soft key is quieter (dB) (control: VELOCITY 0)", [&](bool c) { base(P); P[kVelocity] = c ? 0 : 1;
          auto a = run(P, {{0, 1, 36, 1.0f}}, 0.5), b = run(P, {{0, 1, 36, 0.3f}}, 0.5); return db(rms(b, 0.1, 0.4) / rms(a, 0.1, 0.4)); },
          [](double v) { return v < -6; });
    // 16 pitch wheel
    check("bend: +12 st doubles the pitch (ratio) (control: no bend)", [&](bool c) { base(P); P[kLength] = 6;
          std::vector<Ev> ev = {{0, 1, 33, 1}}; if (!c) ev.push_back({0.05, 2, 0, 12}); return pitchHz(run(P, ev, 1.0), 0.3, 0.9) / 55.0; },
          [](double v) { return std::fabs(v - 2) < 0.01; });
    // 16b a trap 808 part (8ths at 140 BPM: re-hits of a ringing 808, overlaps that slide, gaps) never goes past full scale.
    //     Frost Trap measured REESE / GROWLER / MOON BOUNCE at 2x to 3x through this; the layer's phase left its cycle.
    auto trapPart = [&](const float *Q) {
        const double e8 = 60.0 / 140 / 2; struct N { double t, len; int n; } part[] = {{0,3,36},{3,1,36},{4,2,43},{5.5,1,39},{6,2,36},{8,0.5,36},{8.5,0.5,36},{9,3,48},{11.5,1,36},{12,4,41},{15,1,43}};
        std::vector<Ev> ev; for (auto &x : part) { ev.push_back({x.t * e8, 1, x.n, 1}); ev.push_back({(x.t + x.len) * e8, 0, x.n, 0}); }
        return peak(run(Q, ev, 18 * e8 + 1.0));
    };
    {   double worst = 0; const char *wn = "";
        for (int i = 0; i < kNumPresets; i++) { float Q[kNumParams]; presetValues(i, Q); double pk = trapPart(Q); if (pk > worst) { worst = pk; wn = kPresets[i].name; } }
        char name[110]; snprintf(name, sizeof name, "trap part: every 808 stays under full scale (loudest %s, peak) (control: REESE +12 dB)", wn);
        check(name, [&](bool c) { if (!c) return worst; float Q[kNumParams]; for (int i = 0; i < kNumPresets; i++) if (!strcmp(kPresets[i].name, "REESE")) presetValues(i, Q); Q[kVolume] += 12; return trapPart(Q); },
              [](double v) { return v < 0.99; });
    }
    // 16c LOOK AT ME, measured off the song's bass stem (tools/harmonics.py, 2026-11-20): F1 held 2.15 s, its 2nd harmonic
    //     -26 dB and 3rd -30 dB under the fundamental (WARM drive), barely falling while held
    auto lookAtMe = [&](float *Q) { for (int i = 0; i < kNumPresets; i++) if (!strcmp(kPresets[i].name, "LOOK AT ME")) presetValues(i, Q); };
    auto harmDb = [&](const std::vector<float> &x, double t0, double t1, double f0, int k) {   // k-th harmonic vs the 1st (Goertzel, Hann)
        size_t a = (size_t)(t0 * SR), b = std::min(x.size(), (size_t)(t1 * SR)); double h[2];
        for (int j = 0; j < 2; j++) { const double w = 2 * kPi * f0 * (j ? k : 1) / SR; double re = 0, im = 0;
            for (size_t i = a; i < b; i++) { double hw = 0.5 - 0.5 * std::cos(2 * kPi * (i - a) / (b - a)); re += x[i] * hw * std::cos(w * i); im += x[i] * hw * std::sin(w * i); }
            h[j] = std::hypot(re, im); }
        return db(h[1] / h[0]);
    };
    check("LOOK AT ME: 2nd harmonic -26 dB like the song (control: SOFT drive)", [&](bool c) { lookAtMe(P); if (c) P[kDriveShape] = 0;
          return harmDb(run(P, {{0, 1, 29, 1}, {2.15, 0, 29, 0}}, 2.5), 0.3, 2.0, noteHz(29), 2); }, [](double v) { return std::fabs(v + 26) < 2; });
    check("LOOK AT ME: 3rd harmonic -30 dB like the song (control: DRIVE 0)", [&](bool c) { lookAtMe(P); if (c) P[kDrive] = 0;
          return harmDb(run(P, {{0, 1, 29, 1}, {2.15, 0, 29, 0}}, 2.5), 0.3, 2.0, noteHz(29), 3); }, [](double v) { return std::fabs(v + 30) < 2; });
    check("LOOK AT ME: held 2 s it falls under 2 dB (song: 0.9) (control: LENGTH 2.5 s)", [&](bool c) { lookAtMe(P); if (c) P[kLength] = 2.5f;
          auto x = run(P, {{0, 1, 29, 1}, {2.15, 0, 29, 0}}, 2.5); return db(rms(x, 0.2, 0.4) / rms(x, 1.9, 2.1)); }, [](double v) { return v < 2; });
    check("LOOK AT ME: settled on F1 by 0.1 s (control: DROP TIME 60 ms)", [&](bool c) { lookAtMe(P); if (c) P[kDropTime] = 60;
          return 1200 * std::log2(pitchHz(run(P, {{0, 1, 29, 1}}, 0.5), 0.1, 0.2) / noteHz(29)); }, [](double v) { return std::fabs(v) < 8; });
    // 16c2 YEERN 101, measured off the song's bass stem and its drumless intro (tools/yeern_compare.py, 2026-11-25): each hit
    //     starts ~28 st up with a hard knock and is on the note by ~70 ms; held, it is a sine hard-clipped a little off centre
    //     (HARD WARM): 3rd harmonic -17 dB, the 5th ~24 dB under the 3rd (a hard clip's dip; a soft clip's 5th is only ~13
    //     under), 7th -35 dB, a faint 2nd at -32 dB; it holds its level ~0.4 s, then fades (the record's long notes: -1.4 dB at
    //     0.72 s, -7.7 dB at 1.13 s), and is cut dead when the key lets go. The song's roll re-hits it every ~40 ms.
    auto yeern = [&](float *Q) { for (int i = 0; i < kNumPresets; i++) if (!strcmp(kPresets[i].name, "YEERN 101")) presetValues(i, Q); };
    auto yeernHeld = [&](const float *Q) { return run(Q, {{0, 1, 27, 1}, {0.43, 0, 27, 0}}, 0.8); };
    check("HARD WARM: a hard clip with a 2nd harmonic (dB re 1st) (control: HARD)", [&](bool c) { base(P); P[kDrive] = 0.19f; P[kDriveShape] = c ? 1 : 4; P[kLength] = 30;
          return harmDb(yeernHeld(P), 0.15, 0.40, noteHz(27), 2); }, [](double v) { return v > -36 && v < -22; });
    check("YEERN 101: 3rd harmonic -17 dB like the song (control: DRIVE 0)", [&](bool c) { yeern(P); if (c) P[kDrive] = 0;
          return harmDb(yeernHeld(P), 0.15, 0.40, noteHz(27), 3); }, [](double v) { return std::fabs(v + 17.2) < 2.5; });
    check("YEERN 101: 5th harmonic 18+ dB under the 3rd, a hard clip's dip (song: 24) (control: SOFT drive)", [&](bool c) { yeern(P); if (c) P[kDriveShape] = 0;
          auto x = yeernHeld(P); return harmDb(x, 0.15, 0.40, noteHz(27), 3) - harmDb(x, 0.15, 0.40, noteHz(27), 5); }, [](double v) { return v > 18; });
    check("YEERN 101: 7th harmonic -35 dB like the song (control: SOFT drive)", [&](bool c) { yeern(P); if (c) P[kDriveShape] = 0;
          return harmDb(yeernHeld(P), 0.15, 0.40, noteHz(27), 7); }, [](double v) { return std::fabs(v + 35.6) < 3; });
    check("YEERN 101: 2nd harmonic within 5 dB of the song's -32 (control: HARD drive)", [&](bool c) { yeern(P); if (c) P[kDriveShape] = 1;
          return harmDb(yeernHeld(P), 0.15, 0.40, noteHz(27), 2); }, [](double v) { return std::fabs(v + 32.6) < 5; });
    check("YEERN 101: the hit starts far above the note (first 35 ms of a D#2, x the note) (control: DROP 0)", [&](bool c) { yeern(P); if (c) P[kDrop] = 0;
          return pitchHz(run(P, {{0, 1, 39, 1}}, 0.3), 0.0, 0.035) / noteHz(39); }, [](double v) { return v > 1.5; });
    check("YEERN 101: on the note within 1 st by 60-110 ms (song: 0.8) (control: DROP TIME 60 ms)", [&](bool c) { yeern(P); if (c) P[kDropTime] = 60;
          return 12 * std::log2(pitchHz(run(P, {{0, 1, 39, 1}}, 0.3), 0.06, 0.11) / noteHz(39)); }, [](double v) { return std::fabs(v) < 1.0; });
    check("YEERN 101: held 0.43 s it holds its level, dB 0.1 -> 0.33 s (song: -0.2) (control: LENGTH 0.6 s)", [&](bool c) { yeern(P); if (c) P[kLength] = 0.6f;
          auto x = yeernHeld(P); return db(rms(x, 0.30, 0.36) / rms(x, 0.08, 0.14)); }, [](double v) { return v > -0.6; });
    check("YEERN 101: cut dead, dB 0.1 s after the key lets go (control: RELEASE 1000 ms)", [&](bool c) { yeern(P); if (c) P[kRelease] = 1000;
          auto x = yeernHeld(P); return db(rms(x, 0.53, 0.56) / rms(x, 0.30, 0.40)); }, [](double v) { return v < -40; });
    check("YEERN 101: the hit is no higher than the record's (first 35 ms of a D#2, x the note) (control: DROP 36)", [&](bool c) { yeern(P); if (c) P[kDrop] = 36;
          return pitchHz(run(P, {{0, 1, 39, 1}}, 0.3), 0.0, 0.035) / noteHz(39); }, [](double v) { return v < 2.7; });
    check("YEERN 101: the hit knocks, 1 kHz up in its first 12 ms, dB re the held level (control: CLICK 0)", [&](bool c) { yeern(P); if (c) P[kClick] = 0;
          auto x = yeernHeld(P); return db(above(x, 0.0, 0.012, 1000) / rms(x, 0.15, 0.40)); }, [](double v) { return v > -38; });
    check("YEERN 101: the knock's top is taken off, 3 kHz up in its first 12 ms, dB re the held level (control: TONE 6000)", [&](bool c) { yeern(P); if (c) P[kTone] = 6000;
          auto x = yeernHeld(P); return db(above(x, 0.0, 0.012, 3000) / rms(x, 0.15, 0.40)); }, [](double v) { return v < -45; });
    check("YEERN 101: a long note fades like the record's, dB at 1.1 s re 0.15 s (record: -7.7) (control: LENGTH 18 s)", [&](bool c) { yeern(P); if (c) P[kLength] = 18;
          auto x = run(P, {{0, 1, 27, 1}, {1.3, 0, 27, 0}}, 1.5); return db(rms(x, 1.07, 1.15) / rms(x, 0.10, 0.20)); }, [](double v) { return v < -4.5 && v > -9.5; });
    check("YEERN 101: a re-hit 36 ms on drops again, the song's roll (D#2, x the note at 40-75 ms) (control: one hit, held)", [&](bool c) { yeern(P);
          auto x = c ? run(P, {{0, 1, 39, 1}, {0.3, 0, 39, 0}}, 0.5) : run(P, {{0, 1, 39, 1}, {0.035, 0, 39, 0}, {0.036, 1, 39, 1}, {0.3, 0, 39, 0}}, 0.5);
          return pitchHz(x, 0.040, 0.075) / noteHz(39); }, [](double v) { return v > 1.4; });
    // 16d KICK (Frost Trap's kick on the key): its drop falls in Hz, so 60-120 ms in it is still ~3 st up on average, where
    //     REAL's semitone drop is down to ~1.4 st. tools/kick_match compares the four KICK sounds against Frost Trap's own code.
    check("KICK: drop falls in Hz (st up, 60-120 ms in) (control: REAL)", [&](bool c) { base(P); P[kMode] = c ? 0 : 3; P[kDrop] = 28.3f; P[kDropTime] = 28; P[kLength] = 3;
          auto x = run(P, {{0, 1, 30, 1}}, 0.5); return 12 * std::log2(pitchHz(x, 0.06, 0.12) / pitchHz(x, 0.3, 0.45)); }, [](double v) { return v > 2.4; });
    // 17 every preset: sounds, stays under full scale, stops after release, is centred, has no NaN
    for (int i = 0; i < kNumPresets; i++) {
        char name[96]; snprintf(name, sizeof name, "preset %-16s sounds, peak < 0 dBFS (control: silence)", kPresets[i].name);
        float Q[kNumParams]; presetValues(i, Q);
        auto x = run(Q, {{0, 1, 24, 1}, {0.4, 1, 31, 1}, {0.5, 0, 24, 0}, {1.0, 0, 31, 0}}, 3.5);
        bool finite = true; for (float v : x) if (!std::isfinite(v)) finite = false;
        double mean = 0; for (float v : x) mean += v; mean /= x.size();
        double pk = db(peak(x)), level = db(rms(x, 0.0, 1.0)), tail = db(rms(x, 3.2, 3.5));
        check(name, [&](bool c) { return c ? -200.0 : (finite && std::fabs(mean) < 1e-3 && tail < -70 ? level : -999.0); },
              [&](double v) { return v > -40 && pk < -0.1; });
        if (pk >= -0.1 || !finite || tail >= -70) printf("      %s: peak %.2f dBFS, tail %.1f dBFS, mean %.5f, finite %d\n", kPresets[i].name, pk, tail, mean, finite);
    }
    synthChecks();
    printf("\n%d checks passed, %d failed (each check's control was made to fail)\n", passes, fails);
    return fails ? 1 : 0;
}
