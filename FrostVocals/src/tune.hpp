#pragma once
// FROST: TUNE -- snaps a sung voice onto the notes of a key (hard tune at Speed 0, gentle correction above it).
// Pedal shape (FrostSuite/kit/pedal.hpp), so it is its own FL plugin AND the TUNE block of Frost Vocals, one source.
//
// How it works, all in the time domain so it can run with almost no delay:
//   1. Detector: the voice, low-passed and thinned to ~12 kHz, goes through a YIN difference function every 4 ms
//      (first clear dip = one period of the voice), refined over several periods so the reading is good to ~1 cent.
//   2. Note: the nearest note of the chosen key and scale, with a little stickiness so it does not flutter between two.
//   3. Shifter: the voice is read back out of a short delay line a little faster or slower than it went in. When the
//      read point drifts a whole period of the voice away, it hops back by exactly one period under a short crossfade,
//      so the hop lands on the same point of the next wave and is not heard.
//   LIVE on : the read point sits ~1.5 ms behind the mic (nothing to wait for). The detector's reading is ~15 ms old,
//             so fast vibrato is flattened a little less exactly.
//   LIVE off: the read point sits ~24 ms behind, level with the middle of the detector's window, so each moment of
//             the voice is corrected by its own reading. latency() reports it and FL lines the track up.
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <vector>

