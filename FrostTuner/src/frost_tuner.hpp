// FROST TUNER's pitch finder: header-only C++17, namespace frosttune, no Audio Unit or Apple code, so the main Frost
// synth (or any other Frost plugin) can include it.
//
// The audio thread only low-passes the sound and writes it into a ring (push). A reader (the window's timer, ~30 times a
// second) asks for a reading (analyse): YIN on a copy decimated to ~11-12 kHz finds the period roughly, then the same
// difference function at the full rate, around that period, with a parabola through the three best lags, pins it to
// a fraction of a sample. Low enough for a 5-string bass's B0 (30.9 Hz), high enough for a banjo's or a guitar's
// highest open string with room to spare (to ~1.2 kHz).
//
// Instruments: each one is its strings' notes. Strings are matched by NOTE NAME, not octave, so a bajo sexto's octave
// pairs (and the sources that disagree about which octave its courses sit in) cannot fool it: every string of an
// all-fourths bajo is a different note.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include "../../FrostSuite/kit/biquad.hpp"   // frost::BiquadDF1F: the suite's one biquad (SUITE.md rule 1)

namespace frosttune {

constexpr float kMinHz = 28.f, kMaxHz = 1250.f;

struct Reading {
    bool pitched = false;   // a steady note was heard
    float hz = 0;           // its frequency
    float clarity = 0;      // 1 = a pure tone, 0 = noise
    float rmsDb = -120;     // how loud the window was
};

// The low-pass: two frost::BiquadDF1F (FrostSuite/kit/biquad.hpp), 2nd-order Butterworth (q = 1/sqrt 2), direct form I
// in float with the |y| < 1e-30 flush. Bit-identical to the Biquad this file carried until 2026-11-22, whose lowpass()
// also cleared the state (hence the reset() after each design; FrostSuite/tests/biquad_parity.cpp case 4; the old
// struct is in attic/frosttune-biquad-before-kit.hpp).

class Analyser {
public:
    static constexpr int kRing = 1 << 16;   // 1.36 s at 48 kHz, 0.34 s at 192 kHz

    void prepare(double sampleRate) {
        rate = sampleRate;
        dec = std::max(1, (int)std::lround(sampleRate / 11025.0));
        dr = rate / dec;
        maxLagD = (int)std::ceil(dr / kMinHz) + 2;
        minLagD = std::max(2, (int)std::floor(dr / kMaxHz));
        winD = maxLagD + 64;                       // the integration window: at least one period of the lowest note
        needFull = (winD + maxLagD + 4) * dec;
        lp1.lowpass(std::min(2400.0, rate * 0.2), M_SQRT1_2, rate); lp1.reset(); lp2.lowpass(std::min(2400.0, rate * 0.2), M_SQRT1_2, rate); lp2.reset();
        ring.assign(kRing, 0.f); w.store(0); lastW = 0; stale = 0;
        work.assign(needFull, 0.f); xd.assign(needFull / dec + 1, 0.f); d.assign(maxLagD + 2, 0.f);
    }
    void clear() { std::fill(ring.begin(), ring.end(), 0.f); lp1.reset(); lp2.reset(); }

    // audio thread: one or two channels (summed to mono)
    void push(const float *a, const float *b, int n) {
        uint64_t p = w.load(std::memory_order_relaxed);
        for (int i = 0; i < n; i++) {
            float x = b ? 0.5f * (a[i] + b[i]) : a[i];
            ring[(p + i) & (kRing - 1)] = lp2.run(lp1.run(x));
        }
        w.store(p + n, std::memory_order_release);
    }

