// Frost Vocals rack: checks and offline renders. No sound is played.
//   build: clang++ -std=c++17 -O2 -arch arm64 tools/racktest.cpp -framework Accelerate -o build/racktest
//   build/racktest test
//   build/racktest render in.wav out.wav "<starting point>" <bpm> [tail seconds] [id=value ...]
//   build/racktest list
#include "../src/frostvocals.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <set>

using namespace frostvocals;
static int gOk = 0, gBad = 0;
static void check(bool ok, const char *what, const std::string &detail = "") { std::printf("  %s  %s  %s\n", ok ? "ok  " : "FAIL", what, detail.c_str()); (ok ? gOk : gBad)++; }
static std::string f(const char *fmt, double a = 0, double b = 0, double c = 0) { char s[240]; std::snprintf(s, sizeof s, fmt, a, b, c); return s; }

static std::vector<float> voice(double sr, double seconds) {      // a sung-like tone with vibrato and two "words"
    size_t n = (size_t)(sr * seconds); std::vector<float> x(n); double ph = 0;
    for (size_t i = 0; i < n; i++) { double t = i / sr, midi = (t < 1.2 ? 56.2 : 54.3) + 0.3 * std::sin(6.283185307179586 * 5.5 * t), hz = 440 * std::exp2((midi - 69) / 12);
        ph += hz / sr; ph -= std::floor(ph); double s = 0; for (int h = 1; h <= 20; h++) s += std::sin(6.283185307179586 * h * ph + 0.7 * h) / h;
        double gate = (t < 1.0 || (t > 1.2 && t < 2.0)) ? 1 : 0; x[i] = (float)(0.12 * s * gate); }
    return x;
}
static void run(Rack &r, std::vector<float> &L, std::vector<float> &R, int slice = 208) { for (size_t i = 0; i < L.size(); i += slice) { int n = (int)std::min<size_t>(slice, L.size() - i); r.process(L.data() + i, R.data() + i, n); } }
static int pointNamed(const char *name) { const auto &sp = startingPoints(); for (size_t i = 0; i < sp.size(); i++) if (!std::strcmp(sp[i].name, name)) return (int)i; return -1; }

