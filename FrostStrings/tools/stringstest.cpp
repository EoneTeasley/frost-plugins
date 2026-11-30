// stringstest: the engine (src/strings.hpp) on its own, offline. Nothing is played aloud.
//   clang++ -std=c++17 -O2 -arch arm64 -framework Accelerate tools/stringstest.cpp -o tools/stringstest && tools/stringstest
// Two checks have failing controls built from the same file (README "Build and check"):
//   -DFS_STALE_RESET_CONTROL  the room is not cleared by reset()       -> "after reset() it is silent" must fail
//   -DFS_SNAP_CONTROL         a let-go note is cut off at once (a click) -> "a let-go note fades, no click" must fail
//   -DFS_LETGO_CONTROL        every note lets go as a held one            -> "a 0.2 s stab falls ... faster" must fail
#include "../src/strings.hpp"
#include <chrono>
#include <cstdio>
#include <vector>

namespace {
int oks = 0, fails = 0;
void check(bool good, const char *what, double a = NAN, double b = NAN) {
    (good ? oks : fails)++;
    printf("%s  %s", good ? "ok  " : "FAIL", what);
    if (!std::isnan(a)) printf("  [%g", a);
    if (!std::isnan(b)) printf(", %g", b);
    if (!std::isnan(a)) printf("]");
    printf("\n");
}
struct Take { std::vector<float> l, r; };
// a fresh engine at `sr` with `set` applied to its knobs, playing `play` (which calls on/off/run)
template <class Set, class Play> Take take(double sr, Set set, Play play) {
    fstr::Engine e; e.prepare(sr, 0); set(e.knobs); Take t;
    auto run = [&](double s) { const int n = (int)(s * sr); const size_t at = t.l.size(); t.l.resize(at + n); t.r.resize(at + n); e.process(t.l.data() + at, t.r.data() + at, n); };
    play(e, run);
    return t;
}
double peak(const std::vector<float> &x, size_t a = 0, size_t b = SIZE_MAX) { double p = 0; for (size_t i = a; i < std::min(b, x.size()); i++) p = std::max(p, (double)std::fabs(x[i])); return p; }
double rms(const std::vector<float> &x, size_t a = 0, size_t b = SIZE_MAX) { double s = 0; size_t n = 0; for (size_t i = a; i < std::min(b, x.size()); i++, n++) s += x[i] * x[i]; return n ? std::sqrt(s / n) : 0; }
double apart(const Take &a, const Take &b) {   // the difference of two takes against the first's level, as a fraction
    double d = 0; const size_t n = std::min(a.l.size(), b.l.size());
    for (size_t i = 0; i < n; i++) d += (a.l[i] - b.l[i]) * (a.l[i] - b.l[i]) + (a.r[i] - b.r[i]) * (a.r[i] - b.r[i]);
    const double base = rms(a.l) * rms(a.l) + rms(a.r) * rms(a.r);
    return base > 0 ? std::sqrt(d / n / base) : 0;
}
bool finite(const Take &t) { for (size_t i = 0; i < t.l.size(); i++) if (!std::isfinite(t.l[i]) || !std::isfinite(t.r[i])) return false; return true; }
// the strongest pitch in a stretch, Hz (a long plain DFT around a guess, fine enough for cents)
double pitchNear(const std::vector<float> &x, double sr, double guess) {
    double best = 0, at = guess;
    for (double c = -60; c <= 60; c += 0.25) {
        const double hz = guess * std::pow(2.0, c / 1200); double re = 0, im = 0;
        for (size_t i = 0; i < x.size(); i++) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / x.size()); re += w * x[i] * std::cos(2 * M_PI * hz * i / sr); im += w * x[i] * std::sin(2 * M_PI * hz * i / sr); }
        if (re * re + im * im > best) { best = re * re + im * im; at = hz; }
    }
    return at;
}
const int kChord[] = {62, 65, 69, 74};   // D minor, as the record's held chord
auto none = [](fstr::Knobs &) {};
auto chord = [](int vel, double hold, double after) {
    return [=](fstr::Engine &e, auto run) { for (int k : kChord) e.noteOn(k, vel); run(hold); for (int k : kChord) e.noteOff(k); run(after); };
};
}