    // reader thread (one at a time): the newest window's pitch
    Reading analyse() {
        Reading r;
        if (ring.empty()) return r;
        uint64_t p = w.load(std::memory_order_acquire);
        if (p == lastW) { if (++stale > 8) return r; } else { stale = 0; lastW = p; }   // the host stopped sending sound
        if (p < (uint64_t)needFull) return r;
        for (int i = 0; i < needFull; i++) work[i] = ring[(p - needFull + i) & (kRing - 1)];
        // loudness of the newest part (what the player hears now)
        double e = 0; int nE = std::min(needFull, (int)(rate * 0.05));
        for (int i = needFull - nE; i < needFull; i++) e += (double)work[i] * work[i];
        r.rmsDb = (float)(10 * std::log10(e / nE + 1e-24));
        if (r.rmsDb < -62) return r;
        // decimate (the low-pass already took out everything above ~2.4 kHz)
        int nD = needFull / dec;
        for (int i = 0; i < nD; i++) xd[i] = work[i * dec];
        // YIN: difference function and its cumulative-mean-normalised form, on the decimated copy
        const float *x = xd.data() + (nD - winD - maxLagD);
        for (int tau = 1; tau <= maxLagD; tau++) {
            double s = 0;
            for (int j = 0; j < winD; j++) { float t = x[j] - x[j + tau]; s += t * t; }
            d[tau] = (float)s;
        }
        d[0] = 1; double run = 0;
        for (int tau = 1; tau <= maxLagD; tau++) { run += d[tau]; d[tau] = run > 0 ? (float)(d[tau] * tau / run) : 1.f; }
        int best = -1;
        for (int tau = minLagD; tau < maxLagD; tau++)
            if (d[tau] < 0.15f) { while (tau + 1 < maxLagD && d[tau + 1] < d[tau]) tau++; best = tau; break; }
        if (best < 0) {   // nothing under the threshold: the deepest dip, if it is deep enough
            float m = 1e9f;
            for (int tau = minLagD; tau < maxLagD; tau++) if (d[tau] < m) { m = d[tau]; best = tau; }
            if (m > 0.35f) best = -1;
        }
        if (best < 0) return r;
        r.clarity = std::clamp(1.f - d[best], 0.f, 1.f);
        // refine at the full rate around best*dec: raw difference over the same span of time
        int winF = winD * dec, lo = std::max(2, best * dec - dec - 2), hi = best * dec + dec + 2;
        const float *xf = work.data() + (needFull - winF - hi - 1);
        int bt = lo; double bv = 1e300; std::vector<double> &df = dfull; df.assign(hi - lo + 3, 0.0);
        for (int tau = lo - 1; tau <= hi + 1; tau++) {
            double s = 0;
            for (int j = 0; j < winF; j++) { float t = xf[j] - xf[j + tau]; s += t * t; }
            df[tau - lo + 1] = s;
            if (tau >= lo && tau <= hi && s < bv) { bv = s; bt = tau; }
        }
        double y0 = df[bt - lo], y1 = df[bt - lo + 1], y2 = df[bt - lo + 2], den = y0 - 2 * y1 + y2;
        double frac = den > 0 ? 0.5 * (y0 - y2) / den : 0;
        frac = std::clamp(frac, -0.5, 0.5);
        double period = bt + frac;
        r.hz = (float)(rate / period);
        r.pitched = r.hz >= kMinHz && r.hz <= kMaxHz;
        return r;
    }

