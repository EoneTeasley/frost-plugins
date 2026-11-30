// FROST COMPRESSOR, the sound engine. One header, no Audio Unit code: the AU (au/CompAU.cpp), the offline checks
// (tools/comptest.cpp) and the main Frost synth all include this file and get the same sound.
//
// What it does, in the order the sound goes through it:
//   detector  the sidechain (another track) or the sound itself, through the SIDECHAIN LOW CUT, linked across channels
//   bands     BANDS off: one compressor on the whole sound. BANDS on: split into lows / mids / highs by two
//             Linkwitz-Riley 4th-order crossovers (the three add back to the input's exact level at every pitch),
//             each band its own detector and its own SQUEEZE amount
//   level     PEAK (CLEAN, PUNCH) or RMS (VOCAL, GLUE). RMS is scaled +3.01 dB so a steady sine reads its PEAK level
//             in every mode, and the threshold means the same thing whichever mode is picked
//   curve     threshold, ratio and a soft knee whose width is set by the mode (Giannoulis, Massberg & Reiss 2012)
//   timing    ATTACK and RELEASE are time constants (63% of the way in that time). Release first follows a
//             release-only peak tracker, attack then smooths only the rises, so a step is exactly one time constant
//             each way and a steady sine has almost no ripple (0.06 dB at 1 kHz, 120 ms release)
//   modes     CLEAN nothing else. VOCAL the release slows the longer it has been squeezing (an opto cell).
//             PUNCH a little odd-harmonic bite that grows with the squeeze (a FET). GLUE gentle wide knee, RMS
//   lookahead the sound is held back 5 ms so the squeeze is already on when a hit lands (latency 5 ms, reported)
//   makeup    MAKEUP knob, and AUTO GAIN: turns the squeezed sound back up by what was squeezed off, measured as the
//             loudness (1.5 s) of the untouched sound over the squeezed one, so louder never fools the ear
//   mix       MIX blends the squeezed sound with the untouched one (parallel compression)
//   output    OUTPUT knob, then CEILING: a soft limiter that never lets a sample past -0.1 dBFS
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "../../FrostSuite/kit/biquad.hpp"   // the suite's one Biquad (SUITE.md rule 1); this file's own copy is in attic/

