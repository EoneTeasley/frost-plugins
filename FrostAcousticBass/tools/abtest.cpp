// abtest: the engine's checks, offline. Nothing is played aloud.
//   clang++ -std=c++17 -O2 tools/abtest.cpp -o tools/abtest && tools/abtest
//   Controls (each must FAIL the check named): -DAB_RELEASE_CONTROL (a let-go drops the loop gain in one sample: "no tick
//   at the let-go"), -DAB_TUNE_CONTROL (the loop's low-pass delay not taken off: "in tune"), -DAB_BEND_CONTROL (the
//   wheel ignored: "the pitch wheel bends").
#include "../src/abass.hpp"
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <string>

static int oks = 0, fails = 0;
static void check(bool ok, const std::string &what, double a = NAN, double b = NAN) {
    printf("%s  %s", ok ? "ok  " : "FAIL", what.c_str());
    if (!std::isnan(a)) printf("  [%.4g", a); if (!std::isnan(b)) printf(", %.4g", b); if (!std::isnan(a)) printf("]");
    printf("\n"); (ok ? oks : fails)++;
}
using Wave = std::vector<float>;
constexpr double kSr = 48000;
// play: a list of (time s, key, velocity; 0 = let go) through a fresh engine at sound s, knobs set by `set`
static Wave play(std::vector<std::tuple<double, int, int>> ev, double seconds, int sound = 0, std::function<void(abass::Knobs &)> set = {}, double sr = kSr, const abass::Sound *row = nullptr, float wheel = 0) {
    abass::Engine e; e.prepare(sr, sound); if (row) e.useRow(row); if (set) set(e.knobs); e.bend(wheel);
    Wave out((size_t)(seconds * sr)); size_t next = 0;
    std::sort(ev.begin(), ev.end(), [](auto &a, auto &b) { return std::get<0>(a) < std::get<0>(b); });
    for (size_t at = 0; at < out.size();) {
        while (next < ev.size() && (size_t)(std::get<0>(ev[next]) * sr) <= at) { auto [t, k, v] = ev[next++]; v ? e.noteOn(k, v) : e.noteOff(k); }
        size_t stop = std::min(out.size(), at + 208); if (next < ev.size()) stop = std::min(stop, std::max(at + 1, (size_t)(std::get<0>(ev[next]) * sr)));
        e.process(out.data() + at, nullptr, (int)(stop - at)); at = stop;
    }
    return out;
}
static double rms(const Wave &w, double a, double b, double sr = kSr) { double s = 0; size_t i0 = (size_t)(a * sr), i1 = std::min(w.size(), (size_t)(b * sr)); for (size_t i = i0; i < i1; i++) s += (double)w[i] * w[i]; return std::sqrt(s / std::max<size_t>(1, i1 - i0)); }
static double db(double x) { return 20 * std::log10(x + 1e-12); }
// the fundamental's frequency: the strongest of the DFT near the expected one, refined by a parabola on log magnitudes
static double pitchOf(const Wave &w, double a, double b, double expect, double sr = kSr) {
    const size_t i0 = (size_t)(a * sr), n = (size_t)((b - a) * sr); double best = 0, bestHz = 0, prev = 0, prev2 = 0, at = 0;
    auto mag = [&](double hz) { std::complex<double> s = 0; for (size_t i = 0; i < n; i++) { const double win = 0.5 - 0.5 * std::cos(2 * M_PI * i / n); s += win * (double)w[i0 + i] * std::polar(1.0, -2 * M_PI * hz * i / sr); } return std::abs(s); };
    const double step = expect * 0.0005;
    for (double hz = expect * 0.97; hz <= expect * 1.03; hz += step) { const double m = mag(hz); if (m > best) { best = m; bestHz = hz; } }
    prev = std::log(mag(bestHz - step) + 1e-12); prev2 = std::log(mag(bestHz + step) + 1e-12); at = std::log(best + 1e-12);
    const double d = 0.5 * (prev - prev2) / (prev - 2 * at + prev2); return bestHz + d * step;
}
static double cents(double hz, double want) { return 1200 * std::log2(hz / want); }

