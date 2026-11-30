// FROST CHIP offline: checks of the engine, and renders of the factory sounds to WAV (nothing is played aloud).
//   chiptool test                 the checks, each with a control that must fail
//   chiptool reel <out.wav>       every factory sound, one after another, plus <out>.txt saying when each starts
//   chiptool one <name> <out.wav> one factory sound
//   chiptool reels <out.wav> <group>...   those groups in stereo (pads as held chords)
//   chiptool bitify <in.wav> <out.wav> [noise 0..1] [rate Hz] [metal 0/1]   8-BITIFY a recording (src/bitify.hpp)
#include "../src/chip.hpp"
#include "../src/bitify.hpp"
#include <set>
#include <cstring>
#include <cstdio>
#include <string>
#include <complex>

static const double FS = 48000;

static void writeWav(const char *path, const std::vector<float> &x) {
    FILE *f = fopen(path, "wb"); if (!f) { printf("cannot write %s\n", path); return; }
    uint32_t n = (uint32_t)x.size(), bytes = n * 2, rate = (uint32_t)FS, br = rate * 2, riff = 36 + bytes, fmt = 16;
    uint16_t pcm = 1, ch = 1, align = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (float v : x) { int s = (int)std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767); int16_t w = (int16_t)s; fwrite(&w, 2, 1, f); }
    fclose(f);
}

static void load(chip::Engine &e, int preset) { chipPresetValues(preset, e.p.v); }
static int findPreset(const char *name) { for (int i = 0; i < kNumChipPresets; i++) if (!strcasecmp(name, kChipPresets[i].name)) return i; return -1; }
static double rmsOf(const std::vector<float> &x) { double s = 0; for (float v : x) s += (double)v * v; return x.empty() ? 0 : std::sqrt(s / x.size()); }

// hold `note` for holdS seconds, then let go and run on for tailS
static std::vector<float> play(chip::Engine &e, int note, double holdS, double tailS, int vel = 110) {
    std::vector<float> out; int h = (int)(holdS * FS), t = (int)(tailS * FS);
    e.noteOn(note, vel);
    for (int i = 0; i < h; i++) out.push_back((float)e.process());
    e.noteOff(note);
    for (int i = 0; i < t; i++) out.push_back((float)e.process());
    return out;
}

static void fft(std::vector<std::complex<double>> &a) {
    size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = -2 * chip::kPi / len; std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) { std::complex<double> w(1); for (size_t k = 0; k < len / 2; k++) { auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } }
    }
}
// magnitude spectrum of the first 2^16 samples from `from`, Blackman-Harris window
static std::vector<double> spectrum(const std::vector<float> &x, size_t from) {
    const size_t N = 65536; std::vector<std::complex<double>> a(N);
    for (size_t i = 0; i < N; i++) {
        double w = 0.35875 - 0.48829 * std::cos(2 * chip::kPi * i / N) + 0.14128 * std::cos(4 * chip::kPi * i / N) - 0.01168 * std::cos(6 * chip::kPi * i / N);
        a[i] = (from + i < x.size() ? x[from + i] : 0.0) * w;
    }
    fft(a); std::vector<double> m(N / 2); for (size_t i = 0; i < N / 2; i++) m[i] = std::abs(a[i]); return m;
}
static double peakHz(const std::vector<float> &x, size_t from, double lo = 30, double hi = 20000) {
    auto m = spectrum(x, from); const double bin = FS / 65536; size_t b = 0;
    for (size_t i = (size_t)(lo / bin); i < (size_t)(hi / bin); i++) if (m[i] > m[b]) b = i;
    double a = std::log(m[b - 1] + 1e-30), c = std::log(m[b + 1] + 1e-30), bb = std::log(m[b] + 1e-30);
    return (b + 0.5 * (a - c) / (a - 2 * bb + c)) * bin;
}
// the loudest thing below 18 kHz that is NOT a harmonic of f0, in dB under the fundamental
static double aliasDb(const std::vector<float> &x, double f0) {
    auto m = spectrum(x, 4800); const double bin = FS / 65536; double fund = 0, worst = 0;
    for (size_t i = (size_t)(40 / bin); i < (size_t)(18000 / bin); i++) {
        double f = i * bin, h = f / f0, off = std::fabs(h - std::round(h)) * f0;
        if (std::round(h) == 1 && off < 4 * bin) fund = std::max(fund, m[i]);
        if (off > 8 * bin) worst = std::max(worst, m[i]);            // well clear of every harmonic's window skirt
    }
    return 20 * std::log10(worst / fund + 1e-30);
}
// a square made the lazy way (sampled, not averaged): the control for the aliasing check
static std::vector<float> naiveSquare(double f0, double secs) {
    std::vector<float> x; double ph = 0; for (int i = 0; i < (int)(secs * FS); i++) { x.push_back(ph < 0.5 ? 0.25f : -0.25f); ph += f0 / FS; ph -= std::floor(ph); } return x;
}
static double freqWindow(const std::vector<float> &x, double t0, double t1) {      // pitch from upward zero crossings
    size_t a = (size_t)(t0 * FS), b = std::min(x.size() - 1, (size_t)(t1 * FS)); double first = -1, last = -1; int n = 0;
    for (size_t i = a + 1; i <= b; i++) if (x[i - 1] < 0 && x[i] >= 0) { double z = i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]); if (first < 0) first = z; last = z; n++; }
    return n > 1 ? (n - 1) * FS / (last - first) : 0;
}

static int fails = 0;
static void check(const char *what, bool ok, const std::string &detail) { printf("%-74s %s  %s\n", what, ok ? "ok  " : "FAIL", detail.c_str()); fails += !ok; }
static std::string fmt(const char *f, double a = 0, double b = 0, double c = 0) { char s[200]; snprintf(s, sizeof s, f, a, b, c); return s; }

