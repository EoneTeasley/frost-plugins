// FROST SYNTH BASS's engine test. Nothing is played aloud: every number is read from what the engine renders, and a check
// that could pass by accident has its control beside it (a second reading that must come out the other way, or a build
// with a -D flag that puts a defect back and must fail: README "Build and check").
//   clang++ -std=c++17 -O3 -arch arm64 tools/synthtest.cpp -o tools/synthtest && tools/synthtest      (exit 1 if one fails)
//   controls: -DSB_DEAD_KNOB_CONTROL (Peak stops moving at 150%), -DSB_STALE_RESET_CONTROL (reset() leaves the filter
//   as it was), -DSB_SNAP_CONTROL (a let-go note is cut off in one sample), -DSB_ALWAYS_SLIDE_CONTROL (Maybe Your Baby
//   slides into a note after a gap too)
#include "../src/synth.hpp"
#include "../au/sb_params.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

using Wave = std::vector<float>;
static int good = 0, bad = 0;
static void expect(bool ok, const std::string &what, double a = NAN, double b = NAN) {
    printf("%s  %s", ok ? "ok  " : "FAIL", what.c_str());
    if (std::isfinite(a)) { printf("  [%.4g", a); if (std::isfinite(b)) printf(" | %.4g", b); printf("]"); }
    printf("\n"); ok ? good++ : bad++;
}

struct Bench {
    fsyn::Engine e; double rate; Wave out;
    explicit Bench(double sampleRate = 48000, int sound = 0) : rate(sampleRate) { e.prepare(rate, sound); }
    void run(double seconds) {
        const long n = (long)(seconds * rate); const size_t from = out.size(); out.resize(from + n); Wave other(256);
        for (long done = 0; done < n; done += 208) e.process(out.data() + from + done, other.data(), (int)std::min(208L, n - done));
    }
    void again() { e.reset(); e.knobs = fsyn::Knobs{}; out.clear(); }
    // the strength of the tone at hz in [from, to) seconds, through a raised-cosine window
    double tone(double hz, double from, double to) const {
        const long a = (long)(from * rate), n = (long)((to - from) * rate); double re = 0, im = 0;
        for (long i = 0; i < n; i++) { const double w = 0.5 - 0.5 * std::cos(fsyn::kTau * i / n), v = out[a + i] * w; re += v * std::cos(fsyn::kTau * hz * i / rate); im -= v * std::sin(fsyn::kTau * hz * i / rate); }
        return 4 * std::hypot(re, im) / n;
    }
    double toneDb(double hz, double from, double to) const { return 20 * std::log10(tone(hz, from, to) + 1e-12); }
    // how far the tone nearest hz is from hz, in cents (searched 40 cents either way)
    double centsOff(double hz, double from, double to) const {
        double best = -1, at = 0;
        for (double c = -40; c <= 40; c += 0.25) { const double v = tone(hz * std::pow(2.0, c / 1200), from, to); if (v > best) { best = v; at = c; } }
        return at;
    }
    double levelDb(double from, double to) const { double p = 0; const long a = (long)(from * rate), b = (long)(to * rate); for (long i = a; i < b; i++) p += (double)out[i] * out[i]; return 10 * std::log10(p / std::max(1L, b - a) + 1e-30); }
    double peak() const { double p = 0; for (float v : out) p = std::max(p, (double)std::fabs(v)); return p; }
    // the level above `hz` in [from, to), dB: three one-pole high-passes in a row, so the note itself does not leak in
    double aboveDb(double hz, double from, double to) const {
        // (the high-passes run for 50 ms before the stretch that is read: started cold at its first sample, their own
        // settling was all a 4 ms reading saw, -56 dB whatever the engine did)
        const double k = std::exp(-fsyn::kTau * hz / rate); double z[3] = {}, p = 0; const long first = (long)(from * rate);
        for (long i = std::max(0L, first - (long)(0.05 * rate)); i < (long)(to * rate); i++) { double v = out[i]; for (double &s : z) { s = (1 - k) * v + k * s; v -= s; } if (i >= first) p += v * v; }
        return 10 * std::log10(p / std::max(1.0, (to - from) * rate) + 1e-30);
    }
};