    double sampleRate() const { return rate; }

private:
    double rate = 48000, dr = 12000;
    int dec = 4, maxLagD = 430, minLagD = 9, winD = 494, needFull = 0;
    frost::BiquadDF1F lp1, lp2;
    std::vector<float> ring, work, xd, d;
    std::vector<double> dfull;
    std::atomic<uint64_t> w{0};
    uint64_t lastW = 0; int stale = 0;
};

// Holds a reading steady: the median of the last few, restarted when the note changes; holds the last note a moment
// after the sound stops so the player can read it.
class Tracker {
public:
    struct Out { bool pitched = false; bool held = false; float hz = 0; float clarity = 0; float rmsDb = -120; };
    Out update(const Reading &r, double now) {
        Out o; o.rmsDb = r.rmsDb;
        if (r.pitched) {
            float c = 1200.f * std::log2(r.hz / 440.f);
            if (n > 0 && std::fabs(c - median()) > 60.f) { if (++jump >= 2) { n = 0; jump = 0; } else return lastOut(now, r.rmsDb); }
            else jump = 0;
            hist[pos] = c; pos = (pos + 1) % kN; n = std::min(n + 1, kN);
            last = 440.f * std::exp2(median() / 1200.f); lastClarity = r.clarity; lastT = now;
            o.pitched = true; o.hz = last; o.clarity = r.clarity;
            return o;
        }
        return lastOut(now, r.rmsDb);
    }
private:
    Out lastOut(double now, float db) {
        Out o; o.rmsDb = db;
        if (last > 0 && now - lastT < 1.2) { o.held = true; o.hz = last; o.clarity = lastClarity; }
        else n = 0;
        return o;
    }
    float median() const {
        float t[kN]; std::copy(hist, hist + n, t); std::sort(t, t + n);
        return n % 2 ? t[n / 2] : 0.5f * (t[n / 2 - 1] + t[n / 2]);
    }
    static constexpr int kN = 5;
    float hist[kN] = {}; int pos = 0, n = 0, jump = 0;
    float last = 0, lastClarity = 0; double lastT = -10;
};

// ---------------------------------------------------------------- notes and instruments
static const char *kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

struct Note { int midi; float cents; };   // the nearest note and how far off it is, in cents (-50..+50)
inline Note nearest(float hz, float refA) {
    double m = 69 + 12 * std::log2(hz / refA);
    int n = (int)std::lround(m);
    return {n, (float)((m - n) * 100)};
}

struct Instrument {
    const char *name;
    int count;
    const char *label[8];   // what is lettered on each string, low to high
    int pc[8];              // each string's note (0 = C .. 11 = B)
};
//  pitch classes: C0 C#1 D2 D#3 E4 F5 F#6 G7 G#8 A9 A#10 B11
static const Instrument kInstruments[] = {
    {"CHROMATIC", 0, {}, {}},
    {"BAJO SEXTO", 6, {"6 E", "5 A", "4 D", "3 G", "2 C", "1 F"}, {4, 9, 2, 7, 0, 5}},
    {"BAJO QUINTO", 5, {"5 A", "4 D", "3 G", "2 C", "1 F"}, {9, 2, 7, 0, 5}},
    {"BAJO SEXTO SOLO", 6, {"6 E", "5 A", "4 D", "3 G", "2 B", "1 E"}, {4, 9, 2, 7, 11, 4}},
    {"BASS 4", 4, {"4 E", "3 A", "2 D", "1 G"}, {4, 9, 2, 7}},
    {"BASS 5", 5, {"5 B", "4 E", "3 A", "2 D", "1 G"}, {11, 4, 9, 2, 7}},
    {"BANJO", 5, {"5 g", "4 D", "3 G", "2 B", "1 D"}, {7, 2, 7, 11, 2}},
    {"GUITAR", 6, {"6 E", "5 A", "4 D", "3 G", "2 B", "1 E"}, {4, 9, 2, 7, 11, 4}},
    // added 2026-11-20 for Hard Rain (centred on A, minor), his ask: "i need the low one to be an A so i can play the
    // drone"; then "my low is already in A". No capo: 4th string A2 (his), 3rd E3, 2nd A3, 1st E4, 5th a4 -- A and E only.
    // New instruments go at the END: FL saves the number.
    {"BANJO LOW A", 5, {"5 a", "4 A", "3 E", "2 A", "1 E"}, {9, 9, 4, 9, 4}},
};
constexpr int kInstrumentCount = sizeof(kInstruments) / sizeof(kInstruments[0]);

// Which string a note belongs to and how far off it is (cents, signed, can be past +-50 when a string is far out).
// Strings are matched by note name: the nearest string note up or down within half an octave.
struct StringMatch { int pc = -1; float cents = 0; };
inline StringMatch matchString(const Instrument &ins, float hz, float refA) {
    StringMatch s;
    if (ins.count == 0) return s;
    double m = 69 + 12 * std::log2(hz / refA);           // midi, fractional
    double best = 1e9;
    for (int i = 0; i < ins.count; i++) {
        double diff = std::fmod(m - ins.pc[i], 12.0); if (diff < 0) diff += 12;
        if (diff >= 6) diff -= 12;                        // -6 .. +6 semitones
        if (std::fabs(diff) < std::fabs(best)) { best = diff; s.pc = ins.pc[i]; }
    }
    s.cents = (float)(best * 100);
    return s;
}

} // namespace frosttune