namespace vocaltune {

inline constexpr const char *kKeys[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
inline constexpr const char *kScales[] = {"Every note", "Major", "Minor", "Major five-note", "Minor five-note", "Blues",
                                          "Dorian", "Mixolydian", "Harmonic minor"};
// each scale as a 12-bit mask from its root (bit 0 = the root)
inline constexpr unsigned kScaleMask[] = {0xFFF, 0xAB5, 0x5AD, 0x295, 0x4A9, 0x4E9, 0x6AD, 0x6B5, 0x9AD};
inline constexpr const char *kRanges[] = {"Low voice", "Middle", "High voice"};
inline constexpr double kRangeLo[] = {55, 75, 140}, kRangeHi[] = {360, 620, 1100};

enum { kKey, kScale, kSpeed, kAmount, kStick, kTranspose, kReference, kRange, kLive, kNumParams };

inline constexpr frost::Param kParams[] = {
    {"Key", 0, 11, 0, frost::Unit::Indexed, kKeys},
    {"Scale", 0, 8, 0, frost::Unit::Indexed, kScales},
    {"Speed", 0, 400, 0, frost::Unit::Milliseconds},      // 0 = hard tune: the note is hit at once
    {"Amount", 0, 100, 100, frost::Unit::Percent},
    {"Stick", 0, 100, 40, frost::Unit::Percent},          // how hard it holds a note before moving to the next
    {"Transpose", -12, 12, 0, frost::Unit::Generic},      // semitones, after the snap
    {"Reference", -50, 50, 0, frost::Unit::Generic},      // cents off A 440, for a song that is not at concert pitch
    {"Range", 0, 2, 1, frost::Unit::Indexed, kRanges},
    {"Live", 0, 1, 0, frost::Unit::Switch},
};
inline constexpr frost::PedalInfo kInfo = {"Tune", "FTne", "Tune", kParams, std::size(kParams), frost::Io::Stereo};

// ------------------------------------------------------------------------------------------------ the detector
struct Reading { double hz = 0; bool voiced = false; double clarity = 0; };

class Detector {
public:
    void prepare(double rate) {
        sr = rate; dec = std::max(1, (int)std::lround(sr / 12000.0)); fs = sr / dec;
        for (auto &f : lp) f.lowpass(0.36 * fs, 0.70710678, sr);
        lp[0].lowpass(0.36 * fs, 0.5412, sr); lp[1].lowpass(0.36 * fs, 1.3066, sr);     // 4th-order Butterworth
        hp.highpass(45, 0.70710678, sr);
        hop = std::max(8, (int)std::lround(fs * 0.004));
        buf.assign(kN, 0.f); lin.assign(kMaxW + kMaxTau + 8, 0.f); d.assign(kMaxTau + 4, 0.0);
        setRange(1); reset();
    }
    void reset() {
        std::fill(buf.begin(), buf.end(), 0.f); pos = 0; phase = 0; sinceHop = 0; last = Reading(); lastTau = 0;
        for (auto &f : lp) f.reset(); hp.reset();
    }
    void setRange(int r) {
        r = std::clamp(r, 0, 2);
        tauMin = std::max(4, (int)std::floor(fs / kRangeHi[r])); tauMax = std::min(kMaxTau - 3, (int)std::ceil(fs / kRangeLo[r]));
        W = std::min(kMaxW, (int)std::lround(tauMax * 1.15));
    }
    // seconds from "now" back to the middle of the stretch of voice a reading describes (the decimation filter's
    // delay is ~0.4 ms and ignored)
    double lag() const { return 0.5 * (W + tauMax) / fs; }
    double hopSeconds() const { return hop / fs; }
    // feed one sample; true when a new reading is ready in `last`
    bool push(float x) {
        double y = lp[1].run(lp[0].run(hp.run(x)));
        if (++phase < dec) return false;
        phase = 0; buf[pos] = (float)y; pos = (pos + 1) & (kN - 1);
        if (++sinceHop < hop) return false;
        sinceHop = 0; analyse(); return true;
    }
    Reading last;

private:
    static constexpr int kN = 2048, kMaxTau = 240, kMaxW = 300;
    void analyse() {
        const int n = W + tauMax + 2;
        for (int i = 0; i < n; i++) lin[i] = buf[(pos - n + i) & (kN - 1)];
        const float *x = lin.data();
        double e = 0; for (int j = 0; j < W; j++) e += (double)x[j] * x[j];
        if (e / W < 1e-7) { last = Reading(); lastTau = 0; return; }                    // quieter than -70 dB: no voice
        // YIN: d(tau) = sum (x[j] - x[j+tau])^2, then the running-mean normalisation
        double run = 0; d[0] = 1;
        for (int tau = 1; tau <= tauMax + 1; tau++) {
            float s = 0; const float *a = x, *b = x + tau;
            for (int j = 0; j < W; j++) { float v = a[j] - b[j]; s += v * v; }
            run += s; d[tau] = run > 0 ? s * tau / run : 1;
        }
        auto localMin = [&](int t) { while (t + 1 <= tauMax && d[t + 1] < d[t]) t++; return t; };
        int best = -1;
        // the note it was on a moment ago, if it is still a clear dip (stops octave slips mid-note)
        if (lastTau > 0) {
            int a = std::max(tauMin, (int)std::floor(lastTau * 0.94)), b = std::min(tauMax, (int)std::ceil(lastTau * 1.06)), m = a;
            for (int t = a; t <= b; t++) if (d[t] < d[m]) m = t;
            if (d[m] < 0.18 && m > a && m < b) best = m;
        }
        if (best < 0) for (int t = tauMin; t <= tauMax; t++) if (d[t] < 0.12) { best = localMin(t); break; }
        if (best < 0) { int m = tauMin; for (int t = tauMin; t <= tauMax; t++) if (d[t] < d[m]) m = t; if (d[m] < 0.30) best = m; }
        if (best < 0 || best <= tauMin || best >= tauMax) { last = Reading(); lastTau = 0; return; }
        double tau = parabola(best), clarity = 1 - d[best];
        // refine over several periods: the dip near k * tau is k times as sharp a ruler
        int k = (int)std::floor((tauMax - 2) / tau);
        if (k >= 2) {
            int c = (int)std::lround(k * tau), a = std::max(tauMin + 1, c - 2), b = std::min(tauMax - 1, c + 2), m = a;
            for (int t = a; t <= b; t++) if (d[t] < d[m]) m = t;
            if (m > a - 1 && m < b + 1 && d[m] < 0.25 && m > tauMin && m < tauMax) {
                double tk = parabola(m) / k;
                if (std::fabs(tk - tau) < 0.03 * tau) tau = tk;
            }
        }
        lastTau = tau; last.hz = fs / tau; last.voiced = true; last.clarity = clarity;
    }
    double parabola(int t) const {
        double a = d[t - 1], b = d[t], c = d[t + 1], den = a - 2 * b + c;
        return den > 1e-12 ? t + 0.5 * (a - c) / den : (double)t;
    }
    double sr = 48000, fs = 12000, lastTau = 0; int dec = 4, hop = 48, pos = 0, phase = 0, sinceHop = 0, tauMin = 20, tauMax = 160, W = 184;
    frost::Biquad lp[2], hp; std::vector<float> buf, lin; std::vector<double> d;
};

// ------------------------------------------------------------------------------------------------ the note
// nearest allowed note to a pitch (in semitones, MIDI numbering), holding the note it is on unless another is nearer
// by more than `stick` semitones
inline int snapNote(double midi, unsigned mask12, int key, int current, bool haveCurrent, double stick) {
    int base = (int)std::floor(midi), best = 0; double bd = 1e9;
    for (int n = base - 6; n <= base + 7; n++) {
        if (!((mask12 >> (((n - key) % 12 + 12) % 12)) & 1)) continue;
        double dist = std::fabs(midi - n); if (dist < bd) { bd = dist; best = n; }
    }
    if (haveCurrent && best != current && ((mask12 >> (((current - key) % 12 + 12) % 12)) & 1) && std::fabs(midi - current) < bd + stick) return current;
    return best;
}

// ------------------------------------------------------------------------------------------------ the engine
class Engine {
public:
    void prepare(double sampleRate, int /*maxBlock*/) {
        sr = sampleRate; det.prepare(sr);
        for (auto &b : line) b.assign(kLine, 0.f);
        reset();
    }
    void reset() {
        det.reset(); det.setRange(range);
        for (auto &b : line) std::fill(b.begin(), b.end(), 0.f);
        w = 0; fading = false; fade = 0; corr = 0; note = 0; haveNote = false; heldFor = 0; clock = 0; nFrames = 0; head = 0;
        period = sr * 0.008; applyMode(); delay = dmin + 0.5 * period; lastRatio = 1; lastMidi = 0; lastOut = 0; lastVoiced = false;
    }
    void set(int id, float v) {
        switch (id) {
            case kKey: key = std::clamp((int)std::lround(v), 0, 11); break;
            case kScale: scale = std::clamp((int)std::lround(v), 0, 8); break;
            case kSpeed: speedMs = std::clamp((double)v, 0.0, 400.0); break;
            case kAmount: amount = std::clamp(v * 0.01, 0.0, 1.0); break;
            case kStick: stick = std::clamp(v * 0.01, 0.0, 1.0) * 0.45; break;
            case kTranspose: transpose = std::clamp((int)std::lround(v), -12, 12); break;
            case kReference: refCents = std::clamp((double)v, -50.0, 50.0); break;
            case kRange: { int r = std::clamp((int)std::lround(v), 0, 2); if (r != range) { range = r; det.setRange(r); applyMode(); } } break;
            case kLive: { bool l = v >= 0.5f; if (l != live) { live = l; applyMode(); } } break;
        }
    }
    // Not knobs of Frost: Tune (off there, so Tune sounds as it did): DEEP (src/deep.hpp) runs this same shifter with no
    // snapping, every moment of the voice moved by shiftSemis; the detector is only there to time the hops.
    bool shiftOnly = false; double shiftSemis = 0;
    int latency() const { return live ? 0 : (int)std::lround(dmin + 0.0025 * sr); }
    double tail() const { return 0.05; }

    void process(float *L, float *R, int n) {
        const double cSpeed = speedMs < 0.5 ? 1.0 : 1 - std::exp(-1.0 / (speedMs * 0.001 * sr));
        const double cRelax = 1 - std::exp(-1.0 / (0.004 * sr));
        const double ref = 69.0 - refCents / 100.0;                    // subtracting moves A up by refCents
        for (int i = 0; i < n; i++) {
            float l = L[i], r = R[i];
            line[0][w] = l; line[1][w] = r;
            if (det.push(0.5f * (l + r))) {
                Frame &f = frames[head]; head = (head + 1) % kFrames; if (nFrames < kFrames) nFrames++;
                f.t = (double)clock - det.lag() * sr; f.voiced = det.last.voiced;
                f.midi = det.last.voiced ? 12 * std::log2(det.last.hz / 440.0) + ref : 0;
            }
            // the reading that belongs to the voice now at the read point
            double m = 0; bool voiced = readingAt((double)clock - (live ? 0.0 : delay), m);
            if (shiftOnly) {                                            // DEEP: no snap, the whole voice moved by shiftSemis
                if (voiced) period = sr / (440.0 * std::exp2((m - ref) / 12.0));   // the hops still land a period apart
                corr += (shiftSemis - corr) * cRelax;
            } else if (voiced) {
                // a note only "sticks" once it has been held 20 ms: the first readings of a word can be a little off
                int nn = snapNote(m, kScaleMask[scale], key, note, haveNote && heldFor > 0.020 * sr, stick);
                if (!haveNote) { haveNote = true; heldFor = 0; if (cSpeed < 1) corr = 0; }
                if (nn != note) heldFor = 0; else heldFor++;
                note = nn;
                double want = (note + transpose) - m;
                corr += (want - corr) * cSpeed;
                period = sr / (440.0 * std::exp2((m - ref) / 12.0));
            } else { haveNote = false; corr += (0 - corr) * cRelax; }
            double semis = std::clamp(shiftOnly ? corr : amount * corr, -14.0, 14.0);
            double ratio = std::exp2(semis / 12.0);
            // read point: `delay` samples behind the write point; a ratio above 1 reads faster, so it closes in
            delay += 1.0 - ratio;
            if (fading) {
                delay2 += 1.0 - ratio; fade += fadeStep;
                if (fade >= 1) { delay = delay2; fading = false; }
            }
            if (!fading) {
                double P = std::clamp(period, sr / 1200.0, sr / 50.0);
                // a big upward shift eats into the cushion while a crossfade runs: keep that much more of it
                double low = dmin + std::max(0.0, ratio - 1) * 0.006 * sr + 2;
                if (delay < low) hop(delay + P, P);
                else if (delay > low + P * 1.02) hop(delay - P, P);
            }
            float oL, oR;
            if (fading) {
                float a = (float)fade, b = 1 - a;
                oL = b * read(0, delay) + a * read(0, delay2); oR = b * read(1, delay) + a * read(1, delay2);
            } else { oL = read(0, delay); oR = read(1, delay); }
            L[i] = oL; R[i] = oR;
            w = (w + 1) & (kLine - 1); clock++;
            lastRatio = ratio; lastMidi = m; lastVoiced = voiced; lastOut = voiced ? m + semis : 0;
        }
    }
    // for the window's pitch picture and the tests: what it heard and what it sang, in semitones (MIDI numbers)
    bool heardVoiced() const { return lastVoiced; }
    double heardMidi() const { return lastMidi; }
    double sungMidi() const { return lastOut; }
    double ratioNow() const { return lastRatio; }

private:
    static constexpr int kLine = 1 << 14, kFrames = 32;
    struct Frame { double t = 0, midi = 0; bool voiced = false; };
    void applyMode() {
        // LIVE off: far enough back that the reading for the read point has already arrived, plus one hop to
        // interpolate towards
        dmin = live ? 0.0015 * sr : (det.lag() + 2.5 * det.hopSeconds()) * sr;
    }
    void hop(double to, double P) {
        delay2 = to; fading = true; fade = 0;
        fadeStep = 1.0 / std::clamp(0.5 * P, 0.001 * sr, 0.006 * sr);
    }
    float read(int c, double dl) const {                               // 4-point Hermite, dl samples behind w
        double p = (double)w - std::max(dl, 2.0); int i = (int)std::floor(p); float f = (float)(p - i);
        const float *b = line[c].data();
        float xm = b[(i - 1) & (kLine - 1)], x0 = b[i & (kLine - 1)], x1 = b[(i + 1) & (kLine - 1)], x2 = b[(i + 2) & (kLine - 1)];
        float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2 * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    // the detector's reading for time t (in samples on `clock`): between two voiced readings, the line between them;
    // past the newest one, the newest (LIVE)
    bool readingAt(double t, double &midi) const {
        if (!nFrames) return false;
        int newest = (head - 1 + kFrames) % kFrames;
        if (t >= frames[newest].t) {
            // LIVE: the newest reading is ~15 ms old. Carry it forward along the slope of the last three readings
            // (a vibrato keeps moving), held to 60% of the slope and to half a semitone so a misreading cannot fling it.
            const Frame &n0 = frames[newest]; midi = n0.midi;
            if (n0.voiced && nFrames >= 3) {
                const Frame &n2 = frames[(newest - 2 + kFrames) % kFrames], &n1 = frames[(newest - 1 + kFrames) % kFrames];
                if (n1.voiced && n2.voiced && std::fabs(n0.midi - n2.midi) < 0.6)
                    midi += std::clamp(0.6 * (n0.midi - n2.midi) / std::max(1.0, n0.t - n2.t) * (t - n0.t), -0.5, 0.5);
            }
            return n0.voiced;
        }
        for (int k = 1; k < nFrames; k++) {
            const Frame &b = frames[(newest - k + 1 + kFrames) % kFrames], &a = frames[(newest - k + kFrames) % kFrames];
            if (t >= a.t) {
                if (a.voiced && b.voiced && std::fabs(a.midi - b.midi) < 1.5) { double u = (t - a.t) / std::max(1.0, b.t - a.t); midi = a.midi + u * (b.midi - a.midi); return true; }
                const Frame &n = (t - a.t) < (b.t - t) ? a : b; midi = n.midi; return n.voiced;
            }
        }
        const Frame &o = frames[(newest - nFrames + 1 + kFrames) % kFrames]; midi = o.midi; return o.voiced;
    }
    double sr = 48000; Detector det; std::vector<float> line[2];
    int w = 0; double delay = 0, delay2 = 0, dmin = 0, fade = 0, fadeStep = 0, period = 384; bool fading = false;
    double corr = 0; int note = 0; bool haveNote = false; long long clock = 0, heldFor = 0;
    Frame frames[kFrames]; int nFrames = 0, head = 0;
    int key = 0, scale = 0, transpose = 0, range = 1; double speedMs = 0, amount = 1, stick = 0.18, refCents = 0; bool live = false;
    double lastRatio = 1, lastMidi = 0, lastOut = 0; bool lastVoiced = false;
};

}  // namespace vocaltune