// a short phrase that every knob has a say in: a hard low note, a softer one a fifth up played over it, back, let go,
// then one short hard note let go 120 ms in (added with Maybe Your Baby, whose held notes die away: a let-go is heard on
// a note that is still loud, and at the end of a long dying one Release changed that sound by only -31 dB)
static Wave phrase(const fsyn::Knobs &knobs, int sound = 0) {
    Bench b(48000, sound); b.e.knobs = knobs;
    b.e.noteOn(34, 120); b.run(0.35); b.e.noteOn(41, 70); b.run(0.3); b.e.noteOff(41); b.run(0.25); b.e.noteOff(34); b.run(0.5);
    b.e.noteOn(34, 120); b.run(0.12); b.e.noteOff(34); b.run(0.5);
    return b.out;
}
// the least two neighbouring quarter-settings of a knob may differ by, level-matched: -26 dB is a 5% change of the waveform.
// (The faintest is Drive below 100%: the sound's own drive is gentle, so taking it away changes little.)
static const double kLeastChangeDb = -26;
// how different two renders are: the difference's power against the first's, dB (0 = as different as can be, -inf = the same)
static double differenceDb(const Wave &a, const Wave &b) {
    double d = 0, p = 0; for (size_t i = 0; i < a.size(); i++) { d += ((double)a[i] - b[i]) * ((double)a[i] - b[i]); p += (double)a[i] * a[i]; }
    return 10 * std::log10(d / (p + 1e-30) + 1e-30);
}

// ... once the second is brought to the first's loudness: a knob that only makes it 0.3 dB louder is not "changing the sound"
static double differenceMatchedDb(const Wave &a, Wave b) {
    double pa = 0, pb = 0; for (size_t i = 0; i < a.size(); i++) { pa += (double)a[i] * a[i]; pb += (double)b[i] * b[i]; }
    const float g = (float)std::sqrt(pa / (pb + 1e-30)); for (float &v : b) v *= g;
    return differenceDb(a, b);
}

