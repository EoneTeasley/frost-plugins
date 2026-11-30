// Frost Vocals engine checks and offline renders. No sound is played.
//   build: clang++ -std=c++17 -O2 -arch arm64 tools/vocaltest.cpp -o build/vocaltest
//   build/vocaltest test                         every check, each with its control
//   build/vocaltest tune in.wav out.wav key scale speedMs live [range] [amount]
//   build/vocaltest double in.wav out.wav voices detune delayMs width mix
#include "../src/tune.hpp"
#include "../src/double.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int gOk = 0, gBad = 0;
static void check(bool ok, const char *what, const std::string &detail = "") {
    std::printf("  %s  %s  %s\n", ok ? "ok  " : "FAIL", what, detail.c_str()); (ok ? gOk : gBad)++;
}
static std::string f(const char *fmt, double a = 0, double b = 0, double c = 0) { char s[200]; std::snprintf(s, sizeof s, fmt, a, b, c); return s; }

// a voice-like test tone: harmonics falling 6 dB an octave with two formant bumps, at a pitch curve given in MIDI
static std::vector<float> voice(double sr, double seconds, double (*midiAt)(double), double level = 0.25) {
    size_t n = (size_t)(sr * seconds); std::vector<float> x(n); double ph = 0;
    for (size_t i = 0; i < n; i++) {
        double hz = 440 * std::exp2((midiAt(i / sr) - 69) / 12); ph += hz / sr; ph -= std::floor(ph);
        double s = 0;
        for (int h = 1; h <= 24 && h * hz < 0.45 * sr; h++) {
            double fr = h * hz, g = 1.0 / h * (1 + 2.5 * std::exp(-std::pow((fr - 700) / 180, 2)) + 1.5 * std::exp(-std::pow((fr - 1500) / 250, 2)));
            s += g * std::sin(6.283185307179586 * h * ph + 0.7 * h);
        }
        x[i] = (float)(level * s * 0.4);
    }
    return x;
}
// an independent pitch meter (not the engine's detector): the autocorrelation peak near a guess, over `len` seconds
// wide: search +-3 semitones around the guess over ONE period (a pitch that may be anywhere near), then sharpen
static double meterMidi(const std::vector<float> &x, double sr, double from, double len, double guessMidi, bool wide = false);
static double meterWide(const std::vector<float> &x, double sr, double from, double len, double guessMidi) {
    size_t a = (size_t)(from * sr), n = (size_t)(len * sr); if (a + n > x.size()) return 0;
    double g = sr / (440 * std::exp2((guessMidi - 69) / 12)); int lo = (int)(g / 1.19), hi = (int)(g * 1.19) + 1, m = lo; double best = -2;
    for (int t = lo; t <= hi; t++) { double s = 0, e1 = 0, e2 = 0; for (size_t j = 0; j + t < n; j++) { s += (double)x[a + j] * x[a + j + t]; e1 += (double)x[a + j] * x[a + j]; e2 += (double)x[a + j + t] * x[a + j + t]; }
        double r = s / std::sqrt(e1 * e2 + 1e-20); if (r > best) { best = r; m = t; } }
    return meterMidi(x, sr, from, len, 69 + 12 * std::log2(sr / m / 440));
}
static double meterMidi(const std::vector<float> &x, double sr, double from, double len, double guessMidi, bool wide) {
    if (wide) return meterWide(x, sr, from, len, guessMidi);
    size_t a = (size_t)(from * sr), n = (size_t)(len * sr); if (a + n > x.size()) return 0;
    double g = sr / (440 * std::exp2((guessMidi - 69) / 12)); int k = std::max(1, (int)std::floor(0.5 * n / g)); if (k > 8) k = 8;
    // use the lag of k periods for sharpness
    int lo = (int)std::floor(k * g * 0.955), hi = (int)std::ceil(k * g * 1.045); std::vector<double> r(hi - lo + 3);
    for (int t = lo - 1; t <= hi + 1; t++) { double s = 0, e1 = 0, e2 = 0; for (size_t j = 0; j + t < n; j++) { s += (double)x[a + j] * x[a + j + t]; e1 += (double)x[a + j] * x[a + j]; e2 += (double)x[a + j + t] * x[a + j + t]; }
        r[t - lo + 1] = s / std::sqrt(e1 * e2 + 1e-20); }
    int m = 1; for (int i = 1; i <= hi - lo + 1; i++) if (r[i] > r[m]) m = i;
    double den = r[m - 1] - 2 * r[m] + r[m + 1], t = (lo - 1 + m) + (std::fabs(den) > 1e-12 ? 0.5 * (r[m - 1] - r[m + 1]) / den : 0);
    return 69 + 12 * std::log2(sr / (t / k) / 440);
}
template <class E> static void run(E &e, std::vector<float> &L, std::vector<float> &R, int slice = 208) {
    for (size_t i = 0; i < L.size(); i += slice) { int n = (int)std::min<size_t>(slice, L.size() - i); e.process(L.data() + i, R.data() + i, n); }
}
static std::vector<float> tuned(const std::vector<float> &in, double sr, std::initializer_list<std::pair<int, float>> knobs, int slice = 208, vocaltune::Engine *keep = nullptr) {
    vocaltune::Engine local, &e = keep ? *keep : local; e.prepare(sr, 4096);
    for (auto &k : knobs) e.set(k.first, k.second);
    e.reset(); std::vector<float> L = in, R = in; run(e, L, R, slice); return L;
}
static double rmsDb(const std::vector<float> &x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += (double)x[i] * x[i]; return 10 * std::log10(s / (b - a) + 1e-20); }