namespace frostcomp {

enum Mode { kClean = 0, kVocal, kPunch, kGlue, kNumModes };
enum Target { k808 = 0, kKick, kVocalT, kGuitarBass, kDrums, kNumTargets };
static const char *const kModeNames[kNumModes] = {"CLEAN", "VOCAL", "PUNCH", "GLUE"};
static const char *const kTargetNames[kNumTargets] = {"808", "KICK", "VOCAL", "GUITAR/BASS", "DRUMS"};

constexpr double kLookaheadMs = 5.0;
constexpr double kCeilingDb = -0.1;
constexpr int kMaxCh = 2;

struct Settings {
    int mode = kClean;
    double threshold = -18;      // dBFS
    double ratio = 4;            // 1 .. 20
    double attack_ms = 10;       // 0.1 .. 200, time constant
    double release_ms = 120;     // 5 .. 3000, time constant
    double makeup_db = 0;        // -12 .. +24
    double mix = 1;              // 0 .. 1
    double output_db = 0;        // -24 .. +12
    bool autogain = false, ceiling = true, sidechain = false, lookahead = false;
    double sc_lowcut_hz = 0;     // 0 = off, else 20 .. 500
    bool bands = false;
    double split_lo = 150, split_hi = 2500;
    double amount[3] = {1, 1, 1};  // SQUEEZE per band, 0 .. 2 (1 = as set)
};

// What each mode adds beside the knobs.
struct ModeSpec { double knee_db; bool rms; double rms_ms; double opto; double bite; };
inline const ModeSpec &modeSpec(int m) {
    static const ModeSpec s[kNumModes] = {
        {4.0, false, 0.0, 0.0, 0.0},    // CLEAN
        {12.0, true, 20.0, 3.0, 0.0},   // VOCAL: release up to 4x slower after a long squeeze
        {2.0, false, 0.0, 0.0, 1.0},    // PUNCH
        {10.0, true, 8.0, 0.0, 0.0},    // GLUE
    };
    return s[std::clamp(m, 0, kNumModes - 1)];
}

// The static curve: how many dB a steady level x (dBFS) is pushed down.
inline double curveGR(double x, double T, double R, double W) {
    R = std::max(1.0, R);
    double o = x - T;
    if (2 * o < -W) return 0;
    if (W > 0 && 2 * std::fabs(o) <= W) { double a = o + W / 2; return -(1 / R - 1) * a * a / (2 * W); }
    return o - o / R;
}

// The one-knob HIT: what each "what is it on" choice sets at HIT 0..1. HIT 0 = ratio 1, nothing squeezed.
// Changes mode, threshold, ratio, attack, release, makeup (half the squeeze at a -6 dBFS hit; 0 when AUTO GAIN is on) and, for drums, mix.
inline Settings hitSettings(int target, double h, Settings s) {
    h = std::clamp(h, 0.0, 1.0);
    auto L = [h](double a, double b) { return a + (b - a) * h; };
    switch (std::clamp(target, 0, kNumTargets - 1)) {
    case k808:        s.mode = kClean; s.threshold = L(0, -28); s.ratio = L(1, 8); s.attack_ms = L(25, 8);  s.release_ms = L(150, 70); break;
    case kKick:       s.mode = kPunch; s.threshold = L(0, -26); s.ratio = L(1, 8); s.attack_ms = L(30, 12); s.release_ms = L(90, 45); break;
    case kVocalT:     s.mode = kVocal; s.threshold = L(0, -30); s.ratio = L(1, 6); s.attack_ms = L(15, 4);  s.release_ms = L(220, 120); break;
    case kGuitarBass: s.mode = kVocal; s.threshold = L(0, -30); s.ratio = L(1, 8); s.attack_ms = L(20, 6);  s.release_ms = L(250, 140); break;
    case kDrums:      s.mode = kGlue;  s.threshold = L(0, -24); s.ratio = L(1, 4); s.attack_ms = L(30, 10); s.release_ms = L(250, 120);
                      s.mix = L(1, 0.65); break;
    }
    s.makeup_db = std::round(0.5 * curveGR(-6, s.threshold, s.ratio, modeSpec(s.mode).knee_db) * 10) / 10;
    if (s.autogain) s.makeup_db = 0;   // AUTO GAIN already turns it back up: do not add a second boost
    return s;
}

// The filters are the kit's frost::Biquad (RBJ, transposed direct form II, double), with this plugin's own cutoff
// floor 5 Hz and ceiling 0.45 fs (kLo, kHiFrac). Moved 2026-11-22, bit-identical (FrostSuite/tests/biquad_parity.cpp).
constexpr double kLo = 5, kHiFrac = 0.45;

// Three bands that add back to the input: low = AP(f2)(LR4 LP f1), mid = LR4 LP f2 (LR4 HP f1), high = LR4 HP f2 (HP f1).
struct Splitter {
    frost::Biquad lp1[2], hp1[2], lp2[2], hp2[2], ap2;
    bool allpass = true;   // the checks turn it off to prove it is what keeps the sum flat
    void set(double f1, double f2, double fs) {
        const double q = M_SQRT1_2;
        for (int i = 0; i < 2; i++) { lp1[i].lowpass(f1, q, fs, kLo, kHiFrac); hp1[i].highpass(f1, q, fs, kLo, kHiFrac);
                                      lp2[i].lowpass(f2, q, fs, kLo, kHiFrac); hp2[i].highpass(f2, q, fs, kLo, kHiFrac); }
        ap2.allpass(f2, q, fs, kLo, kHiFrac);
    }
    void split(double x, double out[3]) {
        double l = lp1[1].run(lp1[0].run(x)), h = hp1[1].run(hp1[0].run(x));
        out[0] = allpass ? ap2.run(l) : l;
        out[1] = lp2[1].run(lp2[0].run(h));
        out[2] = hp2[1].run(hp2[0].run(h));
    }
    void clear() { for (int i = 0; i < 2; i++) { lp1[i].reset(); hp1[i].reset(); lp2[i].reset(); hp2[i].reset(); } ap2.reset(); }
};

// One band's detector: level -> curve -> timing. Works in dB of gain reduction (positive = pushed down).
struct Detector {
    double ms = 0;       // RMS mean square
    double rel = 0;      // release-only tracker
    double gr = 0;       // smoothed gain reduction, dB
    double held = 0;     // VOCAL: how long it has been squeezing, 0..1
    void clear() { ms = rel = gr = held = 0; }
    double step(double d, const Settings &s, const ModeSpec &m, double fs, double aA, double aR_base, double aMs) {
        double lvl;
        if (m.rms) { ms = aMs * ms + (1 - aMs) * d * d; lvl = 10 * std::log10(ms + 1e-30) + 3.0103; }
        else lvl = 20 * std::log10(std::fabs(d) + 1e-15);
        double target = curveGR(lvl, s.threshold, s.ratio, m.knee_db);
        double aR = aR_base;
        if (m.opto > 0) {
            double on = gr > 1.0 ? 1.0 : 0.0;   // rises over ~1 s of squeezing, falls over ~3 s
            double k = on > held ? 1.0 / fs : 1.0 / (3.0 * fs);
            held += (on - held) * k;
            double tr = s.release_ms * 0.001 * (1 + m.opto * std::clamp(held, 0.0, 1.0));
            aR = std::exp(-1.0 / (tr * fs));
        }
        rel = std::max(target, aR * rel + (1 - aR) * target);
        gr = rel > gr ? aA * gr + (1 - aA) * rel : rel;
        return gr;
    }
};

// One column of the live picture: 100 a second.
struct Column { float inPeak, outPeak, gr, grBand[3]; };

class Compressor {
public:
    Settings s;
    std::vector<Column> columns;       // filled as it runs; the host takes them (takeColumns)
    double lastGR = 0, lastInDb = -120, lastOutDb = -120;   // for the number and the dot on the curve

