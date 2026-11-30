// FROST ROTARY SPEAKER -- a rotating-speaker cabinet in the Frost suite pedal shape (../../FrostSuite/kit/pedal.hpp).
// Two cabinets:
//   0  Fender Vibratone (Leslie 16 design): one 10" speaker firing into a rotating styrofoam drum with a slot in it.
//      Stevie Ray Vaughan, "Cold Shot".
//   1  Leslie 122/147: 40 W tube amp, 800 Hz 12 dB/oct passive crossover, treble HORN rotor above, 15" woofer into a
//      rotating bass DRUM below. Jimi Hendrix, "Little Wing".
//
// What makes it real, and how each is done here (not a chorus with an LFO -- the sound is worked out from geometry):
//  - Doppler: every rotor's radiating point moves on a circle of radius r; each mic reads the rotor's own delay line at
//    the acoustic travel time dist(t)/c, so the pitch shift (1 - dist'/c) and its waveform come out of the geometry and
//    the mic distance, never from a set depth.
//  - Amplitude modulation: the radiator points outward along its rotation angle; the gain toward each mic follows the
//    angle between where it points and where the mic is (directivity, sharper for the bright band than the dark band)
//    and 1/distance spreading.
//  - The cabinet: one wall reflection behind the rotors (an image source, with its own Doppler), and each cabinet's
//    band filtering (crossover, the speaker's band).
//  - Slow/fast with inertia: each rotor's speed follows its target with its own spin-up and spin-down time (the drum is
//    slower to change than the horn). The Acceleration knob scales those times.
//  - Two mics at Mic distance, Mic spread degrees apart around the cabinet's front: stereo out.
//  - Drive: the amp in front (the guitar amp for the Vibratone, the Leslie's own tube amp for the 122), an asymmetric
//    tube-style saturation with first-order antiderivative anti-aliasing.
//
// Numbers, with their sources (full list and quotes: README.md "Frost Rotary Speaker"):
//  - Leslie 147 rotor speeds, John Fisher's measurement reported on HammondWiki via diyAudio: horn 400 rpm tremolo /
//    48 rpm chorale, drum ~342 / 40 rpm. Wikipedia "Leslie speaker": ~400/50 horn, 340/40 woofer.
//  - Leslie spin times, mantor.info (DIY Leslie, 2008): horn up ~1 s, down ~1.5 s; bass rotor up ~5 s, down ~7 s.
//    organforum.com (Leslie 2101 set to match a 122): drum slow->fast 5 s, coast down 7-8 s.
//  - Crossover: Henricksen 1981, "Unearthing the mysteries of the Leslie cabinet" (R-E/P): 800 Hz 16-ohm passive,
//    12 dB/octave, 40 W tube amp (122/147).
//  - Vibratone: 10" Jensen into a 15" styrofoam rotor, two speeds ~40 and 340 rpm (Guitar Player "Fender Vibratone";
//    Premier Guitar). Its crossover keeps lows off the 10" (groupdiy estimate: a 200 uF series cap).
// NOT published anywhere found (searched: Wikipedia Leslie + Fender amplifier articles, Henricksen 1981, CCRMA
// "The Leslie" pages, GRAIL Herrera/Hanson/Abel abstract, mantor.info, Premier Guitar, Guitar Player, groupdiy; not
// searched: Leslie/Fender service manuals, the DAFx 2002 paper body) and so CHOSEN here, say so if asked:
//  the radiating radii (horn 0.18 m, drums 0.15 m), directivity floors, wall distances and reflection gains, the
//  Vibratone's spin times (1.5 s up / 2.5 s down, between a horn and a wooden drum: its rotor is light foam), the
//  Vibratone crossover corner (first order at 200 Hz: 200 uF into the 4-ohm Jensen) and the speakers' top-end corners.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace rotary {

inline constexpr const char *kCabinets[] = {"Vibratone (Leslie 16)", "Leslie 122/147"};
inline constexpr const char *kSpeeds[] = {"Slow (chorale)", "Fast (tremolo)"};

