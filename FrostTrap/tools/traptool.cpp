// Frost Trap's offline tool: renders, the MIDI library, and the checks (every check has a control that must FAIL it).
//   ./traptool test
//   ./traptool render <pattern number or name> <out.wav> [bars=4] [bpm=pattern's] [swing=0]
//        as the plugin plays it at its default knobs: a record rhythm with its record kit (kits/) in the record's key
//   ./traptool kitreel <out.wav>          every drum once, a beat apart, then the hat strip sliding down
//   ./traptool midi <dir>                  every pattern as a .mid (drums, and the 808 part when it has one)
//   ./traptool list
#include "../src/trap_player.hpp"
#include "../src/flp_send.hpp"
#include "../src/record_kits.hpp"
#include "../au/trap_params.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
using namespace trap;

static void writeWav(const char *path, const std::vector<float> &L, const std::vector<float> &R, int sr) {
    FILE *f = fopen(path, "wb"); if (!f) { perror(path); exit(1); }
    uint32_t n = (uint32_t)L.size(), data = n * 2 * 4;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); u32(36 + data); fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(3); u16(2); u32(sr); u32(sr * 8); u16(8); u16(32);
    fwrite("data", 1, 4, f); u32(data);
    for (uint32_t i = 0; i < n; i++) { fwrite(&L[i], 4, 1, f); fwrite(&R[i], 4, 1, f); }
    fclose(f);
}

static int findPattern(const char *s) {
    char *end; long n = strtol(s, &end, 10); if (!*end) return (int)n;
    for (int i = 0; i < kTrapNumPatterns; i++) if (!strcasecmp(kTrapPatterns[i].name, s)) return i;
    fprintf(stderr, "no pattern %s\n", s); exit(1);
}

// render a pattern as the plugin would: the player feeding the kit, in buffers of `block` samples
struct Render { std::vector<float> L, R; long hits = 0, bass = 0; std::vector<long> at; };
static Render renderPattern(int pat, double bars, double bpm, double swing, int sr = 48000, int block = 512, Kit *kitIn = nullptr, int key = 0, bool keepEnds = true) {
    Kit local; Kit &kit = kitIn ? *kitIn : local; kit.prepare(sr);
    Player pl; pl.pattern = pat; pl.swing = swing; pl.key = key;
    Render r; long n = (long)(bars * 4 * 60.0 / bpm * sr); r.L.resize(n); r.R.resize(n);
    double beat = 0, perSample = bpm / 60.0 / sr;
    for (long s = 0; s < n; s += block) {
        int m = (int)std::min<long>(block, n - s);
        struct H { int off; bool end; TrapEvent e; }; std::vector<H> hs;
        pl.run(beat, beat + m * perSample, m, [&](int off, const TrapEvent &e, bool end) { if (keepEnds || !end) hs.push_back({off, end, e}); });
        std::stable_sort(hs.begin(), hs.end(), [](const H &a, const H &b) { return cueBefore(a, b); });
        size_t k = 0;
        for (int i = 0; i < m; i++) {
            while (k < hs.size() && hs[k].off <= i) { const auto &h = hs[k++]; playCue(kit, h.e, h.end, key, base808(pat)); if (h.e.lane != k808) r.at.push_back(s + i); }
            double a, b; kit.process(a, b); r.L[s + i] = (float)a; r.R[s + i] = (float)b;
        }
        beat += m * perSample;
    }
    r.hits = pl.hits; r.bass = pl.bass; return r;
}
static std::vector<float> renderHit(int lane, double vel, double semis, double secs, int sr = 48000, std::function<void(Kit &)> setup = nullptr, std::function<void(Kit &, long)> during = nullptr) {
    Kit kit; kit.prepare(sr); if (setup) setup(kit);
    kit.hit(lane, vel, semis);
    std::vector<float> out((size_t)(secs * sr));
    for (size_t i = 0; i < out.size(); i++) { if (during) during(kit, (long)i); double a, b; kit.process(a, b); out[i] = (float)(0.5 * (a + b)); }
    return out;
}
static double peak(const std::vector<float> &v, size_t a = 0, size_t b = (size_t)-1) { double p = 0; for (size_t i = a; i < std::min(b, v.size()); i++) p = std::max(p, (double)std::fabs(v[i])); return p; }
static double rms(const std::vector<float> &v, size_t a, size_t b) { double s = 0; b = std::min(b, v.size()); for (size_t i = a; i < b; i++) s += v[i] * v[i]; return b > a ? std::sqrt(s / (b - a)) : 0; }
static double db(double x) { return 20 * std::log10(std::max(1e-12, x)); }
// brightness: mean |difference| over mean |value| -- rises with the sound's top end (no FFT needed)
static double bright(const std::vector<float> &v, size_t a, size_t b) { double d = 0, s = 0; for (size_t i = a + 1; i < b; i++) { d += std::fabs(v[i] - v[i - 1]); s += std::fabs(v[i]); } return d / std::max(1e-12, s); }
static double zcHz(const std::vector<float> &v, size_t a, size_t b, int sr) {      // from the first rising zero crossing to the last
    double first = -1, last = -1; int c = 0;
    for (size_t i = a + 1; i < std::min(b, v.size()); i++) if (v[i - 1] < 0 && v[i] >= 0) { double at = i - 1 + v[i - 1] / (v[i - 1] - v[i]); if (first < 0) first = at; last = at; c++; }
    return c > 1 ? (c - 1) * (double)sr / (last - first) : 0;
}
// pitch by autocorrelation (the record 808's harmonics fool zero crossings: KEY C read 42.6 Hz where pYIN reads 33.1)
static double acHz(const std::vector<float> &v, size_t a, size_t b, int sr, double lo = 20, double hi = 200) {
    b = std::min(b, v.size()); int l0 = (int)(sr / hi), l1 = (int)(sr / lo); double best = -1; int bl = 0; std::vector<double> ac;
    for (int lag = l0; lag <= l1 && a + lag < b; lag++) { double s = 0, n0 = 0, n1 = 0;
        for (size_t i = a; i + lag < b; i++) { s += v[i] * v[i + lag]; n0 += v[i] * v[i]; n1 += v[i + lag] * v[i + lag]; }
        double c = s / std::sqrt(n0 * n1 + 1e-12); ac.push_back(c); if (c > best) { best = c; bl = lag; } }
    for (size_t j = 0; j < ac.size(); j++) if (ac[j] >= 0.9 * best && (j == 0 || ac[j] >= ac[j - 1]) && (j + 1 == ac.size() || ac[j] >= ac[j + 1])) { bl = l0 + (int)j; break; }   // the first peak near the best, not a multiple of the period
    return bl ? (double)sr / bl : 0;
}


