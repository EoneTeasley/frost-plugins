// THE BASSBREAKER MEASUREMENT SIGNAL: one 37-second test file played into his real Bassbreaker 30R's INPUT while its
// DIRECT OUT is recorded (MUTE on: the speaker is silent), once per dial setting on the sheet (measure/README.md).
// This header IS the signal: tools/bbmeasure-make.cpp writes it to a WAV, and the tool that reads his recordings
// includes the same table, so a segment's place and level are never typed twice. Test tools only.
// Levels are in dBFS of the FILE. What that is in volts at the amp depends on the interface (README: his Scarlett Solo
// 3rd Gen with its big knob at full is +15.5 dBu at 0 dBFS balanced; take 0 on the sheet measures what the guitar
// cable really carries), so the staircases run from -84 to -6 dBFS to cover 0.3 mV to 1 V either way.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace bbmeasure {

constexpr double kFs = 48000.0;
struct Seg { std::string name; double start, dur; double db; double hz; };   // seconds; db = its level (dBFS peak); hz where one applies
struct Signal { std::vector<float> x; std::vector<Seg> segs; };

inline double amp(double db) { return std::pow(10.0, db / 20.0); }
constexpr double kSyncDb = -36, kSweepLowDb = -72, kSweepHighDb = -48, kSweepF1 = 20, kSweepF2 = 20000, kSweepSeconds = 5;
constexpr double kBurstDb = -12, kProbeDb = -66, kClickDb = -24, kPluckDb = -24;
constexpr int kSteps440 = 14;                       // -84 .. -6 dBFS in 6 dB steps
constexpr int kStepsSide = 7;                       // -78 .. -6 dBFS in 12 dB steps, at 110 Hz and at 1760 Hz
inline double step440Db(int k) { return -84.0 + 6.0 * k; }
inline double stepSideDb(int k) { return -78.0 + 12.0 * k; }

// the sweep's frequency at time t into it, and its phase (exponential sine sweep)
inline double sweepHz(double t) { return kSweepF1 * std::pow(kSweepF2 / kSweepF1, t / kSweepSeconds); }
inline double sweepPhase(double t) {
    const double L = kSweepSeconds / std::log(kSweepF2 / kSweepF1);
    return 2 * M_PI * kSweepF1 * L * (std::exp(t / L) - 1);
}
// the sync chirp alone (what a recording is searched for): 500 Hz to 5 kHz in a quarter second
inline std::vector<float> syncChirp() {
    const int n = (int)(0.25 * kFs); std::vector<float> c(n);
    for (int i = 0; i < n; i++) {
        const double t = i / kFs, w = 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1));
        c[i] = (float)(amp(kSyncDb) * w * std::sin(2 * M_PI * (500 * t + 0.5 * (4500 / 0.25) * t * t)));
    }
    return c;
}

