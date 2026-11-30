// Reads one recording of the measurement signal (tools/bbmeasure.hpp) into numbers: where the sync is, whether the
// interface clipped, the floor, the response from both sweeps, the three staircases, the recovery after a burst and the
// click's tail. Used by tools/bbmeasure-read.cpp (prints his takes) and tools/bassbreaker15test.cpp (reads his takes AND
// the plugin's engine playing the same file, with this same code, so the two are compared like for like). Test tools only.
// Levels are dBFS of the recording; inputs are dBFS of the test file.
#pragma once
#include "bbmeasure.hpp"
#include "../../PedalCircuits/tools/testkit.hpp"

namespace bbmeasure {

inline double dBv(double v) { return 20 * std::log10(std::max(v, 1e-12)); }
inline const std::vector<double> &sweepFreqs() {
    static const std::vector<double> f = {40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000};
    return f;
}
struct StepRead { double inDb, hz, outDb, h2, h3, all; };      // harmonics as a share of the fundamental
struct Reading {
    long delay = 0; double peakDb = 0, floorDb = 0, hum60 = 0, hum120 = 0, hum180 = 0; long clipped = 0;
    std::vector<double> sweepLow, sweepHigh;                    // dB re the file, at sweepFreqs()
    std::vector<StepRead> s440, s110, s1760;
    std::vector<double> recoveryDb; double probeDb = 0, probeUnderBurstDb = 0;   // at kRecoveryMs after the burst, re settled
    std::vector<double> tailDb; double clickDb = 0;             // each 0.1 s after the click, re the click's own 0.1 s
};
inline const std::vector<double> &recoveryMs() { static const std::vector<double> m = {10, 30, 60, 100, 160, 250, 400, 700}; return m; }

inline double toneAmp(const std::vector<float> &y, long a, long n, double hz) {      // amplitude of hz in y[a, a+n), Hann window
    if (a < 0 || a + n > (long)y.size()) return 0;
    testkit::LockIn L; for (long i = 0; i < n; i++) L.add(y[a + i], 2 * M_PI * hz * i / kFs, 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)));
    return std::abs(L.val());
}
inline double rmsOf(const std::vector<float> &y, long a, long n) {
    if (a < 0) a = 0; if (a + n > (long)y.size()) n = (long)y.size() - a; if (n <= 0) return 0;
    double e = 0; for (long i = 0; i < n; i++) e += (double)y[a + i] * y[a + i]; return std::sqrt(e / n);
}

// `delay` < 0: find the sync; otherwise the recording is known to start that many samples late (a take too quiet to find)
inline Reading read(const std::vector<float> &y, const Signal &s, long delay = -1) {
    Reading r; auto seg = [&](const char *name) -> const Seg * { for (auto &g : s.segs) if (g.name == name) return &g; return nullptr; };
    const long d = delay >= 0 ? delay : findSync(y) - (long)std::lround(seg("sync")->start * kFs); r.delay = d;
    auto at = [&](double sec) { return (long)std::lround(sec * kFs) + d; };
    double pk = 0; for (float v : y) { pk = std::max(pk, (double)std::fabs(v)); if (std::fabs(v) >= 0.999f) r.clipped++; }
    r.peakDb = dBv(pk); r.floorDb = dBv(rmsOf(y, at(0.05), 19200));
    r.hum60 = dBv(toneAmp(y, at(0.05), 19200, 60)); r.hum120 = dBv(toneAmp(y, at(0.05), 19200, 120)); r.hum180 = dBv(toneAmp(y, at(0.05), 19200, 180));
    // the sweeps, read coherently: the recording times the sweep's own sine and cosine, summed over an 80 ms Hann window
    // where the sweep passes each frequency. Only what follows the sweep's phase counts, so hiss and hum 40 dB above a
    // broadband reading drop out (take 1 at minimum input gain: the quiet sweep sat AT the hiss).
    for (const char *name : {"sweep low", "sweep high"}) {
        const Seg *g = seg(name); auto &out = std::string(name) == "sweep low" ? r.sweepLow : r.sweepHigh;
        for (double hz : sweepFreqs()) {
            const double t = kSweepSeconds * std::log(hz / kSweepF1) / std::log(kSweepF2 / kSweepF1);
            const long n = (long)(0.08 * kFs), o = (long)((g->start + t) * kFs) - n / 2;
            double I = 0, Q = 0, W = 0;
            for (long i = 0; i < n; i++) {
                const long j = o + i + d; if (j < 0 || j >= (long)y.size()) continue;
                const double ph = sweepPhase((o + i) / kFs - g->start), win = 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1));
                I += win * y[j] * std::sin(ph); Q += win * y[j] * std::cos(ph); W += win;
            }
            out.push_back(dBv(2 * std::hypot(I, Q) / W / amp(g->db)));
        }
    }
    for (const char *name : {"step 440", "step 110", "step 1760"}) {
        auto &out = std::string(name) == "step 440" ? r.s440 : std::string(name) == "step 110" ? r.s110 : r.s1760;
        for (auto &g : s.segs) if (g.name == name) {
            const long n = (long)((g.dur - 0.12) * kFs), a = at(g.start + 0.08);
            const double h1 = toneAmp(y, a, n, g.hz); double all = 0;
            for (int h = 2; h <= 10 && h * g.hz < 20000; h++) all += std::pow(toneAmp(y, a, n, h * g.hz), 2);
            out.push_back({g.db, g.hz, dBv(h1), toneAmp(y, a, n, 2 * g.hz) / std::max(h1, 1e-12), toneAmp(y, a, n, 3 * g.hz) / std::max(h1, 1e-12), std::sqrt(all) / std::max(h1, 1e-12)});
        }
    }
    {   const Seg *g = seg("recovery"); const double end = toneAmp(y, at(g->start + 1.7), 14400, 2000);
        for (double ms : recoveryMs()) r.recoveryDb.push_back(dBv(toneAmp(y, at(g->start + 0.6 + ms / 1000), 1440, 2000) / std::max(end, 1e-12)));
        r.probeDb = dBv(end); r.probeUnderBurstDb = dBv(toneAmp(y, at(g->start + 0.3), 9600, 2000) / std::max(end, 1e-12)); }
    {   const Seg *g = seg("click and tail"); const double c0 = rmsOf(y, at(g->start), 4800); r.clickDb = dBv(c0);
        for (int i = 1; i <= 24; i++) r.tailDb.push_back(dBv(rmsOf(y, at(g->start + 0.1 * i), 4800) / std::max(c0, 1e-12))); }
    return r;
}

}  // namespace bbmeasure