static int fails = 0, passes = 0;
static void check(bool ok, const char *what, const char *fmt = "", double x = 0, double y = 0) {
    printf("%s %s ", ok ? "  ok  " : "  FAIL", what); printf(fmt, x, y); printf("\n"); (ok ? passes : fails)++;
}

static bool libraryValid(const TrapEvent *ev, const TrapPattern *pats, int np) {
    for (int p = 0; p < np; p++) for (int i = 0; i < pats[p].count; i++) {
        const TrapEvent &e = ev[pats[p].first + i];
        if (e.lane >= kTrapNumLanes || e.tick >= pats[p].bars * 4 * kTrapPPQ || e.vel < 1 || e.vel > 127) return false;
        if (e.lane == kHat && (e.pitch < -24 || e.pitch > 0)) return false;
    }
    return true;
}
// read back the note-ons of a MIDI file we wrote (format 0/1, our own simple shape)
static std::vector<std::pair<uint32_t, int>> noteOns(const std::vector<unsigned char> &f, double *bpm) {
    std::vector<std::pair<uint32_t, int>> out; size_t p = 14;
    while (p + 8 <= f.size()) {
        size_t len = (f[p + 4] << 24) | (f[p + 5] << 16) | (f[p + 6] << 8) | f[p + 7], q = p + 8, end = q + len; uint32_t t = 0;
        while (q < end) {
            uint32_t d = 0; unsigned char c; do { c = f[q++]; d = (d << 7) | (c & 127); } while (c & 128); t += d;
            unsigned char st = f[q++];
            if (st == 0xFF) { unsigned char ty = f[q++]; uint32_t l = 0; do { c = f[q++]; l = (l << 7) | (c & 127); } while (c & 128);
                if (ty == 0x51 && bpm) *bpm = 60e6 / ((f[q] << 16) | (f[q + 1] << 8) | f[q + 2]); q += l; continue; }
            unsigned char k = f[q++], v = f[q++];
            if ((st & 0xF0) == 0x90 && v) out.push_back({t, k});
        }
        p = end;
    }
    return out;
}