enum { kCabinet = 0, kSpeed, kAccel, kMicDist, kMicSpread, kDrive };
inline constexpr frost::Param kParams[] = {
    {"Cabinet", 0, 1, 0, frost::Unit::Indexed, kCabinets},
    {"Speed", 0, 1, 1, frost::Unit::Indexed, kSpeeds},
    {"Acceleration", 0, 100, 50, frost::Unit::Percent},           // 50 = the stock spin times; 0 = 4x slower, 100 = 4x faster
    {"Mic distance (cm)", 30, 300, 90, frost::Unit::Generic},     // from the rotor shaft to each mic
    {"Mic spread (deg)", 0, 180, 120, frost::Unit::Generic},      // angle between the two mics around the cabinet's front
    {"Drive", 0, 100, 20, frost::Unit::Percent},                  // the amp in front: 0 = clean
};
inline constexpr frost::PedalInfo kInfo = {"Rotary Speaker", "Rtry", "Rotary", kParams, std::size(kParams), frost::Io::Stereo};

constexpr double kC = 343.0;          // speed of sound, m/s (20 C)
constexpr double kPi = 3.14159265358979323846;

// One rotor's fixed description. Times are 0 -> 90% of a speed change (the rotor's own inertia).
struct RotorSpec {
    double slowRpm, fastRpm;
    double upSec, downSec;
    double radius;        // m, radiating point from the shaft
    double dir;           // +1 counter-clockwise from above, -1 clockwise
    double split;         // Hz, bright/dark band split for directivity
    double floorHi, floorLo;   // gain straight away from the mic, bright and dark band (1 = no directivity)
    double wall, reflect; // m behind the shaft; reflection gain
};
struct CabSpec {
    int rotors;
    RotorSpec r[2];
    double makeup;        // output level so a clean signal comes out at about the level it went in
};
// [0] Vibratone: one foam drum carries the whole band. [1] Leslie 122: horn (treble, r[0]) and drum (bass, r[1]).
inline const CabSpec kCab[2] = {
    {1, {{40, 340, 1.5, 2.5, 0.15, +1, 1500, 0.22, 0.55, 0.20, 0.30}, {}}, 1.9},
    {2, {{48, 400, 1.0, 1.5, 0.18, +1, 2500, 0.15, 0.45, 0.25, 0.35},
         {40, 342, 5.0, 7.5, 0.15, -1, 300, 0.40, 0.75, 0.30, 0.30}}, 1.6},
};