static int test() {
    chip::Engine e; e.prepare(FS);
    auto plain = [&](int wave) { for (int i = 0; i < kcNumParams; i++) e.p.v[i] = kChipParams[i].def; e.p.v[kcWave] = (float)wave; e.p.v[kcSustain] = 100; e.clear(); };

    // 1. tuning
    const char *wn[3] = {"pulse", "triangle", "saw"};
    for (int w = 0; w < 3; w++) { plain(w); auto x = play(e, 69, 2.0, 0.1); double f = peakHz(x, 4800); check((std::string("A4 on the ") + wn[w] + " is 440 Hz").c_str(), std::fabs(f - 440) < 0.2, fmt("%.3f Hz", f)); }
    plain(0); e.bend = 1; { auto x = play(e, 69, 2.0, 0.1); double f = peakHz(x, 4800); check("control: the same check with the pitch wheel a semitone up fails it", std::fabs(f - 440) > 20, fmt("%.3f Hz", f)); } e.bend = 0;

    // 2. no aliasing whine on high notes
    for (int w = 0; w < 3; w++) for (int note : {84, 96, 103}) {
        plain(w); e.p.v[kcCrunch] = 0; auto x = play(e, note, 2.0, 0.1); double f0 = 440 * std::pow(2, (note - 69) / 12.0), d = aliasDb(x, f0);
        check((std::string("high ") + wn[w] + fmt(" note %.0f: nothing between its harmonics", note)).c_str(), d < -60, fmt("%.1f dB under the note", d));
    }
    { double f0 = 440 * std::pow(2, (96 - 69) / 12.0); double d = aliasDb(naiveSquare(f0, 2.1), f0); check("control: a square sampled the lazy way whines", d > -45, fmt("%.1f dB under the note", d)); }

    // 3. crunch: the volume falls in at most 16 steps
    auto levels = [&](bool crunch) {          // flat stretches of a fading 220 Hz square: runs of 4+ cycles at one level
        plain(0); e.p.v[kcCrunch] = crunch; e.p.v[kcSustain] = 0; e.p.v[kcDecay] = 1000; e.p.v[kcDuty] = 2;
        auto x = play(e, 57, 1.1, 0.05); std::vector<double> lv;
        for (size_t i = 480; i + 218 < x.size(); i += 218) { double s = 0; for (size_t k = i; k < i + 218; k++) s += std::fabs(x[k]); lv.push_back(s / 218 * 2000); }
        int plateaus = 0, run = 1;
        for (size_t i = 1; i < lv.size(); i++) { if (std::fabs(lv[i] - lv[i - 1]) < 0.6 && lv[i] > 3) run++; else { if (run >= 4) plateaus++; run = 1; } }
        if (run >= 4) plateaus++;
        return plateaus;
    };
    { int c = levels(true), s = levels(false); check("crunch on: a one-second fade is 10 to 16 flat volume steps", c <= 16 && c >= 10, fmt("%.0f steps", c)); check("control: crunch off has no flat steps, it fades smoothly", s == 0, fmt("%.0f steps", s)); }

    // 4. an arpeggio plays its notes in order, at its speed
    { plain(0); e.p.v[kcArp] = 8; e.p.v[kcArpSpeed] = 10; e.p.v[kcArpLoop] = 0;
      auto x = play(e, 60, 0.9, 0.05); const ChipArp &a = kArps[8]; bool ok = true; std::string got;
      for (int i = 0; i < a.n; i++) { double f = freqWindow(x, i * 0.1 + 0.02, i * 0.1 + 0.095), want = 261.6256 * std::pow(2, a.steps[i] / 12.0); ok &= std::fabs(1200 * std::log2(f / want)) < 12; got += fmt("%.0f ", f); }
      double fl = freqWindow(x, 0.75, 0.88), wl = 261.6256 * 4; ok &= std::fabs(1200 * std::log2(fl / wl)) < 12;
      check("FANFARE at 10 notes a second: each tenth is the right note, and the last holds", ok, got + "Hz");
      e.p.v[kcArp] = 0; e.clear(); auto y = play(e, 60, 0.9, 0.05); double f = freqWindow(y, 0.62, 0.69);
      check("control: with the arp off the seventh tenth is NOT two octaves up", std::fabs(1200 * std::log2(f / (261.6256 * 4))) > 100, fmt("%.0f Hz", f)); }

    // 5. slide and sweep move the pitch the way they say
    { plain(0); e.p.v[kcSweep] = 24; auto x = play(e, 57, 1.2, 0.05); double f = freqWindow(x, 0.98, 1.02), want = 220 * std::pow(2, 24.0 / 12);
      check("SWEEP +24: two octaves up after one second", std::fabs(1200 * std::log2(f / want)) < 40, fmt("%.0f Hz, want %.0f", f, want)); }
    { plain(0); e.p.v[kcSlideFrom] = 12; e.p.v[kcSlideTime] = 400; auto x = play(e, 57, 1.0, 0.05); double f0 = freqWindow(x, 0.004, 0.03), f1 = freqWindow(x, 0.5, 0.6);
      check("SLIDE FROM +12: starts near an octave up, lands on the note", std::fabs(1200 * std::log2(f0 / 440)) < 80 && std::fabs(1200 * std::log2(f1 / 220)) < 5, fmt("%.0f Hz then %.0f Hz", f0, f1)); }

    // 6. the noise is the chip's shift register
    { chip::Noise n; int per = 0; uint32_t r0 = n.reg; do { n.clock(false); per++; } while (n.reg != r0 && per < 100000); check("hiss: the shift register repeats every 32767 clocks", per == 32767, fmt("%.0f", per));
      chip::Noise m; for (int i = 0; i < 200; i++) m.clock(true); r0 = m.reg; per = 0; do { m.clock(true); per++; } while (m.reg != r0 && per < 100000); check("metal: the short loop repeats every 93 (or 31) clocks", per == 93 || per == 31, fmt("%.0f", per)); }

    // 7. several keys at once all sound; MONO keeps one
    auto strong = [&](const std::vector<float> &x, double f) { auto m = spectrum(x, 4800); const double bin = FS / 65536; size_t b = (size_t)std::lround(f / bin); double v = 0, top = 0; for (size_t i = b - 3; i <= b + 3; i++) v = std::max(v, m[i]); for (double q : m) top = std::max(top, q); return v > 0.2 * top; };
    for (int mono = 0; mono < 2; mono++) {
        plain(1); e.p.v[kcMono] = (float)mono; std::vector<float> x; e.noteOn(60, 110); e.noteOn(64, 110); e.noteOn(67, 110);
        for (int i = 0; i < (int)(1.8 * FS); i++) x.push_back((float)e.process());
        bool c = strong(x, 261.626), g = strong(x, 391.995);
        if (!mono) check("three keys on the triangle: the lowest and the highest are both there", c && g, ""); else check("control: with MONO on only the last key sounds", !c && g, "");
    }

    // 8. every factory sound: makes sound, never runs away, and goes quiet after the key comes up
    int bad = 0; std::string names;
    for (int i = 0; i < kNumChipPresets; i++) {
        load(e, i); e.clear(); const ChipPreset &ps = kChipPresets[i]; auto x = play(e, ps.note, ps.holdMs / 1000.0, e.tailSeconds() + 3.0);
        float pk = 0; bool fin = true; for (float v : x) { pk = std::max(pk, std::fabs(v)); fin &= std::isfinite(v); }
        float end = 0; for (size_t k = x.size() - 4800; k < x.size(); k++) end = std::max(end, std::fabs(x[k]));
        if (!fin || pk < 0.03f || pk > 0.9f || end > 0.002f) { bad++; names += std::string(ps.name) + fmt(" (peak %.3f, end %.4f) ", pk, end); }
    }
    check(fmt("all %.0f factory sounds: audible, under full scale, silent 3 s after the tail", kNumChipPresets).c_str(), bad == 0, names);
    { load(e, 0); e.clear(); e.noteOn(72, 110); std::vector<float> x; for (int i = 0; i < (int)(4 * FS); i++) x.push_back((float)e.process()); float end = 0; for (size_t k = x.size() - 4800; k < x.size(); k++) end = std::max(end, std::fabs(x[k]));
      check("control: a key that is never let go is NOT silent at the end", end > 0.02f, fmt("%.3f", end)); }

    // 9. HELD KEYS: one voice runs round the keys that are down, low to high, and stops when the last comes up
    { load(e, findPreset("CHORDS")); e.p.v[kcArpSpeed] = 10; e.clear(); std::vector<float> x;
      e.noteOn(64, 110); e.noteOn(60, 110); e.noteOn(67, 110);                      // pressed out of order on purpose
      for (int i = 0; i < (int)(0.4 * FS); i++) x.push_back((float)e.process());
      e.noteOff(64); for (int i = 0; i < (int)(0.2 * FS); i++) x.push_back((float)e.process());      // E comes up: C and G go on
      e.noteOff(60); e.noteOff(67); for (int i = 0; i < (int)(0.6 * FS); i++) x.push_back((float)e.process());
      double want[6] = {261.63, 329.63, 392.0, 261.63, 261.63, 392.0}; bool ok = true; std::string got;
      for (int i = 0; i < 6; i++) { double f = freqWindow(x, i * 0.1 + 0.025, i * 0.1 + 0.092); ok &= std::fabs(1200 * std::log2(f / want[i])) < 15; got += fmt("%.0f ", f); }
      float end = 0; for (size_t k = x.size() - 4800; k < x.size(); k++) end = std::max(end, std::fabs(x[k]));
      check("HELD KEYS, C E G down: C E G C, then with E up C G, then silence", ok && end < 0.002f, got + fmt("Hz, end %.4f", end));
      e.clear(); auto y = play(e, 60, 0.5, 0.05); double f = freqWindow(y, 0.125, 0.192);
      check("control: with one key down the second tenth is still C, not E", std::fabs(1200 * std::log2(f / 261.63)) < 15, fmt("%.0f Hz", f)); }

    // 10. DRUM KIT: a key's name picks the drum
    // how jagged a stretch of sound is: the mean step between samples over the mean size (a low thump is near 0, hiss near 1)
    auto zcr = [&](const std::vector<float> &x, double t0, double t1) { double d = 0, a = 0; for (size_t i = (size_t)(t0 * FS) + 1; i < (size_t)(t1 * FS) && i < x.size(); i++) { d += std::fabs(x[i] - x[i - 1]); a += std::fabs(x[i]); } return d / (a + 1e-12); };
    { load(e, findPreset("DRUM KIT")); e.clear(); auto kick = play(e, 36, 0.1, 0.4); e.clear(); auto hat = play(e, 42, 0.03, 0.2); e.clear(); auto kick2 = play(e, 24, 0.1, 0.4);
      double zk = zcr(kick, 0.05, 0.1), zh = zcr(hat, 0.0, 0.04), zk2 = zcr(kick2, 0.05, 0.1);
      check("DRUM KIT: C is a low thump, F sharp a hiss, and C an octave down is the same thump", zk < 0.1 && zh > 0.5 && std::fabs(zk - zk2) < 0.001, fmt("jaggedness %.3f, %.3f, %.3f", zk, zh, zk2));
      plain(1); auto a = play(e, 36, 0.1, 0.2); e.clear(); auto b = play(e, 42, 0.1, 0.2);
      double za = zcr(a, 0.01, 0.09), zb = zcr(b, 0.01, 0.09);
      check("control: with the kit off those two keys are the same sound six semitones apart", zb / za > 1.3 && zb / za < 1.55, fmt("ratio %.2f", zb / za));
      int quiet = 0; std::string which;
      for (int d = 0; d < 12; d++) { load(e, findPreset("DRUM KIT")); e.clear(); auto x = play(e, 36 + d, 0.05, 1.8); float pk = 0; for (float v : x) pk = std::max(pk, std::fabs(v)); float end = 0; for (size_t k = x.size() - 2400; k < x.size(); k++) end = std::max(end, std::fabs(x[k])); if (pk < 0.03f || end > 0.002f) { quiet++; which += std::string(kChipKit[d].name) + " "; } }
      check("all 12 drums sound and die away", quiet == 0, which);
      auto ring = [&](bool choke) { load(e, findPreset("DRUM KIT")); e.clear(); std::vector<float> x; e.noteOn(46, 110); for (int i = 0; i < (int)(0.1 * FS); i++) x.push_back((float)e.process()); if (choke) { e.noteOn(44, 1); }
          for (int i = 0; i < (int)(0.2 * FS); i++) x.push_back((float)e.process()); double s = 0; for (size_t k = (size_t)(0.2 * FS); k < (size_t)(0.29 * FS); k++) s += x[k] * x[k]; return std::sqrt(s / (0.09 * FS)); };
      double open = ring(false), choked = ring(true);
      check("a pedal hat stops an open hat", choked < open * 0.2, fmt("%.4f against %.4f left ringing", choked, open)); }
      // the tuned hat: keys 60 to 84 are the hat, darker the lower the key, and the top key is the normal hat
      auto jag = [&](int key) { load(e, findPreset("DRUM KIT")); e.clear(); auto x = play(e, key, 0.03, 0.2); return zcr(x, 0.0, 0.04); };
      double j60 = jag(60), j66 = jag(66), j72 = jag(72), j78 = jag(78), j84 = jag(84), jf = jag(42);
      check("TUNED HAT: keys 60 66 72 78 84 get brighter step by step", j60 < j66 && j66 < j72 && j72 < j78 && j78 < j84 && j84 > 2.0 * j60, fmt("jaggedness %.2f %.2f %.2f", j60, j72, j84) + fmt(" (66: %.2f, 78: %.2f)", j66, j78));
      check("and the top key is about as bright as the normal F sharp hat", std::fabs(j84 - jf) < 0.2 * jf, fmt("%.2f against %.2f", j84, jf));
      check("control: the same drum outside the strip does not change with the octave (F sharp, keys 30 and 42)", std::fabs(jag(30) - jf) < 1e-9, fmt("%.4f and %.4f", jag(30), jf));
      { auto ring2 = [&](int chokeKey) { load(e, findPreset("DRUM KIT")); e.clear(); std::vector<float> x; e.noteOn(46, 110); for (int i = 0; i < (int)(0.1 * FS); i++) x.push_back((float)e.process()); if (chokeKey) e.noteOn(chokeKey, 1);
            for (int i = 0; i < (int)(0.2 * FS); i++) x.push_back((float)e.process()); double s = 0; for (size_t k = (size_t)(0.2 * FS); k < (size_t)(0.29 * FS); k++) s += x[k] * x[k]; return std::sqrt(s / (0.09 * FS)); };
        double left = ring2(0), cut = ring2(70);
        check("a tuned hat stops an open hat too", cut < left * 0.2, fmt("%.4f against %.4f left ringing", cut, left)); }

    // 11. MATCH BPM: the arp's speed comes from the tempo, and its steps land on the exact time, not the next 60th of a second
    auto firstChange = [&](const std::vector<float> &x) {       // when the pitch first changes: the first cycle whose length differs from the first cycle's
        std::vector<double> z; for (size_t i = 100; i < x.size(); i++) if (x[i - 1] < 0 && x[i] >= 0) z.push_back(i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]));
        for (size_t k = 2; k < z.size(); k++) if (std::fabs((z[k] - z[k - 1]) - (z[1] - z[0])) > 0.04 * (z[1] - z[0])) return z[k - 1] / FS;
        return -1.0; };
    auto arpAt = [&](int sync, double bpm, double speed) { plain(0); e.p.v[kcArp] = 8; e.p.v[kcArpLoop] = 0; e.p.v[kcArpSync] = (float)sync; e.p.v[kcArpSpeed] = (float)speed; e.tempo = bpm; auto x = play(e, 84, 0.6, 0.05); return firstChange(x); };
    { double a = arpAt(3, 120, 20), b = arpAt(3, 90, 20), c = arpAt(5, 120, 20), d = arpAt(2, 65, 20);
      check("MATCH BPM 1/16 at 120: the arp steps after an eighth of a second", std::fabs(a - 0.125) < 0.002, fmt("%.4f s", a));
      check("the same setting at 90: a sixth of a second (it follows the tempo)", std::fabs(b - 1.0 / 6) < 0.002, fmt("%.4f s", b));
      check("1/32 at 120 is twice as fast; 1/8 triplet at 65 is three a beat", std::fabs(c - 0.0625) < 0.002 && std::fabs(d - 60.0 / 65 / 3) < 0.002, fmt("%.4f s and %.4f s", c, d));
      double f = arpAt(0, 120, 8), g = arpAt(0, 300, 8);
      check("control: on FREE the tempo changes nothing (8 a second at 120 and at 300)", std::fabs(f - g) < 1e-9 && f > 0.12 && f < 0.14, fmt("%.4f s and %.4f s", f, g));
      check("control: FREE steps on the next 60th of a second, so it is late where matched is exact", f - 0.125 > 0.004 && std::fabs(a - 0.125) < 0.002, fmt("free %.4f s, matched %.4f s, wanted 0.1250", f, a)); }
    { load(e, findPreset("CHORDS")); e.p.v[kcArpSync] = 3; e.tempo = 120; e.clear(); std::vector<float> x; e.noteOn(60, 110); e.noteOn(64, 110); e.noteOn(67, 110);
      for (int i = 0; i < (int)(0.5 * FS); i++) x.push_back((float)e.process());
      double w[4] = {261.63, 329.63, 392.0, 261.63}; bool ok = true; std::string got; for (int i = 0; i < 4; i++) { double f = freqWindow(x, i * 0.125 + 0.02, i * 0.125 + 0.115); ok &= std::fabs(1200 * std::log2(f / w[i])) < 15; got += fmt("%.0f ", f); }
      check("HELD KEYS matched to the tempo: C E G C, an eighth of a second each", ok, got + "Hz"); e.tempo = 120; }

    // 12. GENESIS FM: four sine operators. Every partial lands on a harmonic of the key; depth and fall set the brightness
    auto centroid = [&](const std::vector<float> &x, size_t from) { auto m = spectrum(x, from); const double bin = FS / 65536; double a = 0, b = 0; for (size_t i = (size_t)(40 / bin); i < (size_t)(16000 / bin); i++) { a += i * bin * m[i] * m[i]; b += m[i] * m[i]; } return a / (b + 1e-30); };
    { plain(4); auto x = play(e, 69, 2.0, 0.1); double d = aliasDb(x, 440), f = peakHz(x, 4800, 300, 600);
      check("GENESIS FM, A4 (two pairs, ratios 1 1 2): every partial is a harmonic of 440", d < -55 && std::fabs(f - 440) < 0.3, fmt("%.1f dB between harmonics, %.3f Hz", d, f));
      plain(4); e.p.v[kcFmRatioA] = 0; auto y = play(e, 69, 2.0, 0.1); double dy = aliasDb(y, 440);
      check("control: op 1 at ratio 1/2 puts sound BETWEEN the harmonics (a 220 Hz undertone)", dy > -30, fmt("%.1f dB", dy)); }
    for (int note : {84, 96}) { plain(4); e.p.v[kcCrunch] = 0; auto x = play(e, note, 2.0, 0.1); double f0 = 440 * std::pow(2, (note - 69) / 12.0), d = aliasDb(x, f0);
      check(fmt("high GENESIS FM note %.0f: nothing between its harmonics", note).c_str(), d < -60, fmt("%.1f dB under the note", d)); }
    { plain(4); e.p.v[kcFmDepth] = 0; e.p.v[kcFmFeedback] = 0; auto x = play(e, 57, 1.0, 0.05); plain(4); e.p.v[kcFmDepth] = 85; e.p.v[kcFmFall] = 0; auto y = play(e, 57, 1.0, 0.05);
      double c0 = centroid(x, 4800), c1 = centroid(y, 4800);
      check("FM depth 0 is a pure 220 Hz tone; depth 85 is far brighter", c0 < 260 && c1 > 3 * c0, fmt("centre of the sound %.0f Hz, then %.0f Hz", c0, c1));
      plain(4); e.p.v[kcFmDepth] = 85; e.p.v[kcFmFall] = 250; auto z = play(e, 57, 2.0, 0.05); double early = zcr(z, 0.03, 0.12), late = zcr(z, 1.2, 1.29);
      plain(4); e.p.v[kcFmDepth] = 85; e.p.v[kcFmFall] = 0; auto w = play(e, 57, 2.0, 0.05); double early0 = zcr(w, 0.03, 0.12), late0 = zcr(w, 1.2, 1.29);
      check("FM fall 250 ms: the note starts bright and goes darker (jaggedness)", late < 0.6 * early, fmt("%.3f, then %.3f", early, late));
      check("control: fall 0 stays as bright as it started", std::fabs(late0 - early0) < 0.05 * early0, fmt("%.3f, then %.3f", early0, late0)); }
    { auto pipes = [&](int algo) { plain(4); e.p.v[kcFmAlgo] = (float)algo; e.p.v[kcFmRatioA] = 0; e.p.v[kcFmRatioB] = 2; e.p.v[kcFmRatioC] = 3; e.p.v[kcFmFeedback] = 0; return play(e, 69, 1.5, 0.05); };
      auto o = pipes(7), s = pipes(0);
      check("4 ORGAN PIPES with ratios 1/2 2 3: the 220 Hz pipe is heard", strong(o, 220) && strong(o, 440), "");
      check("control: STACK OF 4 with the same ratios hears only op 4, no 220 Hz pipe", !strong(s, 220), ""); }
    // 13. GAME BOY WAVE: 32 steps of 16 levels, round and round
    { plain(5); auto x = play(e, 69, 2.0, 0.1); double f = peakHz(x, 4800); check("GAME BOY WAVE, soft sine: A4 is 440 Hz", std::fabs(f - 440) < 0.2, fmt("%.3f Hz", f)); }
    for (int shape : {2, 4, 10}) for (int note : {84, 96}) { plain(5); e.p.v[kcWaveShape] = (float)shape; e.p.v[kcCrunch] = 0; auto x = play(e, note, 2.0, 0.1); double f0 = 440 * std::pow(2, (note - 69) / 12.0), d = aliasDb(x, f0);
      check((std::string("high wave note, ") + kChipParams[kcWaveShape].choices[shape] + fmt(" %.0f: nothing between its harmonics", note)).c_str(), d < -60, fmt("%.1f dB under the note", d)); }
    { unsigned char sq[32]; chipWaveShape(4, sq); e.setUserWave(sq);
      plain(5); e.p.v[kcWaveShape] = 4; auto a = play(e, 60, 0.5, 0.05); plain(5); e.p.v[kcWaveShape] = kChipWaveOwn; auto b = play(e, 60, 0.5, 0.05);
      double diff = 0; for (size_t i = 0; i < a.size(); i++) diff = std::max(diff, (double)std::fabs(a[i] - b[i]));
      check("YOUR OWN drawn as the square plays exactly the built-in SQUARE", diff < 1e-6, fmt("largest difference %.2g", diff));
      unsigned char si[32]; chipWaveShape(0, si); e.setUserWave(si); plain(5); e.p.v[kcWaveShape] = kChipWaveOwn; auto c = play(e, 60, 0.5, 0.05);
      double diff2 = 0; for (size_t i = 0; i < a.size(); i++) diff2 = std::max(diff2, (double)std::fabs(a[i] - c[i]));
      unsigned char back[32]; e.userWave(back);
      check("control: redrawn as the soft sine it no longer does, and reads back as drawn", diff2 > 0.02 && !memcmp(back, si, 32), fmt("largest difference %.3f", diff2)); }
    { int gen = 0, gbw = 0; for (int i = 0; i < kNumChipPresets; i++) { gen += kChipPresets[i].group >= cgGenLead && kChipPresets[i].group <= cgGenLow; gbw += kChipPresets[i].group >= cgGbLead && kChipPresets[i].group <= cgGbLow; }
      check("the new pages hold their sounds: GENESIS and GAME BOY", gen >= 25 && gbw >= 25, fmt("%.0f and %.0f", gen, gbw)); }

    // 14. 3D HANDS: each way of moving the sound does what it says, and a control that should NOT change it does not
    {
      auto lr = [&](int note, double holdS, double tailS, std::vector<float> &L, std::vector<float> &R) {
          L.clear(); R.clear(); int h = (int)(holdS * FS), t = (int)(tailS * FS); e.noteOn(note, 110);
          for (int i = 0; i < h + t; i++) { if (i == h) e.noteOff(note); L.push_back((float)e.process()); R.push_back((float)e.lastR); } };
      auto rms = [&](const std::vector<float> &x, double t0, double t1) { double s2 = 0; size_t n = 0; for (size_t i = (size_t)(t0 * FS); i < (size_t)(t1 * FS) && i < x.size(); i++) { s2 += x[i] * x[i]; n++; } return std::sqrt(s2 / std::max<size_t>(1, n)); };
      auto db = [](double a, double b) { return 20 * std::log10((a + 1e-12) / (b + 1e-12)); };
      std::vector<float> L, R, L2, R2;
      // ROOM: left/right
      plain(1); e.p.v[kcRoomX] = 100; lr(60, 0.6, 0.05, L, R); double side = db(rms(R, 0.1, 0.5), rms(L, 0.1, 0.5));
      check("ROOM: moved hard right, the right ear is far louder than the left", side > 10, fmt("%.1f dB", side));
      plain(1); lr(60, 0.6, 0.05, L, R); double mid = 0; for (size_t i = 0; i < L.size(); i++) mid = std::max(mid, (double)std::fabs(L[i] - R[i]));
      check("control: left where it is, both ears are exactly the same", mid == 0, fmt("largest difference %.2g", mid));
      // ROOM: behind you is muffled; the same distance in front is not
      auto hiShare = [&](const std::vector<float> &x, double t0, double t1) { double a = 0, d = 0; for (size_t i = (size_t)(t0 * FS) + 1; i < (size_t)(t1 * FS); i++) { a += x[i] * x[i]; d += (x[i] - x[i - 1]) * (x[i] - x[i - 1]); } return std::sqrt(d / (a + 1e-20)); };
      auto bright = [&](float front) { plain(2); e.p.v[kcRoomFront] = front; lr(57, 0.8, 0.05, L, R); return hiShare(L, 0.2, 0.7); };
      double zf = bright(60), zb = bright(-60), zf2 = bright(60);
      check("ROOM: behind you (front/back -60) the saw is duller than in front (+60)", zb < zf * 0.6, fmt("high share %.3f behind vs %.3f in front", zb, zf));
      check("control: in front twice gives the same", std::fabs(zf - zf2) < 1e-9, fmt("%.4f and %.4f", zf, zf2));
      // ROOM: far away is quieter and wetter
      plain(1); lr(60, 0.5, 1.0, L, R); double nearL = rms(L, 0.1, 0.4), nearTail = rms(L, 0.75, 1.2);
      plain(1); e.p.v[kcRoomFront] = 100; e.p.v[kcRoomX] = 0; e.p.v[kcRoomHeight] = 100; lr(60, 0.5, 1.0, L, R); double farL = rms(L, 0.1, 0.4), farTail = rms(L, 0.75, 1.2);
      check("ROOM: far away (front +100, height +100) is quieter", db(farL, nearL) < -4, fmt("%.1f dB", db(farL, nearL)));
      check("ROOM: and rings on in the stone room after the key is up; at rest it does not", farTail > 1e-4 && nearTail < 1e-6, fmt("tail %.2g far vs %.2g at rest", farTail, nearTail));
      // ROOM: orbit -- the sound swings from one ear to the other in time
      plain(1); e.tempo = 120; e.p.v[kcRoomOrbit] = 5; e.p.v[kcRoomX] = 0; e.p.v[kcRoomFront] = 60; lr(60, 1.0, 0.05, L, R);
      double lmax = -99, lmin = 99; for (double t = 0.05; t < 0.95; t += 0.05) { double b = db(rms(R, t, t + 0.05), rms(L, t, t + 0.05)); lmax = std::max(lmax, b); lmin = std::min(lmin, b); }
      check("ROOM ORBIT 1 BEAT: within a second it passes both ears", lmax > 6 && lmin < -6, fmt("right minus left from %.1f to %.1f dB", lmin, lmax));
      plain(1); e.p.v[kcRoomX] = 0; e.p.v[kcRoomFront] = 60; lr(60, 1.0, 0.05, L, R);
      lmax = -99; lmin = 99; for (double t = 0.05; t < 0.95; t += 0.05) { double b = db(rms(R, t, t + 0.05), rms(L, t, t + 0.05)); lmax = std::max(lmax, b); lmin = std::min(lmin, b); }
      check("control: orbit OFF, it stays put (only the room's echoes differ ear to ear)", lmax - lmin < 1.5, fmt("swing %.2f dB", lmax - lmin));
      // GRAB: tone and brightness
      auto edge = [&](int p, float v) { plain(1); e.p.v[p] = v; lr(57, 0.8, 0.05, L, R); return zcr(L, 0.2, 0.7); };
      double t0 = edge(kcGrabTone, 0), tg = edge(kcGrabTone, 100), tr = edge(kcGrabTone, -100), b0 = edge(kcGrabBright, 0), bu = edge(kcGrabBright, 100), bd = edge(kcGrabBright, -100);
      check("GRAB right (tone +100) is grittier, left (-100) rounder, than at rest", tg > t0 * 1.3 && tr < t0 * 0.8, fmt("edge %.3f / %.3f / %.3f", tr, t0, tg));
      check("GRAB up (bright +100) is brighter, down (-100) darker", bu > b0 * 1.3 && bd < b0 * 0.9, fmt("edge %.3f / %.3f / %.3f", bd, b0, bu));
      // GRAB: space
      plain(1); e.p.v[kcGrabSpace] = 100; lr(60, 0.3, 1.0, L, R); double sp = rms(L, 0.6, 1.0), spR = rms(R, 0.6, 1.0);
      check("GRAB SPACE 100: the sound rings on in both ears after the key is up", sp > 1e-3 && spR > 1e-3, fmt("tail %.4f left, %.4f right", sp, spR));
      // WAVE LAND: its edges ARE the GAME BOY shapes; the middle is neither
      auto wl = [&](int wave, float place, int shape, float tilt = 0) { plain(wave); e.p.v[kcCrunch] = 0; e.p.v[kcLandPlace] = place; e.p.v[kcLandTilt] = tilt; e.p.v[kcWaveShape] = (float)shape; return play(e, 60, 0.4, 0.02); };
      auto maxd = [](const std::vector<float> &a, const std::vector<float> &b) { double d = 0; for (size_t i = 0; i < a.size() && i < b.size(); i++) d = std::max(d, (double)std::fabs(a[i] - b[i])); return d; };
      auto land0 = wl(6, 0, 0), gb0 = wl(5, 0, 0), land100 = wl(6, 100, 0), gb9 = wl(5, 0, 9), landMid = wl(6, 45, 0), landTilt = wl(6, 0, 0, 100);
      check("WAVE LAND at 0 plays exactly SOFT SINE, at 100 exactly BUZZ", maxd(land0, gb0) < 1e-9 && maxd(land100, gb9) < 1e-9, fmt("differences %.2g and %.2g", maxd(land0, gb0), maxd(land100, gb9)));
      check("control: half way it is neither; tilted it is not the soft sine", maxd(landMid, gb0) > 0.02 && maxd(landMid, gb9) > 0.02 && maxd(landTilt, gb0) > 0.02, fmt("%.3f, %.3f, %.3f", maxd(landMid, gb0), maxd(landMid, gb9), maxd(landTilt, gb0)));
      // WAVE LAND: travel changes the wave over time
      auto cyc = [&](const std::vector<float> &x, double t) { std::vector<float> c; size_t a = (size_t)(t * FS); for (size_t i = a; i < a + 184; i++) c.push_back(x[i]); return c; };
      plain(6); e.tempo = 120; e.p.v[kcLandTravel] = 4; e.p.v[kcLandSpan] = 100; e.p.v[kcCrunch] = 0; auto tv = play(e, 69, 1.2, 0.02);
      plain(6); e.p.v[kcCrunch] = 0; auto st = play(e, 69, 1.2, 0.02);
      double moved = maxd(cyc(tv, 0.2), cyc(tv, 1.0)), still = maxd(cyc(st, 0.2), cyc(st, 1.0));
      check("WAVE LAND TRAVEL 1 BAR: the wave a second later is a different wave", moved > 0.05, fmt("difference %.3f", moved));
      check("control: travel OFF, the same wave a second later", still < 1e-6, fmt("difference %.2g", still));
      // SCULPT: a smooth ball is a pure tone; spikes are bright; turning a spiky ball changes it, turning a smooth one does not
      auto harm = [&](const std::vector<float> &x, double f0) { auto m = spectrum(x, 4800); const double bin = FS / 65536; double fund = 0, rest = 0;
          for (int k = 1; k * f0 < 18000; k++) { double pk = 0; for (int d = -3; d <= 3; d++) pk = std::max(pk, m[(size_t)std::lround(k * f0 / bin) + d]); if (k == 1) fund = pk; else rest = std::max(rest, pk); }
          return 20 * std::log10(rest / fund + 1e-30); };
      auto sc = [&](int kind, float spin, int note = 57) { ChipSculpt h; chipSculptStart(kind, h); e.setSculpt(h); plain(7); e.p.v[kcCrunch] = 0; e.p.v[kcSculptSpin] = spin; return play(e, note, 1.6, 0.02); };
      double f57 = 220.0, hBall = harm(sc(0, 0), f57), hSpike = harm(sc(1, 0), f57);
      check("SCULPT: a smooth ball is a pure tone (no harmonic within 70 dB)", hBall < -70, fmt("loudest harmonic %.1f dB", hBall));
      check("SCULPT: a spiky ball is rich (a harmonic within 25 dB)", hSpike > -25, fmt("loudest harmonic %.1f dB", hSpike));
      auto s0 = sc(1, 0), s90 = sc(1, 37), b0s = sc(0, 0), b90 = sc(0, 37);
      check("SCULPT: turning the spiky ball changes the sound", maxd(s0, s90) > 0.02, fmt("difference %.3f", maxd(s0, s90)));
      check("control: turning the smooth ball does not", maxd(b0s, b90) < 1e-6, fmt("difference %.2g", maxd(b0s, b90)));
      { auto x = sc(1, 0, 96); double d = aliasDb(x, 440 * std::pow(2, (96 - 69) / 12.0)); check("SCULPT high note: nothing between its harmonics", d < -60, fmt("%.1f dB under the note", d)); }
      ChipSculpt z = {}; e.setSculpt(z);
    }

    // 15. MAGIC: SPREAD widens the sound into both ears, SHIMMER rings on and climbs an octave, neither runs away
    {
      auto lr = [&](int note, double holdS, double tailS, std::vector<float> &L, std::vector<float> &R) {
          L.clear(); R.clear(); int h = (int)(holdS * FS), t = (int)(tailS * FS); e.noteOn(note, 110);
          for (int i = 0; i < h + t; i++) { if (i == h) e.noteOff(note); L.push_back((float)e.process()); R.push_back((float)e.lastR); } };
      auto corr = [&](const std::vector<float> &L, const std::vector<float> &R, double t0, double t1) { double a = 0, b = 0, c = 0;
          for (size_t i = (size_t)(t0 * FS); i < (size_t)(t1 * FS); i++) { a += L[i] * R[i]; b += L[i] * L[i]; c += R[i] * R[i]; } return a / std::sqrt(b * c + 1e-30); };
      auto rms = [&](const std::vector<float> &x, double t0, double t1) { double s2 = 0; size_t n = 0; for (size_t i = (size_t)(t0 * FS); i < (size_t)(t1 * FS) && i < x.size(); i++) { s2 += x[i] * x[i]; n++; } return std::sqrt(s2 / std::max<size_t>(1, n)); };
      std::vector<float> L, R;
      plain(2); e.p.v[kcCrunch] = 0; e.p.v[kcSpread] = 100; lr(57, 1.5, 0.1, L, R); double cw = corr(L, R, 0.5, 1.4);
      check("SPREAD 100: the two ears differ (a wide sound)", cw < 0.8, fmt("ears alike %.3f", cw));
      plain(2); e.p.v[kcCrunch] = 0; lr(57, 1.5, 0.1, L, R); double mid = 0; for (size_t i = 0; i < L.size(); i++) mid = std::max(mid, (double)std::fabs(L[i] - R[i]));
      check("control: SPREAD 0, both ears are exactly the same", mid == 0, fmt("largest difference %.2g", mid));
      auto tail = [&](float shim) { plain(1); e.p.v[kcCrunch] = 0; e.p.v[kcRelease] = 20; e.p.v[kcShimmer] = shim; lr(60, 0.4, 3.0, L, R); return rms(L, 1.4, 2.4); };
      double t0 = tail(0), t80 = tail(80);
      check("SHIMMER 80: the sound still rings a second after the key is up", t80 > 0.003 && t80 > 300 * (t0 + 1e-9), fmt("%.4f against %.2g without", t80, t0));
      { tail(80); auto m = spectrum(L, (size_t)(0.9 * FS)); auto bin = [&](double f) { size_t k = (size_t)std::lround(f * 65536 / FS); double b = 0; for (size_t j = k - 41; j <= k + 41; j++) b = std::max(b, m[j]); return b; };
        double f0 = 261.6256, up = 20 * std::log10(bin(2 * f0) / bin(f0));
        plain(1); e.p.v[kcCrunch] = 0; auto x = play(e, 60, 2.0, 0.1); auto d = spectrum(x, 4800);
        auto dbin = [&](double f) { size_t k = (size_t)std::lround(f * 65536 / FS); double b = 0; for (size_t j = k - 41; j <= k + 41; j++) b = std::max(b, d[j]); return b; };
        double dry = 20 * std::log10(dbin(2 * f0) / dbin(f0));
        check("SHIMMER: its tail holds the octave above the note (within 30 Hz: it climbs in 50 ms grains)", up > -20, fmt("octave %.1f dB against the note", up));
        check("control: the triangle itself has nothing within 30 Hz of the octave", dry < -60, fmt("%.1f dB", dry)); }
      { plain(2); e.p.v[kcCrunch] = 0; e.p.v[kcShimmer] = 100; e.p.v[kcSpread] = 100; e.p.v[kcRelease] = 20; lr(48, 8.0, 14.0, L, R);
        float pk = 0; bool fin = true; for (size_t i = 0; i < L.size(); i++) { pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(R[i]))); fin &= std::isfinite(L[i]) && std::isfinite(R[i]); }
        double end = rms(L, 21.0, 22.0) + rms(R, 21.0, 22.0), at = rms(L, 7.0, 8.0);
        check("SHIMMER and SPREAD at 100 on an 8 s saw: never past full scale, gone 13 s after", fin && pk < 0.95 && end < 0.0005, fmt("peak %.3f, last second %.5f", pk, end));
        check("control: while it is held it IS loud", at > 0.02, fmt("%.3f", at)); }
      int jg = 0; for (int i = 0; i < kNumChipPresets; i++) jg += kChipPresets[i].group >= cgJungleLead && kChipPresets[i].group <= cgJungleLow;
      check("the JUNGLE page holds its sounds", jg >= 36, fmt("%.0f", jg));
    }

    // 16. DRUM OUTS: each kit drum out of its own output, and the twelve added up are exactly the old single output
    {
      const int kitP = findPreset("DRUM KIT");
      auto kitOn = [&](bool split) { load(e, kitP); e.p.v[kcEchoLevel] = 0; e.p.v[kcKitOuts] = split ? 1.0f : 0.0f; e.clear(); };
      // a busy bar: every drum, some on top of each other, then two seconds of tail
      const int keys[] = {48, 54, 50, 54, 48, 51, 54, 58, 53, 55, 57, 50, 52, 49, 56, 59, 70, 66, 48, 50};
      std::vector<float> M; std::vector<std::vector<float>> D(12);
      auto run = [&] {
          M.clear(); for (auto &d : D) d.clear();
          const int step = (int)(0.11 * FS), n = (int)(sizeof keys / sizeof keys[0]) * step + (int)(2.0 * FS);
          for (int i = 0; i < n; i++) {
              if (i % step == 0 && i / step < (int)(sizeof keys / sizeof keys[0])) e.noteOn(keys[i / step], 100 + (i / step) % 27);
              if (i % step == step / 2 && i / step < (int)(sizeof keys / sizeof keys[0])) e.noteOff(keys[i / step]);
              M.push_back((float)e.process()); for (int d = 0; d < 12; d++) D[d].push_back(e.kitOut[d]);
          } };
      kitOn(false); run(); std::vector<float> M0 = M; float offOut = 0; for (auto &d : D) for (float x : d) offOut = std::max(offOut, std::fabs(x));
      check("DRUM OUTS off: the kit plays on the main output as before, nothing on the drum outputs", offOut == 0 && rmsOf(M0) > 0.01, fmt("drum outputs peak %.2g, main rms %.3f", offOut, rmsOf(M0)));
      kitOn(true); run(); float mainLeft = 0; for (float x : M) mainLeft = std::max(mainLeft, std::fabs(x));
      check("DRUM OUTS on: nothing of the kit is left on the main output", mainLeft == 0, fmt("main peak %.2g", mainLeft));
      auto sumDiff = [&](int skip) { double w = 0; for (size_t i = 0; i < M0.size(); i++) { double s = 0; for (int d = 0; d < 12; d++) if (d != skip) s += D[d][i]; w = std::max(w, std::fabs(s - M0[i])); } return w; };
      check("DRUM OUTS on: the twelve outputs added up are the old main output, sample for sample", sumDiff(-1) < 1e-6, fmt("largest difference %.2g", sumDiff(-1)));
      check("control: leave out the SNARE's output and they no longer add up", sumDiff(2) > 0.01, fmt("largest difference %.3f", sumDiff(2)));
      int wrong = 0; std::string bad;
      for (int dr = 0; dr < 12; dr++) {                         // each drum alone: on its own output, and nowhere else
          kitOn(true); const int key = 36 + dr; e.noteOn(key, 110); double own = 0, other = 0;
          for (int i = 0; i < (int)(1.5 * FS); i++) { if (i == (int)(0.05 * FS)) e.noteOff(key); e.process(); for (int d = 0; d < 12; d++) (d == chipDrumOf(key) ? own : other) += (double)e.kitOut[d] * e.kitOut[d]; }
          if (own < 1e-4 || other != 0) { wrong++; bad += std::string(kChipKit[dr].name) + " "; }
      }
      check("each of the 12 drums comes out of its own output (KICK..CRASH) and no other", wrong == 0, bad);
      kitOn(true); e.p.v[kcKit] = 0; e.clear(); auto x = play(e, 48, 0.3, 0.3); float nk = 0; for (int d = 0; d < 12; d++) nk = std::max(nk, std::fabs(e.kitOut[d]));
      check("control: with the kit off, DRUM OUTS on leaves an ordinary sound on the main output", rmsOf(x) > 0.01 && nk == 0, fmt("main rms %.3f", rmsOf(x)));
    }

    // 17. SHAPES (wave 8): the simple smooth shapes of the main screen's cloud
    printf("\n-- SHAPES\n");
    {
        // the level of harmonic h, in dB under the fundamental (the loudest bin within 3 of each)
        auto harm = [&](const std::vector<float> &x, double f0, int h) {
            auto m = spectrum(x, 4800); const double bin = FS / 65536;
            auto at = [&](double f) { size_t c = (size_t)std::lround(f / bin); double b = 0; for (size_t i = c - 3; i <= c + 3; i++) b = std::max(b, m[i]); return b; };
            return 20 * std::log10(at(h * f0) / at(f0) + 1e-30);
        };
        auto sh = [&](float shape, float bend = 0, float sync = 0, int note = 69) { plain(8); e.p.v[kcCrunch] = 0; e.p.v[kcShape] = shape; e.p.v[kcShapeBend] = bend; e.p.v[kcShapeSync] = sync; return play(e, note, 2.0, 0.05); };
        { auto x = sh(200); double f = peakHz(x, 4800); check("A4 on the SHAPES square is 440 Hz", std::fabs(f - 440) < 0.2, fmt("%.3f Hz", f)); }
        { auto x = sh(0); double h2 = harm(x, 440, 2), h3 = harm(x, 440, 3);
          check("SINE is a pure tone: 2nd and 3rd harmonics under -90 dB", h2 < -90 && h3 < -90, fmt("%.1f / %.1f dB", h2, h3)); }
        { auto x = sh(100); double h3 = harm(x, 440, 3); check("control: the TRIANGLE has its 3rd harmonic at about -19 dB", std::fabs(h3 + 19.1) < 1.5, fmt("%.1f dB", h3)); }
        { auto x = sh(200); double h2 = harm(x, 440, 2), h3 = harm(x, 440, 3); check("SQUARE: odd harmonics only (3rd about -9.5 dB, 2nd gone)", std::fabs(h3 + 9.5) < 1.0 && h2 < -60, fmt("3rd %.1f, 2nd %.1f dB", h3, h2)); }
        { auto x = sh(300); double h2 = harm(x, 440, 2); check("SAW: every harmonic (2nd about -6 dB)", std::fabs(h2 + 6.0) < 1.0, fmt("%.1f dB", h2)); }
        { double t = harm(sh(100), 440, 3), s = harm(sh(200), 440, 3), m = harm(sh(150), 440, 3);
          check("halfway from TRIANGLE to SQUARE the 3rd harmonic lies between the two", m > t + 1 && m < s - 1, fmt("%.1f < %.1f < %.1f dB", t, m, s)); }
        { double b = harm(sh(0, 60), 440, 2), c = harm(sh(0, 0), 440, 2);
          check("BEND puts overtones on a sine (2nd harmonic up from nothing)", b > -30 && c < -90, fmt("bent %.1f, straight %.1f dB", b, c)); }
        { auto bright = [&](const std::vector<float> &x) { double s = 0; for (int h = 4; h <= 12; h++) s += std::pow(10, harm(x, 440, h) / 20); return 20 * std::log10(s); };
          double a = bright(sh(0, 0, 60)), b = bright(sh(0, 0, 0));
          check("SYNC makes a sine bright (harmonics 4-12 summed)", a > -20 && b < -80, fmt("synced %.1f, plain %.1f dB", a, b)); }
        // the loudest thing that is not a harmonic of f0, under the loudest harmonic (a synced wave's fundamental is quiet)
        auto alias2 = [&](const std::vector<float> &x, double f0) {
            auto m = spectrum(x, 4800); const double bin = FS / 65536; double top = 0, worst = 0;
            for (size_t i = (size_t)(40 / bin); i < (size_t)(18000 / bin); i++) { double f = i * bin, off = std::fabs(f / f0 - std::round(f / f0)) * f0; if (off < 4 * bin) top = std::max(top, m[i]); if (off > 8 * bin) worst = std::max(worst, m[i]); }
            return 20 * std::log10(worst / top + 1e-30);
        };
        { auto x = sh(0, 0, 100); double h7 = harm(x, 440, 7), h8 = harm(x, 440, 8), h9 = harm(x, 440, 9), d = alias2(x, 440);
          check("full SYNC keeps the note's pitch: its sound sits on 440 Hz's harmonics (7, 8, 9 all there)", d < -80 && h7 > h8 - 10 && h9 > h8 - 10, fmt("7th %.1f 9th %.1f against 8th %.1f dB", h7 - h8, h9 - h8, d)); }
        // full sync at the very top (C7) puts 8 jumps in every cycle: held to -50 dB there, -60 everywhere else
        for (float shape : {200.0f, 300.0f}) for (float sync : {0.0f, 100.0f}) for (int note : {84, 96}) {
            auto x = sh(shape, 0, sync, note); double d = alias2(x, 440 * std::pow(2, (note - 69) / 12.0)), lim = sync > 0 && note == 96 ? -50 : -60;
            check(fmt("high SHAPES note %.0f (shape %.0f, sync %.0f): nothing between its harmonics", note, shape, sync).c_str(), d < lim, fmt("%.1f dB under the note", d));
        }
        { auto a = sh(250), b = sh(250); bool same = a == b; e.p.v[kcShape] = 0;
          check("the same shape plays the same samples twice (the table is rebuilt, not left over)", same, ""); }
    }

    // 18. DRUM KIT SOUNDS: each kit drum can be swapped to a factory drum sound (the DRUMS screen)
    printf("\n-- DRUM KIT SOUNDS\n");
    {
      const int kitP = findPreset("DRUM KIT");
      int missing = 0; std::string miss;
      for (int c = 0; c < kNumKitSounds; c++) if (chipPresetNamed(kChipKitSounds[c].name) < 0) { missing++; miss += std::string(kChipKitSounds[c].name) + " "; }
      check("every kit sound names a factory sound that exists", missing == 0, missing ? miss : fmt("%.0f sounds", kNumKitSounds));
      check("control: a made-up name finds nothing, a real one is found", chipPresetNamed("NOT A SOUND") < 0 && chipPresetNamed("CASTLE SNARE") >= 0, "");
      auto kitWith = [&](int drum, int choice) { load(e, kitP); for (int d = 0; d < 12; d++) e.p.v[kcKitSound + d] = 0; if (drum >= 0) e.p.v[kcKitSound + drum] = (float)choice; e.clear(); };
      auto choiceOf = [&](const char *n) { for (int c = 0; c < kNumKitSounds; c++) if (!strcmp(kChipKitSounds[c].name, n)) return c + 1; return 0; };
      // the kick swapped to CASTLE KICK is that factory sound (the kick sits at full loudness, so sample for sample)
      const int ck = choiceOf("CASTLE KICK"), ckP = findPreset("CASTLE KICK"), cs = choiceOf("CASTLE SNARE");
      kitWith(0, ck); auto sw = play(e, 36, 0.15, 0.6);
      load(e, ckP); e.clear(); auto own = play(e, kChipPresets[ckP].note, 0.15, 0.6);
      double worst = 0; for (size_t i = 0; i < sw.size(); i++) worst = std::max(worst, std::fabs((double)sw[i] - (double)own[i]));
      check("the kick swapped to CASTLE KICK plays that factory sound, sample for sample", worst < 1e-6 && rmsOf(sw) > 0.01, fmt("largest difference %.2g", worst));
      kitWith(-1, 0); auto builtin = play(e, 36, 0.15, 0.6); double d0 = 0; for (size_t i = 0; i < sw.size(); i++) d0 = std::max(d0, (double)std::fabs((double)sw[i] - (double)builtin[i]));
      check("control: the built-in kick is a different sound", d0 > 0.01, fmt("largest difference %.3f", d0));
      // only the swapped drum changes
      int changed = 0; std::string which;
      for (int k = 36; k < 48; k++) {
          if (k == 38) continue;
          kitWith(-1, 0); auto a = play(e, k, 0.05, 0.5); kitWith(2, cs); auto b = play(e, k, 0.05, 0.5);
          bool same = true; for (size_t i = 0; i < a.size(); i++) same &= a[i] == b[i];
          if (!same) { changed++; which += std::string(kChipKit[chipDrumOf(k)].name) + " "; }
      }
      check("swapping the snare leaves the other 11 drums sample for sample as they were", changed == 0, which);
      // every sound on every drum: heard, and gone again (no hanging note)
      int bad = 0; std::string badS; float lo = 1e9, hi = 0;
      for (int dr = 0; dr < 12; dr++) for (int c = 1; c <= kNumKitSounds; c++) {
          kitWith(dr, c); auto x = play(e, 36 + dr, 0.05, 2.6); float pk = 0, end = 0;
          for (float v : x) pk = std::max(pk, std::fabs(v));
          for (size_t k = x.size() - 2400; k < x.size(); k++) end = std::max(end, std::fabs(x[k]));
          if (pk < 0.03f || end > 0.002f) { bad++; badS += std::string(kChipKitSounds[c - 1].name) + " on " + kChipKit[dr].name + " "; }
          if (dr == 0) { lo = std::min(lo, pk); hi = std::max(hi, pk); }
      }
      check("every kit sound on every drum (348) is heard and dies away", bad == 0, bad ? badS : fmt("peaks %.2f..%.2f", lo, hi));
      // the TUNED HAT strip follows a swapped closed hat: its top key is the new sound itself, a key lower is lower
      const int th = choiceOf("TIGHT HAT");
      kitWith(6, th); auto top = play(e, 84, 0.03, 0.3); kitWith(6, th); auto f = play(e, 42, 0.03, 0.3);
      bool same = true; for (size_t i = 0; i < top.size(); i++) same &= top[i] == f[i];
      kitWith(6, th); auto low = play(e, 72, 0.03, 0.3); double dl = 0; for (size_t i = 0; i < low.size(); i++) dl = std::max(dl, (double)std::fabs(low[i] - top[i]));
      kitWith(-1, 0); auto plainTop = play(e, 84, 0.03, 0.3); double dp = 0; for (size_t i = 0; i < top.size(); i++) dp = std::max(dp, (double)std::fabs(top[i] - plainTop[i]));
      check("the tuned hat strip follows a swapped closed hat (C7 = the new hat, not the built-in; C6 lower)", same && dp > 0.01 && dl > 0.01, fmt("C7 off the built-in by %.3f, C6 off C7 by %.3f", dp, dl));
      // a swap made while the song plays takes from the drum's next hit
      kitWith(0, 0); e.noteOn(36, 110); for (int i = 0; i < (int)(0.05 * FS); i++) e.process(); e.noteOff(36); for (int i = 0; i < (int)(1.0 * FS); i++) e.process();
      e.p.v[kcKitSound + 0] = (float)choiceOf("SNARE"); auto next = play(e, 36, 0.05, 0.3);
      kitWith(0, choiceOf("SNARE")); auto fresh = play(e, 36, 0.05, 0.3); kitWith(0, 0); auto old = play(e, 36, 0.05, 0.3);
      const double zn = zcr(next, 0.0, 0.04), zf = zcr(fresh, 0.0, 0.04), zo = zcr(old, 0.0, 0.04);      // jaggedness: a snare's noise is jagged, a kick's low tone smooth
      check("a drum swapped while playing takes its new sound from its next hit (kick -> SNARE)", std::fabs(zn - zf) < 0.15 * zf && zn > 2 * zo, fmt("jaggedness: next %.3f, snare %.3f, built-in kick %.3f", zn, zf, zo));
      // DRUM OUTS: a swapped drum still comes out of its own drum's output
      kitWith(0, cs); e.p.v[kcKitOuts] = 1; e.p.v[kcEchoLevel] = 0; e.clear(); e.noteOn(36, 110); double ownO = 0, other = 0;
      for (int i = 0; i < (int)(1.0 * FS); i++) { if (i == 2400) e.noteOff(36); e.process(); for (int d = 0; d < 12; d++) (d == 0 ? ownO : other) += (double)e.kitOut[d] * e.kitOut[d]; }
      check("DRUM OUTS: the kick swapped to a snare sound still comes out of the KICK output", ownO > 1e-4 && other == 0, fmt("own %.3g, others %.3g", ownO, other));
    }

    // 8-BITIFY (src/bitify.hpp): a decaying noise burst, like a shot
    { std::vector<float> x((size_t)FS); uint32_t r = 12345; for (size_t i = 0; i < x.size(); i++) { r = r * 1664525u + 1013904223u; x[i] = (float)(((r >> 8) / 8388608.0 - 1.0) * std::exp(-(double)i / (0.15 * FS))); }
      chip::BitifySettings bs; bs.noise = 0; auto y = chip::bitify(x, FS, bs);
      auto changes = [](const std::vector<float> &v) { size_t c = 0; for (size_t i = 1; i < v.size(); i++) c += v[i] != v[i - 1]; return c; };
      size_t cy = changes(y), cx = changes(x);
      check("8-BITIFY: the wave only moves at RATE (11025 a second) or at a 60th's volume step", cy <= 11025 + 60 && cx > 40000, fmt("output %.0f changes in 1 s (input %.0f)", (double)cy, (double)cx));
      std::set<float> lv(y.begin(), y.end()), lx(x.begin(), x.end());
      check("8-BITIFY: at most 16 levels x 16 volume steps", lv.size() <= 256 && lx.size() > 10000, fmt("%.0f values (input %.0f)", (double)lv.size(), (double)lx.size()));
      double py = 0, px = 0; for (float v : y) py = std::max(py, (double)std::fabs(v)); for (float v : x) px = std::max(px, (double)std::fabs(v));
      check("8-BITIFY: peaks where the recording did", std::fabs(py - px) < 1e-4, fmt("%.4f vs %.4f", py, px));
      bs.noise = 1; auto z = chip::bitify(x, FS, bs); double cor = 0, nz = 0, ny = 0; for (size_t i = 0; i < z.size(); i++) { cor += (double)z[i] * x[i]; nz += (double)z[i] * z[i]; ny += (double)x[i] * x[i]; }
      check("8-BITIFY: NOISE 1 is the chip's own noise, not the recording", std::fabs(cor / std::sqrt(nz * ny)) < 0.05, fmt("correlation with the recording %.3f", cor / std::sqrt(nz * ny)));
    }

    // YOUR SOUND: a recording dropped on the window plays on the keys, 8-bitified (bitify.hpp yourSound + Engine::setYourSound)
    { const double RR = 44100; std::vector<float> rec((size_t)(0.5 * RR)); uint32_t r = 777;
      for (size_t i = 0; i < rec.size(); i++) { r = r * 1664525u + 1013904223u; rec[i] = (float)(0.3 * ((r >> 8) / 8388608.0 - 1.0) * std::exp(-(double)i / (0.1 * RR)) + 0.3 * std::sin(i * 0.05)); }
      float dv[kcNumParams]; for (int i = 0; i < kcNumParams; i++) dv[i] = kChipParams[i].def;
      const std::vector<float> buf = chip::yourSound(rec, RR, FS, chip::yourSettings(dv));
      auto play = [&](bool drop, bool give, int key, size_t n) { chip::Engine y; y.prepare(FS); y.p.v[kcDrop] = drop ? 1 : 0; if (give) y.setYourSound(buf.data(), buf.size());
          y.noteOn(key, 127); std::vector<float> o(n); for (size_t i = 0; i < n; i++) o[i] = (float)y.process(); return o; };
      auto corr = [](const std::vector<float> &a, const std::vector<float> &b, size_t n, size_t step) { double c = 0, x = 0, z = 0; for (size_t i = 0; i < n && i * step < b.size() && i < a.size(); i++) { c += (double)a[i] * b[i * step]; x += (double)a[i] * a[i]; z += (double)b[i * step] * b[i * step]; } return c / std::sqrt(x * z + 1e-30); };
      const size_t n = buf.size() + 4800;
      auto on = play(true, true, 60, n), off = play(false, true, 60, n), none = play(true, false, 60, n);
      check("YOUR SOUND: 44.1 kHz recording moved to 48 kHz keeps its length", std::fabs((double)buf.size() - 0.5 * FS) <= 1, fmt("%.0f samples", (double)buf.size()));
      auto dif = [](const std::vector<float> &a) { std::vector<float> d(a.size() > 1 ? a.size() - 1 : 0); for (size_t i = 0; i < d.size(); i++) d[i] = a[i + 1] - a[i]; return d; };   // steps: what the 12 Hz low-cut leaves alone
      check("YOUR SOUND: C4 plays the 8-bit recording as made, step for step", corr(dif(on), dif(buf), buf.size() - 1, 1) > 0.999, fmt("correlation %.5f (of the waves themselves %.4f, after the low-cut)", corr(dif(on), dif(buf), buf.size() - 1, 1), corr(on, buf, buf.size(), 1)));
      auto c5 = play(true, true, 72, n); double tail = 0, all = 0; for (size_t i = 0; i < n; i++) { all += (double)c5[i] * c5[i]; if (i > buf.size() / 2 + 960) tail += (double)c5[i] * c5[i]; }
      check("YOUR SOUND: C5 plays it twice as fast (every other step) and is done in half the time", corr(c5, buf, buf.size() / 2, 2) > 0.97 && tail / all < 1e-3, fmt("correlation %.4f, after half-time %.1e of it", corr(c5, buf, buf.size() / 2, 2), tail / all));
      check("control: YOUR SOUND off, C4 is the chip's note, not the recording", std::fabs(corr(off, buf, buf.size(), 1)) < 0.1, fmt("correlation %.4f", corr(off, buf, buf.size(), 1)));
      bool sameAsOff = true; for (size_t i = 0; i < n; i++) sameAsOff &= none[i] == off[i];
      check("YOUR SOUND on with nothing dropped yet: the chip plays as usual", sameAsOff, sameAsOff ? "sample for sample" : "differs");
      double po = 0, pc = 0; for (size_t i = 0; i < n; i++) { po = std::max(po, (double)std::fabs(on[i])); pc = std::max(pc, (double)std::fabs(off[i])); }
      check("YOUR SOUND peaks within 6 dB of a chip note at the same level", std::fabs(20 * std::log10(po / pc)) < 6, fmt("%.1f dB vs the chip's %.1f dB", 20 * std::log10(po), 20 * std::log10(pc)));
    }

    printf("\n%s\n", fails ? "FAILED" : "all checks pass");
    return fails ? 1 : 0;
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "test") return test();
    chip::Engine e; e.prepare(FS);
    if (cmd == "bitify" && argc > 3) {                        // 8-BITIFY a recording: mono WAV in (16/24-bit or float, any rate), 48 kHz mono out
        FILE *f = fopen(argv[2], "rb"); if (!f) { printf("cannot read %s\n", argv[2]); return 1; }
        std::vector<unsigned char> d; unsigned char buf[65536]; size_t k; while ((k = fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + k); fclose(f);
        auto u32 = [&](size_t o) { return (uint32_t)d[o] | (uint32_t)d[o + 1] << 8 | (uint32_t)d[o + 2] << 16 | (uint32_t)d[o + 3] << 24; };
        auto u16 = [&](size_t o) { return (uint16_t)(d[o] | d[o + 1] << 8); };
        if (d.size() < 12 || memcmp(d.data(), "RIFF", 4) || memcmp(d.data() + 8, "WAVE", 4)) { printf("not a WAV: %s\n", argv[2]); return 1; }
        int fmtTag = 0, chans = 0, bits = 0; double rate = 0; size_t data = 0, dataLen = 0;
        for (size_t o = 12; o + 8 <= d.size(); ) { uint32_t len = u32(o + 4);
            if (!memcmp(&d[o], "fmt ", 4)) { fmtTag = u16(o + 8); chans = u16(o + 10); rate = u32(o + 12); bits = u16(o + 22); if (fmtTag == 0xFFFE) fmtTag = u16(o + 32); }
            if (!memcmp(&d[o], "data", 4)) { data = o + 8; dataLen = std::min<size_t>(len, d.size() - data); break; }
            o += 8 + len + (len & 1); }
        if (!data || chans < 1 || !(fmtTag == 1 && (bits == 16 || bits == 24)) && !(fmtTag == 3 && bits == 32)) { printf("unsupported WAV (format %d, %d bits)\n", fmtTag, bits); return 1; }
        size_t bps = bits / 8, frames = dataLen / (bps * chans); std::vector<float> x(frames);
        for (size_t i = 0; i < frames; i++) { double acc = 0; for (int c = 0; c < chans; c++) { size_t o = data + (i * chans + c) * bps; double v;
            if (fmtTag == 3) { float fv; memcpy(&fv, &d[o], 4); v = fv; } else if (bits == 16) v = (int16_t)u16(o) / 32768.0; else v = ((int32_t)((uint32_t)d[o] << 8 | (uint32_t)d[o + 1] << 16 | (uint32_t)d[o + 2] << 24) >> 8) / 8388608.0;
            acc += v; } x[i] = (float)(acc / chans); }
        if (rate != FS) { std::vector<float> y((size_t)(frames * FS / rate)); for (size_t i = 0; i < y.size(); i++) { double t = i * rate / FS; size_t j = (size_t)t; double fr = t - j; y[i] = (float)(x[std::min(j, frames - 1)] * (1 - fr) + x[std::min(j + 1, frames - 1)] * fr); } x.swap(y); }
        chip::BitifySettings bs; if (argc > 4) bs.noise = atof(argv[4]); if (argc > 5) bs.rate = atof(argv[5]); if (argc > 6) bs.metal = atoi(argv[6]) != 0;
        writeWav(argv[3], chip::bitify(x, FS, bs)); printf("8-bitified %s -> %s (noise %.2f, rate %.0f Hz%s)\n", argv[2], argv[3], bs.noise, bs.rate, bs.metal ? ", metal" : ""); return 0;
    }
    if (cmd == "one" && argc > 3) {
        int i = findPreset(argv[2]); if (i < 0) { printf("no factory sound called %s\n", argv[2]); return 1; }
        load(e, i); writeWav(argv[3], play(e, kChipPresets[i].note, kChipPresets[i].holdMs / 1000.0, e.tailSeconds() + 0.3)); return 0;
    }
    if ((cmd == "reel" && argc > 2) || (cmd == "reelg" && argc > 3)) {
        std::vector<float> all; std::string cue;
        const bool byGroup = cmd == "reelg";
        int from = byGroup ? 0 : (argc > 3 ? atoi(argv[3]) : 0), to = byGroup ? kNumChipPresets : (argc > 4 ? atoi(argv[4]) : kNumChipPresets);
        for (int i = from; i < to && i < kNumChipPresets; i++) {
            const ChipPreset &ps = kChipPresets[i];
            if (byGroup) { bool want = false; for (int a = 3; a < argc; a++) want |= atoi(argv[a]) == ps.group; if (!want) continue; }
            load(e, i); e.clear();
            char line[160]; snprintf(line, sizeof line, "%6.1f s  %s\n", all.size() / FS, ps.name); cue += line;
            int reps = chipIsInstrument(ps.group) ? 1 : 2;
            for (int r = 0; r < reps; r++) {
                std::vector<float> x;
                if (chipIsInstrument(ps.group) && ps.holdMs >= 250 && e.p.v[kcMono] < 0.5f && e.p.v[kcArp] == 0 && e.p.v[kcWave] != 3) {
                    static const int tune[] = {0, 4, 7, 12, 7, 4, 0};                 // a plain broken chord, so an instrument is heard as one
                    for (int s : tune) { auto y = play(e, ps.note + s - 5, 0.16, 0.02); x.insert(x.end(), y.begin(), y.end()); }
                    auto y = play(e, ps.note - 5, 0.5, std::min(1.2, e.tailSeconds())); x.insert(x.end(), y.begin(), y.end());
                } else if (chipIsInstrument(ps.group)) {
                    for (int s : {0, 0, 3, 5}) { auto y = play(e, ps.note + s, ps.holdMs / 1000.0, 0.12); x.insert(x.end(), y.begin(), y.end()); }
                    auto y = play(e, ps.note, ps.holdMs / 1000.0, std::min(1.0, e.tailSeconds())); x.insert(x.end(), y.begin(), y.end());
                } else x = play(e, ps.note + (r ? -5 : 0), ps.holdMs / 1000.0, std::min(1.2, e.tailSeconds()));
                all.insert(all.end(), x.begin(), x.end());
                all.insert(all.end(), (size_t)(0.25 * FS), 0.0f);
            }
            all.insert(all.end(), (size_t)(0.35 * FS), 0.0f);
        }
        writeWav(argv[2], all);
        std::string t = std::string(argv[2]) + ".txt"; FILE *f = fopen(t.c_str(), "w"); fputs(cue.c_str(), f); fclose(f);
        printf("%s%.1f s -> %s\n", cue.c_str(), all.size() / FS, argv[2]);
        return 0;
    }
    if (cmd == "reels" && argc > 3) {                      // like reelg, in stereo (SPREAD, SHIMMER and ROOM are heard); slow pads play a held chord
        std::vector<float> L, R; std::string cue;
        auto run = [&](const std::vector<int> &keys, double holdS, double tailS) {
            for (int k : keys) e.noteOn(k, 110);
            int h = (int)(holdS * FS), t = (int)(tailS * FS);
            for (int i = 0; i < h + t; i++) { if (i == h) for (int k : keys) e.noteOff(k); L.push_back((float)e.process()); R.push_back((float)e.lastR); } };
        auto gap = [&](double s) { L.insert(L.end(), (size_t)(s * FS), 0.0f); R.insert(R.end(), (size_t)(s * FS), 0.0f); };
        for (int i = 0; i < kNumChipPresets; i++) {
            const ChipPreset &ps = kChipPresets[i];
            bool want = false; for (int a = 3; a < argc; a++) want |= atoi(argv[a]) == ps.group; if (!want) continue;
            load(e, i); e.clear();
            char line[160]; snprintf(line, sizeof line, "%6.1f s  %s\n", L.size() / FS, ps.name); cue += line;
            const size_t seg0 = L.size();
            const bool mono = e.p.v[kcMono] >= 0.5f, arp = e.p.v[kcArp] != 0, noise = e.p.v[kcWave] == 3;
            const double tail = std::min(3.0, e.tailSeconds());
            if (e.p.v[kcAttack] >= 150 && !mono) {          // a pad: a chord held, then another
                run({ps.note - 12, ps.note - 5, ps.note, ps.note + 4}, 2.2, 0.05); run({ps.note - 12, ps.note - 3, ps.note, ps.note + 5}, 2.2, tail);
            } else if (ps.holdMs >= 250 && !mono && !arp && !noise) {
                for (int s : {0, 4, 7, 12, 7, 4, 0}) run({ps.note + s - 5}, 0.16, 0.02);
                run({ps.note - 5}, 0.5, std::min(1.5, tail));
            } else {
                for (int s : {0, 0, 3, 5}) run({ps.note + s}, ps.holdMs / 1000.0, 0.12);
                run({ps.note}, ps.holdMs / 1000.0, std::min(1.2, tail));
            }
            { float sp = 0; for (size_t k = seg0; k < L.size(); k++) sp = std::max(sp, std::max(std::fabs(L[k]), std::fabs(R[k]))); cue.pop_back(); cue += fmt("   peak %.2f\n", sp); }
            gap(0.5);
        }
        FILE *f = fopen(argv[2], "wb"); if (!f) { printf("cannot write %s\n", argv[2]); return 1; }
        uint32_t n = (uint32_t)L.size(), bytes = n * 4, rate = (uint32_t)FS, br = rate * 4, riff = 36 + bytes, fmtLen = 16; uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
        fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmtLen, 4, 1, f);
        fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
        fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
        float pk = 0;
        for (uint32_t i = 0; i < n; i++) for (float v : {L[i], R[i]}) { pk = std::max(pk, std::fabs(v)); int16_t s = (int16_t)std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767); fwrite(&s, 2, 1, f); }
        fclose(f);
        std::string t = std::string(argv[2]) + ".txt"; FILE *g = fopen(t.c_str(), "w"); fputs(cue.c_str(), g); fclose(g);
        printf("%s%.1f s stereo, peak %.3f -> %s\n", cue.c_str(), n / FS, pk, argv[2]);
        return 0;
    }
    if (cmd == "song" && argc > 3) {                       // a whole layered score: see tools/make_layers_project.py for the lines
        FILE *f = fopen(argv[2], "r"); if (!f) { printf("cannot read %s\n", argv[2]); return 1; }
        struct N { long on, off; int key, vel; }; struct L { std::string label; int preset; std::vector<N> notes; std::vector<std::pair<int, float>> set; };
        std::vector<L> layers; double tempo = 120, ppq = 96; char line[400];
        while (fgets(line, sizeof line, f)) {
            char a[200], b[200]; long s, l; int k, v;
            if (sscanf(line, "tempo %lf", &tempo) == 1 || sscanf(line, "ppq %lf", &ppq) == 1) continue;
            if (sscanf(line, "layer %199[^|]|%199[^\n]", a, b) == 2) { int p = findPreset(b); if (p < 0) { printf("no sound called %s\n", b); return 1; } layers.push_back({a, p, {}, {}}); continue; }
            if (sscanf(line, "n %ld %ld %d %d", &s, &l, &k, &v) == 4 && !layers.empty()) layers.back().notes.push_back({s, s + l, k, v});
            int pi; double pv; if (sscanf(line, "p %d %lf", &pi, &pv) == 2 && !layers.empty() && pi >= 0 && pi < kcNumParams) layers.back().set.push_back({pi, (float)pv});      // a control set off the factory sound
        }
        fclose(f);
        double perTick = 60.0 / tempo / ppq * FS; long last = 0; for (auto &l : layers) for (auto &n : l.notes) last = std::max(last, n.off);
        size_t total = (size_t)(last * perTick + 1.5 * FS); std::vector<float> mix(total, 0.0f);
        for (auto &l : layers) {
            chip::Engine en; en.prepare(FS); load(en, l.preset); en.tempo = tempo; for (auto &q : l.set) en.p.v[q.first] = q.second;
            struct E { size_t at; int on, key, vel; }; std::vector<E> evs;
            for (auto &n : l.notes) { evs.push_back({(size_t)(n.on * perTick), 1, n.key, n.vel}); evs.push_back({(size_t)(n.off * perTick), 0, n.key, 0}); }
            std::stable_sort(evs.begin(), evs.end(), [](const E &a, const E &b) { return a.at != b.at ? a.at < b.at : a.on < b.on; });
            std::vector<float> x(total); size_t k = 0;
            for (size_t i = 0; i < total; i++) { while (k < evs.size() && evs[k].at <= i) { if (evs[k].on) en.noteOn(evs[k].key, evs[k].vel); else en.noteOff(evs[k].key); k++; } x[i] = (float)en.process(); mix[i] += x[i]; }
            float pk = 0; for (float v : x) pk = std::max(pk, std::fabs(v));
            std::string p = std::string(argv[3]) + "-" + l.label + ".wav"; writeWav(p.c_str(), x); printf("%-10s %3zu notes, peak %.3f -> %s\n", l.label.c_str(), l.notes.size(), pk, p.c_str());
        }
        float pk = 0; for (float v : mix) pk = std::max(pk, std::fabs(v));
        std::string p = std::string(argv[3]) + "-all-layers.wav"; writeWav(p.c_str(), mix); printf("all layers: %.1f s, peak %.3f -> %s\n", total / FS, pk, p.c_str());
        return 0;
    }
    printf("usage: chiptool test | reel <out.wav> [from to] | one <name> <out.wav> | song <score.txt> <out-prefix>\n");
    return 2;
}
