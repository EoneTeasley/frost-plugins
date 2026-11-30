// FROST EQ's sound engine, whole, in one header (no Audio Unit code), so the main Frost synth can include it.
//
// Up to 24 bands in a row, each a low cut, low shelf, bell, notch, high shelf or high cut (cuts 12 / 24 / 48 dB an
// octave), each on both sides, the middle only or the sides only. Every band is a "state variable" filter (Andrew
// Simper's trapezoidal SVF), the kind that stays clean while its knobs move: knob moves glide (about 15 ms), a change
// of KIND fades the band out, swaps it and fades it back (5 ms), so nothing clicks.
//
// SOLO, the part he asked to be the best (2026-11-20): any band can be heard alone, either as THE SLICE it touches
// (a band-pass at a bell, everything below a low cut or low shelf, everything above a high one) or as WHAT IT CHANGES
// (the input minus what the band alone makes of it: for a cut, exactly what is being taken away). Several bands can be
// soloed at once (the stay-on buttons) and one more can be held (the window's press-and-hold, which follows the band
// while it is dragged); a held SEARCHLIGHT band-pass can roam the graph before any band is there. The solo is level
// matched toward 6 dB under the input (never boosted more than 18 dB, never above the input) and glides in and out.
//
// DYNAMIC bands: a bell or shelf whose gain moves by up to RANGE dB as the sound in its own slice rises over THRESHOLD.
// CLEAN MASTER mode: every band that is not dynamic is folded into one linear-phase filter (16384 taps at 44.1/48 kHz,
// built on a helper thread and crossfaded in), dynamic bands follow it in normal mode. It delays the sound by
// latency() samples, which the host is told. COLOUR: a gentle saturation run at twice the sample rate (so it makes no
// aliasing), 31 samples late while it is on. AUTO LEVEL: worked out from the curve (the loudness change it makes on
// pink noise), so it never pumps. The INSTANCES SEE EACH OTHER through a small shared memory board (Board): each one
// publishes its sound's spectrum about 15 times a second, and any one can draw another's behind its curve and find
// where the two fight (findClash), for the 808-and-kick helper.
#pragma once
#include <Accelerate/Accelerate.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace frosteq {

constexpr int kMaxBands = 24;
enum Type : int { LowCut, LowShelf, Bell, Notch, HighShelf, HighCut, kNumTypes };
enum Chan : int { Stereo, Mid, Side };
enum Listen : int { ListenSlice, ListenChange };
inline bool hasGain(int t) { return t == LowShelf || t == Bell || t == HighShelf; }
inline bool isCut(int t) { return t == LowCut || t == HighCut; }
inline int cutStages(int slope) { return slope <= 0 ? 1 : slope == 1 ? 2 : 4; }   // 12, 24, 48 dB an octave

struct BandSet {
    bool used = false, on = true;          // used: the band exists (a marker on the graph); on: it is switched on
    int type = Bell;
    double freq = 1000, gain = 0, q = 0.70710678;
    int slope = 1, chan = Stereo;
    bool solo = false;                     // the stay-on solo button
    bool dyn = false; double thr = -30, range = 0;
    bool track = false; double trackMul = 1;     // track: the band follows the singer's note (its Hz = the note x trackMul)
    double att = 10, rel = 100;                  // a dynamic band's attack and release, ms
    bool sideExt = false;                       // a dynamic band listens to the sidechain input instead of its own sound
};
struct Settings {
    BandSet band[kMaxBands];
    double outDb = 0; bool autoLevel = false; double colour = 0; bool clean = false; int listen = ListenSlice;
    double inDb = 0, mix = 1; bool power = true;   // input trim, dry / wet, the power button
};

// ---------------------------------------------------------------- the filter
enum Kind { kLP, kHP, kBP, kNotch, kBell, kLS, kHS };
struct Svf { double g = 0, k = 1, a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0; };
struct SvfState { double ic1 = 0, ic2 = 0; };

inline double clampF(double f, double sr) { return std::min(std::max(f, 2.0), 0.49 * sr); }