int main() {
    const double sr = 48000;
    // ---- silence, a chord, its level, its lights
    {
        fstr::Engine e; e.prepare(sr, 0); std::vector<float> l(4800), r(4800);
        e.process(l.data(), r.data(), 4800);
        check(peak(l) == 0 && peak(r) == 0, "silent before any key (peak)", peak(l));
        e.noteOn(69, 100); std::vector<float> l2(9600), r2(9600); e.process(l2.data(), r2.data(), 9600);
        check(peak(l2) > 0.01 && e.keyLevel[69] > 0.1f && e.keyLevel[70] == 0 && e.playersNow == 5,
              "A4 sounds, its key is lit and the next is not, and five players bow it (peak, players)", peak(l2), e.playersNow);
    }
    const Take loud = take(sr, none, [](fstr::Engine &e, auto run) { for (int k : {50, 62, 65, 69, 74, 77, 81, 86}) e.noteOn(k, 127); run(1.5); });
    check(peak(loud.l) < 1 && peak(loud.r) < 1 && peak(loud.l) > 0.1, "eight keys at full velocity stay under full scale with every knob at its start (peak)", std::max(peak(loud.l), peak(loud.r)));
    {   // harder is louder, by the sound's touch
        auto one = [](int vel) { return [vel](fstr::Engine &e, auto run) { e.noteOn(69, vel); run(1.2); }; };
        const Take soft = take(sr, none, one(40)), hard = take(sr, none, one(127));
        const double db = 20 * std::log10(rms(hard.l, 24000) / rms(soft.l, 24000)), want = fstr::kSounds[0].touch * 87.0 / 127;
        check(std::fabs(db - want) < 4, "a hard key plays louder than a soft one by about the sound's touch (dB, dB the touch alone gives)", db, want);
    }
    // ---- in tune: A4 with the players' spread and vibrato off reads 440 Hz; Tune moves it; control: Tune at +30
    {
        auto straight = [](float tune) { return [tune](fstr::Knobs &k) { k.spread = 0; k.vibrato = 0; k.tune = tune; }; };
        auto held = [](fstr::Engine &e, auto run) { e.noteOn(69, 100); run(1.6); };
        const Take a = take(sr, straight(0), held), b = take(sr, straight(30), held);
        std::vector<float> ta(a.l.begin() + 38400, a.l.end()), tb(b.l.begin() + 38400, b.l.end());
        const double ca = 1200 * std::log2(pitchNear(ta, sr, 440) / 440), cb = 1200 * std::log2(pitchNear(tb, sr, 440) / 440);
        check(std::fabs(ca) < 3, "A4 played straight is 440 Hz (cents off)", ca);
        check(std::fabs(cb - 30) < 3, "control: the Tune knob at +30 reads +30 cents (cents)", cb);
    }
    // ---- reset(): after it the engine plays as a fresh one, the room included
    {
        fstr::Engine e; e.prepare(sr, 0); std::vector<float> l(96000), r(96000);
        for (int k : kChord) e.noteOn(k, 120);
        e.process(l.data(), r.data(), 48000); e.reset(); e.process(l.data() + 48000, r.data() + 48000, 48000);
        check(peak(l, 48000) == 0 && peak(r, 48000) == 0, "after reset() it is silent at once, the room too (peak after the reset)", std::max(peak(l, 48000), peak(r, 48000)));
        const Take fresh = take(sr, none, chord(100, 0.5, 0.5));
        Take again; again.l.resize(fresh.l.size()); again.r.resize(fresh.l.size());
        for (int k : kChord) e.noteOn(k, 100);
        e.process(again.l.data(), again.r.data(), 24000); for (int k : kChord) e.noteOff(k); e.process(again.l.data() + 24000, again.r.data() + 24000, (int)fresh.l.size() - 24000);
        check(apart(fresh, again) < 1e-6, "... and plays the same samples as a fresh engine (difference against the level)", apart(fresh, again));
    }
    // ---- a let-go note fades (no click): the held take minus the let-go take, in the first 16 samples after the key comes up
    {
        auto play = [](bool off) { return [off](fstr::Engine &e, auto run) { e.noteOn(57, 110); run(0.8); if (off) e.noteOff(57); run(0.05); }; };
        const Take held = take(sr, none, play(false)), gone = take(sr, none, play(true));
        const size_t at = (size_t)(0.8 * sr); double jump = 0;
        for (size_t i = at; i < at + 16; i++) jump = std::max(jump, (double)std::fabs(held.l[i] - gone.l[i]));
        check(jump < 0.05 * peak(held.l, at - 4800, at), "a let-go note fades, no click (most change in 16 samples, against the note's peak)", jump / peak(held.l, at - 4800, at));
        check(peak(gone.l, at + (size_t)(0.04 * sr)) < 0.5 * peak(held.l, at - 4800, at), "... and is under half its level 40 ms after the key came up (fraction)", peak(gone.l, at + (size_t)(0.04 * sr)) / peak(held.l, at - 4800, at));
    }
    // ---- a stab lets go faster than a held note (the record: 769-833 dB/s after a stab, 179-182 after a held chord).
    // One key, the room off, held 0.2 s and 1.0 s: how long until it is 20 dB under where it was as the key came up.
    {
        auto fall = [&](double hold) {
            const Take t = take(sr, [](fstr::Knobs &k) { k.room = 0; }, [hold](fstr::Engine &e, auto run) { e.noteOn(69, 110); run(hold); e.noteOff(69); run(0.6); });
            const size_t at = (size_t)(hold * sr), w = (size_t)(0.005 * sr); const double before = rms(t.l, at - 4 * w, at);
            for (size_t i = at; i + w < t.l.size(); i += w / 5) if (rms(t.l, i, i + w) < 0.1 * before) return (i - at) / sr * 1000;
            return 1e9;
        };
        const double stab = fall(0.2), heldMs = fall(1.0);
        check(stab * 3 < heldMs, "a 0.2 s stab falls 20 dB at least three times faster than a note held 1 s (ms, ms)", stab, heldMs);
    }
    // ---- it dies away: a chord let go is silent within its room's tail
    {
        const Take t = take(sr, none, chord(110, 1.0, 3.0));
        check(peak(t.l, (size_t)(3.5 * sr)) < 1e-3 && peak(t.r, (size_t)(3.5 * sr)) < 1e-3, "a chord let go is under -60 dBFS 2.5 s later (peak)", std::max(peak(t.l, (size_t)(3.5 * sr)), peak(t.r, (size_t)(3.5 * sr))));
    }
    // ---- every knob does something at every quarter of its travel (a knob that moves nothing is a lie on the window).
    // Control: the same take twice is identical, so a difference is the knob's.
    {
        auto play = chord(105, 0.7, 0.6);
        const Take a = take(sr, none, play), b = take(sr, none, play);
        check(apart(a, b) == 0, "control: the same chord rendered twice is the same samples (difference)", apart(a, b));
        static const char *names[] = {"volume", "section", "spread", "vibrato", "attack", "release", "bright", "octave", "bow", "body", "width", "room", "tune"};
        float fstr::Knobs::*at[] = {&fstr::Knobs::volumeDb, &fstr::Knobs::section, &fstr::Knobs::spread, &fstr::Knobs::vibrato, &fstr::Knobs::attack, &fstr::Knobs::release,
                                    &fstr::Knobs::bright, &fstr::Knobs::octave, &fstr::Knobs::bow, &fstr::Knobs::body, &fstr::Knobs::width, &fstr::Knobs::room, &fstr::Knobs::tune};
        const float lo[] = {-36, 0, 0, 0, -3, -2, -2, fstr::kOctaveOff, 0, 0, 0, 0, -100}, hi[] = {12, 2, 3, 3, 3, 4, 2, 0, 3, 2, 2, 2, 100};
        int moving = 0; double least = 1;
        for (int p = 0; p < 13; p++) {
            Take last; bool all = true; double small = 1;
            for (int q = 0; q <= 4; q++) {
                const float v = lo[p] + (hi[p] - lo[p]) * q / 4;
                const Take t = take(sr, [&](fstr::Knobs &k) { k.*at[p] = v; }, play);
                if (!finite(t)) { all = false; printf("      %s at %g: not a number in the output\n", names[p], v); }
                if (q > 0) { const double d = apart(last, t); small = std::min(small, d); if (d < 0.01) { all = false; printf("      %s from %g to %g moved the sound only %.4f\n", names[p], v - (hi[p] - lo[p]) / 4, v, d); } }
                last = t;
            }
            moving += all; least = std::min(least, small);
        }
        check(moving == 13, "each of the 13 knobs changes the sound at every quarter of its travel, by 1% or more (knobs that do, the least any quarter moved)", moving, least);
    }
    // ---- many keys: more than there are voices; every output a number; extreme settings too
    {
        const Take t = take(sr, none, [](fstr::Engine &e, auto run) { for (int k = 40; k < 72; k++) { e.noteOn(k, 90); run(0.02); } run(0.5); for (int k = 40; k < 72; k++) e.noteOff(k); run(0.5); });
        check(finite(t) && peak(t.l) > 0.01 && peak(t.l) < 2, "32 keys held at once (16 voices): every sample a number, no blow-up (peak)", peak(t.l));
        const Take wild = take(sr, [](fstr::Knobs &k) { k.section = 2; k.spread = 3; k.vibrato = 3; k.attack = -3; k.release = 4; k.bright = 2; k.octave = 0; k.bow = 3; k.body = 2; k.width = 2; k.room = 2; k.volumeDb = 12; },
                              [](fstr::Engine &e, auto run) { for (int k : {36, 60, 84, 108}) e.noteOn(k, 127); e.modWheel(1); e.bend(1); run(1.0); e.allOff(); run(0.3); });
        check(finite(wild), "every knob at its end, the mod wheel up and the bend at its top: every sample a number");
    }
    // ---- other rates play the same note in tune
    {
        int right = 0;
        for (double rate : {44100.0, 88200.0, 96000.0}) {
            const Take t = take(rate, [](fstr::Knobs &k) { k.spread = 0; k.vibrato = 0; }, [](fstr::Engine &e, auto run) { e.noteOn(69, 100); run(1.5); });
            std::vector<float> tail(t.l.begin() + (size_t)(0.8 * rate), t.l.end());
            const double c = 1200 * std::log2(pitchNear(tail, rate, 440) / 440);
            if (std::fabs(c) < 3 && peak(t.l) > 0.01) right++; else printf("      at %g Hz: %+.1f cents, peak %g\n", rate, c, peak(t.l));
        }
        check(right == 3, "at 44.1, 88.2 and 96 kHz A4 sounds and is in tune (rates right)", right);
    }
    // ---- what it costs: a six-key chord at the sound's own settings, and the most it can be asked (16 keys, full desks, the octave on)
    {
        auto cost = [&](int keys, auto set) {
            fstr::Engine e; e.prepare(sr, 0); set(e.knobs); std::vector<float> l(256), r(256);
            for (int k = 0; k < keys; k++) e.noteOn(48 + 2 * k, 100);
            const int blocks = (int)(10 * sr / 256); const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; b++) e.process(l.data(), r.data(), 256);
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 10 * 100;   // % of one core
        };
        const double usual = cost(6, none), most = cost(16, [](fstr::Knobs &k) { k.section = 2; k.octave = 0; });
        printf("      cost: a six-key chord %.1f%% of one core, sixteen keys with full desks and the octave %.1f%%\n", usual, most);
        check(usual < 6, "a six-key chord at the sound's own settings costs under 6% of one core (%, measured on this Mac under whatever else is running)", usual);
    }
    printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