static int test() {
    const int sr = 48000;
    printf("library\n");
    check(kTrapNumPatterns >= 160, "library holds every rhythm", "(%g patterns)", kTrapNumPatterns);
    check(libraryValid(kTrapEvents, kTrapPatterns, kTrapNumPatterns), "every hit is on a real drum, inside its pattern");
    { TrapEvent bad[] = {{400, 0, 100, 0, 0}}; TrapPattern bp[] = {{"x", "x", 140, 1, 0, 1}};
      check(!libraryValid(bad, bp, 1), "control: a hit past the end of its bar is caught"); }
    int styles[kTrapNumStyles] = {}; for (int i = 0; i < kTrapNumPatterns; i++) for (int s = 0; s < kTrapNumStyles; s++) if (!strcmp(kTrapPatterns[i].style, kTrapStyles[s])) styles[s]++;
    bool all = true; for (int s = 0; s < kTrapNumStyles; s++) all = all && styles[s] > 0; check(all, "every style has patterns");

    printf("drums\n");
    for (int l = 0; l < kNumDrums; l++) {
        auto v = renderHit(l, 1.0, 0, 5.0);
        double p = peak(v), tail = peak(v, (size_t)(4.6 * sr));
        char what[96]; snprintf(what, sizeof what, "%-10s sounds, then stops", kTrapLaneNames[l]);
        check(p > 0.1 && p < 1.0 && tail < 1e-6, what, "(peak %.1f dBFS, tail %.0f dB)", db(p), db(tail));
    }
    { auto v = renderHit(kKick, 1, 0, 1, sr, [](Kit &k) { k.knobs[kKick].level = 0; });
      check(peak(v) == 0, "control: a drum at level 0 is silent"); }
    { auto a = renderHit(kKick, 1, 0, 0.4), b = renderHit(kKick, 1, 12, 0.4);
      double fa = zcHz(a, (size_t)(0.12 * sr), (size_t)(0.3 * sr), sr), fb = zcHz(b, (size_t)(0.12 * sr), (size_t)(0.3 * sr), sr);
      check(fa > 40 && fa < 56, "kick settles on its low note", "(%.1f Hz)", fa);
      check(std::fabs(fb / fa - 2) < 0.12, "kick TUNE +12 is an octave up", "(x%.2f)", fb / fa); }
    { auto soft = renderHit(kSnare, 0.35, 0, 0.3), loud = renderHit(kSnare, 1, 0, 0.3);
      check(peak(loud) > 2 * peak(soft), "a ghost note is much softer than an accent", "(%.1f dB apart)", db(peak(loud)) - db(peak(soft))); }
    // the closed hat chokes the open hat
    { long when = (long)(0.1 * sr);
      auto choked = renderHit(kOpenHat, 1, 0, 0.3, sr, nullptr, [&](Kit &k, long i) { if (i == when) { k.knobs[kHat].level = 0; k.hit(kHat, 1); } });
      auto free_ = renderHit(kOpenHat, 1, 0, 0.3, sr);
      double after = rms(choked, when + (size_t)(0.008 * sr), when + (size_t)(0.03 * sr)), ring = rms(free_, when + (size_t)(0.008 * sr), when + (size_t)(0.03 * sr));
      check(db(after) < -90, "a closed hat shuts the open hat", "(%.0f dB after 8 ms)", db(after));
      check(db(ring) > -40, "control: with no closed hat the open hat rings on", "(%.0f dB)", db(ring)); }
    // hat slides go darker as they go down
    { auto top = renderHit(kHat, 1, 0, 0.05), low = renderHit(kHat, 1, -12, 0.05), same = renderHit(kHat, 1, 0, 0.05);
      double bt = bright(top, 0, top.size()), bl = bright(low, 0, low.size()), bs = bright(same, 0, same.size());
      check(bl < 0.75 * bt, "a hat slid down an octave is darker", "(brightness %.2f -> %.2f)", bt, bl);
      check(std::fabs(bs - bt) < 0.02 * bt, "control: the same hat twice is the same brightness", "(%.3f vs %.3f)", bt, bs); }
    // your own sample on a drum
    { auto s = std::make_shared<Sample>(); s->rate = sr; s->data.resize(sr / 4); for (size_t i = 0; i < s->data.size(); i++) s->data[i] = (float)(0.5 * std::sin(2 * kPi * 100 * i / sr));
      auto v = renderHit(kKick, 1, 0, 0.5, sr, [&](Kit &k) { k.setSample(kKick, s.get()); k.knobs[kKick].pan = 0.5; });
      auto up = renderHit(kKick, 1, 12, 0.5, sr, [&](Kit &k) { k.setSample(kKick, s.get()); });
      double f = zcHz(v, 1000, sr / 5, sr), fu = zcHz(up, 1000, sr / 10, sr);
      size_t lastV = 0, lastU = 0; for (size_t i = 0; i < v.size(); i++) { if (std::fabs(v[i]) > 1e-4) lastV = i; if (std::fabs(up[i]) > 1e-4) lastU = i; }
      check(std::fabs(f - 100) < 2, "a sample on the kick plays as recorded", "(%.1f Hz)", f);
      check(std::fabs(fu - 200) < 4 && std::fabs((double)lastU / lastV - 0.5) < 0.02, "TUNE +12 plays a sample an octave up, twice as fast", "(%.0f Hz, %.2f long)", fu, (double)lastU / lastV); }

    printf("sound types\n");
    { int differ = 0, total = 0; double worstPk = 0; bool finite = true;
      for (int l = 0; l < kNumDrums; l++) {
          auto zero = renderHit(l, 1, 0, 0.6, sr, [&](Kit &k) { k.knobs[l].type = 0; });
          for (int y = 1; y < kDrumTypes[l].n; y++) {
              auto v = renderHit(l, 1, 0, 0.6, sr, [&](Kit &k) { k.knobs[l].type = y; });
              double d = 0; for (size_t i = 0; i < v.size(); i++) { d = std::max(d, (double)std::fabs(v[i] - zero[i])); if (!std::isfinite(v[i])) finite = false; }
              total++; if (d > 0.05) differ++; else printf("    %s %s sounds like %s\n", kTrapLaneNames[l], kDrumTypes[l].names[y], kDrumTypes[l].names[0]);
              worstPk = std::max(worstPk, peak(v));
          } }
      check(differ == total && finite, "every made-in-code sound of a drum is its own sound", "(%g of %g differ from the first)", differ, total);
      check(worstPk < 1.0, "none of them clips on its own", "(loudest %.2f)", worstPk);
      auto punch = renderHit(kKick, 1, 0, 1.0, sr, [](Kit &k) { k.knobs[kKick].type = 1; }), sub = renderHit(kKick, 1, 0, 1.0, sr, [](Kit &k) { k.knobs[kKick].type = 3; });
      double tp = rms(punch, (size_t)(0.3 * sr), (size_t)(0.5 * sr)), ts = rms(sub, (size_t)(0.3 * sr), (size_t)(0.5 * sr));
      check(db(ts / tp) > 6, "kick SUB rings on long after PUNCH has gone", "(%.0f dB louder at 0.3-0.5 s)", db(ts / tp));
      check(zcHz(sub, (size_t)(0.3 * sr), (size_t)(0.5 * sr), sr) < zcHz(punch, (size_t)(0.15 * sr), (size_t)(0.25 * sr), sr), "and sits lower");
      auto clean = renderHit(kSnare, 1, 0, 0.3, sr, [](Kit &k) { k.knobs[kSnare].type = 0; }), lofi = renderHit(kSnare, 1, 0, 0.3, sr, [](Kit &k) { k.knobs[kSnare].type = 3; });
      auto steps = [](const std::vector<float> &v) { std::vector<float> s(v); std::sort(s.begin(), s.end()); return (double)(std::unique(s.begin(), s.end()) - s.begin()); };
      check(steps(lofi) < 60 && steps(clean) > 1000, "snare LO-FI has only a few steps of loudness", "(%g distinct values, the TRAP snare %g)", steps(lofi), steps(clean));
      auto bright = renderHit(kHat, 1, 0, 0.1, sr, [](Kit &k) { k.knobs[kHat].type = 1; }), dark = renderHit(kHat, 1, 0, 0.1, sr, [](Kit &k) { k.knobs[kHat].type = 2; });
      check(::bright(bright, 0, 2400) > ::bright(dark, 0, 2400) * 1.15, "hat BRIGHT is brighter than hat DARK", "(%.2f vs %.2f)", ::bright(bright, 0, 2400), ::bright(dark, 0, 2400)); }

    printf("player\n");
    int basic = findPattern("Look At Me!");      // a rhythm taken from a record, with drums and an 808 line
    { const TrapPattern &p = kTrapPatterns[basic];
      auto r = renderPattern(basic, p.bars * 2, 140, 0);
      int drums = 0, b8 = 0; for (int i = 0; i < p.count; i++) (kTrapEvents[p.first + i].lane == k808 ? b8 : drums)++;
      check(r.hits == 2 * drums && r.bass == 2 * b8, "a 2-bar pattern over 4 bars plays every hit twice", "(%g hits)", r.hits);
      // every hit at its exact sample
      long worst = 0; size_t j = 0; double spb = 60.0 / 140 * sr;
      std::vector<long> want; for (int rep = 0; rep < 2; rep++) for (int i = 0; i < p.count; i++) { const auto &e = kTrapEvents[p.first + i]; if (e.lane != k808) want.push_back((long)std::ceil((rep * p.bars * 4 + e.tick / 96.0) * spb - 1e-6)); }
      std::sort(want.begin(), want.end());
      for (j = 0; j < want.size() && j < r.at.size(); j++) worst = std::max(worst, std::labs(want[j] - r.at[j]));
      check(want.size() == r.at.size() && worst <= 1, "every hit lands on its own sample", "(worst %g samples off)", worst);
      auto big = renderPattern(basic, p.bars * 2, 140, 0, sr, 4096), odd = renderPattern(basic, p.bars * 2, 140, 0, sr, 37);
      double d = 0; for (size_t i = 0; i < big.L.size(); i++) d = std::max(d, (double)std::fabs(big.L[i] - odd.L[i]));
      check(d < 1e-6, "the same beat whatever FL's buffer size", "(max diff %.1g)", d);
      double pk = std::max(peak(r.L), peak(r.R));
      check(pk < 0.99, "the whole kit playing does not clip", "(peak %.1f dBFS)", db(pk)); }
    { // swing pushes the off sixteenths and nothing else
      TrapEvent off = {24, kHat, 100, 0, 0}, on = {48, kHat, 100, 0, 0};
      check(std::fabs(eventBeat(off, 1) - (32.0 / 96)) < 1e-9 && eventBeat(on, 1) == 0.5, "SWING moves the off sixteenths only");
      check(eventBeat(off, 0) == 0.25, "control: no swing, no move"); }

    printf("808\n");
    { // the first held 808 note in the library (72+ ticks, within an octave of the key) with a quiet gap of 16+ ticks before the next 808
      // note: it must sound at its pitch, follow KEY, and let go at its length. Drums silenced to hear it.
      int p8 = -1, ni = -1;
      for (int p = 0; p < kTrapNumPatterns && p8 < 0; p++) { const TrapPattern &P = kTrapPatterns[p]; std::vector<int> b8;
          for (int i = 0; i < P.count; i++) if (kTrapEvents[P.first + i].lane == k808) b8.push_back(P.first + i);
          for (size_t j = 0; j + 1 < b8.size(); j++) { const auto &e = kTrapEvents[b8[j]], &nx = kTrapEvents[b8[j + 1]];
              if (std::abs(e.pitch) <= 12 && e.len >= 72 && nx.tick >= e.tick + e.len + 16) { p8 = p; ni = b8[j]; break; } } }
      check(p8 >= 0, "the library has a held 808 note to test"); if (p8 >= 0) printf("       (%s, tick %d)\n", kTrapPatterns[p8].name, kTrapEvents[ni].tick); else return 1;
      const TrapEvent &e8 = kTrapEvents[ni >= 0 ? ni : 0]; int nextTick = 0;
      for (int i = 0; i < kTrapPatterns[p8].count; i++) { const auto &x = kTrapEvents[kTrapPatterns[p8].first + i]; if (x.lane == k808 && x.tick > e8.tick) { nextTick = x.tick; break; } }
      const double spb = 60.0 / 140 * sr; const double s0 = e8.tick / 96.0 * spb;
      auto only808 = [&](int key, double level, bool ends, Render *out = nullptr) { Kit k; for (auto &kn : k.knobs) kn.level = 0; k.bassLevel = level; k.master = 0.8;
          auto r = renderPattern(p8, kTrapPatterns[p8].bars, 140, 0, sr, 512, &k, key, ends); if (out) *out = r; return r.L; };
      auto c = only808(0, 0.8, true), up = only808(3, 0.8, true), off = only808(0, 0, true), held = only808(0, 0.8, false);
      size_t a = (size_t)(s0 + 0.35 * spb), b = (size_t)(s0 + std::min(1.5, (e8.len - 8) / 96.0) * spb);   // after the drop, before the let-go
      double hz = zcHz(c, a, b, sr), hzUp = zcHz(up, a, b, sr), want = 440.0 * std::pow(2.0, (base808(p8) + e8.pitch - 69) / 12.0);   // KEY 0 = the C of its octave (C2, or a record's own)
      check(peak(c) > 0.1 && std::fabs(hz / want - 1) < 0.015, "the 808 lane sounds, at its note in the key of C (its octave's C + its semitones)", "(%.2f Hz, want %.2f)", hz, want);
      check(std::fabs(hzUp / hz - std::pow(2.0, 3 / 12.0)) < 0.01, "808 KEY D# plays it three semitones up", "(%.2f Hz)", hzUp);
      check(peak(off) < 1e-6, "control: 808 level 0 is silent");
      // where the note lets go and the next starts: the gap is quiet only if the note-off reached the 808
      size_t g0 = (size_t)((e8.tick + e8.len + 5) / 96.0 * spb), g1 = (size_t)(nextTick / 96.0 * spb) - 2;
      double inGap = rms(c, g0, g1), during = rms(c, a, b), gapHeld = rms(held, g0, g1);
      check(db(inGap / during) < -15, "an 808 note lets go at its length", "(%.0f dB in the gap)", db(inGap / during));
      check(db(gapHeld / inGap) > 10, "control: with the let-go cues removed it rings through the gap", "(%.0f dB louder than let go)", db(gapHeld / inGap));   // the 808 decays by itself, so compare against the let-go gap, not the note
      Kit k2; k2.setBassPreset(6); auto knock = renderPattern(basic, 2, 140, 0, sr, 512, &k2); Kit k3; auto lng = renderPattern(basic, 2, 140, 0, sr, 512, &k3);
      double dsum = 0; for (size_t i = 0; i < knock.L.size(); i++) dsum = std::max(dsum, (double)std::fabs(knock.L[i] - lng.L[i]));
      check(dsum > 0.05, "a different 808 sound (KNOCK) changes the beat", "(diff %.2f)", dsum);
      check(std::max(peak(lng.L), peak(lng.R)) < 0.99, "the kit and the 808 together do not clip", "(peak %.1f dBFS)", db(std::max(peak(lng.L), peak(lng.R)))); }

    printf("midi\n");
    { double bpm = 0, bpmT = 0; auto f = patternMidi(basic, 2, 0, 0, 140); auto ons = noteOns(f, &bpm);
      noteOns(patternMidi(basic, 2, 0, 0, 140, 1, ~0u, true), &bpmT);
      check((int)ons.size() == kTrapPatterns[basic].count && bpm == 0, "the dragged MIDI has every hit and NO tempo (FL took it as the song's: 65 -> 70)", "(%g notes, tempo %g)", (double)ons.size(), bpm);
      check(std::fabs(bpmT - 140) < 0.01, "control: asked for, the tempo is written", "(%g)", bpmT);
      auto d = patternMidi(basic, 0, 0, 0, 140), b = patternMidi(basic, 1, 3, 0, 140);
      auto od = noteOns(d, nullptr), ob = noteOns(b, nullptr); bool keysOk = true;
      for (auto &n : ob) keysOk = keysOk && n.second >= 36 + 3 - 12 && n.second <= 36 + 3 + 24;
      check(od.size() + ob.size() == ons.size() && keysOk, "drums and 808 split cleanly; the 808 follows KEY", "(%g + %g)", (double)od.size(), (double)ob.size()); }
    { int slides = findPattern("Hat Roll 32nds Down"); auto ons = noteOns(patternMidi(slides, 0, 0, 0, 140), nullptr);
      int strip = 0; for (auto &n : ons) if (n.second >= 60 && n.second < 84) strip++;
      check(strip == 7, "slid hats are written on the tuned hat strip", "(%g notes on 60-83)", strip); }

    printf("send to FL\n");
    { // every hit lands in exactly one instrument's notes; the 808's on channel 2, the drums' on 10
      int p = basic; size_t total = 0; bool chans = true;
      for (int l : lanesUsed(p)) for (auto &n : laneNotes(p, l, 0, 0)) { total++; chans = chans && n.ch == (l == k808 ? 1 : 9); }
      check((int)total == kTrapPatterns[p].count && chans, "each instrument's notes add up to the whole rhythm; 808 on channel 2", "(%g of %g)", (double)total, (double)kTrapPatterns[p].count);
      unsigned kick = 1u << kKick; auto ok = noteOns(patternMidi(p, 0, 0, 0, 140, 1, kick), nullptr); bool onlyKick = !ok.empty();
      for (auto &n : ok) onlyKick = onlyKick && n.second == kTrapLaneKeys[kKick];
      check(onlyKick, "one instrument's MIDI holds only that instrument", "(%g notes)", (double)ok.size());
      // the bounce is one clean loop: laid end to end, the join matches what the beat plays across its own loop point
      const int sr = 48000; Kit a; std::vector<float> L, R; bounceLoop(a, p, -1, 0, 0, 140, sr, L, R);
      auto whole = renderPattern(p, kTrapPatterns[p].bars * 3, 140, 0, sr);
      long n = (long)L.size(); double d = 0; for (long i = 0; i < n; i++) d = std::max(d, (double)std::fabs(L[i] - whole.L[n + i]));
      check(n == (long)std::lround(kTrapPatterns[p].bars * 4 * 60.0 / 140 * sr) && d < 1e-4, "a bounce is exactly one loop, the same as the beat's second pass", "(diff %.1g)", d);
      double d0 = 0; for (long i = 0; i < n; i++) d0 = std::max(d0, (double)std::fabs(L[i] - whole.L[i]));
      // a muted instrument still chokes: the open hat alone, with the closed hats at level 0, matches the beat's open hat
      int ph = p; for (int i = 0; i < kTrapNumPatterns; i++) { if (kTrapPatterns[i].kit) continue; /* a written rhythm, whose closed hats do cut its open ones */ auto u = lanesUsed(i); if (std::count(u.begin(), u.end(), (int)kHat) && std::count(u.begin(), u.end(), (int)kOpenHat)) { ph = i; break; } }
      Kit oh; for (int l = 0; l < kNumDrums; l++) if (l != kOpenHat) oh.knobs[l].level = 0; oh.bassLevel = 0;
      std::vector<float> oL, oR; bounceLoop(oh, ph, -1, 0, 0, 140, sr, oL, oR);
      Kit oh2; std::vector<float> nL, nR; bounceLoop(oh2, ph, kOpenHat, 0, 0, 140, sr, nL, nR);
      double e1 = 0, e2 = 0; for (size_t i = 0; i < oL.size(); i++) { e1 += oL[i] * oL[i]; e2 += nL[i] * nL[i]; }
      check(e1 > 0 && e2 > e1 * 1.05, "an open hat bounced with the closed hats muted is still cut off by them", "(%.1f vs %.1f uncut)", e1, e2); }
    if (const char *song = getenv("FT_SONG")) {                // a copy of a real FL song: the writer, read back
      FILE *in = fopen(song, "rb"); std::vector<uint8_t> d; if (in) { int c; while ((c = fgetc(in)) != EOF) d.push_back((uint8_t)c); fclose(in); }
      int p = basic; std::vector<flsend::Part> parts;
      for (int l : lanesUsed(p)) { flsend::Part pt; pt.name = std::string(kTrapLaneNames[l]) + " · FROST TRAP"; for (auto &n : laneNotes(p, l, 0, 0)) pt.notes.push_back({n.tick, n.len, n.key, n.vel, n.ch}); pt.wav = "/tmp/x.wav"; parts.push_back(pt); }
      auto r = flsend::send(d, "frosttrap-samples", 0, parts, kTrapPPQ, kTrapPatterns[p].bars);
      if (!r.ok) printf("       (%s)\n", r.error.c_str()); check(r.ok, "a real song takes a MIDI send", "");
      auto r0 = flsend::send(d, "no-such-marker-anywhere", 0, parts, kTrapPPQ, kTrapPatterns[p].bars);
      check(!r0.ok, "control: a marker that is not in the song finds no Frost Trap", "");
      auto w = flsend::send(d, "frosttrap-samples", 1, parts, kTrapPPQ, kTrapPatterns[p].bars);
      if (!w.ok) printf("       (%s)\n", w.error.c_str()); check(w.ok, "a real song takes a WAVEFORM send", "");
      if (const char *out = getenv("FT_OUT")) { std::string o = out; FILE *f1 = fopen((o + ".midi.flp").c_str(), "wb"); fwrite(r.data.data(), 1, r.data.size(), f1); fclose(f1);
        FILE *f2 = fopen((o + ".wave.flp").c_str(), "wb"); fwrite(w.data.data(), 1, w.data.size(), f2); fclose(f2); }
      // everything the song had is still there, byte for byte, in order
      auto e0 = flsend::parse(d), e1 = flsend::parse(r.data); size_t j = 0, kept = 0;
      for (auto &e : e0) { std::vector<uint8_t> x(d.begin() + e.s, d.begin() + e.e);
        size_t q = j; while (q < e1.size() && !(e1[q].e - e1[q].s == x.size() && std::equal(x.begin(), x.end(), r.data.begin() + e1[q].s))) q++;
        if (q < e1.size()) { kept++; j = q + 1; } }
      check(kept >= e0.size() - 2, "the song's own events all survive in order (only the playlist's clip list and a track name change)", "(%g of %g)", (double)kept, (double)e0.size());
    }

    printf("record kits (run from the FrostTrap folder)\n");
    {   const int sr = 48000;
        auto kits = loadRecordKits("kits", kTrapDefaultLevel, 0.95 * 0.7 / 0.6), none = loadRecordKits("no-such-kits");
        int recs = 0, loaded = 0, ctl = 0;
        for (int p = 0; p < kTrapNumPatterns; p++) if (kTrapPatterns[p].kit) { recs++; loaded += kits[p].any && kits[p].bass && kits[p].drum[kKick]; ctl += none[p].any; }
        check(recs >= 8 && loaded == recs && ctl == 0, "every record rhythm has its record kit (a kick and an 808 at least); a wrong folder loads none", "(%g of %g, the wrong folder's control loads 0)", (double)loaded, (double)recs); if (ctl) printf("       control loaded %d\n", ctl);
        // its 808 plays in the record's key: alone (drums at 0), the record 808 at the rhythm's default KEY sounds at its root
        int p = findPattern("YuNg BrAtZ"); const TrapPattern &P = kTrapPatterns[p];
        int ni = -1; for (int i = 0; i < P.count; i++) { const auto &e = kTrapEvents[P.first + i]; if (e.lane == k808 && e.pitch == 0 && e.len >= 96) { ni = P.first + i; break; } }
        auto alone = [&](int key) { Kit k; for (auto &kn : k.knobs) kn.level = 0; k.bassLevel = 0.8; k.master = 0.8; useRecordKit(k, p, kits, nullptr);
            return renderPattern(p, P.bars, P.bpm, 0, sr, 512, &k, key).L; };
        double spb = 60.0 / P.bpm * sr, s0 = ni >= 0 ? kTrapEvents[ni].tick / 96.0 * spb : 0;
        size_t a = (size_t)(s0 + 0.15 * spb), b = (size_t)(s0 + 0.9 * spb);
        auto rec = alone(defaultKey(p)), c = alone(0);
        double hz = acHz(rec, a, b, sr), hzC = acHz(c, a, b, sr), want = 440.0 * std::pow(2.0, (P.root - 69) / 12.0);
        check(ni >= 0 && P.root && std::fabs(std::log2(hz / want) * 12) < 0.6 && std::fabs(std::log2(hzC / want) * 12) > 2,
              "a record rhythm's 808 plays its record note at its own KEY (YuNg BrAtZ: F1); KEY C moves it", "(%.1f Hz, want the root; KEY C: %.1f Hz)", hz, hzC); printf("       root %.1f Hz\n", want);
        // a held 808 longer than its cut sustains to its end (Look At Me!: one note for 4 bars; the cut is shorter)
        {   int pl = findPattern("Look At Me!"); const TrapPattern &Q = kTrapPatterns[pl]; double spq = 60.0 / Q.bpm * sr;
            auto held = [&](bool loop) { Kit k; for (auto &kn : k.knobs) kn.level = 0; k.bassLevel = 0.8; k.master = 0.8; useRecordKit(k, pl, kits, nullptr);
                if (!loop) k.loopLen = 0; return renderPattern(pl, Q.bars, Q.bpm, 0, sr, 512, &k, defaultKey(pl)).L; };
            auto on = held(true), off = held(false); size_t a = (size_t)(15.0 * spq), b = (size_t)(15.8 * spq);
            double cut = kits[pl].bass ? kits[pl].bass->data.size() / kits[pl].bass->rate : 0;
            check(cut < 15.8 * 60 / Q.bpm && rms(on, a, b) > 0.05 && rms(off, a, b) < 0.01, "a held record 808 longer than its cut sustains to its end (control: no loop, silent)",
                  "(%.2f vs control %.3f)", rms(on, a, b), rms(off, a, b)); }
        // a record rhythm with its switches on plays the record's drums even with your sample in a slot (2026-11-23: "the
        // plugin does not auto switch to those sounds"); a drum switched off plays your sample, or the made one; a written
        // rhythm keeps your sample and the made kit; the 808 switch off gives the Frost 808 engine back
        Sample mine; mine.data.assign(4800, 0.1f); const Sample *user[kNumDrums] = {}; user[kKick] = &mine;
        bool allOn[kNumDrums], kickOff[kNumDrums], allOff[kNumDrums];
        for (int l = 0; l < kNumDrums; l++) { allOn[l] = true; kickOff[l] = l != kKick; allOff[l] = false; }
        Kit k1; useRecordKit(k1, p, kits, user, allOn); Kit k2; useRecordKit(k2, p, kits, user, kickOff); Kit k3; useRecordKit(k3, p, kits, nullptr, allOff, false);
        Kit k4; useRecordKit(k4, findPattern("Hats Bounce"), kits, user, allOn);
        check(k1.samples[kKick] == kits[p].drum[kKick].get() && k1.bassSmp, "a record rhythm switched on plays the record's kick and 808 over your sample in the slot");
        check(k2.samples[kKick] == &mine && k2.samples[kHat] == kits[p].drum[kHat].get(), "a drum switched off the record plays your sample; the others stay on the record");
        check(!k3.samples[kKick] && !k3.samples[kHat] && !k3.bassSmp && k4.samples[kKick] == &mine && !k4.samples[kHat] && !k4.bassSmp,
              "control: every switch off gives the made drums and the Frost 808; a written rhythm keeps your sample and the made kit");
    }

    printf("\n%d ok, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "traptool test | render | kitreel | midi | list\n"); return 2; }
    std::string cmd = argv[1];
    if (cmd == "test") return test();
    if (cmd == "list") { for (int i = 0; i < kTrapNumPatterns; i++) printf("%3d  %-12s %-34s %3.0f BPM  %d bar%s%s\n", i, kTrapPatterns[i].style, kTrapPatterns[i].name, kTrapPatterns[i].bpm, kTrapPatterns[i].bars, kTrapPatterns[i].bars > 1 ? "s" : "", patternHas808(i) ? "  +808" : ""); return 0; }
    if (cmd == "render" && argc >= 4) {
        int p = findPattern(argv[2]); double bars = argc > 4 ? atof(argv[4]) : 4, bpm = argc > 5 ? atof(argv[5]) : kTrapPatterns[p].bpm, sw = argc > 6 ? atof(argv[6]) : 0;
        static auto kits = loadRecordKits("kits", kTrapDefaultLevel, 0.95 * 0.7 / 0.6);
        Kit kit; kit.master = trapParamSpec(tpMaster).def; kit.bassLevel = trapParamSpec(tp808Level).def;
        for (int l = 0; l < kTrapNumDrums; l++) { kit.knobs[l].level = kTrapDefaultLevel[l]; kit.knobs[l].pan = kTrapDefaultPan[l]; }
        useRecordKit(kit, p, kits, nullptr);
        auto r = renderPattern(p, bars, bpm, sw, 48000, 512, &kit, defaultKey(p)); writeWav(argv[3], r.L, r.R, 48000);
        if (kTrapPatterns[p].kit) printf("  record kit %s: %s\n", kTrapPatterns[p].kit, kits[p].any ? "loaded" : "MISSING (run from the FrostTrap folder)");
        printf("%s: %s, %.0f BPM, %g bars, %ld hits (%ld 808 notes, %s), peak %.1f dBFS\n", argv[3], kTrapPatterns[p].name, bpm, bars, r.hits, r.bass, f808::kPresets[0].name, db(std::max(peak(r.L), peak(r.R))));
        return 0;
    }
    if (cmd == "kitreel" && argc >= 3) {
        const int sr = 48000; Kit kit; kit.prepare(sr); std::vector<float> L, R; double spb = 0.6;
        auto run = [&](double secs) { for (long i = 0; i < (long)(secs * sr); i++) { double a, b; kit.process(a, b); L.push_back((float)a); R.push_back((float)b); } };
        for (int l = 0; l < kNumDrums; l++) { kit.hit(l, 1); run(l == kCrash || l == kRide ? 2.0 : spb); }
        for (int s = 0; s >= -24; s -= 2) { kit.hit(kHat, 0.9, s); run(0.09); }
        run(0.5); writeWav(argv[2], L, R, sr); printf("%s: every drum, then the hat strip sliding down two octaves (%.1f s)\n", argv[2], L.size() / (double)sr); return 0;
    }
    if (cmd == "midi" && argc >= 3) {
        int n = 0;
        for (int i = 0; i < kTrapNumPatterns; i++) {
            const TrapPattern &p = kTrapPatterns[i];
            std::string dir = std::string(argv[2]) + "/" + p.style; std::string mk = "mkdir -p '" + dir + "'"; if (system(mk.c_str())) return 1;
            auto save = [&](int part, const char *suffix) { auto f = patternMidi(i, part, defaultKey(i), 0, p.bpm, 1, ~0u, true); char path[512];   // the library keeps its tempos
                snprintf(path, sizeof path, "%s/%03.0f BPM %s%s.mid", dir.c_str(), p.bpm, p.name, suffix); FILE *o = fopen(path, "wb"); fwrite(f.data(), 1, f.size(), o); fclose(o); n++; };
            save(0, ""); if (patternHas808(i)) save(1, " (808)");
        }
        printf("%d MIDI files in %s\n", n, argv[2]); return 0;
    }
    fprintf(stderr, "bad arguments\n"); return 2;
}