// coefficients; the analogue prototypes are RBJ's (the cookbook's), made digital the same (bilinear) way
inline Svf design(Kind kind, double f, double sr, double q, double db) {
    Svf c; double A = std::pow(10.0, db / 40.0), g = std::tan(M_PI * clampF(f, sr) / sr), k = 1.0 / q;
    switch (kind) {
        case kLP: c.m0 = 0; c.m1 = 0; c.m2 = 1; break;
        case kHP: c.m0 = 1; c.m1 = -k; c.m2 = -1; break;
        case kBP: c.m0 = 0; c.m1 = k; c.m2 = 0; break;            // 0 dB at the centre
        case kNotch: c.m0 = 1; c.m1 = -k; c.m2 = 0; break;
        case kBell: k = 1.0 / (q * A); c.m0 = 1; c.m1 = k * (A * A - 1); c.m2 = 0; break;
        case kLS: g /= std::sqrt(A); c.m0 = 1; c.m1 = k * (A - 1); c.m2 = A * A - 1; break;
        case kHS: g *= std::sqrt(A); c.m0 = A * A; c.m1 = k * (1 - A) * A; c.m2 = 1 - A * A; break;
    }
    c.g = g; c.k = k; c.a1 = 1.0 / (1.0 + g * (g + k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
    return c;
}
inline double tick(const Svf &c, SvfState &s, double v0) {
    double v3 = v0 - s.ic2, v1 = c.a1 * s.ic1 + c.a2 * v3, v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
    s.ic1 = 2 * v1 - s.ic1; s.ic2 = 2 * v2 - s.ic2;
    return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
}
// the band-pass and low-pass outputs too (the dynamic detector: at the centre they are equal and a quarter turn apart, so
// k^2 (bp^2 + lp^2) is the tone's level with no ripple)
inline void tick2(const Svf &c, SvfState &s, double v0, double &bp, double &lp) {
    double v3 = v0 - s.ic2, v1 = c.a1 * s.ic1 + c.a2 * v3, v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
    s.ic1 = 2 * v1 - s.ic1; s.ic2 = 2 * v2 - s.ic2; bp = v1; lp = v2;
}
// what the filter does to frequency f, exactly (the same maths as tick, in the frequency domain)
inline std::complex<double> response(const Svf &c, double f, double sr) {
    std::complex<double> s(0.0, std::tan(M_PI * std::min(f, 0.49999 * sr) / sr) / c.g);
    std::complex<double> D = s * s + c.k * s + 1.0;
    return c.m0 + (c.m1 * s + c.m2) / D;
}

// a whole band: one filter, or 2 / 4 in a row for the steeper cuts (Butterworth; Q lifts the last one's resonance)
struct BandDesign { int n = 0; Svf st[4]; };
inline double cutQ(int slope, int i) {
    static const double q12[1] = {0.70710678}, q24[2] = {0.54119610, 1.30656296}, q48[4] = {0.50979558, 0.60134489, 0.89997622, 2.56291545};
    return slope <= 0 ? q12[i] : slope == 1 ? q24[i] : q48[i];
}
inline BandDesign designBand(int type, int slope, double f, double q, double db, double sr) {
    BandDesign d;
    switch (type) {
        case LowCut: case HighCut: {
            d.n = cutStages(slope);
            for (int i = 0; i < d.n; i++) { double qq = cutQ(slope, i); if (i == d.n - 1) qq *= q / 0.70710678; d.st[i] = design(type == LowCut ? kHP : kLP, f, sr, qq, 0); }
            break;
        }
        case LowShelf: d.n = 1; d.st[0] = design(kLS, f, sr, q, db); break;
        case HighShelf: d.n = 1; d.st[0] = design(kHS, f, sr, q, db); break;
        case Notch: d.n = 1; d.st[0] = design(kNotch, f, sr, q, 0); break;
        default: d.n = 1; d.st[0] = design(kBell, f, sr, q, db); break;
    }
    return d;
}
// a glide between two designs, one sample at a time (coefficients change every sample, not in steps every 4)
inline void rampInc(const BandDesign &from, const BandDesign &to, BandDesign &inc, int steps) {
    inc.n = to.n;
    for (int k = 0; k < to.n; k++) { const Svf &a = from.st[k], &b = to.st[k]; Svf &d = inc.st[k];
        d.a1 = (b.a1 - a.a1) / steps; d.a2 = (b.a2 - a.a2) / steps; d.a3 = (b.a3 - a.a3) / steps; d.m0 = (b.m0 - a.m0) / steps; d.m1 = (b.m1 - a.m1) / steps; d.m2 = (b.m2 - a.m2) / steps; }
}
inline void rampStep(BandDesign &d, const BandDesign &inc) {
    for (int k = 0; k < d.n; k++) { Svf &a = d.st[k]; const Svf &i = inc.st[k]; a.a1 += i.a1; a.a2 += i.a2; a.a3 += i.a3; a.m0 += i.m0; a.m1 += i.m1; a.m2 += i.m2; }
}
inline std::complex<double> bandResponse(const BandDesign &d, double f, double sr) {
    std::complex<double> h = 1.0; for (int i = 0; i < d.n; i++) h *= response(d.st[i], f, sr); return h;
}
inline std::complex<double> bandResponse(const BandSet &b, double f, double sr, double extraDb = 0) {
    if (!b.used || !b.on) return 1.0;
    return bandResponse(designBand(b.type, b.slope, b.freq, b.q, b.gain + extraDb, sr), f, sr);
}
// a band whose shape moves while it plays (dynamic, or tracking a note): never folded into the clean master filter
inline bool isLive(const BandSet &x) { return (x.dyn && hasGain(x.type)) || x.track; }
// the slice a band touches, for solo: a band-pass at a bell or notch, below a low cut / shelf, above a high one
inline BandDesign designSlice(int type, double f, double q, double sr) {
    BandDesign d;
    if (type == LowCut || type == LowShelf) { d.n = 2; for (int i = 0; i < 2; i++) d.st[i] = design(kLP, f, sr, cutQ(1, i), 0); }
    else if (type == HighCut || type == HighShelf) { d.n = 2; for (int i = 0; i < 2; i++) d.st[i] = design(kHP, f, sr, cutQ(1, i), 0); }
    else { d.n = 1; d.st[0] = design(kBP, f, sr, q, 0); }
    return d;
}
// the whole curve for one side (mid or side), dB, at frequency f: what the window draws
inline double curveDb(const Settings &s, double f, double sr, int side /*0 mid, 1 side*/, bool staticOnly = false, const float *dynDb = nullptr) {
    std::complex<double> h = 1.0;
    for (int b = 0; b < kMaxBands; b++) {
        const BandSet &x = s.band[b];
        if (!x.used || !x.on) continue;
        if (x.chan == Mid && side == 1) continue;
        if (x.chan == Side && side == 0) continue;
        bool dyn = x.dyn && hasGain(x.type);
        if (staticOnly && dyn) continue;
        h *= bandResponse(x, f, sr, dyn && dynDb ? dynDb[b] : 0);
    }
    return 20 * std::log10(std::max(1e-12, std::abs(h)));
}
// the auto level: minus the loudness change the curve makes on pink noise (equal energy an octave, 20 Hz - 20 kHz),
// the middle counted 70%, the sides 30%
inline double autoLevelDb(const Settings &s, double sr) {
    constexpr int n = 120; double hm[n], hs[n];
    for (int i = 0; i < n; i++) hm[i] = hs[i] = 1;
    for (int b = 0; b < kMaxBands; b++) {
        const BandSet &x = s.band[b];
        if (!x.used || !x.on) continue;
        BandDesign d = designBand(x.type, x.slope, x.freq, x.q, x.gain, sr);
        for (int i = 0; i < n; i++) {
            double p = std::norm(bandResponse(d, 20 * std::pow(1000.0, (i + 0.5) / n), sr));
            if (x.chan != Side) hm[i] *= p;
            if (x.chan != Mid) hs[i] *= p;
        }
    }
    double pm = 0, ps = 0; for (int i = 0; i < n; i++) { pm += hm[i]; ps += hs[i]; }
    double p = 0.7 * pm / n + 0.3 * ps / n;
    return std::clamp(-10 * std::log10(std::max(1e-9, p)), -24.0, 24.0);
}
inline bool sameBands(const Settings &a, const Settings &b) {
    for (int i = 0; i < kMaxBands; i++) {
        const BandSet &x = a.band[i], &y = b.band[i];
        if (x.used != y.used || x.on != y.on || x.type != y.type || x.freq != y.freq || x.gain != y.gain || x.q != y.q || x.slope != y.slope || x.chan != y.chan) return false;
    }
    return true;
}

// ---------------------------------------------------------------- what the window and the tests can read
constexpr uint32_t kRing = 16384;          // the last moments of sound (the middle), before and after, for the pictures
struct Audition { int mode = 0; int band = -1; double freq = 1000, q = 2; };     // mode 0 none, 1 a held band, 2 searchlight
struct Shared {
    float pre[kRing] = {}, post[kRing] = {};
    std::atomic<uint32_t> written{0};
    std::atomic<float> dynDb[kMaxBands] = {};               // each dynamic band's moving part right now
    std::atomic<int> audMode{0}, audBand{-1};
    std::atomic<float> audFreq{1000}, audQ{2};
    std::atomic<float> soloMix{0};
    std::atomic<float> pitchHz{0}, pitchConf{0};          // the singer's note right now (0 = none heard)
    std::atomic<int> wantPitch{0};                         // the window asks for the note (Learn, the picture): chunks left
    std::atomic<float> trackHz[kMaxBands] = {};            // a tracking band's Hz right now
    std::atomic<float> inPk[2] = {}, outPk[2] = {};      // the loudest sample since the window last looked, in and out
    std::atomic<float> grDb[kMaxBands] = {};               // (spare)
    std::atomic<int> scLive{0};                             // something is arriving on the sidechain input
    void hold(const Audition &a) { audBand.store(a.band); audFreq.store((float)a.freq); audQ.store((float)a.q); audMode.store(a.mode); }
};

// ---------------------------------------------------------------- the singer's note (for TRACK and LEARN)
// YIN on the middle, taken down to about 12 kHz: a 1024-sample window there (85 ms) hears notes from 55 Hz to 1.2 kHz.
// It runs only while a band tracks or the window asks, every 256 of those samples (21 ms).
class Pitch {
public:
    void prepare(double rate) {
        dec = std::max(1, (int)std::lround(rate / 12000.0)); fs = rate / dec;
        buf.assign(kN, 0.0f); d.assign(kN / 2, 0.0f); pos = 0; acc = 0; cnt = 0; since = 0; hz = 0; conf = 0;
        lp = SvfState(); aa = design(kLP, std::min(0.45 * fs, 5000.0), rate, 0.70710678, 0);
    }
    // feed n samples of the middle; returns true when a new reading is ready
    bool push(const float *x, int n) {
        bool fresh = false;
        for (int i = 0; i < n; i++) {
            double bp, l; tick2(aa, lp, x[i], bp, l); acc += l;
            if (++cnt < dec) continue;
            buf[pos] = (float)(acc / dec); pos = (pos + 1) & (kN - 1); acc = 0; cnt = 0;
            if (++since >= 256) { since = 0; analyse(); fresh = true; }
        }
        return fresh;
    }
    double hz = 0, conf = 0;
private:
    static constexpr int kN = 1024;
    void analyse() {
        int W = kN / 2, tmin = std::max(2, (int)(fs / 1200)), tmax = std::min(W - 1, (int)(fs / 55));
        float t[kN]; for (int i = 0; i < kN; i++) t[i] = buf[(pos + i) & (kN - 1)];
        double e = 0; for (int i = 0; i < kN; i++) e += t[i] * (double)t[i];
        if (e / kN < 1e-7) { conf = 0; return; }                          // silence: keep the last note
        d[0] = 1; double run = 0;
        for (int tau = 1; tau <= tmax; tau++) {
            double s = 0; for (int j = 0; j < W; j++) { double q = t[j] - t[j + tau]; s += q * q; }
            run += s; d[tau] = (float)(run > 0 ? s * tau / run : 1);
        }
        int best = -1;
        for (int tau = tmin; tau < tmax; tau++) if (d[tau] < 0.15f) { while (tau + 1 < tmax && d[tau + 1] < d[tau]) tau++; best = tau; break; }
        if (best < 0) { conf = 0; return; }
        double a = d[best - 1], b = d[best], c = d[best + 1], den = a - 2 * b + c;
        double tau = best + (std::fabs(den) > 1e-12 ? 0.5 * (a - c) / den : 0);
        hz = fs / tau; conf = 1 - b;
    }
    int dec = 4, pos = 0, cnt = 0, since = 0; double fs = 12000, acc = 0;
    std::vector<float> buf, d; SvfState lp; Svf aa;
};

// ---------------------------------------------------------------- clean master mode: one long linear-phase filter
class LinPhase {
public:
    static constexpr int B = 512, LOG2N = 10, N = 2 * B;
    ~LinPhase() { stopWorker(); if (fftN) vDSP_destroy_fftsetup(fftN); if (fftL) vDSP_destroy_fftsetup(fftL); }

    void prepare(double rate, bool threaded) {
        stopWorker();
        sr = rate; L = 16384; int lg = 14; while (sr > 50000 * (L / 16384) * 1.0 && L < 65536) { L *= 2; lg++; }
        log2L = lg; P = L / B;
        if (fftN) vDSP_destroy_fftsetup(fftN); if (fftL) vDSP_destroy_fftsetup(fftL);
        fftN = vDSP_create_fftsetup(LOG2N, FFT_RADIX2); fftL = vDSP_create_fftsetup(log2L, FFT_RADIX2);
        for (int s = 0; s < 3; s++) for (int c = 0; c < 2; c++) { hRe[s][c].assign((size_t)P * B, 0); hIm[s][c].assign((size_t)P * B, 0); }
        for (int c = 0; c < 2; c++) { xRe[c].assign((size_t)P * B, 0); xIm[c].assign((size_t)P * B, 0); inBuf[c].assign(B, 0); prevIn[c].assign(B, 0); outBuf[c].assign(B, 0); }
        accRe.assign(B, 0); accIm.assign(B, 0); acc2Re.assign(B, 0); acc2Im.assign(B, 0); win.assign(N, 0); tmp.assign(N, 0); tmp2.assign(N, 0);
        bigRe.assign(L / 2, 0); bigIm.assign(L / 2, 0); big.assign(L, 0);
        tanK.resize(L / 2 + 1); for (int k = 0; k <= L / 2; k++) tanK[k] = std::tan(M_PI * std::min((double)k / L, 0.49999));
        // the scale: a flat curve must come out as a single 1 in the middle
        std::vector<double> flat(L / 2 + 1, 1.0), dummy(L / 2 + 1, 1.0); scale = 1; makeImpulse(flat, big); scale = 1.0 / big[L / 2];
        build(flat, dummy, 0); cur = 0; fadeTo = -1; ready = -1; pending = false;
        clear();
        sync = !threaded;
        if (threaded) { quit = false; worker = std::thread([this] { work(); }); }
    }
    int latency() const { return L / 2 + B; }
    void clear() {
        for (int c = 0; c < 2; c++) { std::fill(xRe[c].begin(), xRe[c].end(), 0); std::fill(xIm[c].begin(), xIm[c].end(), 0); std::fill(inBuf[c].begin(), inBuf[c].end(), 0); std::fill(prevIn[c].begin(), prevIn[c].end(), 0); std::fill(outBuf[c].begin(), outBuf[c].end(), 0); }
        pos = 0; ring = 0;
    }
    // the audio thread asks for the curve of these settings (static bands only); the helper builds it
    bool request(const Settings &s) {
        if (sync) { buildFrom(s, cur == 0 ? 1 : 0); std::lock_guard<std::mutex> g(m); ready = cur == 0 ? 1 : 0; return true; }
        if (!m.try_lock()) return false;
        want = s; pending = true; m.unlock(); cv.notify_one(); return true;
    }
    // n samples of the middle (m) and the sides (s), in place, latency() late
    void process(float *mid, float *side, int n) {
        float *io[2] = {mid, side};
        for (int i = 0; i < n; i++) {
            for (int c = 0; c < 2; c++) { float x = io[c][i]; io[c][i] = outBuf[c][pos]; inBuf[c][pos] = x; }
            if (++pos == B) { block(); pos = 0; }
        }
    }

private:
    void work() {
        std::unique_lock<std::mutex> lk(m);
        while (true) {
            cv.wait(lk, [this] { return pending || quit; });
            if (quit) return;
            Settings s = want; pending = false;
            int idx = 0; if (ready >= 0) { idx = ready; ready = -1; } else { while (idx == cur || idx == fadeTo) idx++; }
            lk.unlock();
            buildFrom(s, idx);
            lk.lock();
            ready = idx;
        }
    }
    void stopWorker() { if (worker.joinable()) { { std::lock_guard<std::mutex> g(m); quit = true; } cv.notify_one(); worker.join(); } }

    void buildFrom(const Settings &s, int idx) {
        std::vector<double> mag[2]; for (int c = 0; c < 2; c++) mag[c].assign(L / 2 + 1, 1.0);
        for (int b = 0; b < kMaxBands; b++) {
            const BandSet &x = s.band[b];
            if (!x.used || !x.on || isLive(x)) continue;
            BandDesign d = designBand(x.type, x.slope, x.freq, x.q, x.gain, sr);
            for (int k = 0; k <= L / 2; k++) {
                std::complex<double> h = 1.0;
                for (int j = 0; j < d.n; j++) { const Svf &c = d.st[j]; std::complex<double> sj(0.0, tanK[k] / c.g); h *= c.m0 + (c.m1 * sj + c.m2) / (sj * sj + c.k * sj + 1.0); }
                double a = std::abs(h);
                if (x.chan != Side) mag[0][k] *= a;
                if (x.chan != Mid) mag[1][k] *= a;
            }
        }
        build(mag[0], mag[1], idx);
    }
    // zero-phase impulse of a magnitude curve, centred at L/2, Hann-windowed
    void makeImpulse(const std::vector<double> &mag, std::vector<float> &out) {
        bigRe[0] = (float)mag[0]; bigIm[0] = (float)mag[L / 2];
        for (int k = 1; k < L / 2; k++) { bigRe[k] = (float)mag[k]; bigIm[k] = 0; }
        DSPSplitComplex z{bigRe.data(), bigIm.data()};
        vDSP_fft_zrip(fftL, &z, 1, log2L, FFT_INVERSE);
        std::vector<float> t(L); vDSP_ztoc(&z, 1, reinterpret_cast<DSPComplex *>(t.data()), 2, L / 2);
        for (int i = 0; i < L; i++) {
            float v = t[(i + L / 2) % L] * (float)scale;              // the middle of the circle to the middle of the filter
            double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / L);
            out[i] = (float)(v * w);
        }
    }
    void build(const std::vector<double> &magM, const std::vector<double> &magS, int idx) {
        std::vector<float> imp(L), pad(N);
        const float sc = 1.0f / (4.0f * N);
        for (int c = 0; c < 2; c++) {
            makeImpulse(c ? magS : magM, imp);
            for (int p = 0; p < P; p++) {
                std::fill(pad.begin(), pad.end(), 0.0f);
                for (int i = 0; i < B; i++) pad[i] = imp[p * B + i] * sc;
                DSPSplitComplex s{&hRe[idx][c][(size_t)p * B], &hIm[idx][c][(size_t)p * B]};
                vDSP_ctoz(reinterpret_cast<const DSPComplex *>(pad.data()), 2, &s, 1, B);
                vDSP_fft_zrip(fftN, &s, 1, LOG2N, FFT_FORWARD);
            }
        }
    }
    void convolve(int c, int set, std::vector<float> &re, std::vector<float> &im, std::vector<float> &out) {
        std::fill(re.begin(), re.end(), 0.0f); std::fill(im.begin(), im.end(), 0.0f);
        float dc = 0, ny = 0;
        DSPSplitComplex a{re.data() + 1, im.data() + 1};
        for (int k = 0; k < P; k++) {
            int r = (ring - k + P) % P;
            DSPSplitComplex xs{&xRe[c][(size_t)r * B + 1], &xIm[c][(size_t)r * B + 1]};
            DSPSplitComplex hs{&hRe[set][c][(size_t)k * B + 1], &hIm[set][c][(size_t)k * B + 1]};
            vDSP_zvma(&xs, 1, &hs, 1, &a, 1, &a, 1, B - 1);
            dc += xRe[c][(size_t)r * B] * hRe[set][c][(size_t)k * B];
            ny += xIm[c][(size_t)r * B] * hIm[set][c][(size_t)k * B];
        }
        re[0] = dc; im[0] = ny;
        DSPSplitComplex acc{re.data(), im.data()};
        vDSP_fft_zrip(fftN, &acc, 1, LOG2N, FFT_INVERSE);
        vDSP_ztoc(&acc, 1, reinterpret_cast<DSPComplex *>(out.data()), 2, B);
    }
    void block() {
        // a finished curve from the helper starts fading in at a block's edge (never waits on the helper)
        if (fadeTo < 0 && m.try_lock()) { if (ready >= 0) { fadeTo = ready; ready = -1; } m.unlock(); }
        for (int c = 0; c < 2; c++) {
            std::memcpy(win.data(), prevIn[c].data(), B * sizeof(float));
            std::memcpy(win.data() + B, inBuf[c].data(), B * sizeof(float));
            DSPSplitComplex x{&xRe[c][(size_t)ring * B], &xIm[c][(size_t)ring * B]};
            vDSP_ctoz(reinterpret_cast<const DSPComplex *>(win.data()), 2, &x, 1, B);
            vDSP_fft_zrip(fftN, &x, 1, LOG2N, FFT_FORWARD);
            std::memcpy(prevIn[c].data(), inBuf[c].data(), B * sizeof(float));
        }
        for (int c = 0; c < 2; c++) {
            convolve(c, cur, accRe, accIm, tmp);
            if (fadeTo >= 0) {
                convolve(c, fadeTo, acc2Re, acc2Im, tmp2);
                for (int i = 0; i < B; i++) { float r = (i + 0.5f) / B; outBuf[c][i] = tmp[B + i] * (1 - r) + tmp2[B + i] * r; }
            } else std::memcpy(outBuf[c].data(), tmp.data() + B, B * sizeof(float));
        }
        if (fadeTo >= 0) { std::lock_guard<std::mutex> g(m); cur = fadeTo; fadeTo = -1; }
        ring = (ring + 1) % P;
    }

    double sr = 48000, scale = 1; int L = 16384, log2L = 14, P = 32, pos = 0, ring = 0;
    FFTSetup fftN = nullptr, fftL = nullptr;
    std::vector<float> hRe[3][2], hIm[3][2], xRe[2], xIm[2], inBuf[2], prevIn[2], outBuf[2];
    std::vector<float> accRe, accIm, acc2Re, acc2Im, win, tmp, tmp2, bigRe, bigIm, big;
    std::vector<double> tanK;
    int cur = 0, fadeTo = -1, ready = -1;
    bool sync = true, pending = false, quit = false;
    Settings want;
    std::mutex m; std::condition_variable cv; std::thread worker;
};

// ---------------------------------------------------------------- colour: gentle saturation at twice the rate
class Colour {
public:
    static constexpr int T = 63, kLatency = 31;      // half-band filter taps; (31 + 31) at 2x = 31 samples
    Colour() {
        double beta = 9.0, i0b = bessel0(beta);
        for (int n = 0; n < T; n++) {
            double x = n - (T - 1) / 2.0, s = x == 0 ? 0.5 : std::sin(M_PI * x / 2) / (M_PI * x);
            double r = 2.0 * n / (T - 1) - 1; h[n] = s * bessel0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / i0b;
        }
        double sum = 0; for (int n = 0; n < T; n++) sum += h[n]; for (int n = 0; n < T; n++) h[n] /= sum;   // unity at DC
        clear();
    }
    void clear() { std::memset(up, 0, sizeof up); std::memset(dn, 0, sizeof dn); upPos = dnPos = 0; dcx = dcy = 0; }
    void setRate(double sr) { dcR = std::exp(-2 * M_PI * 5.0 / sr); }
    // drive and bias for colour c (0..1)
    static void amounts(double c, double &drive, double &bias) { drive = 0.35 + 1.65 * c; bias = 0.12 * c; }
    double process(double x, double drive, double bias, bool oversample = true) {
        double fb = shape(bias), norm = 1.0 / (drive * (1 - fb * fb));
        if (!oversample) { double y = (shape(drive * x + bias) - fb) * norm; return dcBlock(y); }   // (the tests' control)
        // up: zero-stuffed, filtered (polyphase: the two 2x samples)
        upPos = (upPos + 1) % T; up[upPos] = x;
        double v[2] = {0, 0};
        for (int j = 0; j * 2 < T; j++) { double xs = up[(upPos - j + T * 4) % T]; v[0] += 2 * h[2 * j] * xs; if (2 * j + 1 < T) v[1] += 2 * h[2 * j + 1] * xs; }
        double out = 0;
        for (int p = 0; p < 2; p++) {
            double w = (shape(drive * v[p] + bias) - fb) * norm;
            dnPos = (dnPos + 1) % (T + 1); dn[dnPos] = w;
            if (p == 0) for (int k = 0; k < T; k++) out += h[k] * dn[(dnPos - k + (T + 1) * 4) % (T + 1)];
        }
        return dcBlock(out);
    }
private:
    static double shape(double u) { return std::tanh(u); }
    double dcBlock(double x) { double y = x - dcx + dcR * dcy; dcx = x; dcy = y; return y; }
    static double bessel0(double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
    double h[T]; double up[T]; double dn[T + 1]; int upPos = 0, dnPos = 0; double dcx = 0, dcy = 0, dcR = 0.9993;
};

// ---------------------------------------------------------------- the engine
class Engine {
public:
    Shared shared;
    bool noSmoothing = false;    // tests only: knobs jump each block instead of gliding (the zipper control)
    bool soloLevelMatch = true;  // tests only: off = the solo's raw signal
    bool colourOversample = true;// tests only: off = the aliasing control

    void prepare(double rate, bool threadedClean = true) {
        sr = rate; lin.prepare(sr, threadedClean); colour[0].setRate(sr); colour[1].setRate(sr);
        a4 = 1 - std::exp(-4.0 / (0.008 * sr)); wStep = 1.0 / (0.008 * sr); fadeStep = 1.0 / (0.008 * sr); soloStep = 1.0 / (0.010 * sr);
        aGain = 1 - std::exp(-1.0 / (0.020 * sr)); aPow = 1 - std::exp(-1.0 / (0.3 * sr)); aSolo = 1 - std::exp(-1.0 / (0.1 * sr));
        aAtt = 1 - std::exp(-1.0 / (0.005 * sr)); aRel = 1 - std::exp(-1.0 / (0.12 * sr));
        pitch.prepare(sr);
        dly[0].assign(kDelay, 0); dly[1].assign(kDelay, 0); dpos = 0;
        reset();
    }
    void reset() {
        for (auto &b : rt) { b = BandRT(); }
        lin.clear(); colour[0].clear(); colour[1].clear();
        std::fill(dly[0].begin(), dly[0].end(), 0.0f); std::fill(dly[1].begin(), dly[1].end(), 0.0f);
        gFade = 1; soloMix = 0; inPow = solPow = 0; soloGain = 1; sl[0] = sl[1] = SvfState();
        appliedClean = target.clean; appliedColour = target.colour > 0.0005; gainLin = targetGain(); outLin = targetOut(); wetMix = targetMix(); inLin = target.power ? std::pow(10.0, target.inDb / 20.0) : 1.0; pitchHeld = 0;
        needBuild = true;
        built = target; sinceBuild = 0; autoDb = autoLevelDb(target, sr); sinceAuto = 0;
    }
    void set(const Settings &s) { target = s; }
    const Settings &settings() const { return target; }
    int latency() const { return (appliedClean ? lin.latency() : 0) + (appliedColour ? Colour::kLatency : 0); }
    double autoLevel() const { return autoDb; }
    double rate() const { return sr; }
    // jump every glide to where it is going (tests, and a fresh load)
    void snap() {
        for (int b = 0; b < kMaxBands; b++) { applyStruct(b); BandRT &r = rt[b]; r.w = r.active ? 1 : 0; snapBand(b); }
        appliedClean = target.clean; appliedColour = target.colour > 0.0005; gFade = 1;
        autoDb = autoLevelDb(target, sr); gainLin = targetGain(); outLin = targetOut(); wetMix = targetMix(); inLin = target.power ? std::pow(10.0, target.inDb / 20.0) : 1.0; colourNow = target.colour;
        if (appliedClean) { lin.request(target); built = target; needBuild = false; }
    }

    void process(const float *inL, const float *inR, float *outL, float *outR, int n, const float *scL = nullptr, const float *scR = nullptr) {
        int done = 0;
        while (done < n) { int c = std::min(kChunk, n - done); chunk(inL + done, inR + done, outL + done, outR + done, c, scL ? scL + done : nullptr, scR ? scR + done : (scL ? scL + done : nullptr)); done += c; }
    }

private:
    static constexpr int kChunk = 256; static constexpr uint32_t kDelay = 1 << 17;
    struct BandRT {
        int type = Bell, slope = 1, chan = Stereo; bool active = false, dyn = false, tracking = false;
        double lf = 10, gdb = 0, lq = -0.5, lf1 = 10, g1 = 0, lq1 = -0.5, w = 0, env = 0, dynDb = 0;   // two glide stages: no kink when a glide starts
        BandDesign d, slice, dInc, sInc; Svf det; int ramp = 0; bool sliceOn = false;
        SvfState st[2][4], sh[2][4], sc[2][2], ds[2];
        bool designed = false;
    };

    double targetGain() const { return std::pow(10.0, (target.autoLevel ? autoDb : 0) / 20.0); }
    double targetOut() const { return target.power ? std::pow(10.0, target.outDb / 20.0) : 1.0; }
    double targetMix() const { return target.power ? std::clamp(target.mix, 0.0, 1.0) : 0.0; }
    bool structDiffers(int b) const {
        const BandSet &t = target.band[b]; const BandRT &r = rt[b];
        bool act = t.used && t.on, dyn = t.dyn && hasGain(t.type);
        return r.active != act || r.type != t.type || r.slope != t.slope || r.chan != t.chan || r.dyn != dyn;
    }
    void applyStruct(int b) {
        const BandSet &t = target.band[b]; BandRT &r = rt[b];
        r.active = t.used && t.on; r.type = t.type; r.slope = t.slope; r.chan = t.chan; r.dyn = t.dyn && hasGain(t.type);
        std::memset(r.st, 0, sizeof r.st); std::memset(r.sh, 0, sizeof r.sh); std::memset(r.sc, 0, sizeof r.sc); std::memset(r.ds, 0, sizeof r.ds);
        r.env = 0; r.dynDb = 0; r.designed = false;
    }
    void snapBand(int b) {
        const BandSet &t = target.band[b]; BandRT &r = rt[b];
        r.lf = r.lf1 = std::log2(clampF(t.freq, sr)); r.gdb = r.g1 = t.gain; r.lq = r.lq1 = std::log2(std::max(0.05, t.q)); redesign(b, true);
    }
    void redesign(int b, bool solo, bool glide = false) {
        BandRT &r = rt[b]; double f = std::exp2(r.lf), q = std::exp2(r.lq);
        BandDesign nd = designBand(r.type, r.slope, f, q, r.gdb + r.dynDb, sr);
        if (glide && nd.n == r.d.n) { rampInc(r.d, nd, r.dInc, 4); r.ramp = 4; } else { r.d = nd; r.ramp = 0; }
        if (solo) { BandDesign ns = designSlice(r.type, f, q, sr); if (glide && r.sliceOn && ns.n == r.slice.n) rampInc(r.slice, ns, r.sInc, 4); else { r.slice = ns; r.sInc = BandDesign(); r.sInc.n = ns.n; } r.sliceOn = true; }
        if (r.dyn) r.det = design(kBP, f, sr, q, 0);
        r.designed = true;
    }

    // one band over a chunk: the main path (buf, unless clean mode carries it) and its solo part (from sIn into acc)
    void runBand(int b, float *const *buf, const float *const *sIn, float *const *acc, int n, bool runMain, int soloKind /*0 none, 1 slice, 2 change*/) {
        BandRT &r = rt[b]; const BandSet &t = target.band[b];
        bool differs = structDiffers(b);
        double wT = differs ? 0.0 : (r.active ? 1.0 : 0.0);
        if (differs && r.w <= 0) { applyStruct(b); snapBand(b); wT = r.active ? 1.0 : 0.0; differs = false; }
        if (r.w <= 0 && wT <= 0 && soloKind != 1) { r.w = 0; return; }
        r.tracking = t.track;
        double hzT = t.track && pitchHeld > 0 ? pitchHeld * t.trackMul : t.freq;
        double tlf = std::log2(clampF(hzT, sr)), tg = t.gain, tlq = std::log2(std::max(0.05, t.q));
        double aA = 1 - std::exp(-1.0 / (std::max(0.1, t.att) * 0.001 * sr)), aR = 1 - std::exp(-1.0 / (std::max(1.0, t.rel) * 0.001 * sr));
        const float *const *det = t.sideExt && scBuf[0] ? scBuf : (const float *const *)buf;
        if (noSmoothing) { r.lf = r.lf1 = tlf; r.gdb = r.g1 = tg; r.lq = r.lq1 = tlq; r.w = wT; redesign(b, soloKind != 0); }
        else if (!r.designed) redesign(b, soloKind != 0);
        else if (soloKind != 0 && !r.sliceOn) { double f = std::exp2(r.lf), q = std::exp2(r.lq); r.slice = designSlice(r.type, f, q, sr); r.sInc = BandDesign(); r.sInc.n = r.slice.n; r.sliceOn = true; }
        if (soloKind == 0) r.sliceOn = false;
        int c0 = r.chan == Side ? 1 : 0, c1 = r.chan == Mid ? 0 : 1;
        for (int i = 0; i < n; i++) {
            if ((i & 3) == 0 && !noSmoothing) {
                bool moving = std::fabs(r.lf - tlf) > 1e-7 || std::fabs(r.gdb - tg) > 1e-6 || std::fabs(r.lq - tlq) > 1e-7 || r.lf1 != tlf || r.g1 != tg || r.lq1 != tlq;
                if (moving || r.dyn) {
                    if (moving) {
                        r.lf1 += (tlf - r.lf1) * a4; r.g1 += (tg - r.g1) * a4; r.lq1 += (tlq - r.lq1) * a4;
                        if (std::fabs(r.lf1 - tlf) < 1e-7) r.lf1 = tlf; if (std::fabs(r.g1 - tg) < 1e-6) r.g1 = tg; if (std::fabs(r.lq1 - tlq) < 1e-7) r.lq1 = tlq;
                        r.lf += (r.lf1 - r.lf) * a4; r.gdb += (r.g1 - r.gdb) * a4; r.lq += (r.lq1 - r.lq) * a4;
                        if (std::fabs(r.lf - tlf) < 1e-7 && r.lf1 == tlf) r.lf = tlf; if (std::fabs(r.gdb - tg) < 1e-6 && r.g1 == tg) r.gdb = tg; if (std::fabs(r.lq - tlq) < 1e-7 && r.lq1 == tlq) r.lq = tlq;
                    }
                    if (r.dyn) {
                        double envDb = 10 * std::log10(r.env + 1e-12), over = std::max(0.0, envDb - t.thr);
                        r.dynDb = (t.range < 0 ? -1 : 1) * std::min(std::fabs(t.range), over * 0.75);
                    }
                    redesign(b, soloKind != 0, true);
                }
            }
            if (r.ramp > 0) { rampStep(r.d, r.dInc); if (r.sliceOn) rampStep(r.slice, r.sInc); r.ramp--; }
            double we = r.w * r.w * (3 - 2 * r.w);           // fades follow a smooth S, so their ends make no click
            if (!noSmoothing) { if (r.w < wT) r.w = std::min(wT, r.w + wStep); else if (r.w > wT) r.w = std::max(wT, r.w - wStep); }
            if (r.dyn) {          // the detector listens to the band's own slice of what reaches it
                double p = 0; for (int c = c0; c <= c1; c++) { double bp, lp; tick2(r.det, r.ds[c], det[c][i], bp, lp); p += r.det.k * r.det.k * (bp * bp + lp * lp); }
                r.env += (p - r.env) * (p > r.env ? aA : aR);
            }
            if (runMain && r.w > 0) for (int c = c0; c <= c1; c++) {
                double x = buf[c][i], y = x; for (int k = 0; k < r.d.n; k++) y = tick(r.d.st[k], r.st[c][k], y);
                buf[c][i] = (float)(x + we * (y - x));
            }
            if (soloKind == 1) for (int c = c0; c <= c1; c++) {
                double y = sIn[c][i]; for (int k = 0; k < r.slice.n; k++) y = tick(r.slice.st[k], r.sc[c][k], y); acc[c][i] += (float)y;
            } else if (soloKind == 2) for (int c = c0; c <= c1; c++) {
                double x = sIn[c][i], y = x; for (int k = 0; k < r.d.n; k++) y = tick(r.d.st[k], r.sh[c][k], y);
                acc[c][i] += (float)(we * (x - y));
            }
        }
        if (differs && r.w <= 0) { applyStruct(b); snapBand(b); }
        shared.dynDb[b].store((float)r.dynDb, std::memory_order_relaxed);
        shared.trackHz[b].store((float)std::exp2(r.lf), std::memory_order_relaxed);
    }

    void chunk(const float *inL, const float *inR, float *outL, float *outR, int n, const float *scL, const float *scR) {
        float m[kChunk], s[kChunk], dm[kChunk], ds[kChunk], am[kChunk], as[kChunk], scm[kChunk], scs[kChunk];
        double inT = target.power ? std::pow(10.0, target.inDb / 20.0) : 1.0; float pk0 = 0, pk1 = 0;
        for (int i = 0; i < n; i++) {                       // the input trim, then the middle and the sides
            if (noSmoothing) inLin = inT; else inLin += (inT - inLin) * aGain;
            float l = (float)(inL[i] * inLin), r = (float)(inR[i] * inLin);
            m[i] = 0.5f * (l + r); s[i] = 0.5f * (l - r); pk0 = std::max(pk0, std::fabs(l)); pk1 = std::max(pk1, std::fabs(r));
        }
        if (pk0 > shared.inPk[0].load(std::memory_order_relaxed)) shared.inPk[0].store(pk0, std::memory_order_relaxed);
        if (pk1 > shared.inPk[1].load(std::memory_order_relaxed)) shared.inPk[1].store(pk1, std::memory_order_relaxed);
        scBuf[0] = scBuf[1] = nullptr;                      // the sidechain input, as middle and sides
        if (scL) { float pk = 0; for (int i = 0; i < n; i++) { scm[i] = 0.5f * (scL[i] + scR[i]); scs[i] = 0.5f * (scL[i] - scR[i]); pk = std::max(pk, std::fabs(scL[i])); }
                   scBuf[0] = scm; scBuf[1] = scs; shared.scLive.store(pk > 0 ? 1 : 0, std::memory_order_relaxed); }
        else shared.scLive.store(0, std::memory_order_relaxed);
        // the singer's note: only while a band tracks it or the window asks
        bool anyTrack = false; for (int b = 0; b < kMaxBands; b++) anyTrack |= target.band[b].used && target.band[b].on && target.band[b].track;
        int want = shared.wantPitch.load(std::memory_order_relaxed);
        if (anyTrack || want > 0) {
            if (pitch.push(m, n)) { if (pitch.conf > 0.5) pitchHeld = pitch.hz; shared.pitchHz.store(pitch.conf > 0.5 ? (float)pitch.hz : 0.0f, std::memory_order_relaxed); shared.pitchConf.store((float)pitch.conf, std::memory_order_relaxed); }
            if (want > 0) shared.wantPitch.store(want - 1, std::memory_order_relaxed);
        }
        uint32_t w0 = shared.written.load(std::memory_order_relaxed);
        for (int i = 0; i < n; i++) shared.pre[(w0 + i) & (kRing - 1)] = m[i];

        // a change of mode (clean master, colour on/off) fades everything out, switches, fades back in
        bool wantClean = target.clean, wantColour = target.colour > 0.0005;
        bool modeChange = wantClean != appliedClean || wantColour != appliedColour;
        // clean mode: ask the helper for a new long filter when the static bands changed (at most every 2048 samples)
        sinceBuild += n; sinceAuto += n;
        if (appliedClean && sinceBuild >= 2048 && (needBuild || staticChanged())) { if (lin.request(target)) { built = target; sinceBuild = 0; needBuild = false; } }
        if (sinceAuto >= 1024 && target.autoLevel && !sameBands(target, autoFor)) { autoDb = autoLevelDb(target, sr); autoFor = target; sinceAuto = 0; }

        // the solo's input: the same sound, as late as the main path is
        int sDelay = latency();
        for (int i = 0; i < n; i++) {
            dly[0][dpos] = m[i]; dly[1][dpos] = s[i];
            uint32_t rp = (dpos - (uint32_t)sDelay) & (kDelay - 1);
            dm[i] = dly[0][rp]; ds[i] = dly[1][rp]; dpos = (dpos + 1) & (kDelay - 1);
        }
        std::memset(am, 0, sizeof(float) * n); std::memset(as, 0, sizeof(float) * n);

        // who is soloed: the stay-on buttons and the held band (kept through the fade-out so it does not cut off)
        int aMode = shared.audMode.load(std::memory_order_relaxed), aBand = shared.audBand.load(std::memory_order_relaxed);
        bool anySolo = aMode != 0;
        for (int b = 0; b < kMaxBands; b++) if (target.band[b].used && target.band[b].solo) anySolo = true;
        if (anySolo) { lastAudMode = aMode; lastAudBand = aBand; lastListen = target.listen; for (int b = 0; b < kMaxBands; b++) lastSolo[b] = target.band[b].used && target.band[b].solo; }
        bool soloRunning = anySolo || soloMix > 0;
        if (anySolo && soloMix <= 0) { for (auto &r : rt) std::memset(r.sc, 0, sizeof r.sc), std::memset(r.sh, 0, sizeof r.sh); sl[0] = sl[1] = SvfState(); inPow = solPow = 0; }

        float *buf[2] = {m, s}; const float *sIn[2] = {dm, ds}; float *acc[2] = {am, as};
        if (appliedClean) lin.process(m, s, n);
        for (int b = 0; b < kMaxBands; b++) {
            int kind = 0;
            if (soloRunning) {
                bool on = anySolo ? ((target.band[b].used && target.band[b].solo) || (aMode == 1 && aBand == b)) : (lastSolo[b] || (lastAudMode == 1 && lastAudBand == b));
                if (on) kind = (anySolo ? target.listen : lastListen) == ListenChange ? 2 : 1;
            }
            bool runMain = !appliedClean || rt[b].dyn || rt[b].tracking || isLive(target.band[b]);
            if (appliedClean && !runMain && kind == 0 && !structDiffers(b)) { rt[b].w = rt[b].active ? 1 : 0; continue; }
            runBand(b, buf, sIn, acc, n, runMain, kind);
        }
        // the searchlight: a band-pass roaming before any band is there
        if (soloRunning && (anySolo ? aMode : lastAudMode) == 2) {
            double tlf = std::log2(clampF(shared.audFreq.load(), sr)), tlq = std::log2(std::max(0.2f, shared.audQ.load()));
            if (!slInit) { slf = slf1 = tlf; slq = slq1 = tlq; slc.n = 1; slc.st[0] = design(kBP, std::exp2(slf), sr, std::exp2(slq), 0); slInit = true; }
            for (int i = 0; i < n; i++) {
                if ((i & 3) == 0) { slf1 += (tlf - slf1) * a4; slq1 += (tlq - slq1) * a4; slf += (slf1 - slf) * a4; slq += (slq1 - slq) * a4;
                    BandDesign nd; nd.n = 1; nd.st[0] = design(kBP, std::exp2(slf), sr, std::exp2(slq), 0); rampInc(slc, nd, slInc, 4); }
                rampStep(slc, slInc);
                for (int c = 0; c < 2; c++) acc[c][i] += (float)tick(slc.st[0], sl[c], sIn[c][i]);
            }
        } else slInit = false;

        // colour, at twice the rate
        if (appliedColour) for (int i = 0; i < n; i++) {
            colourNow += (target.colour - colourNow) * aGain;
            double dr, bi; Colour::amounts(std::max(0.0, colourNow), dr, bi);
            m[i] = (float)colour[0].process(m[i], dr, bi, colourOversample); s[i] = (float)colour[1].process(s[i], dr, bi, colourOversample);
        }

        double gT = targetGain(), oT = targetOut(), mT = targetMix(); float po0 = 0, po1 = 0;
        uint32_t w1 = w0;
        for (int i = 0; i < n; i++) {
            gainLin += (gT - gainLin) * aGain; outLin += (oT - outLin) * aGain; wetMix += (mT - wetMix) * aGain;
            if (noSmoothing) { outLin = oT; wetMix = mT; }
            if (modeChange) gFade = std::max(0.0, gFade - fadeStep); else if (gFade < 1) gFade = std::min(1.0, gFade + fadeStep);
            if (anySolo) soloMix = std::min(1.0, soloMix + soloStep); else soloMix = std::max(0.0, soloMix - soloStep);
            double L = ((m[i] + s[i]) * gainLin * wetMix + (dm[i] + ds[i]) * (1 - wetMix)) * outLin,
                   R = ((m[i] - s[i]) * gainLin * wetMix + (dm[i] - ds[i]) * (1 - wetMix)) * outLin;
            if (soloMix > 0 || anySolo) {
                double pi = dm[i] * (double)dm[i] + ds[i] * (double)ds[i], po = am[i] * (double)am[i] + as[i] * (double)as[i];
                inPow += (pi - inPow) * aPow; solPow += (po - solPow) * aPow;
                double gt = soloLevelMatch ? std::clamp(std::sqrt(0.25 * inPow / (solPow + 1e-20)), 1.0, 8.0) : 1.0;
                soloGain += (gt - soloGain) * (soloLevelMatch ? aSolo : 1.0);
                double sL = (am[i] + as[i]) * soloGain, sR = (am[i] - as[i]) * soloGain;
                if (soloLevelMatch) { sL = ceiling(sL); sR = ceiling(sR); }     // a soft ceiling over -1 dB: never louder than full scale
                double x = soloMix * soloMix * (3 - 2 * soloMix); L = L * (1 - x) + sL * x; R = R * (1 - x) + sR * x;
            }
            double gf = gFade * gFade * (3 - 2 * gFade); outL[i] = (float)(L * gf); outR[i] = (float)(R * gf);
            po0 = std::max(po0, std::fabs(outL[i])); po1 = std::max(po1, std::fabs(outR[i]));
            shared.post[(w1++) & (kRing - 1)] = 0.5f * (outL[i] + outR[i]);
            if (modeChange && gFade <= 0) {        // silent now: switch
                bool wasClean = appliedClean;
                appliedClean = wantClean; appliedColour = wantColour; modeChange = false;
                colour[0].clear(); colour[1].clear(); colourNow = target.colour;
                if (appliedClean && !wasClean) { lin.clear(); needBuild = true; sinceBuild = 1 << 20; }
                if (!appliedClean) for (auto &r : rt) std::memset(r.st, 0, sizeof r.st);
            }
        }
        if (po0 > shared.outPk[0].load(std::memory_order_relaxed)) shared.outPk[0].store(po0, std::memory_order_relaxed);
        if (po1 > shared.outPk[1].load(std::memory_order_relaxed)) shared.outPk[1].store(po1, std::memory_order_relaxed);
        shared.written.store(w0 + n, std::memory_order_release);
        shared.soloMix.store((float)soloMix, std::memory_order_relaxed);
    }
    static double ceiling(double x) { double a = std::fabs(x); if (a <= 0.89) return x; return (x < 0 ? -1 : 1) * (0.89 + 0.11 * std::tanh((a - 0.89) / 0.11)); }
    bool staticChanged() const {
        for (int b = 0; b < kMaxBands; b++) {
            const BandSet &x = target.band[b], &y = built.band[b];
            bool ax = x.used && x.on && !isLive(x), ay = y.used && y.on && !isLive(y);
            if (ax != ay) return true;
            if (ax && (x.type != y.type || x.freq != y.freq || x.gain != y.gain || x.q != y.q || x.slope != y.slope || x.chan != y.chan)) return true;
        }
        return false;
    }

    double sr = 48000, a4 = 0.01, wStep = 0.004, fadeStep = 0.003, soloStep = 0.002, aGain = 0.001, aPow = 1e-4, aSolo = 1e-3, aAtt = 0.004, aRel = 2e-4;
    Settings target, built, autoFor;
    BandRT rt[kMaxBands];
    LinPhase lin; Colour colour[2];
    std::vector<float> dly[2]; uint32_t dpos = 0;
    bool appliedClean = false, appliedColour = false, needBuild = true;
    double inLin = 1, outLin = 1, wetMix = 1, pitchHeld = 0; Pitch pitch; const float *scBuf[2] = {nullptr, nullptr};
    double gFade = 1, gainLin = 1, autoDb = 0, colourNow = 0;
    int sinceBuild = 0, sinceAuto = 0;
    double soloMix = 0, inPow = 0, solPow = 0, soloGain = 1;
    bool lastSolo[kMaxBands] = {}; int lastAudMode = 0, lastAudBand = -1, lastListen = 0;
    SvfState sl[2]; BandDesign slc, slInc; double slf = 10, slq = 1, slf1 = 10, slq1 = 1; bool slInit = false;
};

// ---------------------------------------------------------------- the spectrum, as the window and the board read it
constexpr int kBins = 120;                                   // twelfths of an octave from 20 Hz to 20.5 kHz
inline double binFreq(int i) { return 20.0 * std::pow(2.0, (i + 0.5) / 12.0); }

class Analyzer {
public:
    static constexpr int LOG2N = 13, N = 1 << LOG2N;
    Analyzer() { fft = vDSP_create_fftsetup(LOG2N, FFT_RADIX2); w.resize(N); vDSP_hann_window(w.data(), N, vDSP_HANN_NORM); wsum = 0; for (float v : w) wsum += v; t.resize(N); re.resize(N / 2); im.resize(N / 2); pw.resize(N / 2); }
    ~Analyzer() { vDSP_destroy_fftsetup(fft); }
    Analyzer(const Analyzer &) = delete;
    // the last N samples of a ring; dB where a full-scale sine reads 0
    void compute(const float *ring, uint32_t written, double sr, float *outDb) {
        for (int i = 0; i < N; i++) t[i] = ring[(written - N + i) & (kRing - 1)] * w[i];
        DSPSplitComplex z{re.data(), im.data()};
        vDSP_ctoz(reinterpret_cast<const DSPComplex *>(t.data()), 2, &z, 1, N / 2);
        vDSP_fft_zrip(fft, &z, 1, LOG2N, FFT_FORWARD);
        double norm = 1.0 / wsum;                            // zrip's 2x and the one-sided 2x cancel the window's 1/2
        for (int k = 1; k < N / 2; k++) pw[k] = (float)((re[k] * (double)re[k] + im[k] * (double)im[k]) * norm * norm);
        pw[0] = 0;
        for (int i = 0; i < kBins; i++) {
            double f0 = 20 * std::pow(2.0, i / 12.0), f1 = f0 * std::pow(2.0, 1 / 12.0);
            double k0 = f0 * N / sr, k1 = f1 * N / sr; double best = 0;
            int a = std::max(1, (int)std::ceil(k0)), b = std::min(N / 2 - 1, (int)std::floor(k1));
            if (a <= b) for (int k = a; k <= b; k++) best = std::max(best, (double)pw[k]);
            else { double kc = 0.5 * (k0 + k1); int k = std::clamp((int)kc, 1, N / 2 - 2); double fr = kc - k; best = pw[k] * (1 - fr) + pw[k + 1] * fr; }
            outDb[i] = (float)(10 * std::log10(best + 1e-14));
        }
    }
private:
    FFTSetup fft; std::vector<float> w, t, re, im, pw; double wsum;
};

// ---------------------------------------------------------------- the board the instances see each other on
static const char *const kLabels[] = {"UNNAMED", "KICK", "808", "BASS", "SNARE", "HATS", "VOCAL", "GUITAR", "KEYS", "DRUMS", "MASTER", "OTHER"};
constexpr int kNumLabels = 12;
struct BoardSlot {
    std::atomic<uint64_t> owner, beat; std::atomic<uint32_t> seq;
    int32_t label; char name[48]; float bins[kBins];
};
struct BoardMem { uint32_t magic, version; BoardSlot slot[32]; };
struct Peer { uint64_t id; int label; char name[48]; float bins[kBins]; };

inline uint64_t nowNs() { static mach_timebase_info_data_t tb = [] { mach_timebase_info_data_t t; mach_timebase_info(&t); return t; }(); return mach_absolute_time() * tb.numer / tb.denom; }

class Board {
public:
    // one mapping per process; shared by every process of this user (so it works if a host runs plugins apart)
    static BoardMem *mem() {
        static BoardMem *m = [] () -> BoardMem * {
            int fd = shm_open("/frosteq.board.v1", O_RDWR | O_CREAT, 0600);
            if (fd < 0) { static BoardMem local{}; return &local; }
            struct stat st; fstat(fd, &st);
            if ((size_t)st.st_size < sizeof(BoardMem)) ftruncate(fd, sizeof(BoardMem));
            void *p = mmap(nullptr, sizeof(BoardMem), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); close(fd);
            if (p == MAP_FAILED) { static BoardMem local{}; return &local; }
            auto *b = static_cast<BoardMem *>(p);
            if (b->magic != 0xF0E9B0A1u) { b->version = 1; b->magic = 0xF0E9B0A1u; }
            return b;
        }();
        return m;
    }
    explicit Board(uint64_t myId) : id(myId) {}
    ~Board() { leave(); }
    void publish(int label, const char *name, const float *bins) {
        BoardMem *b = mem(); uint64_t t = nowNs();
        if (slot < 0 || b->slot[slot].owner.load() != id) {
            slot = -1;
            for (int i = 0; i < 32 && slot < 0; i++) {
                uint64_t o = b->slot[i].owner.load(), beat = b->slot[i].beat.load();
                if (o == 0 || (int64_t)(t - beat) > 5000000000LL) if (b->slot[i].owner.compare_exchange_strong(o, id)) slot = i;
            }
            if (slot < 0) return;
        }
        BoardSlot &s = b->slot[slot];
        s.seq.fetch_add(1); s.label = label; std::strncpy(s.name, name ? name : "", sizeof s.name - 1); s.name[sizeof s.name - 1] = 0;
        std::memcpy(s.bins, bins, sizeof s.bins); s.seq.fetch_add(1); s.beat.store(t);
    }
    void leave() { if (slot >= 0) { BoardMem *b = mem(); uint64_t o = id; b->slot[slot].owner.compare_exchange_strong(o, 0); slot = -1; } }
    // every other live instance (heard from in the last 1.5 s)
    int peers(Peer *out, int max) const {
        BoardMem *b = mem(); uint64_t t = nowNs(); int n = 0;
        for (int i = 0; i < 32 && n < max; i++) {
            BoardSlot &s = b->slot[i]; uint64_t o = s.owner.load();
            if (!o || o == id || (int64_t)(t - s.beat.load()) > 1500000000LL) continue;
            for (int tries = 0; tries < 4; tries++) {
                uint32_t a = s.seq.load(); if (a & 1) continue;
                Peer p; p.id = o; p.label = s.label; std::memcpy(p.name, s.name, sizeof p.name); std::memcpy(p.bins, s.bins, sizeof p.bins);
                if (s.seq.load() == a) { out[n++] = p; break; }
            }
        }
        return n;
    }
    uint64_t myId() const { return id; }
private:
    uint64_t id; int slot = -1;
};

// where two sounds fight in the low end: both strong (within 15 dB of their own loudest point under 320 Hz) at the
// same twelfth of an octave. Returns false when they do not. The carve: a bell at the centre, as wide as the fight.
struct Clash { bool found = false; double lo = 0, hi = 0, centre = 0; bool zone[kBins] = {}; };
inline Clash findClash(const float *mine, const float *theirs) {
    Clash c; float ma = -200, mb = -200; int top = 0;
    for (int i = 0; i < kBins; i++) if (binFreq(i) <= 320) { ma = std::max(ma, mine[i]); mb = std::max(mb, theirs[i]); top = i; }
    if (ma < -70 || mb < -70) return c;
    double best = -1e9; int at = -1;
    for (int i = 0; i <= top; i++) {
        if (binFreq(i) < 25) continue;
        bool both = mine[i] > ma - 15 && theirs[i] > mb - 15;
        c.zone[i] = both;
        if (both) { double v = std::min(mine[i] - ma, theirs[i] - mb); if (v > best) { best = v; at = i; } }
    }
    if (at < 0) return c;
    int lo = at, hi = at; while (lo > 0 && c.zone[lo - 1]) lo--; while (hi < top && c.zone[hi + 1]) hi++;
    for (int i = 0; i < kBins; i++) if (i < lo || i > hi) c.zone[i] = false;
    c.found = true; c.centre = binFreq(at); c.lo = 20 * std::pow(2.0, lo / 12.0); c.hi = 20 * std::pow(2.0, (hi + 1) / 12.0);
    return c;
}
inline BandSet carveBand(const Clash &c) {
    BandSet b; b.used = true; b.on = true; b.type = Bell; b.freq = c.centre; b.gain = -4.5;
    b.q = std::clamp(c.centre / std::max(1.0, c.hi - c.lo), 0.8, 4.0); return b;
}

} // namespace frosteq