inline Signal make() {
    Signal s; auto &x = s.x;
    auto now = [&] { return x.size() / kFs; };
    auto silence = [&](double sec) { x.insert(x.end(), (size_t)std::lround(sec * kFs), 0.f); };
    // a tone of `sec` seconds with 10 ms raised-cosine ends
    auto tone = [&](double hz, double db, double sec) {
        const int n = (int)std::lround(sec * kFs), e = (int)(0.010 * kFs);
        for (int i = 0; i < n; i++) {
            const double w = i < e ? 0.5 - 0.5 * std::cos(M_PI * i / e) : i >= n - e ? 0.5 - 0.5 * std::cos(M_PI * (n - 1 - i) / e) : 1.0;
            x.push_back((float)(amp(db) * w * std::sin(2 * M_PI * hz * i / kFs)));
        }
    };
    auto mark = [&](const char *name, double start, double db, double hz) { s.segs.push_back({name, start, now() - start, db, hz}); };
    uint32_t seed = 0x30B30B;                       // the noise is the same in every copy of the file
    auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (double)(seed >> 8) / 8388608.0 - 1.0; };

    silence(0.5);
    { const double t0 = now(); auto c = syncChirp(); x.insert(x.end(), c.begin(), c.end()); mark("sync", t0, kSyncDb, 0); silence(0.25); }
    for (double db : {kSweepLowDb, kSweepHighDb}) {
        const double t0 = now(); const int n = (int)(kSweepSeconds * kFs), e = (int)(0.020 * kFs);
        for (int i = 0; i < n; i++) {
            const double w = i < e ? 0.5 - 0.5 * std::cos(M_PI * i / e) : i >= n - e ? 0.5 - 0.5 * std::cos(M_PI * (n - 1 - i) / e) : 1.0;
            x.push_back((float)(amp(db) * w * std::sin(sweepPhase(i / kFs))));
        }
        mark(db == kSweepLowDb ? "sweep low" : "sweep high", t0, db, 0); silence(0.5);
    }
    for (int k = 0; k < kSteps440; k++) { const double t0 = now(); tone(440, step440Db(k), 0.4); mark("step 440", t0, step440Db(k), 440); }
    silence(0.3);
    for (int k = 0; k < kStepsSide; k++) { const double t0 = now(); tone(110, stepSideDb(k), 0.5); mark("step 110", t0, stepSideDb(k), 110); }
    silence(0.3);
    for (int k = 0; k < kStepsSide; k++) { const double t0 = now(); tone(1760, stepSideDb(k), 0.4); mark("step 1760", t0, stepSideDb(k), 1760); }
    silence(0.3);
    {   // recovery: a quiet 2 kHz probe for 2.1 s with a loud 220 Hz burst over its first 0.6 s: how the probe comes back
        const double t0 = now(); const size_t at = x.size();
        tone(2000, kProbeDb, 2.1);
        const int n = (int)(0.6 * kFs), e = (int)(0.010 * kFs);
        for (int i = 0; i < n; i++) {
            const double w = i < e ? 0.5 - 0.5 * std::cos(M_PI * i / e) : i >= n - e ? 0.5 - 0.5 * std::cos(M_PI * (n - 1 - i) / e) : 1.0;
            x[at + i] += (float)(amp(kBurstDb) * w * std::sin(2 * M_PI * 220 * i / kFs));
        }
        mark("recovery", t0, kBurstDb, 220); silence(0.3);
    }
    {   // a 20 ms burst of noise, then 3 s of nothing: the reverb's tail (and the amp's own hiss)
        const double t0 = now(); const int n = (int)(0.020 * kFs);
        for (int i = 0; i < n; i++) x.push_back((float)(amp(kClickDb) * (0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1))) * rnd()));
        silence(3.0); mark("click and tail", t0, kClickDb, 0);
    }
    {   // plucked strings (Karplus-Strong): six open strings, an E chord, four low chugs. For listening side by side later.
        const double t0 = now(); const int total = (int)(6.0 * kFs); std::vector<double> y(total, 0.0);
        auto pluck = [&](double hz, double at, double sec, double gain) {
            const int N = (int)std::lround(kFs / hz), n0 = (int)(at * kFs), n = (int)(sec * kFs);
            std::vector<double> d(N); double lp = 0;
            for (int i = 0; i < N; i++) { lp += 0.45 * (rnd() - lp); d[i] = lp; }
            int p = 0; double prev = 0;
            for (int i = 0; i < n && n0 + i < total; i++) {
                const double v = d[p]; y[n0 + i] += gain * v;
                d[p] = 0.996 * 0.5 * (v + prev); prev = v; if (++p == N) p = 0;
            }
        };
        const double open[6] = {82.41, 110.0, 146.83, 196.0, 246.94, 329.63};
        for (int k = 0; k < 6; k++) pluck(open[k], 0.35 * k, 1.2, 1.0);
        const double chord[6] = {82.41, 123.47, 164.81, 207.65, 246.94, 329.63};
        for (int k = 0; k < 6; k++) pluck(chord[k], 2.4 + 0.012 * k, 1.6, 0.7);
        for (int c = 0; c < 4; c++) { pluck(82.41, 4.2 + 0.4 * c, 0.35, 1.0); pluck(123.47, 4.2 + 0.4 * c, 0.35, 0.8); }
        double pk = 0; for (double v : y) pk = std::max(pk, std::fabs(v));
        for (int i = 0; i < total; i++) { const double w = i > total - 480 ? (total - i) / 480.0 : 1.0; x.push_back((float)(amp(kPluckDb) * w * y[i] / pk)); }
        mark("plucks", t0, kPluckDb, 0);
    }
    silence(1.0);
    return s;
}

// where the file's sync chirp starts in a recording (samples), by the largest correlation over the first `searchSec`
inline long findSync(const std::vector<float> &rec, double searchSec = 20.0) {
    const auto c = syncChirp(); const long n = (long)c.size(), lim = std::min<long>((long)rec.size() - n, (long)(searchSec * kFs));
    double best = -1; long at = -1;
    for (long o = 0; o < lim; o++) {
        double a = 0; for (long i = 0; i < n; i += 2) a += (double)rec[o + i] * c[i];
        if (std::fabs(a) > best) { best = std::fabs(a); at = o; }
    }
    return at;
}

}  // namespace bbmeasure