// ---- small filters (TPT state-variable, stable under any parameter, per sample) ----
struct SVF {
    double g = 0, k = 1.4142, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set(double fc, double q, double fs) {
        g = std::tan(kPi * std::min(fc, 0.45 * fs) / fs); k = 1 / q;
        a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void clear() { ic1 = ic2 = 0; }
    // returns low; band and high through refs
    inline double tick(double x, double &bp, double &hp) {
        double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        bp = v1; hp = x - k * v1 - v2; return v2;
    }
    inline double lp(double x) { double b, h; return tick(x, b, h); }
    inline double hpf(double x) { double b, h; tick(x, b, h); return h; }
};
struct OnePole {   // TPT one-pole lowpass
    double G = 0, s = 0;
    void set(double fc, double fs) { double g = std::tan(kPi * std::min(fc, 0.45 * fs) / fs); G = g / (1 + g); }
    void clear() { s = 0; }
    inline double lp(double x) { double v = G * (x - s), y = v + s; s = y + v; return y; }
};

// Test hooks, never touched by the plugin: isolate one mechanism so a measurement reads only that one.
struct Probe {
    int solo = -1;            // -1 all rotors, else only rotor i sounds
    bool noReflect = false;   // drop the wall reflection
    bool noDirectivity = false;
    bool noSpreading = false;
};

class Engine {
public:
    Probe probe;

    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        int need = (int)std::ceil(0.012 * fs) + 8, n = 1;   // span of travel times needed, base subtracted (<= ~4 ms)
        while (n < need) n <<= 1;
        mask = n - 1;
        for (auto &rt : rot) for (auto &l : rt.line) l.assign(n, 0.f);
        smooth = 1 - std::exp(-1 / (0.03 * fs));
        hpIn.set(70, 0.707, fs);
        applyCab(true);
        reset();
    }
    // Suite contract (kit/pedal.hpp): after reset() the engine renders exactly like a freshly prepared one with the same
    // knobs -- rotor angles and speeds included -- so an FL export is the same file twice and a chain preset sounds the
    // same whatever played before it. Knobs set while fresh (before the first process) land at once instead of gliding.
    void reset() {
        for (int k = 0; k < 2; k++) { Rotor &rt = rot[k]; for (auto &l : rt.line) std::fill(l.begin(), l.end(), 0.f);
                                      rt.band1.clear(); rt.band2.clear(); rt.band3.clear(); rt.split.clear();
                                      rt.omega = rt.target; rt.theta = k * 1.3; }
        hpIn.clear(); xPrev = 0; Fprev = F(0); w = 0;
        dist = distT; spread = spreadT;
        fresh = true;
    }
    void set(int id, float v) {
        switch (id) {
            case kCabinet: { int c = std::clamp((int)std::lround(v), 0, 1); if (c != cab) { cab = c; if (fs > 0) applyCab(true); } break; }
            case kSpeed: {   // a project that loads on Slow starts on Slow, not spinning down from Fast
                int s = std::clamp((int)std::lround(v), 0, 1);
                if (s != speed) { speed = s; retarget(); if (fresh) for (auto &rt : rot) rt.omega = rt.target; }
                break;
            }
            case kAccel: accel = std::clamp((double)v, 0.0, 100.0); break;
            case kMicDist: distT = std::clamp((double)v, 30.0, 300.0) * 0.01; if (fresh) dist = distT; break;
            case kMicSpread: spreadT = std::clamp((double)v, 0.0, 180.0) * kPi / 180; if (fresh) spread = spreadT; break;
            case kDrive: { double d = std::clamp((double)v, 0.0, 100.0); driveGain = std::pow(10.0, 0.3 * d / 20); break; }
        }
    }
    void process(float *L, float *R, int n) {
        fresh = false;
        const CabSpec &cs = kCab[cab];
        const double accFactor = std::pow(2.0, (50 - accel) / 25);           // multiplies the spin times
        const double makeup = cs.makeup / std::sqrt(driveGain);
        for (int i = 0; i < n; i++) {
            dist += smooth * (distT - dist); spread += smooth * (spreadT - spread);
            double x = 0.5 * ((double)L[i] + (double)R[i]);
            x = amp(hpIn.hpf(x));
            const double mic[2][2] = {{std::cos(spread / 2), std::sin(spread / 2)}, {std::cos(spread / 2), -std::sin(spread / 2)}};
            double out[2] = {0, 0};
            for (int k = 0; k < cs.rotors; k++) {
                Rotor &rt = rot[k]; const RotorSpec &sp = cs.r[k];
                // inertia: first order toward the target, 90% of a change in up/downSec
                double T = (rt.target > rt.omega ? sp.upSec : sp.downSec) * accFactor;
                rt.omega += (rt.target - rt.omega) * (1 - std::exp(-2.302585093 / (T * fs)));
                rt.theta += sp.dir * rt.omega / fs;
                if (rt.theta > kPi) rt.theta -= 2 * kPi; else if (rt.theta < -kPi) rt.theta += 2 * kPi;
                // the band this rotor carries, then bright/dark split, into its two delay lines
                double b = band(k, x), dark = rt.split.lp(b), bright = b - dark;
                rt.line[0][w] = (float)bright; rt.line[1][w] = (float)dark;
                if (probe.solo >= 0 && probe.solo != k) continue;
                const double c = std::cos(rt.theta), s = std::sin(rt.theta), r = sp.radius;
                const double D = dist, base = D - r;                         // shortest possible path: subtracted
                for (int m = 0; m < 2; m++) {
                    const double mx = D * mic[m][0], my = D * mic[m][1];
                    double acc = 0;
                    for (int p = 0; p < (probe.noReflect ? 1 : 2); p++) {
                        // p 0: the rotor itself; p 1: its image in the wall at x = -wall (direction mirrored in x)
                        double px = r * c, py = r * s, ux = c, uy = s, g = 1;
                        if (p == 1) { px = -2 * sp.wall - px; ux = -ux; g = sp.reflect; }
                        double dx = mx - px, dy = my - py, d = std::sqrt(dx * dx + dy * dy);
                        double tau = (d - base) / kC * fs + 3;                // +3: room for the 4-point read
                        double cosA = (ux * dx + uy * dy) / d, h = 0.5 * (1 + cosA);
                        double gHi = probe.noDirectivity ? 1 : sp.floorHi + (1 - sp.floorHi) * h * h;
                        double gLo = probe.noDirectivity ? 1 : sp.floorLo + (1 - sp.floorLo) * h;
                        double spreadG = probe.noSpreading ? 1 : D / std::max(d, 0.1);
                        acc += g * spreadG * (gHi * read(rt.line[0], tau) + gLo * read(rt.line[1], tau));
                    }
                    out[m] += acc;
                }
            }
            w = (w + 1) & mask;
            L[i] = (float)(out[0] * makeup); R[i] = (float)(out[1] * makeup);
        }
    }
    int latency() const { return 0; }
    double tail() const { return 0.05; }