    void prepare(double sampleRate, int maxCh = kMaxCh) {
        fs = sampleRate; nch = std::clamp(maxCh, 1, kMaxCh);
        la = (int)std::lround(kLookaheadMs * 0.001 * fs);
        for (int c = 0; c < kMaxCh; c++) { dly[c].assign(la + 1, 0.0); }
        colLen = std::max(1, (int)std::lround(fs / 100));
        columns.reserve(4096);
        configure(true);
        clear();
    }
    void clear() {
        for (auto &d : det) d.clear();
        for (auto &sp : mainSplit) sp.clear();
        for (auto &sp : scSplit) sp.clear();
        for (auto &f : scCut) for (auto &b : f) b.reset();
        for (int c = 0; c < kMaxCh; c++) std::fill(dly[c].begin(), dly[c].end(), 0.0);
        dpos = 0; msIn = msWet = 1e-12; autoDb = 0; autoHave = false;
        gMakeup = dbToLin(s.makeup_db); gOut = dbToLin(s.output_db); gMix = s.mix; gAuto = 1;
        colN = 0; col = {0, 0, 0, {0, 0, 0}};
    }
    int latencySamples() const { return s.lookahead ? la : 0; }

    // in/out: nch channel pointers each. sc: the sidechain (scch channels, may be null). Works in place.
    void process(const float *const *in, float *const *out, int ch, const float *const *sc, int scch, int n) {
        configure(false);
        ch = std::clamp(ch, 1, kMaxCh);
        const ModeSpec &m = modeSpec(s.mode);
        const bool useSc = s.sidechain && sc && scch > 0;
        const int L = s.lookahead ? la : 0;
        const double sm = 1 - std::exp(-1.0 / (0.02 * fs));   // 20 ms knob glide
        const double tMakeup = dbToLin(s.makeup_db), tOut = dbToLin(s.output_db), tMix = std::clamp(s.mix, 0.0, 1.0);
        const double ceil = dbToLin(kCeilingDb), knee = ceil * dbToLin(-1.5);
        const int nb = s.bands ? 3 : 1;
        for (int i = 0; i < n; i++) {
            // the detector's signal, split like the sound when BANDS is on, linked across channels (largest wins)
            double dband[3] = {0, 0, 0};
            const int dch = useSc ? std::min(scch, kMaxCh) : ch;
            for (int c = 0; c < dch; c++) {
                double x = useSc ? sc[c][i] : in[c][i];
                if (s.sc_lowcut_hz > 0) x = scCut[c][1].run(scCut[c][0].run(x));
                if (nb == 3) {
                    double b[3]; scSplit[c].split(x, b);
                    for (int k = 0; k < 3; k++) dband[k] = std::max(dband[k], std::fabs(b[k]));
                } else dband[0] = std::max(dband[0], std::fabs(x));
            }
            double grb[3] = {0, 0, 0}, g[3];
            for (int k = 0; k < nb; k++) {
                grb[k] = det[k].step(dband[k], s, m, fs, aA, aR, aMs) * (nb == 3 ? s.amount[k] : 1.0);
                g[k] = dbToLin(-grb[k]);
            }
            gMakeup += (tMakeup - gMakeup) * sm; gOut += (tOut - gOut) * sm; gMix += (tMix - gMix) * sm;
            double peakIn = 0, peakOut = 0, sqIn = 0, sqWet = 0;
            double grAll = nb == 3 ? std::max({grb[0], grb[1], grb[2]}) : grb[0];
            for (int c = 0; c < ch; c++) {
                double x = in[c][i];
                // the sound goes through the lookahead delay; the detector above heard it L samples early
                double dry = x;
                dly[c][dpos] = x;   // always written, so switching LOOKAHEAD on plays the last 5 ms, not old sound
                if (L > 0) { int r = dpos - L; if (r < 0) r += (int)dly[c].size(); dry = dly[c][r]; }
                double wet;
                if (nb == 3) { double b[3]; mainSplit[c].split(dry, b); wet = b[0] * g[0] + b[1] * g[1] + b[2] * g[2]; }
                else wet = dry * g[0];
                if (m.bite > 0) {   // PUNCH: a little odd-harmonic bite that grows with the squeeze
                    double k = 0.045 * std::min(grAll, 15.0);   // none at all while nothing is squeezed
                    if (k > 1e-9) wet = std::tanh(k * wet) / k;
                }
                sqIn += dry * dry; sqWet += wet * wet;
                wet *= gMakeup * (s.autogain ? gAuto : 1.0);
                double y = (gMix * wet + (1 - gMix) * dry) * gOut;
                if (s.ceiling) { double a = std::fabs(y); if (a > knee) y = std::copysign(knee + (ceil - knee) * std::tanh((a - knee) / (ceil - knee)), y); }
                out[c][i] = (float)y;
                peakIn = std::max(peakIn, std::fabs(dry)); peakOut = std::max(peakOut, std::fabs(y));
            }
            dpos = (dpos + 1) % (int)dly[0].size();
            // AUTO GAIN: loudness of the untouched sound over the squeezed one, 1.5 s, held through silence
            msIn = aAuto * msIn + (1 - aAuto) * sqIn / ch; msWet = aAuto * msWet + (1 - aAuto) * sqWet / ch;
            if (msIn > 1e-7) { autoDb = std::clamp(10 * std::log10(msIn / std::max(msWet, 1e-12)), -6.0, 30.0); autoHave = true; }
            gAuto += ((autoHave ? dbToLin(autoDb) : 1.0) - gAuto) * (1 - aAuto);
            // the live picture
            col.inPeak = std::max(col.inPeak, (float)peakIn); col.outPeak = std::max(col.outPeak, (float)peakOut);
            col.gr = std::max(col.gr, (float)grAll);
            for (int k = 0; k < 3; k++) col.grBand[k] = std::max(col.grBand[k], (float)(nb == 3 ? grb[k] : 0));
            if (++colN >= colLen) { if (columns.size() < 4096) columns.push_back(col); colN = 0; col = {0, 0, 0, {0, 0, 0}}; }
            lastGR = grAll;
            lastInDb = 20 * std::log10(peakIn + 1e-15); lastOutDb = 20 * std::log10(peakOut + 1e-15);
        }
    }
    double autoGainDb() const { return autoDb; }
    Splitter mainSplit[kMaxCh], scSplit[kMaxCh];   // public so the checks can switch the allpass off

private:
    static double dbToLin(double d) { return std::pow(10.0, d / 20); }
    void configure(bool force) {
        if (force || s.attack_ms != cAtt || s.release_ms != cRel || s.mode != cMode) {
            cAtt = s.attack_ms; cRel = s.release_ms; cMode = s.mode;
            aA = std::exp(-1.0 / (std::max(0.01, s.attack_ms) * 0.001 * fs));
            aR = std::exp(-1.0 / (std::max(1.0, s.release_ms) * 0.001 * fs));
            const ModeSpec &m = modeSpec(s.mode);
            aMs = m.rms ? std::exp(-1.0 / (m.rms_ms * 0.001 * fs)) : 0;
            aAuto = std::exp(-1.0 / (1.5 * fs));
        }
        if (force || s.split_lo != cLo || s.split_hi != cHi) {
            cLo = s.split_lo; cHi = s.split_hi;
            double f1 = std::clamp(s.split_lo, 30.0, 1000.0), f2 = std::clamp(s.split_hi, f1 * 2, 12000.0);
            for (auto &sp : mainSplit) sp.set(f1, f2, fs);
            for (auto &sp : scSplit) sp.set(f1, f2, fs);
        }
        if (force || s.sc_lowcut_hz != cCut) {
            cCut = s.sc_lowcut_hz;
            for (auto &f : scCut) { f[0].highpass(std::max(20.0, cCut), 0.5412, fs, kLo, kHiFrac); f[1].highpass(std::max(20.0, cCut), 1.3066, fs, kLo, kHiFrac); }  // 4th-order Butterworth
        }
    }
    double fs = 48000; int nch = 2, la = 240;
    double aA = 0, aR = 0, aMs = 0, aAuto = 0;
    double cAtt = -1, cRel = -1, cLo = -1, cHi = -1, cCut = -1; int cMode = -1;
    Detector det[3];
    frost::Biquad scCut[kMaxCh][2];
    std::vector<double> dly[kMaxCh]; int dpos = 0;
    double msIn = 1e-12, msWet = 1e-12, autoDb = 0, gAuto = 1; bool autoHave = false;
    double gMakeup = 1, gOut = 1, gMix = 1;
    int colLen = 480, colN = 0; Column col{};
};

} // namespace frostcomp