int main() {
    using namespace abass;
    // ---- every sound: silent before a key, sounds after, dies after a let-go
    for (int s = 0; s < kNumSounds; s++) {
        Wave w = play({{0.2, 33, 100}, {0.9, 33, 0}}, 2.5, s);
        check(rms(w, 0, 0.19) == 0 && db(rms(w, 0.25, 0.6)) > -45 && db(rms(w, 2.0, 2.5)) < db(rms(w, 0.25, 0.6)) - 50,
              std::string(kSounds[s].id) + ": silent before the key, sounds after it, gone 1 s after the let-go (dB playing, dB after)", db(rms(w, 0.25, 0.6)), db(rms(w, 2.0, 2.5)));
    }
    // ---- in tune at every key, at 48 and 44.1 kHz (the all-pass holds the fraction; the loop low-pass's delay is taken off)
    {   double worst = 0; int at = 0;
        for (double sr : {48000.0, 44100.0}) for (int k = kLowKey; k <= kHighKey; k++) {
            // the fitted string loses its top almost no faster than its low end, so its loop filter (and the delay taken off for
            // it) is near nothing and could not show a mistuning. So the test row is the fitted one with its top dying in 0.15 s,
            // at Bright -1: the filter is as big as the knobs make it, and a delay left in is many cents
            abass::Engine e; e.prepare(sr, 0); abass::Sound row = kSounds[0]; row.life = 0; row.lateMs = 0; row.topRing = 0.15f; e.useRow(&row); e.knobs.bright = -1;
            Wave w((size_t)(0.8 * sr)); e.noteOn(k, 100); e.process(w.data(), nullptr, (int)w.size());
            const double want = Engine::keyHz(k), c = std::fabs(cents(pitchOf(w, 0.25, 0.75, want, sr), want));
            if (c > worst) { worst = c; at = k; }
        }
        check(worst < 4, "in tune: every key B0..G4 at 48 and 44.1 kHz within 4 cents, a dull string at Bright -1 (worst cents, its key)", worst, at);
    }
    // ---- reset() clears everything: the same notes after a reset render the same samples as a fresh engine
    {   abass::Engine e; e.prepare(kSr, 0); Wave a(48000), b(48000);
        auto run = [&](Wave &w) { e.noteOn(28, 110); e.noteOn(40, 90); e.process(w.data(), nullptr, 20000); e.noteOff(28); e.noteOn(33, 127); e.process(w.data() + 20000, nullptr, 28000); };
        run(a); e.reset(); run(b); double d = 0; for (size_t i = 0; i < a.size(); i++) d = std::max(d, (double)std::fabs(a[i] - b[i]));
        check(d == 0 && db(rms(a, 0, 1)) > -50, "after reset() the same notes are the same samples (largest difference, dB)", d, db(rms(a, 0, 1)));
    }
    // ---- no tick at a let-go. The test string has no top at all (its top dies in 0.15 s, Bright -1, no box, no hand
    //      noises, no lateness), so anything over 3 kHz in the 4 ms after the let-go is the let-go itself; it is read
    //      through a 4th-order high-pass, against the note's own level just before
    {   double worst = -400; abass::Sound row = kSounds[0]; row.life = 0; row.lateMs = 0; row.topRing = 0.15f; row.finger = 0; row.thump = 0; row.buzz = 0;
        for (int k : {28, 33, 40, 47}) for (double off : {0.35, 0.3537, 0.3561}) {   // three let-go instants: a step reads louder near a crest
            Wave w = play({{0.1, k, 110}, {off, k, 0}}, off + 0.05, 0, [](Knobs &kn) { kn.bright = -1; kn.body = 0; }, kSr, &row);
            frost::Biquad a, b; a.highpass(3000, 0.707, kSr); b.highpass(3000, 0.707, kSr); Wave hp(w.size());
            for (size_t i = 0; i < w.size(); i++) hp[i] = (float)b.run(a.run(w[i]));
            const double tick = db(rms(hp, off, off + 0.004)), note = db(rms(w, off - 0.03, off));
            worst = std::max(worst, tick - note);
        }
        check(worst < -45, "no tick at the let-go: over 3 kHz in the 4 ms after it, at least 45 dB under the note (worst dB under; a let-go in one step reads 23)", worst);
    }
    // ---- louder when struck harder
    {   double last = -999; bool up = true;
        for (int v : {20, 50, 80, 110, 127}) { const double l = db(rms(play({{0, 33, v}}, 0.4, 0, [](Knobs &k) { k.squeeze = 0; }), 0, 0.4)); up &= l > last + 1; last = l; }
        check(up, "louder with each harder velocity (20, 50, 80, 110, 127), at least 1 dB a step");
    }
    // ---- on the grid by default: a strike sounds on the very sample of its note-on (lateness is the Late knob's, 0 by default)
    {   int worst = 0;
        for (int s = 0; s < kNumSounds; s++) for (double t : {0.1, 0.2371, 0.5}) {
            Wave w = play({{t, 33, 100}}, t + 0.05, s); size_t first = 0; while (first < w.size() && w[first] == 0) first++;
            worst = std::max(worst, (int)first - (int)(t * kSr)); }
        check(worst <= 1, "every sound strikes on its note-on with Late at 0, the default (worst samples late)", worst);
    }
    // ---- with Late up, a chord struck together still lands together: one lateness per instant
    {   auto start = [&](int key) { abass::Engine x; x.prepare(kSr, 0); x.knobs.lateMs = 12; Wave a(24000); x.noteOn(key, 100); x.noteOn(key == 28 ? 40 : 28, 0); x.process(a.data(), nullptr, 24000);
                                    float pk = 0; for (float v : a) pk = std::max(pk, std::fabs(v)); for (size_t i = 0; i < a.size(); i++) if (std::fabs(a[i]) > pk * 0.1f) return (double)i; return -1.0; };
        abass::Engine e; e.prepare(kSr, 0); e.knobs.lateMs = 12; Wave w(24000); e.process(w.data(), nullptr, 4800); std::fill(w.begin(), w.end(), 0.0f);   // struck at 0.1 s, not the reset's first instant
        e.noteOn(28, 100); e.noteOn(40, 100); e.process(w.data(), nullptr, (int)w.size());
        size_t first = 0; while (first < w.size() && w[first] == 0) first++;
        const double s28 = start(28), s40 = start(40);
        check(std::fabs(s28 - s40) < 64 && first > 0, "Late 12 ms: two keys struck at one instant land within 1.3 ms of each other, and later than the note-on (samples apart, samples late)", std::fabs(s28 - s40), (double)first);
    }
    // ---- the pitch wheel bends a held note by the Bend range, both ways (control: -DAB_BEND_CONTROL ignores it)
    {   abass::Sound row = kSounds[0]; row.life = 0; double worst = 0;
        for (float wheel : {1.0f, -1.0f, 0.5f}) {
            Wave w = play({{0, 33, 100}}, 0.8, 0, [](Knobs &k) { k.bendRange = 2; }, kSr, &row, wheel);
            const double want = Engine::keyHz(33) * std::pow(2.0, 2.0 * wheel / 12), c = std::fabs(cents(pitchOf(w, 0.25, 0.75, want), want));
            worst = std::max(worst, c); }
        check(worst < 5, "the pitch wheel bends A1 by +2, -2 and +1 semitones with Bend at 2 (worst cents off the bent pitch)", worst);
    }
    // ---- a bend does not click: the dull test string bent a whole octave at once (the wheel thrown), >3 kHz in the 50 ms
    //      after, against the note just before
    {   double worst = -400; abass::Sound row = kSounds[0]; row.life = 0; row.topRing = 0.15f; row.finger = 0; row.thump = 0; row.buzz = 0;
        for (int k : {23, 28, 33, 40, 47}) {
            abass::Engine e; e.prepare(kSr, 0); e.useRow(&row); e.knobs.bright = -1; e.knobs.body = 0; e.knobs.bendRange = 12;
            Wave w(48000); e.noteOn(k, 110); e.process(w.data(), nullptr, 14400); e.bend(1); e.process(w.data() + 14400, nullptr, 48000 - 14400);
            frost::Biquad a, b; a.highpass(3000, 0.707, kSr); b.highpass(3000, 0.707, kSr); Wave hp(w.size());
            for (size_t i = 0; i < w.size(); i++) hp[i] = (float)b.run(a.run(w[i]));
            worst = std::max(worst, db(rms(hp, 0.3, 0.35)) - db(rms(w, 0.25, 0.3)));
        }
        check(worst < -45, "a whole-octave bend thrown at once does not click: over 3 kHz in the 50 ms after, at least 45 dB under the note (worst dB under)", worst);
    }
    // ---- one note a string: a note on the same string stops the one before; a note on another string does not
    {   abass::Sound row = kSounds[0]; row.life = 0;
        auto lowE = [&](int second) { Wave w = play({{0, 28, 100}, {0.3, second, 100}}, 0.8, 0, [](Knobs &k) { k.ring = 3; }, kSr, &row);
                                      std::complex<double> s = 0; const size_t a = (size_t)(0.55 * kSr), n = (size_t)(0.2 * kSr);
                                      for (size_t i = 0; i < n; i++) s += (double)w[a + i] * std::polar(1.0, -2 * M_PI * Engine::keyHz(28) * i / kSr); return db(std::abs(s) / n); };
        const double same = lowE(30), other = lowE(35);   // F#1 is on the E string; B1 is on the A string
        check(same < other - 20, "a second note on the low E string stops its E1; one on the A string leaves E1 ringing (dB of E1 after, same string, other string)", same, other);
    }
    // ---- a chord spreads over the strings: every note struck in one sample sounds as it does alone (the strings each take
    //      one; the first build gave every key one fixed string and a chord above G2 played only its top note). E1 with G1 is
    //      not a chord a bass can hold (both only on the E string), so it is not asked for here.
    {   abass::Sound row = kSounds[0]; row.life = 0;
        auto fund = [&](const Wave &w, int key) { std::complex<double> z = 0; const size_t a = (size_t)(0.4 * kSr), n = (size_t)(0.5 * kSr);
                                                  for (size_t i = 0; i < n; i++) z += (double)w[a + i] * std::polar(1.0, -2 * M_PI * Engine::keyHz(key) * i / kSr); return db(std::abs(z) / n); };
        double worst = 0; int worstKey = 0;
        for (auto chord : {std::vector<int>{48, 52, 55}, std::vector<int>{33, 36, 40}, std::vector<int>{28, 33, 38, 43}}) {
            std::vector<std::tuple<double, int, int>> all; for (int k : chord) all.push_back({0.0, k, 100});
            const Wave together = play(all, 1.0, 0, [](Knobs &k) { k.ring = 3; }, kSr, &row);
            for (int k : chord) {
                const double alone = fund(play({{0.0, k, 100}}, 1.0, 0, [](Knobs &kn) { kn.ring = 3; }, kSr, &row), k), with = fund(together, k);
                if (alone - with > worst) { worst = alone - with; worstKey = k; }
            }
        }
        check(worst < 3, "a chord struck in one sample (C3 E3 G3, A1 C2 E2, the four open strings) keeps every note within 3 dB of itself alone (worst dB lost, its key)", worst, worstKey);
    }
    // ---- Late turned back to 0: a let-go is not held back by a lateness left over from before (the level 3-40 ms after a
    //      let-go, with the fastest release, after 19 notes at Late 30 (their last lateness is 17 ms: the bug allowed up to
    //      30), against the same note with no Late ever on)
    {   auto after = [&](bool primed) {
            Engine e; e.prepare(kSr, 0); e.knobs.release = 0.02f; Wave w((size_t)(1.0 * kSr)); size_t at = 0;
            auto run = [&](double until) { while (at < (size_t)(until * kSr)) { const int n = (int)std::min<size_t>(208, (size_t)(until * kSr) - at); e.process(w.data() + at, nullptr, n); at += n; } };
            if (primed) { e.knobs.lateMs = 30; for (int i = 0; i < 19; i++) { e.noteOn(33, 100); run(0.01 * (2 * i + 1)); e.noteOff(33); run(0.01 * (2 * i + 2)); } }
            e.knobs.lateMs = 0; run(0.45); e.noteOn(33, 100); run(0.75); e.noteOff(33); run(1.0);
            return db(rms(w, 0.753, 0.79)) - db(rms(w, 0.70, 0.75)); };
        const double primed = after(true), fresh = after(false);
        check(primed - fresh < 2, "after notes at Late 30, Late 0 lets go at once: dB 3-40 ms after a let-go (under the note), after Late 30 and with no Late before, within 2 dB", primed, fresh);
    }
    // ---- every knob changes the sound over every quarter of its travel (neighbouring settings -30 dB apart or more, as waves
    //      or as their top over 1 kHz)
    {   struct K { const char *name; float Knobs::*at; float lo, hi; };
        const K knobs[] = {{"Volume", &Knobs::volumeDb, -36, 12}, {"Body", &Knobs::body, 0, 2}, {"Boom", &Knobs::boomDb, -12, 12}, {"Bright", &Knobs::bright, -1, 1},
                           {"Ring", &Knobs::ring, 0.25f, 3}, {"Buzz", &Knobs::buzz, 0, 2}, {"Finger", &Knobs::finger, 0, 2}, {"Squeeze", &Knobs::squeeze, 0, 2},
                           {"Release", &Knobs::release, 0.02f, 1}, {"Pluck", &Knobs::pluck, -1, 1},
                           {"Late", &Knobs::lateMs, 0, 30}, {"Life", &Knobs::life, 0, 1}, {"Bend", &Knobs::bendRange, 0, 12}};
        for (const K &k : knobs) {
            Wave prev; double least = 1e9;
            for (int q = 0; q <= 4; q++) {
                const float v = k.lo + (k.hi - k.lo) * q / 4;
                // the wheel half up through it all, so Bend's range is heard (the others do not care)
                Wave w = play({{0, 28, 120}, {0.25, 40, 100}, {0.4, 28, 0}, {0.5, 33, 127}, {0.7, 40, 0}, {0.75, 33, 0}}, 1.4, 0, [&](Knobs &kn) { kn.*k.at = v; }, kSr, nullptr, std::string(k.name) == "Bend" ? 0.5f : 0.0f);
                // the change between neighbours, as a wave and in the top (>1 kHz, where the buzz and the scrape live, drowned
                // in the whole wave by the fundamental): whichever is the bigger
                auto top = [](const Wave &x) { Wave h(x.size()); float lp = 0; const float c = 1 - std::exp(-2 * M_PI * 1000 / kSr); for (size_t i = 0; i < x.size(); i++) { lp += (x[i] - lp) * c; h[i] = x[i] - lp; } return h; };
                auto change = [](const Wave &a, const Wave &b) { double num = 0, den = 0; for (size_t i = 0; i < a.size(); i++) { num += std::pow(a[i] - b[i], 2); den += std::pow(b[i], 2) + 1e-20; } return 10 * std::log10(num / den + 1e-20); };
                if (!prev.empty()) least = std::min(least, std::max(change(w, prev), change(top(w), top(prev))));
                prev = w;
            }
            check(least > -30, std::string(k.name) + " changes the sound over every quarter of its travel (least change between neighbours, dB, the wave or its top over 1 kHz)", least);
        }
    }
    // ---- cost: eight notes ringing, FL's 208-sample buffers, the least of three runs, as a share of one core at 48 kHz
    {   double best = 1e9;
        for (int run = 0; run < 3; run++) {
            abass::Engine e; e.prepare(kSr, 0); Wave w(208);
            for (int k = 0; k < 8; k++) e.noteOn(28 + 3 * k, 110);
            const auto t0 = std::chrono::steady_clock::now(); const int blocks = (int)(10 * kSr / 208);
            for (int b = 0; b < blocks; b++) { if (b % 230 == 0) for (int k = 0; k < 8; k++) e.noteOn(28 + 3 * k, 90 + (b / 230) % 30); e.process(w.data(), w.data(), 208); }
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 10.0 * 100);
        }
        check(best < 3, "eight notes cost under 3% of one core at 48 kHz (percent, the least of three runs)", best);
    }
    printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