    // read-only views for tests
    double omega(int k) const { return rot[k].omega; }     // rad/s
    int cabinet() const { return cab; }
    double driveStage(double x) { return amp(x); }   // the amp alone, for tests

private:
    struct Rotor {
        std::vector<float> line[2];
        SVF band1, band2, band3; OnePole split;
        double omega = 0, target = 0, theta = 0;
    };
    Rotor rot[2];
    SVF hpIn;
    double fs = 0, smooth = 0.001;
    int cab = 0, speed = 1, mask = 0, w = 0;
    double accel = 50, distT = 0.9, dist = 0.9, spreadT = 120 * kPi / 180, spread = 120 * kPi / 180, driveGain = std::pow(10.0, 0.3);
    double xPrev = 0, Fprev = 0;
    bool fresh = true;

    void retarget() {
        const CabSpec &cs = kCab[cab];
        for (int k = 0; k < cs.rotors; k++) rot[k].target = 2 * kPi / 60 * (speed ? cs.r[k].fastRpm : cs.r[k].slowRpm);
    }
    void applyCab(bool snap) {
        const CabSpec &cs = kCab[cab];
        retarget();
        for (int k = 0; k < 2; k++) {
            Rotor &rt = rot[k];
            if (snap) { rt.omega = rt.target; rt.theta = k * 1.3; }
            for (auto &l : rt.line) std::fill(l.begin(), l.end(), 0.f);
            rt.band1.clear(); rt.band2.clear(); rt.band3.clear(); rt.split.clear();
            if (k < cs.rotors) rt.split.set(cs.r[k].split, fs);
        }
        if (cab == 0) {          // Vibratone: crossover keeps the lows off the 10" (1st order 200 Hz, as a Q 0.5 2nd-order
            rot[0].band1.set(200, 0.5, fs);   //  pair with the speaker's own low end), 10" Jensen top end ~4.5 kHz
            rot[0].band2.set(4500, 0.8, fs);
        } else {                 // Leslie 122: 800 Hz 12 dB/oct crossover (Butterworth), horn driver top ~7 kHz, woofer ~45 Hz
            rot[0].band1.set(800, 0.707, fs); rot[0].band2.set(7000, 0.707, fs);
            rot[1].band1.set(800, 0.707, fs); rot[1].band2.set(45, 0.707, fs);
        }
    }
    inline double band(int k, double x) {
        Rotor &rt = rot[k];
        if (cab == 0) return rt.band2.lp(rt.band1.hpf(x));
        if (k == 0) return rt.band2.lp(rt.band1.hpf(x));         // horn: high-pass 800, top end
        return rt.band2.hpf(rt.band1.lp(x));                       // drum: low-pass 800, woofer low end
    }
    inline double read(const std::vector<float> &l, double tau) const {   // 4-point Catmull-Rom at w - tau
        double pos = (double)w - tau; int i = (int)std::floor(pos); double f = pos - i;
        double y0 = l[(i - 1) & mask], y1 = l[i & mask], y2 = l[(i + 1) & mask], y3 = l[(i + 2) & mask];
        double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    // the amp in front: y = tanh(g x + b) - tanh(b), b = 0.25 (asymmetric, even harmonics like a single-ended stage
    // pushed), first-order antiderivative anti-aliasing: F(u) = log cosh(u + b) - u tanh(b), u = g x
    static constexpr double kBias = 0.25;
    static inline double logcosh(double z) { z = std::fabs(z); return z + std::log1p(std::exp(-2 * z)) - 0.6931471805599453; }
    static inline double F(double u) { return logcosh(u + kBias) - u * std::tanh(kBias); }
    static inline double f(double u) { return std::tanh(u + kBias) - std::tanh(kBias); }
    inline double amp(double x) {
        double u = driveGain * x, Fu = F(u), du = u - xPrev, y;
        y = std::fabs(du) > 1e-6 ? (Fu - Fprev) / du : f(0.5 * (u + xPrev));
        xPrev = u; Fprev = Fu;
        return y;
    }
};

}  // namespace rotary