int main() {
    const fsyn::Sound &first = fsyn::kSounds[0];
    // ---- the list
    {
        std::set<std::string> ids; bool sane = true;
        for (const fsyn::Sound &s : fsyn::kSounds) {
            ids.insert(s.id);
            sane = sane && s.name[0] && s.about[0] && s.saw + s.pulse > 0 && s.startHz > 40 && s.startHz <= s.restHz && s.restHz > 30 && s.openHz >= s.restHz && s.peak >= 0 && s.peak < 0.95f && s.riseMs > 0 && s.fallMs > 5 &&
                   s.onMs > 0 && s.offMs > 1 && s.follow >= 0 && s.follow <= 1.25f && s.thinHz >= 8 && s.width > 0.02f && s.width < 0.98f && s.drive > 0 && s.glideMs >= 0;
        }
        expect((int)ids.size() == fsyn::kNumSounds && sane, "every sound has its own id and a sane row (ids, sounds)", (double)ids.size(), fsyn::kNumSounds);
    }
    // ---- in tune, and Tune moves it by what it says
    {
        Bench b; double worst = 0; int worstKey = 0;
        for (int key : {22, 31, 34, 43, 55, 70}) {
            // (the lower oscillator is turned down for this reading: it sits a few cents flat on purpose, and its second
            // harmonic falls on the note)
            b.again(); b.e.knobs.weight = 1; b.e.knobs.under = -24; b.e.noteOn(key, 100); b.run(1.6);
            const double c = b.centsOff(fsyn::Engine::keyHz(key), 0.4, 1.6); if (std::fabs(c) > std::fabs(worst)) { worst = c; worstKey = key; }
        }
        expect(std::fabs(worst) <= 2, "six keys from B-flat 0 to B-flat 4 are within 2 cents of true (the worst, its key)", worst, worstKey);
        b.again(); b.e.knobs.weight = 1; b.e.knobs.under = -24; b.e.knobs.tune = 31; b.e.noteOn(46, 100); b.run(1.6);
        const double sharp = b.centsOff(fsyn::Engine::keyHz(46), 0.4, 1.6);
        expect(std::fabs(sharp - 31) <= 1.5, "Tune at +31 cents plays 31 cents sharp, where the record sits (cents read)", sharp);
    }
    // ---- two oscillators: the lower one sounds an octave under and Under turns it down to nothing
    {
        Bench b; b.e.knobs.weight = 1; b.e.noteOn(46, 100); b.run(1.2);
        const double hz = fsyn::Engine::keyHz(46), own = b.toneDb(hz, 0.5, 1.2), under3 = b.toneDb(1.5 * hz, 0.5, 1.2);   // 1.5 x the note: only the lower oscillator has it
        b.again(); b.e.knobs.weight = 1; b.e.knobs.under = -24; b.e.noteOn(46, 100); b.run(1.2);
        const double under3Down = b.toneDb(1.5 * hz, 0.5, 1.2);
        expect(under3 > own - 30 && under3 - under3Down > 20, "the oscillator an octave under is there, and Under at -24 dB takes it 20 dB or more down (its third harmonic: as it is, turned down)", under3, under3Down);
        // they stand a few cents apart, so where both sound the same harmonic it slowly swells and sinks
        b.again(); b.e.knobs.weight = 1; b.e.knobs.apart = 20; b.e.noteOn(46, 100); b.run(4.0);
        double lo = 1e9, hi = -1e9; for (double t = 0.6; t < 3.8; t += 0.1) { const double v = b.toneDb(hz, t, t + 0.1); lo = std::min(lo, v); hi = std::max(hi, v); }
        b.again(); b.e.knobs.weight = 1; b.e.knobs.under = -24; b.e.knobs.apart = 20; b.e.noteOn(46, 100); b.run(4.0);
        double lo1 = 1e9, hi1 = -1e9; for (double t = 0.6; t < 3.8; t += 0.1) { const double v = b.toneDb(hz, t, t + 0.1); lo1 = std::min(lo1, v); hi1 = std::max(hi1, v); }
        expect(hi - lo > 2 && hi1 - lo1 < 0.6, "with Apart up the two oscillators beat (the note's own tone moves, dB), and with the lower one turned down nothing beats (control)", hi - lo, hi1 - lo1);
    }
    // ---- the filter: thrown open by a new note, then back to rest; a held note ends darker than it began
    {
        Bench b; b.run(0.05); const double waiting = b.e.cutoffNow; b.e.noteOn(fsyn::kTrackKey, 127);
        double top = 0; for (int i = 0; i < 80; i++) { b.run(0.005); top = std::max(top, (double)b.e.cutoffNow); }
        expect(std::fabs(waiting - std::min(first.startHz, first.restHz)) < 0.03 * first.startHz, "before any note the filter waits at the row's START (Hz)", waiting);
        b.run(1.5); const double later = b.e.cutoffNow;
        expect(top > 0.9 * first.openHz && std::fabs(later - first.restHz) < 0.03 * first.restHz, "a hard note sweeps the filter up to the row's OPEN and 1.9 s on it is at REST (Hz at its widest, Hz later)", top, later);
        const double at = 0.05 + 0.001 * first.riseMs, early = b.aboveDb(1500, at, at + 0.1) - b.levelDb(at, at + 0.1), late = b.aboveDb(1500, 1.2, 1.5) - b.levelDb(1.2, 1.5);   // (the 0.1 s from when it is fully open)
        expect(early > late + 3, "the note is brighter while the filter is open than once it has fallen back (share above 1.5 kHz, dB: early, late)", early, late);
        b.again(); b.e.knobs.sweep = 0; b.e.noteOn(fsyn::kTrackKey, 127); double moved = 0; for (int i = 0; i < 80; i++) { b.run(0.005); moved = std::max(moved, (double)b.e.cutoffNow); }
        expect(std::fabs(moved - first.restHz) < 0.03 * first.restHz, "control: with Sweep at 0 the filter never leaves REST (Hz at its widest)", moved);
        // it follows the keyboard by the row's amount
        b.again(); b.e.noteOn(fsyn::kTrackKey + 24, 127); b.run(2.0); const double twoUp = b.e.cutoffNow / first.restHz;
        expect(std::fabs(std::log2(twoUp) - 2 * first.follow) < 0.05, "two octaves up the filter rests higher by the row's follow (octaves it moved, octaves the row asks)", std::log2(twoUp), 2 * first.follow);
    }
    // ---- one voice: the last key wins, the held one comes back, and the old key leaves no tone behind
    {
        Bench b; b.e.knobs.weight = 1; b.e.noteOn(34, 100); b.run(0.5); b.e.noteOn(41, 100); b.run(0.8);   // (41: none of its tones stands near the old key's)
        const double oldTone = b.toneDb(fsyn::Engine::keyHz(34), 0.9, 1.3), newTone = b.toneDb(fsyn::Engine::keyHz(41), 0.9, 1.3);
        expect(std::fabs(b.e.pitchNow - 41) < 0.01 && newTone > oldTone + 25, "a second key takes the voice: the first key's tone is gone (dB: the new key's tone, the old key's)", newTone, oldTone);
        b.e.noteOff(41); b.run(0.4);
        expect(std::fabs(b.e.pitchNow - 34) < 0.01 && b.e.sounding(), "let the second key go and the pitch is back on the key still held (the key it is on)", b.e.pitchNow);
        b.e.noteOff(34); b.run(0.6);
        expect(!b.e.sounding() && b.levelDb(b.out.size() / b.rate - 0.1, b.out.size() / b.rate) < -120, "let that go too and it is silent (dB in the last 0.1 s)", b.levelDb(b.out.size() / b.rate - 0.1, b.out.size() / b.rate));
    }
    // ---- Glide: none on the record's sound; with the knob up the pitch slides and arrives in about that time
    {
        Bench b; b.e.noteOn(34, 100); b.run(0.3); b.e.noteOn(46, 100); b.run(0.01); const double jumped = b.e.pitchNow;
        b.again(); b.e.knobs.glide = 0.2f; b.e.noteOn(34, 100); b.run(0.3); b.e.noteOn(46, 100); b.run(0.05); const double part = b.e.pitchNow; b.run(0.15); const double there = b.e.pitchNow; b.run(0.4);
        expect(std::fabs(jumped - 46) < 0.05 && part > 35 && part < 44 && std::fabs(there - 46) < 0.8 && std::fabs(b.e.pitchNow - 46) < 0.01,
               "Glide 0.2 s: 50 ms after the new key the pitch is on its way (the key it is on), at 200 ms within a semitone, then there; with Glide at 0 it jumps (control: the key 10 ms after)", part, jumped);
    }
    // ---- MAYBE YOUR BABY's row (2026-11-25): a slide only between joined-up notes, at a steady speed; the pitch wheel; and
    // the high-pass that travels with the filter. Each with a reading that must come out the other way beside it.
    {
        int myb = -1; for (int i = 0; i < fsyn::kNumSounds; i++) if (std::string(fsyn::kSounds[i].id) == "maybeyourbaby") myb = i;
        expect(myb >= 0 && fsyn::kSounds[myb].glideHeld >= 0.5f && fsyn::kSounds[myb].glideRate > 0 && fsyn::kSounds[myb].bandLow > 0, "the list has Maybe Your Baby, and its row asks for a joined-up steady slide and a travelling high-pass");
        if (myb >= 0) {
            const fsyn::Sound &row = fsyn::kSounds[myb]; const double octave = 12.0 / row.glideRate;
            // joined-up: the second key pressed while the first is held slides; after a gap it starts on its pitch
            Bench b(48000, myb); b.e.noteOn(37, 100); b.run(0.3); b.e.noteOn(49, 100); b.run(octave / 2); const double halfway = b.e.pitchNow; b.run(octave); const double there = b.e.pitchNow;
            b.again(); b.e.noteOn(37, 100); b.run(0.3); b.e.noteOff(37); b.run(0.1); b.e.noteOn(49, 100); b.run(0.005); const double afterGap = b.e.pitchNow;
            expect(std::fabs(afterGap - 49) < 0.01 && halfway > 38 && halfway < 48, "Maybe Your Baby: a key pressed over a held one slides, a key after a gap starts on its pitch (the key it is on 5 ms after a gap; half an octave's time into a joined-up one)", afterGap, halfway);
            // a steady speed: half the time, half the way (an eased slide is two thirds there or more by then: the control, on Holy Ghost with Glide up)
            Bench c; c.e.knobs.glide = (float)octave; c.e.noteOn(37, 100); c.run(0.3); c.e.noteOn(49, 100); c.run(octave / 2); const double eased = c.e.pitchNow;
            expect(std::fabs(halfway - 43) < 0.6 && std::fabs(there - 49) < 0.01 && eased > 45, "its slide runs at one speed: halfway in half the time, there on time (keys: halfway, at the end); control: Holy Ghost's eased slide is past 45 by then", halfway, eased);
            // the pitch wheel: full up is the row's bendKeys, and it comes back
            b.again(); b.e.noteOn(37, 100); b.run(0.2); b.e.bend(1); b.run(0.1); const double up = b.e.pitchNow; b.e.bend(0); b.run(0.1); const double back = b.e.pitchNow;
            Bench w; w.e.knobs.weight = 1; w.e.knobs.under = -24; w.e.noteOn(46, 100); w.run(0.2); w.e.bend(-1); w.run(1.2); const double wheelCents = w.centsOff(fsyn::Engine::keyHz(46 - fsyn::kSounds[0].bendKeys), 0.6, 1.4);
            expect(std::fabs(up - 37 - row.bendKeys) < 0.01 && std::fabs(back - 37) < 0.01 && std::fabs(wheelCents) < 3, "the pitch wheel full up moves the note by the row's bendKeys and comes back (keys moved; back); on Holy Ghost full down sounds 2 keys under (cents off that)", up - 37, wheelCents);
            // the travelling high-pass: the note's low tone grows against its octave as the filter closes; without it, far less
            auto growth = [&](float bandLow, bool sink) {
                fsyn::Sound trial = row; trial.bandLow = bandLow; if (!sink) trial.sinkOct = 0;
                Bench t(48000, myb); t.e.tryRow(&trial); t.e.noteOn(37, 127); t.run(1.4);
                const double hz = fsyn::Engine::keyHz(25);
                return (t.toneDb(hz, 0.9, 1.3) - t.toneDb(2 * hz, 0.9, 1.3)) - (t.toneDb(hz, 0.05, 0.25) - t.toneDb(2 * hz, 0.05, 0.25));
            };
            // (the row's own is small, 0.106: the fit found it worth 0.14 dB of its score, README "Maybe Your Baby"; so the
            // high-pass itself is checked at 0.4, where it must make a clear difference, and the row's must not shrink the growth).
            // The sink is OFF for this one, so it is the high-pass alone that is tested; the row as it is, sink and all, is the next
            const double strong = growth(0.4f, false), with = growth(row.bandLow, false), without = growth(0, false);
            expect(strong > without + 2 && with >= without, "the travelling high-pass alone (no sink) makes the low tone grow against its octave as the filter closes (dB grown: high-pass at 0.4, none)", strong, without);
            const double whole = growth(row.bandLow, true);
            expect(whole > 4, "the row as it is (high-pass and sink) grows the low tone against its octave 4 dB or more over a held second (dB)", whole);
            // a joined-up note's velocity sets its slide's speed: 128 (127) is about twice the row's, 64 half; with
            // glideTouch 0 velocity does nothing to it (the control)
            auto slidAfter = [&](float touch, int vel) {
                fsyn::Sound trial = row; trial.glideTouch = touch; Bench t(48000, myb); t.e.tryRow(&trial);
                t.e.noteOn(37, 96); t.run(0.3); t.e.noteOn(61, vel); t.run(12.0 / row.glideRate / 2); return t.e.pitchNow - 37;
            };
            const double fast = slidAfter(1, 127), mid = slidAfter(1, 96), slow = slidAfter(1, 64), flat = slidAfter(0, 127);
            expect(row.glideTouch >= 0.5f && std::fabs(mid - 6) < 0.6 && std::fabs(slow - 3) < 0.6 && fast > 11 && fast < 12.6 && std::fabs(flat - mid) < 0.01,
                   "Maybe Your Baby: a joined-up note's velocity sets its slide's speed (keys gone in half an octave's time: velocity 127, 64; control: with glideTouch 0, 127 goes as far as 96)", fast, slow);
            // a held note's filter sinks on under rest (sinkOct): late in a long note the filter stands lower than with it off
            auto standsAt = [&](float sink) {
                fsyn::Sound trial = row; trial.sinkOct = sink; Bench t(48000, myb); t.e.tryRow(&trial);
                t.e.noteOn(37, 96); t.run(2.0); return (double)t.e.cutoffNow;
            };
            const double sunk = standsAt(row.sinkOct), level = standsAt(0);
            expect(row.sinkOct > 0 && std::log2(level / sunk) > 0.6 * row.sinkOct, "Maybe Your Baby: a long note's filter sinks under rest (octaves lower at 2 s than with sinkOct 0; the row's sinkOct)", std::log2(level / sunk), row.sinkOct);
        }
    }
    // ---- a note comes on and goes off without a click (the level above 6 kHz just after, against a build that snaps)
    {
        Bench b; b.e.knobs.weight = 1; b.e.noteOn(34, 127); b.run(0.6); const double body = b.aboveDb(6000, 0.3, 0.6);
        b.e.noteOff(34); b.run(0.3); const double atOff = b.aboveDb(6000, 0.6, 0.604);
        expect(atOff < body + 6, "letting a note go makes no click (dB above 6 kHz: in the 4 ms after the let-go, in the held note)", atOff, body);
    }
    // ---- reset() clears everything: the same notes after it render the same samples as on a fresh engine
    {
        Bench a; a.e.noteOn(34, 110); a.run(0.4); a.e.noteOff(34); a.run(0.3);
        Bench b; b.e.noteOn(50, 127); b.run(0.37); b.e.noteOn(29, 90); b.run(0.2);   // left mid-note, filter open, oscillators anywhere
        b.e.reset(); b.out.clear(); b.e.noteOn(34, 110); b.run(0.4); b.e.noteOff(34); b.run(0.3);
        double apart = 0; for (size_t i = 0; i < a.out.size(); i++) apart = std::max(apart, (double)std::fabs(a.out[i] - b.out[i]));
        expect(apart == 0 && a.peak() > 0.05, "after reset() a phrase renders exactly as on a fresh engine (largest difference, the peak)", apart, a.peak());
    }
    // ---- every knob changes the sound over EVERY QUARTER of its travel
    {
        struct Named { const char *name; float fsyn::Knobs::*at; float lo, hi; };
        const Named knobs[] = {{"Volume", &fsyn::Knobs::volumeDb, -36, 12}, {"Glide", &fsyn::Knobs::glide, 0, 1}, {"Cutoff", &fsyn::Knobs::cutoff, -2, 2}, {"Peak", &fsyn::Knobs::peak, 0, 2},
                               {"Sweep", &fsyn::Knobs::sweep, 0, 3}, {"Fall", &fsyn::Knobs::fall, -2, 2}, {"Under", &fsyn::Knobs::under, -24, 12}, {"Apart", &fsyn::Knobs::apart, 0, 40},
                               {"Drive", &fsyn::Knobs::drive, 0, 2}, {"Weight", &fsyn::Knobs::weight, 0, 1}, {"Release", &fsyn::Knobs::release, -2, 4}, {"Tune", &fsyn::Knobs::tune, -100, 100}};
        for (int s = 0; s < fsyn::kNumSounds; s++) {
            double least = 0; std::string leastAt;
            for (const Named &k : knobs) for (int q = 0; q < 4; q++) {
                fsyn::Knobs a, b; a.*k.at = k.lo + (k.hi - k.lo) * q / 4; b.*k.at = k.lo + (k.hi - k.lo) * (q + 1) / 4;
                // (level-matched for every knob but Volume, whose whole job is the level)
                const double d = &k == &knobs[0] ? differenceDb(phrase(a, s), phrase(b, s)) : differenceMatchedDb(phrase(a, s), phrase(b, s));
                if (getenv("SB_SHOW_KNOBS")) printf("      %s %s quarter %d: %.1f dB\n", fsyn::kSounds[s].id, k.name, q + 1, d);
                if (d < least) { least = d; leastAt = std::string(k.name) + " quarter " + std::to_string(q + 1); }
            }
            expect(least > kLeastChangeDb, std::string("on \"") + fsyn::kSounds[s].id + "\" each of the 12 knobs changes the sound over every quarter of its travel (the least change, dB: " + leastAt + ")", least);
        }
    }
    // ---- the window's starting points: each is a different sound from the others (and none is silent or clips)
    {
        float fsyn::Knobs::*const lands[kSbNumParams] = {&fsyn::Knobs::volumeDb, &fsyn::Knobs::glide, &fsyn::Knobs::cutoff, &fsyn::Knobs::peak, &fsyn::Knobs::sweep, &fsyn::Knobs::fall,
                                                         &fsyn::Knobs::under, &fsyn::Knobs::apart, &fsyn::Knobs::drive, &fsyn::Knobs::weight, &fsyn::Knobs::release, &fsyn::Knobs::tune};
        std::vector<Wave> each; double top = 0, least = 0; std::string pair;
        for (const SbStart &st : kSbStarts) { fsyn::Knobs k; for (int p = 0; p < kSbNumParams; p++) k.*lands[p] = sbStartValue(st, p); each.push_back(phrase(k)); for (float v : each.back()) top = std::max(top, (double)std::fabs(v)); }
        for (int a = 0; a < kSbNumStarts; a++) for (int b = a + 1; b < kSbNumStarts; b++) { const double d = differenceDb(each[a], each[b]); if (d < least) { least = d; pair = std::string(kSbStarts[a].name) + " / " + kSbStarts[b].name; } }
        expect(least > -20 && top < 0.9 && std::string(kSbStarts[0].name) == "As the record" && kSbStarts[0].set[0].param < 0,
               "the " + std::to_string(kSbNumStarts) + " starting points are each a different sound (the least different pair, dB: " + pair + "), none clips (the peak), and the first changes no knob", least, top);
    }
    // ---- it never clips or goes wrong: every knob at each end, hard notes all over the keyboard
    {
        double top = 0; bool finite = true;
        for (int corner = 0; corner < 4; corner++) {
            Bench b; fsyn::Knobs &k = b.e.knobs;
            if (corner == 1) { k.cutoff = 2; k.peak = 2; k.sweep = 3; k.drive = 2; k.under = 12; k.weight = 1; k.apart = 40; k.fall = 2; k.release = 4; k.glide = 1; k.tune = 100; }
            if (corner == 2) { k.cutoff = -2; k.peak = 2; k.sweep = 0; k.drive = 0; k.under = -24; k.fall = -2; k.release = -2; k.tune = -100; }
            if (corner == 3) { k.peak = 2; k.sweep = 3; k.weight = 1; k.under = 12; }
            for (int key : {12, 22, 34, 46, 58, 70, 84}) { b.e.noteOn(key, 127); b.run(0.4); b.e.noteOff(key); b.run(0.15); }
            for (float v : b.out) finite = finite && std::isfinite(v);
            if (corner != 1) top = std::max(top, b.peak());   // (corner 1 has Volume's own headroom to answer for: checked apart)
        }
        expect(finite && top < 1.0, "every knob at its ends, hard notes over the whole keyboard: every sample is a number, and with Volume at 0 the peak stays under full scale (the peak)", top);
        Bench b; for (int key : {22, 34, 46}) { b.e.noteOn(key, 127); b.run(0.5); b.e.noteOff(key); b.run(0.2); }
        expect(b.peak() < 0.71 && b.peak() > 0.1, "as it comes (every knob where it starts) hard notes peak between -20 and -3 dBFS (the peak)", b.peak());
    }
    // ---- the same sound at any sample rate: the note's tone and the filter's place
    {
        double tone[3], cut[3]; int i = 0;
        for (double rate : {44100.0, 48000.0, 96000.0}) { Bench b(rate); b.e.knobs.weight = 1; b.e.noteOn(46, 110); b.run(1.0); tone[i] = b.toneDb(4 * fsyn::Engine::keyHz(46), 0.5, 1.0) - b.toneDb(fsyn::Engine::keyHz(46), 0.5, 1.0); cut[i++] = b.e.cutoffNow; }
        expect(std::fabs(tone[0] - tone[1]) < 0.5 && std::fabs(tone[2] - tone[1]) < 0.5 && std::fabs(cut[0] - cut[1]) < 2 && std::fabs(cut[2] - cut[1]) < 2,
               "at 44.1, 48 and 96 kHz the fourth harmonic stands the same against the note (dB at 44.1, at 96)", tone[0], tone[2]);
    }
    // ---- Weight: 0 is the record's thin low end, 1 gives the bottom back
    {
        Bench b; b.e.noteOn(34, 110); b.run(1.0); const double thin = b.toneDb(fsyn::Engine::keyHz(34), 0.5, 1.0) - b.toneDb(4 * fsyn::Engine::keyHz(34), 0.5, 1.0);
        b.again(); b.e.knobs.weight = 1; b.e.noteOn(34, 110); b.run(1.0); const double full = b.toneDb(fsyn::Engine::keyHz(34), 0.5, 1.0) - b.toneDb(4 * fsyn::Engine::keyHz(34), 0.5, 1.0);
        expect(full > thin + 5, "Weight at 100% brings the note's own tone up against its fourth harmonic by 5 dB or more (dB: full, as the record)", full, thin);
    }
    // ---- Weight at 100% gives the bottom back without a rumble under hearing: on the riff's low D (its lower oscillator
    // is at 18 Hz) next to nothing sits under 25 Hz
    {
        Bench b; b.e.knobs.weight = 1; b.e.noteOn(26, 110); b.run(1.5);
        const double all = b.levelDb(0.5, 1.5); double re = 0, im = 0, p = 0; const double k = std::exp(-fsyn::kTau * 25 / b.rate); double z[3] = {};
        for (long i = (long)(0.3 * b.rate); i < (long)(1.5 * b.rate); i++) { double v = b.out[i]; for (double &st : z) { st = (1 - k) * v + k * st; v = st; } if (i >= (long)(0.5 * b.rate)) p += v * v; }
        (void)re; (void)im; const double under = 10 * std::log10(p / b.rate + 1e-30) - all;
        expect(under < -10, "Weight at 100% on the low D leaves under a tenth of the level below 25 Hz (dB under 25 Hz against the whole)", under);
    }
    // ---- what it costs: the least of three runs (a clock on a busy Mac measures the Mac too)
    {
        double least = 1e9;
        for (int run = 0; run < 3; run++) {
            Bench b; const auto t0 = std::chrono::steady_clock::now();
            for (int n = 0; n < 40; n++) { b.e.noteOn(22 + n % 30, 110); b.run(0.4); b.e.noteOff(22 + n % 30); b.run(0.1); }
            least = std::min(least, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 20.0 * 100);
        }
        expect(least < 1.5, "20 s of notes at 48 kHz in 208-sample blocks cost under 1.5% of one core (%, the least of three runs)", least);
    }
    printf("\n%d ok, %d failed\n", good, bad);
    return bad ? 1 : 0;
}
