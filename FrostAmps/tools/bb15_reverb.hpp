// The reverb's ring after the test file's loud burst, read the same way from a recording of his amp and from the
// plugin's engine (see tools/bb15-reverb-read.cpp for why the burst and not the click). Test tools only.
#pragma once
#include "bb15_takes.hpp"
#include "bbmeasure_read.hpp"
namespace bb15reverb {
using namespace bbmeasure;
constexpr int kBandCount = 4;
inline constexpr double kLo[kBandCount] = {150, 350, 800, 2600}, kHi[kBandCount] = {350, 800, 1500, 5000};   // around the probe's 2 kHz
struct Ring { double startDb[kBandCount], rt[kBandCount], floorDb[kBandCount]; std::vector<double> steps[kBandCount]; };
inline Ring ring(const std::vector<float> &y, const Signal &s, long delay) {
    const Seg *rec = nullptr, *clk = nullptr; for (auto &q : s.segs) { if (q.name == "recovery") rec = &q; if (q.name == "click and tail") clk = &q; }
    const long d = delay >= 0 ? delay : findSync(y) - (long)std::lround(s.segs[0].start * kFs);
    const long r0 = (long)std::lround(rec->start * kFs) + d, stop = r0 + (long)(0.6 * kFs), click = (long)std::lround(clk->start * kFs) + d;
    Ring r;
    for (int b = 0; b < kBandCount; b++) {
        frost::Biquad h1, h2, l1, l2; h1.highpass(kLo[b], 0.54, kFs); h2.highpass(kLo[b], 1.31, kFs); l1.lowpass(kHi[b], 0.54, kFs); l2.lowpass(kHi[b], 1.31, kFs);
        std::vector<float> f(y.size()); for (size_t i = 0; i < y.size(); i++) f[i] = (float)l2.run(l1.run(h2.run(h1.run(y[i]))));
        const double dry = rmsOf(f, r0 + (long)(0.2 * kFs), (long)(0.35 * kFs));
        const long w = (long)(0.1 * kFs); std::vector<double> t, v;
        for (int k = 0; k < 48; k++) {
            const long a = stop + (long)(0.02 * kFs) + k * w; if (a + w > (long)f.size()) break;
            const double db = dBv(rmsOf(f, a, w) / std::max(dry, 1e-12)); r.steps[b].push_back(db);
            if (!(a < click + (long)(0.05 * kFs) && a + w > click - (long)(0.01 * kFs))) { t.push_back(0.02 + 0.1 * k + 0.05); v.push_back(db); }   // not the window the click is in
        }
        double fl = 0; int nf = 0; for (size_t k = v.size() >= 5 ? v.size() - 5 : 0; k < v.size(); k++) { fl += v[k]; nf++; } r.floorDb[b] = nf ? fl / nf : 0;
        // the straight line: from 0.15 s on, while the level is 6 dB above the floor (least squares)
        double st = 0, sv = 0, stt = 0, stv = 0; int n = 0;
        for (size_t k = 0; k < v.size(); k++) if (t[k] >= 0.15 && v[k] > r.floorDb[b] + 6) { st += t[k]; sv += v[k]; stt += t[k] * t[k]; stv += t[k] * v[k]; n++; }
        if (n >= 3) { const double slope = (n * stv - st * sv) / (n * stt - st * st); r.rt[b] = slope < 0 ? -60 / slope : 0; r.startDb[b] = (sv - slope * st) / n; }
        else { r.rt[b] = 0; r.startDb[b] = 0; }
    }
    return r;
}
// The cleaner place: the end of the file. The last low chug stops 0.25 s before the file's last second of silence, and
// the recorder runs about a second past the file, so there are two seconds of nothing after a loud, guitar-like sound,
// with no probe tone over them. Five bands; each one's level in 0.1 s steps after the chug stops, dB re that band
// while the chug sounded.
constexpr int kEndBands = 5;
inline constexpr double kEndLo[kEndBands] = {150, 350, 800, 1500, 2600}, kEndHi[kEndBands] = {350, 800, 1500, 2600, 5000};
struct EndRing { std::vector<double> steps[kEndBands]; double floorDb[kEndBands]; };
inline EndRing endRing(const std::vector<float> &y, const Signal &s, long delay, const std::vector<float> *quiet = nullptr) {
    const Seg *pl = nullptr; for (auto &q : s.segs) if (q.name == "plucks") pl = &q;
    const long d = delay >= 0 ? delay : findSync(y) - (long)std::lround(s.segs[0].start * kFs);
    const long p0 = (long)std::lround(pl->start * kFs) + d, stop = p0 + (long)(5.75 * kFs);     // the last chug: 5.4 s to 5.75 s into the plucks
    EndRing r;
    for (int b = 0; b < kEndBands; b++) {
        frost::Biquad h1, h2, l1, l2; h1.highpass(kEndLo[b], 0.54, kFs); h2.highpass(kEndLo[b], 1.31, kFs); l1.lowpass(kEndHi[b], 0.54, kFs); l2.lowpass(kEndHi[b], 1.31, kFs);
        std::vector<float> f(y.size()); for (size_t i = 0; i < y.size(); i++) f[i] = (float)l2.run(l1.run(h2.run(h1.run(y[i]))));
        const double dry = rmsOf(f, p0 + (long)(5.45 * kFs), (long)(0.28 * kFs)); const long w = (long)(0.1 * kFs);
        for (int k = 0; k < 20; k++) { const long at = stop + (long)(0.03 * kFs) + k * w; if (at + w > (long)f.size()) break; r.steps[b].push_back(dBv(rmsOf(f, at, w) / std::max(dry, 1e-12))); }
        // the floor: the same band before the file starts (its hiss), re the same dry level
        r.floorDb[b] = dBv(rmsOf(f, (long)std::lround(0.05 * kFs) + d, (long)(0.35 * kFs)) / std::max(dry, 1e-12));
    }
    (void)quiet; return r;
}
inline EndRing engineEndRing(const Signal &s, const bassbreaker15::Circuit &c, double reverb) {
    bb15takes::Take t = {"", "", 0, .5, .5, .5, .5, .5, reverb, false, false};
    bassbreaker15::Engine e; e.c = c; e.prepare(48000, 512); bb15takes::dial(e, t);
    std::vector<float> y(s.x.size() + 48000, 0.f); for (size_t i = 0; i < s.x.size(); i++) y[i] = (float)(s.x[i] * 3.27);
    for (size_t o = 0; o < y.size(); o += 256) e.process(&y[o], &y[o], (int)std::min<size_t>(256, y.size() - o));
    return endRing(y, s, e.latency());
}
inline Ring engineRing(const Signal &s, const bassbreaker15::Circuit &c, double reverb) {
    bb15takes::Take t = {"", "", 0, .5, .5, .5, .5, .5, reverb, false, false};
    bassbreaker15::Engine e; e.c = c; e.prepare(48000, 512); bb15takes::dial(e, t);
    std::vector<float> y(s.x.size() + 48000, 0.f); for (size_t i = 0; i < s.x.size(); i++) y[i] = (float)(s.x[i] * 3.27);
    for (size_t o = 0; o < y.size(); o += 256) e.process(&y[o], &y[o], (int)std::min<size_t>(256, y.size() - o));
    return ring(y, s, e.latency());
}
}  // namespace bb15reverb