static double gFlat(double) { return 56 - 0.30; }                                   // G#3, 30 cents flat
static double gSharpHigh(double) { return 68 + 0.42; }                              // G#4, 42 cents sharp
static double gVib(double t) { return 54 + 0.10 + 0.40 * std::sin(6.283185307179586 * 5.5 * t); }   // F#3 with +-40 cents vibrato
static double gSlide(double t) { return t < 1 ? 54.2 : t < 1.15 ? 54.2 + (56.1 - 54.2) * (t - 1) / 0.15 : 56.1; }
static double gOutOfKey(double) { return 62.1; }                                    // D4: not in C# minor five-note
static double gLow(double) { return 38.3; }                                         // D2, a low voice

static int tests() {
    using namespace vocaltune; const double sr = 48000;
    std::printf("TUNE\n");
    { auto x = voice(sr, 2.0, gFlat);
      auto y = tuned(x, sr, {{kKey, 1}, {kScale, 2}}), c = tuned(x, sr, {{kKey, 1}, {kScale, 2}, {kAmount, 0}});
      double my = meterMidi(y, sr, 0.8, 0.5, 56), mc = meterMidi(c, sr, 0.8, 0.5, 56), mi = meterMidi(x, sr, 0.8, 0.5, 56);
      check(std::fabs(mi - 55.70) < 0.01, "the meter reads the test tone", f("%.2f cents off G#3 (made 30 flat)", (mi - 56) * 100));
      check(std::fabs(my - 56) < 0.02, "a flat G#3 comes out on G#3 (C# minor)", f("%.1f cents off", (my - 56) * 100));
      check(std::fabs(mc - 55.70) < 0.02, "control: Amount 0 leaves it 30 cents flat", f("%.1f cents off", (mc - 56) * 100));
      check(std::fabs(rmsDb(y, 24000, 90000) - rmsDb(x, 24000, 90000)) < 0.7, "level kept", f("%.2f dB change", rmsDb(y, 24000, 90000) - rmsDb(x, 24000, 90000))); }
    { auto x = voice(sr, 2.0, gSharpHigh); auto y = tuned(x, sr, {{kKey, 1}, {kScale, 2}});
      double my = meterMidi(y, sr, 0.8, 0.5, 68, true); check(std::fabs(my - 68) < 0.02, "a sharp G#4 comes down onto G#4", f("lands on MIDI %.2f", my)); }
    { auto x = voice(sr, 2.0, gLow); auto y = tuned(x, sr, {{kRange, 0}}), c = tuned(x, sr, {{kRange, 2}});
      double my = meterMidi(y, sr, 0.8, 0.6, 38), mc = meterMidi(c, sr, 0.8, 0.6, 38);
      check(std::fabs(my - 38) < 0.03, "Low voice range tunes a D2", f("%.1f cents off", (my - 38) * 100));
      check(std::fabs(mc - 38.3) < 0.03, "control: High voice range cannot hear a D2 and leaves it", f("%.1f cents off D2", (mc - 38) * 100)); }
    for (int live = 0; live < 2; live++) {
      auto x = voice(sr, 3.0, gVib); auto y = tuned(x, sr, {{kKey, 1}, {kScale, 2}, {kLive, (float)live}}); auto c = tuned(x, sr, {{kAmount, 0}, {kLive, (float)live}});
      // wobble: the meter over 40 ms steps
      auto wob = [&](const std::vector<float> &s) { double m = 0, v = 0; int k = 0; std::vector<double> r; for (double t = 0.6; t < 2.6; t += 0.02) r.push_back(meterMidi(s, sr, t, 0.04, 54.1));
          for (double q : r) m += q; m /= r.size(); for (double q : r) v += (q - m) * (q - m); (void)k; return std::make_pair(m, std::sqrt(v / r.size()) * 100); };
      auto a = wob(y), b = wob(c);
      check(a.second < (live ? 9.0 : 4.0), live ? "LIVE: vibrato flattened" : "vibrato flattened to a held F#3", f("wobble %.1f cents (was %.1f), centre %.1f cents off", a.second, b.second, (a.first - 54) * 100));
      check(b.second > 20, "control: untouched vibrato reads wide on the same meter", f("%.1f cents", b.second)); }
    { auto x = voice(sr, 2.4, gSlide); auto y = tuned(x, sr, {{kKey, 1}, {kScale, 2}}), s = tuned(x, sr, {{kKey, 1}, {kScale, 2}, {kSpeed, 120}});
      auto between = [&](const std::vector<float> &v) { double ms = 0; for (double t = 0.9; t < 1.5; t += 0.005) { double m = meterMidi(v, sr, t, 0.03, 55, true); if (std::fabs(m - 54) > 0.25 && std::fabs(m - 56) > 0.25) ms += 5; } return ms; };
      double hard = between(y), soft = between(s), raw = between(x);
      check(hard <= 45, "Speed 0: a slide F#3 to G#3 becomes a step", f("%.0f ms between the notes (the slide itself: %.0f ms)", hard, raw));
      check(soft > hard + 40, "control: Speed 120 ms takes longer to arrive", f("%.0f ms", soft)); }
    { auto x = voice(sr, 1.6, gOutOfKey); auto y = tuned(x, sr, {{kKey, 1}, {kScale, 4}}), c = tuned(x, sr, {{kKey, 1}, {kScale, 0}});
      double my = meterMidi(y, sr, 0.7, 0.4, 62, true), mc = meterMidi(c, sr, 0.7, 0.4, 62);
      check(std::fabs(my - 61) < 0.03 || std::fabs(my - 64) < 0.03, "a D in C# minor five-note moves to a note of the scale", f("lands on MIDI %.2f", my));
      check(std::fabs(mc - 62) < 0.03, "control: Every note keeps it on D", f("MIDI %.2f", mc)); }
    { auto x = voice(sr, 1.6, gFlat); auto y = tuned(x, sr, {{kTranspose, 12}}), z = tuned(x, sr, {{kTranspose, -12}, {kLive, 1}});
      double my = meterMidi(y, sr, 0.7, 0.3, 68), mz = meterMidi(z, sr, 0.7, 0.5, 44);
      check(std::fabs(my - 68) < 0.03 && std::fabs(mz - 44) < 0.03, "Transpose +12 and -12 land an octave away, in tune", f("%.1f and %.1f cents off", (my - 68) * 100, (mz - 44) * 100)); }
    { // noise (an S sound) passes: no pitch, level kept, nothing wild
      std::vector<float> x(96000); unsigned s = 7; for (auto &v : x) { s = s * 1664525u + 1013904223u; v = ((s >> 9) / 4194304.0f - 1) * 0.1f; }
      auto y = tuned(x, sr, {{kKey, 1}, {kScale, 2}}); double pk = 0; bool fin = true; for (float v : y) { pk = std::max(pk, (double)std::fabs(v)); fin &= std::isfinite(v); }
      check(fin && pk < 0.2 && std::fabs(rmsDb(y, 9600, 90000) - rmsDb(x, 9600, 90000)) < 1.0, "noise passes at its own level", f("%.2f dB change, peak %.3f", rmsDb(y, 9600, 90000) - rmsDb(x, 9600, 90000), pk)); }
    { std::vector<float> x(48000, 0.f); auto y = tuned(x, sr, {}); double pk = 0; for (float v : y) pk = std::max(pk, (double)std::fabs(v)); check(pk == 0, "silence in, silence out"); }
    { // the delay it reports is the delay it has (Amount 0, a click train)
      for (int live = 0; live < 2; live++) {
        std::vector<float> x(48000, 0.f); for (int i = 4800; i < 48000; i += 9600) x[i] = 0.5f;
        vocaltune::Engine e; auto y = tuned(x, sr, {{kAmount, 0}, {kLive, (float)live}}, 208, &e);
        int at = 0; for (int i = 4800; i < 9600; i++) if (std::fabs(y[i]) > std::fabs(y[at])) at = i;
        double got = (at - 4800) / sr * 1000, rep = e.latency() / sr * 1000;
        check(live ? got < 12 : std::fabs(got - rep) < 12, live ? "LIVE: delay under 12 ms" : "the reported delay is the real one, within one wave", f("real %.1f ms, reported %.1f ms", got, rep)); } }
    { // same render twice, and in different slice sizes
      auto x = voice(sr, 1.5, gVib); vocaltune::Engine e; auto a = tuned(x, sr, {{kKey, 1}, {kScale, 2}}, 208, &e);
      std::vector<float> L = x, R = x; e.reset(); run(e, L, R, 208); bool same = L == a;
      auto b = tuned(x, sr, {{kKey, 1}, {kScale, 2}}, 61); double worst = 0; for (size_t i = 0; i < a.size(); i++) worst = std::max(worst, (double)std::fabs(a[i] - b[i]));
      check(same, "after reset() it renders the same samples again");
      check(worst < 1e-6, "the slice size does not change the sound", f("largest difference %.2g", worst)); }
    { // cost
      auto x = voice(sr, 10.0, gVib); vocaltune::Engine e; e.prepare(sr, 4096); e.set(kKey, 1); e.set(kScale, 2); e.reset(); std::vector<float> L = x, R = x;
      std::clock_t t0 = std::clock(); run(e, L, R, 208); double s = (double)(std::clock() - t0) / CLOCKS_PER_SEC;
      check(s / 10.0 < 0.03, "cost under 3% of one core", f("%.2f%% of a core at 48 kHz, 208-sample slices", s * 10)); }
    std::printf("DOUBLE\n");
    { using namespace vocaldouble; auto x = voice(sr, 2.0, gFlat);
      auto go = [&](std::initializer_list<std::pair<int, float>> knobs, std::vector<float> &L, std::vector<float> &R) { vocaldouble::Engine e; e.prepare(sr, 4096); for (auto &k : knobs) e.set(k.first, k.second); e.reset(); L = x; R = x; run(e, L, R); };
      auto corr = [&](const std::vector<float> &L, const std::vector<float> &R) { double a = 0, b = 0, c = 0; for (size_t i = 24000; i < L.size(); i++) { a += (double)L[i] * R[i]; b += (double)L[i] * L[i]; c += (double)R[i] * R[i]; } return a / std::sqrt(b * c + 1e-20); };
      std::vector<float> L, R, L0, R0, Lw, Rw;
      go({}, L, R); go({{kMix, 0}}, L0, R0); go({{kWidth, 0}}, Lw, Rw);
      double worst = 0; for (size_t i = 0; i < x.size(); i++) worst = std::max(worst, (double)std::fabs(L0[i] - x[i]));
      check(corr(L, R) < 0.75, "the doubled voice is wide (left and right differ)", f("left/right alike %.2f", corr(L, R)));
      check(corr(Lw, Rw) > 0.999, "control: Width 0 is the same both sides", f("%.4f", corr(Lw, Rw)));
      check(worst < 1e-6, "Mix 0 is the untouched voice", f("largest difference %.2g", worst));
      // each copy alone is a few cents off: Mix 100, two voices, hard left = voice 0 (+10 cents)
      std::vector<float> Lc, Rc; go({{kMix, 100}, {kDetune, 25}}, Lc, Rc); double ml = meterMidi(Lc, sr, 0.8, 0.5, 55.7), mr = meterMidi(Rc, sr, 0.8, 0.5, 55.7);
      check(std::fabs((ml - 55.70) * 100 - 25) < 4 && std::fabs((mr - 55.70) * 100 + 25) < 4, "Detune 25: the left copy is 25 cents sharp, the right 25 flat", f("%.1f and %.1f cents", (ml - 55.70) * 100, (mr - 55.70) * 100));
      double lv = rmsDb(L, 24000, 90000) - rmsDb(x, 24000, 90000); check(lv > 0 && lv < 5.5, "level rise from the copies is modest", f("+%.1f dB a side", lv));
      vocaldouble::Engine e; e.prepare(sr, 4096); e.reset(); std::vector<float> A = x, B = x; std::clock_t t0 = std::clock(); for (int k = 0; k < 5; k++) { A = x; B = x; run(e, A, B); }
      double s = (double)(std::clock() - t0) / CLOCKS_PER_SEC; check(s / 10.0 < 0.01, "cost under 1% of one core", f("%.2f%%", s * 10)); }
    std::printf("\n%d ok, %d failed\n", gOk, gBad); return gBad ? 1 : 0;
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "test") return tests();
    if ((mode == "tune" || mode == "double") && argc >= 4) {
        std::vector<std::vector<float>> ch; double sr = 0;
        if (!frost::wav::readChannels(argv[2], ch, sr) || ch.empty()) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
        if (ch.size() == 1) ch.push_back(ch[0]);
        auto arg = [&](int i, double d) { return argc > i ? std::atof(argv[i]) : d; };
        if (mode == "tune") { vocaltune::Engine e; e.prepare(sr, 4096); e.set(vocaltune::kKey, (float)arg(4, 0)); e.set(vocaltune::kScale, (float)arg(5, 0)); e.set(vocaltune::kSpeed, (float)arg(6, 0));
            e.set(vocaltune::kLive, (float)arg(7, 0)); e.set(vocaltune::kRange, (float)arg(8, 1)); e.set(vocaltune::kAmount, (float)arg(9, 100)); e.reset(); run(e, ch[0], ch[1]); }
        else { vocaldouble::Engine e; e.prepare(sr, 4096); e.set(0, (float)arg(4, 0)); e.set(1, (float)arg(5, 10)); e.set(2, (float)arg(6, 22)); e.set(3, (float)arg(7, 100)); e.set(4, (float)arg(8, 50)); e.reset(); run(e, ch[0], ch[1]); }
        ch.resize(2); return frost::wav::writeChannels24(argv[3], ch, sr) ? 0 : 3;
    }
    std::fprintf(stderr, "usage: vocaltest test | tune in out key scale speed live [range amount] | double in out voices detune delay width mix\n"); return 2;
}