static int tests() {
    const double sr = 48000; auto x = voice(sr, 4.0);
    { bool all = true; std::string bad; for (const auto &sp : startingPoints()) for (const auto &s : sp.set) if (idNamed(s.slot, s.knob) < 0) { all = false; bad = std::string(sp.name) + ": " + s.knob; }
      check(all, "every starting point names knobs that exist", bad);
      check(idNamed(sReverb, "Decayy") < 0, "control: a misspelt knob name is caught"); }
    { std::set<int> ids; bool uniq = true; for (const auto &p : params()) uniq &= ids.insert(p.id).second; check(uniq, "every parameter id is its own", f("%.0f parameters", (double)params().size())); }
    { // TUNE in the rack is Frost: Tune itself, sample for sample
      Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Clean tune")); r.set(idNamed(sTune, "Key"), 1); r.set(idNamed(sTune, "Scale"), 2); r.reset(); std::vector<float> L = x, R = x; run(r, L, R);
      vocaltune::Engine e; e.prepare(sr, 512); e.set(vocaltune::kKey, 1); e.set(vocaltune::kScale, 2); e.reset(); std::vector<float> A = x, B = x; for (size_t i = 0; i < A.size(); i += 208) e.process(A.data() + i, B.data() + i, (int)std::min<size_t>(208, A.size() - i));
      double worst = 0; for (size_t i = 0; i < L.size(); i++) worst = std::max(worst, (double)std::fabs(L[i] - A[i]));
      check(worst < 1e-7, "the rack's TUNE block is the Tune plugin's own sound, sample for sample", f("largest difference %.2g", worst));
      r.set(idNamed(sTune, "Key"), 0); r.set(idNamed(sTune, "Scale"), 1); r.reset(); L = x; R = x; run(r, L, R); double w2 = 0; for (size_t i = 0; i < L.size(); i++) w2 = std::max(w2, (double)std::fabs(L[i] - A[i]));
      check(w2 > 1e-3, "control: C major (no F# or G# in it) is a different sound", f("%.3f", w2)); }
    { Rack r; r.prepare(sr, 512); for (int s = 0; s < kNumSlots; s++) r.set(idOf(s, 0), 0); r.reset(); std::vector<float> L = x, R = x; run(r, L, R);
      double worst = 0; for (size_t i = 0; i < L.size(); i++) worst = std::max(worst, (double)std::fabs(L[i] - x[i])); check(worst == 0, "every block off: the voice passes untouched", f("largest difference %.2g", worst)); }
    { // FILTER's BOOM, BOX and HONK (2026-11-26): each bell moves its own band by its dB and leaves the others; at 0 the
      // block is the two cuts alone, sample for sample the EQ engine with those two bands (what it was before the bells)
      auto gainAt = [&](double hz, std::initializer_list<std::pair<int, float>> knobs) {
          Rack r; r.prepare(sr, 512); for (int s = 0; s < kNumSlots; s++) r.set(idOf(s, 0), 0); r.set(idOf(sFilter, 0), 1);
          for (auto [id, v] : knobs) r.set(id, v); r.reset();
          std::vector<float> L((size_t)sr), R; for (size_t i = 0; i < L.size(); i++) L[i] = (float)(0.1 * std::sin(6.283185307179586 * hz * i / sr)); R = L; auto in = L; run(r, L, R);
          double a = 0, b = 0; for (size_t i = L.size() / 2; i < L.size(); i++) { a += L[i] * L[i]; b += in[i] * in[i]; } return 10 * std::log10(a / b); };
      const int boom = idOf(sFilter, fBoom), boomHz = idOf(sFilter, fBoomHz), box = idOf(sFilter, fBox), boxHz = idOf(sFilter, fBoxHz), honk = idOf(sFilter, fHonk), honkHz = idOf(sFilter, fHonkHz);
      double b1 = gainAt(180, {{boom, 6}, {boomHz, 180}}), b2 = gainAt(2000, {{boom, 6}, {boomHz, 180}}), b0 = gainAt(180, {});
      check(std::fabs(b1 - 6) < 0.3 && std::fabs(b2) < 0.5, "BOOM +6 at 180 Hz lifts 180 Hz 6 dB and leaves 2 kHz", f("%+.2f dB at 180, %+.2f at 2 kHz", b1, b2));
      check(std::fabs(b0) < 0.05, "control: FILTER on with every knob at its default leaves 180 Hz alone", f("%+.3f dB", b0));
      double x1 = gainAt(380, {{box, -4}, {boxHz, 380}}), x2 = gainAt(2000, {{box, -4}, {boxHz, 380}});
      check(std::fabs(x1 + 4) < 0.3 && std::fabs(x2) < 0.5, "BOX -4 at 380 Hz takes 4 dB off 380 Hz and leaves 2 kHz", f("%+.2f dB at 380, %+.2f at 2 kHz", x1, x2));
      double h1 = gainAt(1750, {{honk, -7}, {honkHz, 1750}}), h2 = gainAt(180, {{honk, -7}, {honkHz, 1750}});
      check(std::fabs(h1 + 7) < 0.3 && std::fabs(h2) < 0.5, "HONK -7 at 1750 Hz takes 7 dB off 1750 Hz and leaves 180 Hz", f("%+.2f dB at 1750, %+.2f at 180", h1, h2));
      // the cuts alone, as the block was before the bells: the EQ engine itself with the same two bands
      Rack r; r.prepare(sr, 512); for (int s = 0; s < kNumSlots; s++) r.set(idOf(s, 0), 0); r.set(idOf(sFilter, 0), 1); r.set(idOf(sFilter, fLowCut), 330); r.set(idOf(sFilter, fHighCut), 3000); r.set(idOf(sFilter, fSlope), 0); r.reset();
      std::vector<float> L = x, R = x; run(r, L, R);
      frosteq::Engine e; e.prepare(sr, false); frosteq::Settings s;
      s.band[0].used = true; s.band[0].type = frosteq::LowCut; s.band[0].freq = 330; s.band[0].slope = 0; s.band[1].used = true; s.band[1].type = frosteq::HighCut; s.band[1].freq = 3000; s.band[1].slope = 0;
      e.set(s); e.reset(); e.snap(); std::vector<float> A = x, B = x, oA(x.size()), oB(x.size());
      for (size_t i = 0; i < A.size(); i += 208) { int n = (int)std::min<size_t>(208, A.size() - i); e.process(A.data() + i, B.data() + i, oA.data() + i, oB.data() + i, n); }
      double worst = 0; for (size_t i = 0; i < L.size(); i++) worst = std::max(worst, (double)std::fabs(L[i] - oA[i]));
      check(worst < 1e-6, "with BOOM, BOX and HONK at 0, FILTER is the two cuts alone (the Drugs presets sound as before)", f("largest difference %.2g", worst));
      r.set(boom, 3); r.reset(); L = x; R = x; run(r, L, R); double w2 = 0; for (size_t i = 0; i < L.size(); i++) w2 = std::max(w2, (double)std::fabs(L[i] - oA[i]));
      check(w2 > 1e-3, "control: BOOM +3 is a different sound", f("%.4f", w2)); }
    { // the Gauntlet narrator starting point: what it switches on, and nothing else
      Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Gauntlet narrator"));
      bool want = r.get(idOf(sComp, 0)) > 0.5f && r.get(idOf(sFilter, 0)) > 0.5f && r.get(idOf(sReverb, 0)) > 0.5f;
      bool rest = r.get(idOf(sTune, 0)) < 0.5f && r.get(idOf(sDeep, 0)) < 0.5f && r.get(idOf(sDouble, 0)) < 0.5f && r.get(idOf(sEcho, 0)) < 0.5f && r.get(idOf(sPhone, 0)) < 0.5f;
      check(want && rest, "Gauntlet narrator: COMPRESSOR, FILTER and REVERB on; TUNE, DEEP, DOUBLE, ECHO, TELEPHONE off (he speaks around 119 Hz, the takes around 87: no DEEP)");
      check(std::fabs(r.get(idOf(sFilter, fBoom)) - 7.5) < 1e-4 && std::fabs(r.get(idOf(sFilter, fHonk)) + 6) < 1e-4 && r.get(idOf(sGlobal, gOrder)) == 0, "Gauntlet narrator: BOOM +7.5, HONK -6, the normal order");
      r.loadStartingPoint(pointNamed("Drugs hook"));
      check(std::fabs(r.get(idOf(sFilter, fBoom))) < 1e-4 && std::fabs(r.get(idOf(sFilter, fHonk))) < 1e-4 && std::fabs(r.get(idOf(sFilter, fBox))) < 1e-4, "control: loading Drugs hook after it puts BOOM, BOX and HONK back to 0"); }
    for (const char *name : {"Drugs hook", "Drugs verse", "Drugs intro", "Gauntlet narrator"}) {
      Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed(name)); r.setBeat(60.0 / 140.5); r.roomNow(); r.reset();
      std::vector<float> L = x, R = x; std::clock_t t0 = std::clock(); run(r, L, R); double cpu = (double)(std::clock() - t0) / CLOCKS_PER_SEC / 4.0;
      bool fin = true; double pk = 0; for (size_t i = 0; i < L.size(); i++) { fin &= std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max(pk, (double)std::max(std::fabs(L[i]), std::fabs(R[i]))); }
      std::vector<float> L2 = x, R2 = x; r.reset(); run(r, L2, R2);
      check(fin && pk < 1.0, (std::string(name) + ": no clipping, nothing wild").c_str(), f("peak %.2f", pk));
      check(L == L2 && R == R2, (std::string(name) + ": after reset() the same samples again").c_str());
      check(cpu < 0.12, (std::string(name) + ": cost").c_str(), f("%.1f%% of one core at 48 kHz, 208-sample slices", cpu * 100)); }
    { // a block switched on mid-song fades in: no click (largest sample-to-sample jump stays near the voice's own)
      Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Clean tune")); r.set(idOf(sTune, 0), 0); r.reset(); std::vector<float> L = x, R = x;
      double own = 0; for (size_t i = 1; i < 48000; i++) own = std::max(own, (double)std::fabs(x[i] - x[i - 1]));
      for (size_t i = 0; i < L.size(); i += 208) { if (i >= 24000 && i < 24208) r.set(idOf(sFilter, 0), 1), r.set(idOf(sFilter, fLowCut), 800); r.process(L.data() + i, R.data() + i, (int)std::min<size_t>(208, L.size() - i)); }
      double jump = 0; for (size_t i = 23000; i < 26000; i++) jump = std::max(jump, (double)std::fabs(L[i] - L[i - 1]));
      check(jump < own * 1.5, "switching a block on mid-song does not click", f("largest step %.4f (the voice's own %.4f)", jump, own)); }
    { // THE ORDER: 40320 orders of the eight blocks, each its own, 0 the record's, and each one's words the order itself
      std::set<std::array<int, kNumSlots>> seen; bool round = true, words = true; char t[160];
      for (int k = 0; k < kNumOrders; k++) { auto o = orderOf(k); seen.insert(o); round &= orderIndex(o) == k; orderText(k, t, sizeof t); words &= orderFromText(t) == k; }
      check(seen.size() == 40320 && round, "Order numbers the 40320 orders of the eight blocks, each its own, and back", f("%.0f different", (double)seen.size()));
      check(words, "every order's words turn back into its own number");
      orderText(0, t, sizeof t);
      check(std::string(t) == "TUNE > DEEP > COMPRESSOR > FILTER > TELEPHONE > DOUBLE > ECHO > REVERB", "Order 0: the record's five, the three new ones where a vocal chain has them", t);
      // a song saved with five blocks keeps its order: old numbers 0..119 still put the five in the same order
      bool same5 = true; std::string first;
      for (int k = 0; k < 120; k++) {
          auto o = orderOf(k); std::array<int, 5> five{}; int n = 0; for (int b : o) if (b <= sReverb) five[n++] = b;
          int left[5] = {sTune, sFilter, sDouble, sEcho, sReverb}, m = 5, kk = k, fct = 120; std::array<int, 5> want{};
          for (int i = 0; i < 5; i++) { fct /= (5 - i); int at = kk / fct; kk %= fct; want[i] = left[at]; for (int j = at; j < m - 1; j++) left[j] = left[j + 1]; m--; }
          if (five != want) { same5 = false; if (first.empty()) first = f("Order %.0f", k); }
      }
      check(same5, "a song saved before the new blocks: Order 0..119 still runs the first five in the order it had", first);
      check(orderFromText("tune > filter > double > echo > reverb") < 0, "control: words that leave blocks out are refused");
      check(orderFromText("TUNE > DEEP > COMPRESSOR > FILTER > TELEPHONE > DOUBLE > ECHO > ECHO") < 0, "control: a block named twice is refused");
      std::array<int, kNumSlots> tuneLast = {sDeep, sComp, sFilter, sPhone, sDouble, sEcho, sReverb, sTune};
      int k = orderIndex(tuneLast); orderText(k, t, sizeof t);
      check(std::string(t) == "DEEP > COMPRESSOR > FILTER > TELEPHONE > DOUBLE > ECHO > REVERB > TUNE", "its words name the order", t);
      auto renderAt = [&](int order) { Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Drugs hook")); r.setBeat(60.0 / 140.5); r.set(idOf(sGlobal, gOrder), (float)order); r.roomNow(); r.reset();
        std::vector<float> L = x, R = x; run(r, L, R); return L; };
      auto a = renderAt(0), b = renderAt(k); double d = 0, e = 0; for (size_t i = 0; i < a.size(); i++) { d += (a[i] - b[i]) * (a[i] - b[i]); e += a[i] * a[i]; }
      check(d / e > 1e-3, "TUNE moved after the REVERB is a different sound (the tuner now pulls the echo and the room too)", f("the difference stands at %+.1f dB against the sound", 10 * std::log10(d / e)));
      Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Drugs hook")); r.setBeat(60.0 / 140.5); r.roomNow(); r.reset(); std::vector<float> L = x, R = x; run(r, L, R);
      check(L == a, "control: a starting point leaves the record's order, sample for sample the same as Order 0");
      Rack q; q.prepare(sr, 512); q.loadStartingPoint(pointNamed("Drugs hook")); q.setBeat(60.0 / 140.5); q.set(idOf(sGlobal, gOrder), (float)k); q.roomNow(); q.reset();
      std::vector<float> L1 = x, R1 = x, L2 = x, R2 = x; run(q, L1, R1); q.reset(); run(q, L2, R2);
      check(L1 == L2 && R1 == R2, "in another order, after reset() the same samples again"); }
    // ------------------------------------------------------------------ the three blocks added 2026-11-25
    auto only = [&](Rack &r, int slot) { r.prepare(sr, 512); for (int s = 0; s < kNumSlots; s++) r.set(idOf(s, 0), s == slot ? 1 : 0); };
    auto tone = [&](double hz, double secs, double amp = 0.2) { std::vector<float> v((size_t)(sr * secs)); double ph = 0;
        for (size_t i = 0; i < v.size(); i++) { ph += hz / sr; ph -= std::floor(ph); double s = 0; for (int h = 1; h <= 12; h++) s += std::sin(6.283185307179586 * h * ph) / h; v[i] = (float)(amp * s); } return v; };
    auto pitchOf = [&](const std::vector<float> &v, size_t a, size_t b) {   // autocorrelation, 60..600 Hz, parabola-refined
        int lo = (int)(sr / 600), hi = (int)(sr / 60); std::vector<double> c(hi + 2, 0);
        for (int t = lo - 1; t <= hi + 1; t++) { double s = 0, e0 = 0, e1 = 0; for (size_t i = a; i + t < b; i++) { s += v[i] * v[i + t]; e0 += v[i] * v[i]; e1 += v[i + t] * v[i + t]; } c[t] = s / std::sqrt(e0 * e1 + 1e-20); }
        int best = lo; for (int t = lo; t <= hi; t++) if (c[t] > c[best] + 1e-9 && c[t] > 0.5) { best = t; break; }
        while (best + 1 <= hi && c[best + 1] > c[best]) best++;
        double y0 = c[best - 1], y1 = c[best], y2 = c[best + 1], den = y0 - 2 * y1 + y2, tau = den != 0 ? best + 0.5 * (y0 - y2) / den : best;
        return sr / tau; };
    { // DEEP: the Deep Voice plugin's own sound, and it moves the voice by its Pitch
      auto s = tone(220, 2.0); Rack r; only(r, sDeep); r.reset(); std::vector<float> L = s, R = s; run(r, L, R);
      vocaldeep::Engine e; e.prepare(sr, 512); e.reset(); std::vector<float> A = s, B = s; for (size_t i = 0; i < A.size(); i += 208) e.process(A.data() + i, B.data() + i, (int)std::min<size_t>(208, A.size() - i));
      double worst = 0; for (size_t i = 0; i < L.size(); i++) worst = std::max(worst, (double)std::fabs(L[i] - A[i]));
      check(worst < 1e-7, "the rack's DEEP block is the Deep Voice plugin's own sound, sample for sample", f("largest difference %.2g", worst));
      double hz = pitchOf(L, 48000, 72000), want = 220 * std::exp2(-5 / 12.0);
      check(std::fabs(hz / want - 1) < 0.01, "DEEP at -5 sings a 220 Hz note at 164.8 Hz", f("%.1f Hz", hz));
      r.set(idNamed(sDeep, "Pitch"), -12); r.reset(); L = s; R = s; run(r, L, R); double hz12 = pitchOf(L, 48000, 72000);
      check(std::fabs(hz12 / 110 - 1) < 0.01, "DEEP at -12 sings it an octave down, 110 Hz", f("%.1f Hz", hz12));
      r.set(idNamed(sDeep, "Pitch"), 0); r.reset(); L = s; R = s; run(r, L, R); double hz0 = pitchOf(L, 48000, 72000);
      check(std::fabs(hz0 / 220 - 1) < 0.005, "control: DEEP at 0 leaves it at 220 Hz", f("%.1f Hz", hz0));
      check(r.latency() == 0, "DEEP adds no delay for FL to line up"); }
    { // TELEPHONE: Frost EQ's phone line takes the lows and the top away, the radio is a different band
      auto bandDb = [&](const std::vector<float> &v, double lo, double hi) { frost::Biquad a, b, c, d; a.highpass(lo, 0.5412, sr); b.highpass(lo, 1.3066, sr); c.lowpass(hi, 0.5412, sr); d.lowpass(hi, 1.3066, sr);
          double e = 0; for (size_t i = 0; i < v.size(); i++) { double y = d.run(c.run(b.run(a.run(v[i])))); if (i > 4800) e += y * y; } return 10 * std::log10(e + 1e-20); };
      auto rms = [&](const std::vector<float> &v) { double e = 0; for (float s : v) e += s * s; return 10 * std::log10(e / v.size() + 1e-20); };
      { // the curve, on white noise with no crunch (a voice has almost nothing up at 7-14 kHz to take away)
        std::vector<float> nz(96000); uint32_t s = 1; for (auto &v : nz) { s = s * 1664525u + 1013904223u; v = (float)(0.1 * ((s >> 8) / 8388608.0 - 1)); }
        for (int kind : {0, 1}) { Rack r; only(r, sPhone); r.set(idOf(sPhone, pCrunch), 0); r.set(idOf(sPhone, pKind), kind); r.reset(); std::vector<float> L = nz, R = nz; run(r, L, R);
          double lo = bandDb(nz, 40, 200) - bandDb(L, 40, 200), top = bandDb(nz, 8000, 14000) - bandDb(L, 8000, 14000), mid = bandDb(L, 1700, 2600) - bandDb(nz, 1700, 2600);
          check(lo > 12 && top > 12 && mid > 2, kind ? "RADIO on noise: the lows and the top gone, a bump at 2 kHz" : "OLD TELEPHONE on noise: the lows and the top gone, the middle pushed up",
                f("40-200 Hz %.1f dB down, 8-14 kHz %.1f dB down, 1.7-2.6 kHz %+.1f dB", lo, top, mid)); } }
      { // loudness, on the real dry take (a sung voice, not the test tone, whose low harmonics a phone line takes away)
        std::vector<std::vector<float>> ch; double tsr = 0;
        bool have = frost::wav::readChannels("renders/in/live-vocal-dry-40s.wav", ch, tsr) && !ch.empty();
        check(have, "the dry take is there to measure on (renders/in/live-vocal-dry-40s.wav, run from the FrostVocals folder)");
        if (have) { std::vector<float> take = ch[0]; take.resize(std::min<size_t>(take.size(), (size_t)(tsr * 20)));
          for (int kind : {0, 1}) { Rack r; r.prepare(tsr, 512); for (int s = 0; s < kNumSlots; s++) r.set(idOf(s, 0), s == sPhone); r.set(idOf(sPhone, pKind), kind); r.reset();
            std::vector<float> L = take, R = take; run(r, L, R);
            check(std::fabs(rms(L) - rms(take)) < 0.5, kind ? "RADIO keeps the sung take as loud as it came in" : "OLD TELEPHONE keeps the sung take as loud as it came in", f("%+.2f dB", rms(L) - rms(take))); } } }
      Rack r; only(r, sPhone); r.reset(); std::vector<float> L = x, R = x; run(r, L, R);
      r.set(idOf(sPhone, pKind), 1); r.reset(); std::vector<float> L2 = x, R2 = x; run(r, L2, R2);
      double d = 0, e = 0; for (size_t i = 0; i < L.size(); i++) { d += (L[i] - L2[i]) * (L[i] - L2[i]); e += L[i] * L[i]; }
      check(d / e > 0.01, "RADIO is a different sound from OLD TELEPHONE", f("difference %+.1f dB", 10 * std::log10(d / e)));
      // flipping KIND mid-song does not click
      Rack q; only(q, sPhone); q.reset(); std::vector<float> A = x, B = x; double own = 0, jump = 0;
      { std::vector<float> P = x, Q = x; Rack z; only(z, sPhone); z.reset(); run(z, P, Q); for (size_t i = 23000; i < 26000; i++) own = std::max(own, (double)std::fabs(P[i] - P[i - 1])); }
      for (size_t i = 0; i < A.size(); i += 208) { if (i >= 24000 && i < 24208) q.set(idOf(sPhone, pKind), 1); q.process(A.data() + i, B.data() + i, (int)std::min<size_t>(208, A.size() - i)); }
      for (size_t i = 23000; i < 26000; i++) jump = std::max(jump, (double)std::fabs(A[i] - A[i - 1]));
      check(jump < own * 1.6, "flipping TELEPHONE from old telephone to radio mid-word does not click", f("largest step %.4f (unflipped %.4f)", jump, own)); }
    { // COMPRESSOR: Frost Compressor's own squeeze, HIT for a voice: a loud word and a quiet one come closer together
      std::vector<float> v = x; for (size_t i = 0; i < v.size(); i++) if (i > 57600) v[i] *= 0.25f;   // the second word 12 dB quieter
      auto gap = [&](const std::vector<float> &y) { double a = 0, b = 0; for (size_t i = 9600; i < 43200; i++) a += y[i] * y[i]; for (size_t i = 67200; i < 91200; i++) b += y[i] * y[i];
          return 10 * std::log10((a / 33600) / (b / 24000)); };
      auto rms = [&](const std::vector<float> &y) { double e = 0; for (float s : y) e += s * s; return 10 * std::log10(e / y.size() + 1e-20); };
      Rack r; only(r, sComp); r.set(idOf(sComp, cHit), 80); r.reset(); std::vector<float> L = v, R = v; run(r, L, R);
      double g0 = gap(v), g1 = gap(L);
      check(g0 - g1 > 5, "COMPRESSOR at HIT 80 brings a loud word and one 12 dB quieter closer together", f("%.1f dB apart, was %.1f", g1, g0));
      { // AUTO GAIN follows 1.5 s of sound: judged on 20 s of the real take, after its first 3 s
        std::vector<std::vector<float>> ch; double tsr = 0;
        if (frost::wav::readChannels("renders/in/live-vocal-dry-40s.wav", ch, tsr) && !ch.empty()) {
          std::vector<float> take = ch[0]; take.resize(std::min<size_t>(take.size(), (size_t)(tsr * 20)));
          auto after = [&](const std::vector<float> &y) { return std::vector<float>(y.begin() + (size_t)(3 * tsr), y.end()); };
          double lv[2];
          for (int ag : {1, 0}) { Rack q; q.prepare(tsr, 512); for (int s = 0; s < kNumSlots; s++) q.set(idOf(s, 0), s == sComp); q.set(idOf(sComp, cHit), 80); q.set(idOf(sComp, cAutoGain), ag); q.reset();
            std::vector<float> A = take, B = take; run(q, A, B); lv[ag] = rms(after(A)) - rms(after(take)); }
          check(std::fabs(lv[1]) < 1.5, "with AUTO GAIN the squeezed take comes out about as loud as it went in", f("%+.1f dB", lv[1]));
          check(std::fabs(lv[0] - lv[1]) > 1, "control: AUTO GAIN off is a different level (HIT's own makeup)", f("%+.1f dB", lv[0]));
        } else check(false, "the dry take is there for AUTO GAIN"); }
      r.set(idOf(sComp, cHit), 0); r.reset(); L = v; R = v; run(r, L, R);
      check(std::fabs(gap(L) - g0) < 0.3, "control: at HIT 0 it squeezes nothing", f("%.1f dB apart", gap(L)));
      Rack c; only(c, sComp); c.set(idOf(sTune, 0), 1); c.reset(); Rack t; only(t, sTune); t.reset();
      check(c.latency() == t.latency(), "COMPRESSOR adds no delay (no lookahead in the rack)", f("%.0f samples, TUNE alone %.0f", c.latency(), t.latency())); }
    { // COMPRESSOR's RIDE (706): a slow fader ahead of the squeeze. On the real take (HIT 0, so only RIDE works) it brings
      // the lines' 400 ms levels together; a rest between lines is not pulled up; a fresh rack has it at 0
      auto spread = [&](const std::vector<float> &y, double rate) { std::vector<double> l; size_t w = (size_t)(0.4 * rate), h = (size_t)(0.1 * rate);
          for (size_t a = 0; a + w <= y.size(); a += h) { double e = 0; for (size_t i = a; i < a + w; i++) e += (double)y[i] * y[i]; l.push_back(10 * std::log10(e / w + 1e-12)); }
          std::vector<double> s = l; std::sort(s.begin(), s.end()); double top = s[(size_t)(0.95 * (s.size() - 1))]; std::vector<double> g; for (double v : l) if (v > top - 30) g.push_back(v);
          std::sort(g.begin(), g.end()); return g[(size_t)(0.95 * (g.size() - 1))] - g[(size_t)(0.10 * (g.size() - 1))]; };
      std::vector<std::vector<float>> ch; double tsr = 0;
      if (frost::wav::readChannels("renders/in/live-vocal-dry-40s.wav", ch, tsr) && !ch.empty()) {
        auto rode = [&](float ride) { Rack q; q.prepare(tsr, 512); for (int s = 0; s < kNumSlots; s++) q.set(idOf(s, 0), s == sComp); q.set(idOf(sComp, cHit), 0); q.set(idOf(sComp, cAutoGain), 0); q.set(idOf(sComp, cRide), ride); q.reset();
            std::vector<float> A = ch[0], B = ch[0]; run(q, A, B); return spread(A, tsr); };
        double d0 = spread(ch[0], tsr), r0 = rode(0), r100 = rode(100);
        check(d0 - r100 >= 6, "RIDE 100 brings the take's lines together: its 400 ms spread down 6 dB or more", f("%.1f dB, dry %.1f", r100, d0));
        check(std::fabs(r0 - d0) < 0.5, "control: RIDE 0 leaves the spread alone", f("%.1f dB", r0));
      } else check(false, "the dry take is there for RIDE");
      // a line 12 dB quieter, then a rest of quiet noise (60 dB under the lines): the noise comes out no louder than it went in
      std::vector<float> v(sr * 9, 0.f); uint32_t z = 7;
      for (size_t i = 0; i < v.size(); i++) { double t = i / sr; z = z * 1664525u + 1013904223u; double n = 0.001 * ((z >> 8) / 8388608.0 - 1);
          double a = t < 3 ? 0.3 : t < 6 ? 0.075 : 0; v[i] = (float)(a * std::sin(2 * M_PI * 220 * t) + n); }
      auto rideOn = [&](float ride) { Rack q; only(q, sComp); q.set(idOf(sComp, cHit), 0); q.set(idOf(sComp, cAutoGain), 0); q.set(idOf(sComp, cRide), ride); q.reset();
          std::vector<float> L = v, R = v; run(q, L, R); return L; };
      std::vector<float> L = rideOn(100), L0 = rideOn(0);
      auto lvl = [&](const std::vector<float> &y, double a, double b) { double e = 0; size_t i0 = (size_t)(a * sr), i1 = (size_t)(b * sr); for (size_t i = i0; i < i1; i++) e += (double)y[i] * y[i]; return 10 * std::log10(e / (i1 - i0) + 1e-20); };
      // judged over the quiet line's first second and a bit: a level that stays down for seconds is a new level, and
      // the fader's memory follows it down over about 4 s
      double up = lvl(L, 3.3, 4.5) - lvl(v, 3.3, 4.5), up0 = lvl(L0, 3.3, 4.5) - lvl(v, 3.3, 4.5), rest = lvl(L, 7.0, 9.0) - lvl(v, 7.0, 9.0);
      check(up > 6 && std::fabs(up0) < 0.3, "RIDE 100 turns a line 12 dB quieter up by 6 dB or more in its first second (control: RIDE 0 does not)", f("%+.1f dB, control %+.1f", up, up0));
      check(rest < 1.5, "a rest after it is not pulled up (the fader goes back to 0 dB)", f("%+.1f dB", rest));
      Rack h; h.prepare(sr, 512); check(std::lround(h.get(idOf(sComp, cRide))) == 0, "a fresh rack has RIDE at 0 (off)"); }
    { // the new blocks are off in a fresh rack and in every old starting point: those sound exactly as they did
      Rack r; bool off = true; for (int s : {sDeep, sPhone, sComp}) off &= r.get(idOf(s, 0)) < 0.5f;
      check(off, "a fresh rack has DEEP, TELEPHONE and COMPRESSOR off"); }
    { // cost: every block on
      Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Drugs hook")); for (int s = 0; s < kNumSlots; s++) r.set(idOf(s, 0), 1); r.setBeat(60.0 / 140.5); r.roomNow(); r.reset();
      std::vector<float> L = x, R = x; std::clock_t t0 = std::clock(); run(r, L, R); double cpu = (double)(std::clock() - t0) / CLOCKS_PER_SEC / 4.0;
      bool fin = true; for (size_t i = 0; i < L.size(); i++) fin &= std::isfinite(L[i]) && std::isfinite(R[i]);
      check(fin && cpu < 0.15, "all eight blocks on at once: cost", f("%.1f%% of one core at 48 kHz", cpu * 100)); }
    {   // LIMIT (902, the rack's last step): nothing passes -1 dBFS however hard OUTPUT drives it; control: LIMIT 0 does pass
      auto peakWith = [&](float lim, std::vector<float> *keep = nullptr) {
          Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Clean tune")); r.set(idOf(sGlobal, gOutput), 12); r.set(idOf(sGlobal, gLimit), lim); r.reset();
          std::vector<float> L = x, R = x; for (auto &v : L) v *= 2; for (auto &v : R) v *= 2; run(r, L, R);
          double pk = 0; for (size_t i = 0; i < L.size(); i++) pk = std::max(pk, (double)std::max(std::fabs(L[i]), std::fabs(R[i]))); if (keep) *keep = L; return 20 * std::log10(pk); };
      double on = peakWith(12), off = peakWith(0);
      check(on <= -0.999 && off > 0, "LIMIT holds every sample under -1 dBFS with OUTPUT at +12 (control: LIMIT 0 goes over)", f("%.2f dBFS, control %.2f", on, off));
      // and it takes the peaks off the voice's own level: crest (peak over RMS, 400 ms windows, median) down by 2 dB or more at 9
      auto crest = [&](const std::vector<float> &y) { std::vector<double> c; size_t w = (size_t)(0.4 * sr);
          for (size_t a = 0; a + w <= y.size(); a += w) { double pk = 0, ms = 0; for (size_t i = a; i < a + w; i++) { pk = std::max(pk, (double)std::fabs(y[i])); ms += (double)y[i] * y[i]; }
              ms /= w; if (ms > 1e-6) c.push_back(20 * std::log10(pk / std::sqrt(ms))); }
          std::sort(c.begin(), c.end()); return c.empty() ? 0.0 : c[c.size() / 2]; };
      auto at = [&](float lim, const std::vector<float> &in) { Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Clean tune")); r.set(idOf(sGlobal, gLimit), lim); r.reset();
          std::vector<float> L = in, R = in; run(r, L, R); return L; };
      // a plain sung tone (its peaks within 7 dB of its level, phrases starting hard after a rest) is left as it was
      double c0 = crest(at(0, x)), c9 = crest(at(9, x));
      check(std::fabs(c9 - c0) <= 0.3, "LIMIT 9 leaves a plain sung tone alone, the start of each phrase too (without the 40 ms pass after a rest it raised its crest 6.3 -> 7.7 dB)", f("crest %.1f dB, LIMIT 0 %.1f", c9, c0));
      // the same voice with a sharp spike every 90 ms (3x its level): LIMIT 9 takes 2 dB or more off its peaks
      std::vector<float> sp = x; for (size_t i = (size_t)(0.3 * sr); i < sp.size(); i += (size_t)(0.09 * sr)) for (int k = 0; k < 24 && i + k < sp.size(); k++) sp[i + k] *= 3.0f;
      double s0 = crest(at(0, sp)), s9 = crest(at(9, sp));
      check(s0 - s9 >= 2, "LIMIT 9 takes 2 dB or more off a spiky voice's peaks", f("crest %.1f dB, LIMIT 0 %.1f", s9, s0));
      Rack h; h.prepare(sr, 512); check(std::lround(h.get(idOf(sGlobal, gLimit))) == 0, "a fresh rack has LIMIT at 0 (off)"); }
    {   // CLIP (903, before LIMIT): rounds the peaks off a voice against its own level; the narrator's lines stand 5.6 dB peak-to-loudness
      auto at = [&](float clip, const std::vector<float> &in) { Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Clean tune")); r.set(idOf(sGlobal, gClip), clip); r.reset();
          std::vector<float> L = in, R = in; run(r, L, R); return L; };
      auto pk = [&](const std::vector<float> &y, size_t a, size_t b) { double p = 0, q = 0; for (size_t i = a; i < b && i < y.size(); i++) { p = std::max(p, (double)y[i]); q = std::min(q, (double)y[i]); } return std::make_pair(p, -q); };
      auto rms = [&](const std::vector<float> &y) { double m = 0; for (float v : y) m += (double)v * v; return std::sqrt(m / y.size()); };
      // the same spiky voice as LIMIT's: CLIP 15 takes 4 dB or more off its peaks; control: CLIP 0 is the rack without it, sample for sample
      std::vector<float> sp = x; for (size_t i = (size_t)(0.3 * sr); i < sp.size(); i += (size_t)(0.09 * sr)) for (int k = 0; k < 24 && i + k < sp.size(); k++) sp[i + k] *= 3.0f;
      std::vector<float> a0 = at(0, sp), a15 = at(15, sp), ref; { Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Clean tune")); r.reset(); std::vector<float> L = sp, R = sp; run(r, L, R); ref = L; }
      double same = 0; for (size_t i = 0; i < ref.size(); i++) same = std::max(same, (double)std::fabs(a0[i] - ref[i]));
      check(same == 0, "CLIP 0 is the rack without CLIP, sample for sample", f("largest difference %.3g", same));
      auto p0 = pk(a0, 0, a0.size()), p15 = pk(a15, 0, a15.size());
      double drop = 20 * std::log10(std::max(p0.first, p0.second) / std::max(p15.first, p15.second)), lvl = 20 * std::log10(rms(a15) / rms(a0));
      check(drop >= 4 && lvl > -2.5, "CLIP 15 takes 4 dB or more off a spiky voice's peaks and under 2.5 dB off its level (his 58 real takes: 1.1 dB)", f("peaks -%.1f dB, level %.2f dB", drop, lvl));
      // a lopsided voice (the spikes only on the top of the wave, like his dry takes' 2.5 dB): CLIP evens it; control: CLIP 0 leaves it lopsided
      std::vector<float> ls = x; for (size_t i = (size_t)(0.3 * sr); i < ls.size(); i += (size_t)(0.09 * sr)) for (int k = 0; k < 24 && i + k < ls.size(); k++) if (ls[i + k] > 0) ls[i + k] *= 3.0f;
      auto l0 = pk(at(0, ls), 0, ls.size()), l15 = pk(at(15, ls), 0, ls.size());
      double e0 = 20 * std::log10(l0.first / l0.second), e15 = 20 * std::log10(l15.first / l15.second);
      check(std::fabs(e15) < 1.0 && std::fabs(e0) > 3.0, "CLIP evens a lopsided wave, top and bottom alike (the narrator's peaks are even both ways; control: CLIP 0 leaves it lopsided)", f("top/bottom %.2f dB, CLIP 0 %.2f", e15, e0));
      // after two seconds of quiet, a hard first word is rounded too (LIMIT lets 40 ms after a rest through on purpose); control: CLIP 0 lets it through
      std::vector<float> gp(x.begin(), x.begin() + (size_t)(2 * sr)); gp.resize(gp.size() + (size_t)(2 * sr), 0.0f);
      size_t w0 = gp.size(); for (size_t i = 0; i < (size_t)(0.2 * sr); i++) gp.push_back(x[i] * 3.0f);
      auto g0 = pk(at(0, gp), w0, gp.size()), g15 = pk(at(15, gp), w0, gp.size());
      double gd = 20 * std::log10(std::max(g0.first, g0.second) / std::max(g15.first, g15.second));
      check(gd >= 4, "CLIP 15 rounds a loud first word after two seconds of quiet", f("its peaks -%.1f dB", gd));
      bool fin = true; for (float v : a15) fin &= std::isfinite(v); check(fin, "CLIP's output is finite");
      Rack h; h.prepare(sr, 512); check(std::lround(h.get(idOf(sGlobal, gClip))) == 0, "a fresh rack has CLIP at 0 (off)");
      Rack g; g.prepare(sr, 512); g.loadStartingPoint(pointNamed("Gauntlet narrator")); bool c15 = std::lround(g.get(idOf(sGlobal, gClip))) == 12;
      g.loadStartingPoint(pointNamed("Drugs hook")); check(c15 && std::lround(g.get(idOf(sGlobal, gClip))) == 0, "Gauntlet narrator has CLIP 12; control: loading Drugs hook puts it back to 0");
      // the grit, measured: a steady 150 Hz tone at its own level through the rack with every block off, THD from the
      // first 8 harmonics against the fundamental (Goertzel over the last second); control: CLIP 0 reads ~0
      auto thd = [&](float clip) { Rack r; r.prepare(sr, 512); r.loadStartingPoint(pointNamed("Clean tune")); for (int s2 = 0; s2 < kNumSlots; s2++) r.set(idOf(s2, 0), 0);
          r.set(idOf(sGlobal, gClip), clip); r.reset(); size_t n = (size_t)(3 * sr); std::vector<float> L(n), R(n);
          for (size_t i = 0; i < n; i++) L[i] = R[i] = (float)(0.25 * std::sin(2 * M_PI * 150.0 * i / sr)); run(r, L, R);
          auto mag = [&](double hz) { double c = 0, q = 0; for (size_t i = n - (size_t)sr; i < n; i++) { double ph = 2 * M_PI * hz * i / sr; c += L[i] * std::cos(ph); q += L[i] * std::sin(ph); } return std::hypot(c, q); };
          double f1 = mag(150), h = 0; for (int k = 2; k <= 8; k++) { double m = mag(150.0 * k); h += m * m; } return 100 * std::sqrt(h) / f1; };
      double t0 = thd(0), t12 = thd(12), t15 = thd(15);
      check(t0 < 0.05 && t12 < 1.5 && t15 > t12 * 3, "CLIP adds grit, measured: a steady tone's THD at CLIP 12 under 1.5%, at 15 far more (control: CLIP 0 ~0)", f("CLIP 12 %.2f%%, 15 %.2f%%, 0 %.3f%%", t12, t15, t0)); }
    std::printf("\n%d ok, %d failed\n", gOk, gBad); return gBad ? 1 : 0;
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "test") return tests();
    if (mode == "list") { for (const auto &p : params()) std::printf("%4d  %-14s %-14s %g..%g  default %g\n", p.id, slotName(p.slot), p.name.c_str(), p.min, p.max, p.def);
        for (const auto &sp : startingPoints()) std::printf("START  %s: %s\n", sp.name, sp.about); return 0; }
    if (mode == "render" && argc >= 6) {
        std::vector<std::vector<float>> ch; double sr = 0;
        if (!frost::wav::readChannels(argv[2], ch, sr) || ch.empty()) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
        if (ch.size() == 1) ch.push_back(ch[0]); ch.resize(2);
        int sp = pointNamed(argv[4]); if (sp < 0) { std::fprintf(stderr, "no starting point named %s\n", argv[4]); return 2; }
        double tailS = argc > 6 ? std::atof(argv[6]) : 0; for (auto &c : ch) c.resize(c.size() + (size_t)(tailS * sr), 0.f);
        Rack r; r.prepare(sr, 512); r.loadStartingPoint(sp); r.setBeat(60.0 / std::atof(argv[5]));
        for (int i = 7; i < argc; i++) { int id = 0; float v = 0; if (std::sscanf(argv[i], "%d=%f", &id, &v) == 2) r.set(id, v); }
        r.roomNow(); r.reset(); run(r, ch[0], ch[1]);
        return frost::wav::writeChannels24(argv[3], ch, sr) ? 0 : 3;
    }
    std::fprintf(stderr, "usage: racktest test | list | render in out \"starting point\" bpm [tail] [id=value ...]\n"); return 2;
}
