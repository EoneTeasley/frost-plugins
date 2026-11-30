// SPRING REVERB -- the Fender long tank (Accutronics / Hammond Type 4, part 4AB3C1B, the tank in the Deluxe
// Reverb, Super Reverb and Vibroverb) with the amp's reverb driver and recovery, as a Frost suite pedal
// (FrostSuite/kit/pedal.hpp shape), plus the Fender 6G15 standalone reverb unit's voicing (Voice switch).
//
// ---- LEVELS (the Fender blackface amp #includes this Engine; read this before wiring it) ---------------------
//  Every float is VOLTS: 1.0f = 1 V. Mono in, mono out (both springs share one input and one output transducer:
//  the tank is NOT stereo). Block-size independent, no globals, no allocation after prepare(), zero latency.
//  * Inside the amp: call processWet(). Input = the volts at the AB763's reverb SEND, the vibrato channel's V2B
//    plate after its .02 uF cap (a few volts when played; 2.7 V RMS on Robinette's bench). Output = the reverb's
//    contribution in volts at V4B's GRID with the REVERB knob = Mix (the amp adds its own dry there through
//    3.3 M || 10 pF; that divider is 0.0435 at low frequencies). Dwell and Voice are ignored there.
//  * Tank only, if the amp runs ITS OWN driver and recovery: processTank(). Input = AMPS through the 8 ohm input
//    coil (kDriveFullScale = 0.028 A RMS is the rated full drive; ESP gives 80 mA peak). Output = VOLTS across the
//    2250 ohm output coil, open circuit, into the recovery grid (kTankOutAtFullScale = 0.0065 V RMS at rated drive).
//    No tube, no Dwell / Mix / Tone / Voice: the knobs are yours. The tank is linear, so scale freely.
//  * As the FL plugin (process()): input = the guitar, 1.0 full scale = 1 V (a DI guitar peaking at -20..-6 dBFS
//    is 0.1..0.5 V). Amp voice: the input goes through the amp's preamp gain to the send (Robinette's 37 mV ->
//    2.7 V, times Dwell / 10: Dwell plays the amp's VOLUME, which sits before the send), the dry passes at unity
//    and the reverb is mixed at the amp's own wet/dry ratio at Dwell 5. 6G15 voice: the input IS the 6G15's input
//    jack and the output is the real voltage on its MIXER wiper.
//
// ---- WHAT IS PUBLISHED AND WHAT IS MODELLED ----------------------------------------------------------------
//  The tank (published):
//   - Type 4: 16.75 in (425 mm) long; two-spring 4AB3C1B; per-spring delay 33 ms and 41 ms (vintage Accutronics
//     spec as reproduced by Amplified Parts "Spring Reverb Tanks Explained" and the Soundtronics/Accutronics
//     datasheet 7212-910; an archived accutronicsreverb.com page gives 34 and 41 ms).
//   - 4AB3C1B decode: 4 = Type 4 long tank, A = 8 ohm input coil, B = 2250 ohm output coil, 3 = LONG decay
//     2.75 .. 4.0 s, C = insulated input / grounded output, 1B = no lock, horizontal open side down
//     (Tube Depot / CE Distribution / Watford Valves listings).
//   - coils (Elliott Sound Products, "Care and Feeding of Spring Reverb Tanks", sound-au.com/articles/reverb.htm,
//     Tables 1 and 3): input A = 8 ohm @1 kHz, 0.81 ohm DC, 1.27 mH, 28 mA RMS rated drive (80 mA peak);
//     output B = 2250 ohm, 200 ohm DC, 270 mH, ~6.5 mV RMS out at rated drive. "Output above 7kHz is almost nil";
//     drive "is specified as a current". The tank is driven by current and read by a moving-magnet pickup.
//  The spring model (published structure, Valimaki/Parker/Abel 2010 "Parametric Spring Reverberation Effect",
//   JAES 58(7/8), as summarised in J. Parker 2011 "Efficient Dispersion Generation Structures for Spring Reverb
//   Emulation", EURASIP J. Adv. Signal Process. 2011:646134, eqs. (1)-(4), Table 2):
//   - two families of chirped echoes: C_lf below the transition frequency fC with its group delay MAXIMUM AT fC
//     (higher notes in an echo arrive LATER -- the "drip"), and C_hf over the whole band at much lower level with
//     its maximum group delay at DC, falling with frequency;
//   - both made by cascades of first-order all-passes A(z) = (a + z^-1)/(1 + a z^-1), the C_lf one "stretched"
//     (z^-1 -> z^-k, k = fs / (2 fC), non-integer k by an interpolating first-order all-pass); group delay of the
//     cascade D(w) = k M (1 - a^2) / (1 + 2 a cos(w k) + a^2)  (Parker eq. 4);
//   - chain lengths M_low = 100 and M_high = 200 per loop at 44.1 kHz ("as used by Valimaki et al.", Parker sec. 4).
//  MODELLED (no published number found -- picked, stated, and the test checks the engine against the pick):
//   - fC = 4400 Hz (Parker: "an fC of above 5 kHz is rarely seen in real spring reverberators"; ESP: response
//     "very limited above ~5kHz"); a_lf = +0.6, a_hf = -0.6; C_hf level -12 dB under C_lf;
//   - a spring is a waveguide: echo n arrives after (2n+1) traversals, each traversal a delay plus HALF of the
//     published per-loop chain (M_low/2 = 50 stretched sections, M_high/2 at 44.1 kHz), so dispersion grows
//     with every echo the way a real spring's does. The datasheet delay is read as the LOW-FREQUENCY traversal
//     time, so the echo period below ~500 Hz is 66 ms and 82 ms;
//   - decay: 3.3 s RT60 at 1 kHz (geometric middle of the 2.75..4.0 s LONG code); a one-pole 5 kHz loss in each
//     round trip makes the top decay faster, as real springs do;
//   - not modelled: the springs' small random modulation, the tank's mechanical pre-echo, coil saturation
//     (ESP measures ~250 mA, 9x the rated drive, so the TUBE clips first), microphony / "crash" when kicked.
//
// ---- ELECTRONICS ---------------------------------------------------------------------------------------------
//  (filled in below, at the Driver / Recovery structs, with the schematic values and their sources)
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"   // frost::Biquad, the suite's one (SUITE.md rule 1)
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iterator>
#include <vector>

namespace springreverb {

// ------------------------------------------------------------------------------------------------ parameters
enum Voice { AmpTank = 0, Unit6G15, kVoices };
inline constexpr const char *kVoiceNames[] = {"Amp tank (AB763)", "6G15 unit"};
enum { kDwell = 0, kMix, kTone, kVoice };                       // only ever APPEND (saved projects keep index)
inline constexpr frost::Param kParams[] = {
    {"Dwell", 0, 10, 5, frost::Unit::Generic},       // drive into the tank. Amp: the VOLUME before the send (see below)
    {"Mix", 0, 10, 3, frost::Unit::Generic},         // Amp: the REVERB knob. 6G15: the MIXER knob
    {"Tone", 0, 10, 6, frost::Unit::Generic},        // 6G15 only (the amp has no reverb tone control)
    {"Voice", 0, kVoices - 1, AmpTank, frost::Unit::Indexed, kVoiceNames},
};
inline constexpr frost::PedalInfo kInfo = {"Spring Reverb", "SpRv", "SpringReverb", kParams, std::size(kParams), frost::Io::MonoIn};

// ------------------------------------------------------------------------------------------------ tank numbers
inline constexpr double kSpringDelaySec[2] = {0.033, 0.041};   // published, Type 4
inline constexpr double kDecaySpecLo = 2.75, kDecaySpecHi = 4.0;  // published, decay code 3
inline constexpr double kInCoilOhmDC = 0.81, kInCoilH = 1.27e-3, kInCoilRatedA = 0.028;   // published, ESP Table 1
inline constexpr double kOutCoilOhmDC = 200, kOutCoilH = 0.270, kOutRatedV = 0.0065;      // published, ESP Table 3
// the names the blackface amp wires against (processTank): full drive in, what comes back out at that drive
inline constexpr double kDriveFullScale = kInCoilRatedA;          // A RMS through the input coil
inline constexpr double kTankOutAtFullScale = kOutRatedV;         // V RMS across the output coil, open circuit
inline constexpr int kMLowPerLoop = 100;                         // published (Valimaki et al., per loop)
inline constexpr double kMHighPerLoopAt44k = 200;                 // published (per loop, at 44.1 kHz)

struct Design {                                                   // MODELLED numbers; the test may change a copy
    double fcHz = 4400;
    double aLow = 0.6, aHigh = -0.6;
    double rt60 = 3.3;                     // s, at 1 kHz
    double loopLossHz = 5000;              // one-pole in each round trip
    double hfLevel = 0.25;                 // C_hf under C_lf (-12 dB)
    double springDelay[2] = {kSpringDelaySec[0], kSpringDelaySec[1]};
    int mLowPerTraversal = kMLowPerLoop / 2;
    bool lowpassLf = true;                 // H_low on C_lf (test can switch it off to read the raw chain)
    unsigned springMask = 3;               // test: solo a spring
    bool families[2] = {true, true};       // test: C_lf, C_hf on/off
    bool flushDenormals = true;            // test: control for the denormal check
};

// ------------------------------------------------------------------------------------------------ small filters
// the suite's one biquad (FrostSuite/kit/biquad.hpp): these designs are its own, bit for bit the ones this file wrote
// until 2026-11-22 (that copy: attic/springreverb-own-biquad-2026-11-22.hpp; FrostSuite/tests/biquad_parity.cpp)
using Biquad = frost::Biquad;
inline Biquad bqLowpass(double fs, double f, double q) { Biquad b; b.lowpass(f, q, fs); return b; }      // RBJ cookbook
inline Biquad bqHighpass(double fs, double f, double q) { Biquad b; b.highpass(f, q, fs); return b; }
inline Biquad onePoleLP(double fs, double f) { Biquad b; b.onepoleLow(f, fs); return b; }      // bilinear with prewarp, f under 0.49 fs
inline Biquad onePoleHP(double fs, double f) { Biquad b; b.onepoleHigh(f, fs); return b; }
// H(s) = hfGain * (s + wz) / (s + wp), plain bilinear
inline Biquad firstOrder(double fs, double zeroHz, double poleHz, double hfGain) { Biquad b; b.leadLag(zeroHz, poleHz, hfGain, fs); return b; }
struct Cascade {
    std::vector<Biquad> s;
    double tick(double x) { for (auto &b : s) x = b.run(x); return x; }
    void clear() { for (auto &b : s) b.reset(); }
    std::complex<double> at(double w) const { std::complex<double> h = 1; for (auto &b : s) h *= b.response(w); return h; }
};
inline Cascade butterLP(double fs, double f, int order) {        // even order
    Cascade c;
    for (int k = 1; k <= order / 2; k++) c.s.push_back(bqLowpass(fs, f, 1 / (2 * std::cos((2 * k - 1) * M_PI / (2.0 * order)))));
    return c;
}

// ------------------------------------------------------------------------------------------------ the springs
using v4 = float __attribute__((ext_vector_type(4)));

// M cascaded first-order all-passes on 4 independent lanes, each unit delay stretched to k = K + d samples
// (K whole samples, then a first-order Thiran all-pass for the fraction d, Valimaki et al.'s interpolating
// all-pass). d == 0: plain stretch. Allocation in configure() only.
struct AllpassChain {
    int M = 0, K = 1; float a = 0, eta = 0; bool frac = false; int pos = 0;
    std::vector<v4> buf, vprev, uprev;
    void configure(int m, double k, double coef) {
        M = m; a = (float)coef;
        int Ki = (int)std::floor(k); double d = k - Ki;
        if (d < 1e-6) { frac = false; K = std::max(1, Ki); eta = 0; }
        else {
            if (d < 0.1 && Ki >= 2) { Ki -= 1; d += 1; }       // keep the Thiran pole away from z = -1 (K >= 2 measured better than K = 1 + d > 1)
            frac = true; K = std::max(1, Ki); eta = (float)((1 - d) / (1 + d));
        }
        buf.assign((size_t)std::max(1, M * K), v4(0)); vprev.assign(std::max(1, M), v4(0)); uprev.assign(std::max(1, M), v4(0)); pos = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), v4(0)); std::fill(vprev.begin(), vprev.end(), v4(0)); std::fill(uprev.begin(), uprev.end(), v4(0)); pos = 0; }
    v4 tick(v4 x) {
        if (M == 0) return x;
        v4 *b = buf.data() + pos;
        if (frac) {
            for (int s = 0; s < M; s++, b += K) {
                v4 v = *b, u = eta * v + vprev[s] - eta * uprev[s];
                vprev[s] = v; uprev[s] = u;
                v4 w = x - a * u; *b = w; x = a * w + u;
            }
        } else {
            for (int s = 0; s < M; s++, b += K) { v4 u = *b, w = x - a * u; *b = w; x = a * w + u; }
        }
        if (++pos >= K) pos = 0;
        return x;
    }
    // the exact response of the chain at w (rad/sample), for the test and the delay bookkeeping
    std::complex<double> at(double w) const {
        std::complex<double> z1 = std::polar(1.0, -w), D = std::polar(1.0, -w * K);
        if (frac) D = D * ((double)eta + z1) / (1.0 + (double)eta * z1);
        std::complex<double> s = ((double)a + D) / (1.0 + (double)a * D), h = 1;
        for (int i = 0; i < M; i++) h *= s;
        return h;
    }
    double groupDelay(double w) const {   // samples, by a centred difference of the unwrapped phase
        double dw = 1e-5; return -std::arg(at(w + dw) / at(w - dw)) / (2 * dw);
    }
};

struct DelayLines {                         // 4 lanes, whole-sample delays, one ring per lane
    std::vector<float> r[4]; int len[4] = {1, 1, 1, 1}, w = 0, size = 1;
    void configure(const int d[4]) {
        size = 1; for (int i = 0; i < 4; i++) { len[i] = std::max(1, d[i]); size = std::max(size, len[i] + 1); }
        for (auto &x : r) x.assign(size, 0.f); w = 0;
    }
    void clear() { for (auto &x : r) std::fill(x.begin(), x.end(), 0.f); w = 0; }
    v4 read() const { v4 o; for (int i = 0; i < 4; i++) { int j = w - len[i]; if (j < 0) j += size; o[i] = r[i][j]; } return o; }
    void write(v4 x) { for (int i = 0; i < 4; i++) r[i][w] = x[i]; if (++w >= size) w = 0; }
};

// One family of chirped echoes for BOTH springs: lanes 0,1 = spring 0 going out / coming back, 2,3 = spring 1.
// Out lane: (input + g * loss(return)) -> chain -> traversal delay -> the output transducer (the family's output)
// Back lane: (what reached the output end) -> chain -> traversal delay -> back at the input end.
struct Family {
    AllpassChain chain; DelayLines delay;
    float g[2] = {0, 0}; Biquad loss[2]; float gain[2] = {1, 1};
    int travSamples[2] = {1, 1};
    void clear() { chain.clear(); delay.clear(); for (auto &l : loss) l.reset(); }
    // x = coil drive (same for both springs); returns the sum over springs at the output end
    float tick(float x) {
        v4 d = delay.read();                                        // [out0 arrives, back0 arrives, out1, back1]
        float back0 = (float)loss[0].run(d[1]), back1 = (float)loss[1].run(d[3]);
        v4 in = {x + g[0] * back0, d[0], x + g[1] * back1, d[2]};  // out lanes take the drive + the returning wave
        delay.write(chain.tick(in));
        return gain[0] * d[0] + gain[1] * d[2];
    }
};

struct Tank {                                                       // runs at the internal rate fi
    Design ds; double fi = 22050;
    Family lf, hf; Cascade hlow; Cascade hfTop;
    // per-family numbers the test reads back
    double lfTravel[2] = {0, 0}, hfTravel[2] = {0, 0};
    void prepare(double rate, const Design &d) {
        ds = d; fi = rate;
        double k = fi / (2 * ds.fcHz);
        lf.chain.configure(ds.families[0] ? ds.mLowPerTraversal : 0, k, ds.aLow);
        int mh = (int)std::lround(kMHighPerLoopAt44k / 2 * fi / 44100.0);
        hf.chain.configure(ds.families[1] ? mh : 0, 1.0, ds.aHigh);
        setup(lf, lfTravel); setup(hf, hfTravel);
        for (int s = 0; s < 2; s++) {
            bool on = (ds.springMask >> s) & 1;
            lf.gain[s] = on && ds.families[0] ? 0.5f : 0.f;
            hf.gain[s] = on && ds.families[1] ? (float)(0.5 * ds.hfLevel) : 0.f;
        }
        hlow = butterLP(fi, ds.fcHz, 8);
        hfTop = butterLP(fi, 6500, 2);                              // ESP: current drive "only extends to about 6.5kHz"
    }
    // traversal delay line = (published low-frequency traversal time) - (the chain's own delay near DC);
    // loop gain from RT60 at 1 kHz over the round trip measured AT 1 kHz
    void setup(Family &f, double *travel) {
        double gdDC = f.chain.M ? f.chain.groupDelay(1e-4) : 0;
        int dl[4];
        for (int s = 0; s < 2; s++) {
            int L = std::max(1, (int)std::lround(ds.springDelay[s] * fi - gdDC));
            f.travSamples[s] = L; dl[2 * s] = dl[2 * s + 1] = L;
            f.loss[s] = onePoleLP(fi, ds.loopLossHz);
            double w1k = 2 * M_PI * 1000 / fi;
            double trip = 2 * (L + (f.chain.M ? f.chain.groupDelay(w1k) : 0));   // samples
            double want = std::pow(10.0, -3.0 * (trip / fi) / ds.rt60);
            f.g[s] = (float)(want / std::abs(f.loss[s].response(w1k)));
            travel[s] = (L + gdDC) / fi;
        }
        f.delay.configure(dl);
    }
    void clear() { lf.clear(); hf.clear(); hlow.clear(); hfTop.clear(); }
    float tick(float x) {
        float a = lf.tick(x), b = hf.tick(x);
        double y = (ds.lowpassLf ? hlow.tick(a) : a) + hfTop.tick(b);
        return (float)y;
    }
};

// ------------------------------------------------------------------------------------------------ denormals
struct FlushDenormals {             // FTZ for the duration of a process() call, restored after (safe when nested)
#if defined(__aarch64__)
    uint64_t old = 0; bool on;
    explicit FlushDenormals(bool enable) : on(enable) {
        if (!on) return; old = __builtin_arm_rsr64("fpcr"); __builtin_arm_wsr64("fpcr", old | (1ull << 24));
    }
    ~FlushDenormals() { if (on) __builtin_arm_wsr64("fpcr", old); }
#elif defined(__SSE__)
    unsigned old = 0; bool on;
    explicit FlushDenormals(bool enable) : on(enable) { if (!on) return; old = __builtin_ia32_stmxcsr(); __builtin_ia32_ldmxcsr(old | 0x8040); }
    ~FlushDenormals() { if (on) __builtin_ia32_ldmxcsr(old); }
#else
    explicit FlushDenormals(bool) {}
#endif
};

// ------------------------------------------------------------------------------------------------ the tubes
// Triode: Koren's equation (N. Koren 1996, "Improved VT models for SPICE simulations"), plate current in amps,
// with Koren's published constants. Pentode (6K6GT): Child's law Ip = K (Vgk + Vc)^1.5, fitted to the RCA 6K6GT
// published point (Vp = Vg2 = 250 V, Vg1 = -18 V: Ip 32 mA, Ig2 5.5 mA, gm 2300 umho, rp 90 kohm), Vc scaled to
// the 6G15's ~285 V screen, a soft knee below ~40 V on the plate. MODELLED (a fit, not a published curve).
struct Triode { double mu, ex, kg1, kp, kvb; };
inline constexpr Triode k12AT7 = {60, 1.35, 460, 300, 300};
inline constexpr Triode k12AX7 = {100, 1.4, 1060, 600, 300};   // the 7025 is a low-noise 12AX7
inline double koren(const Triode &t, double vgk, double vpk) {
    if (vpk <= 0) return 0;
    double e1 = vpk / t.kp * std::log1p(std::exp(std::min(60.0, t.kp * (1 / t.mu + vgk / std::sqrt(t.kvb + vpk * vpk)))));
    return e1 > 0 ? 2 * std::pow(e1, t.ex) / t.kg1 : 0;
}
inline constexpr double k6K6Ip = 0.032, k6K6Gm = 0.0023, k6K6Rp = 90e3, k6K6ScreenRatio = 5.5 / 32;   // RCA data
inline constexpr double k6K6Vc = (1.5 * k6K6Ip / k6K6Gm + 18) * 285.0 / 250.0;   // fit: Vgk + Vc = 1.5 Ip / gm = 20.87 V at -18 V
inline double pentode6K6(double vgk, double vpk) {
    double v = vgk + k6K6Vc; if (v <= 0 || vpk <= 0) return 0;
    return k6K6Ip / 95.35 * v * std::sqrt(v) * (1 - std::exp(-vpk / 40));    // 95.35 = 20.87^1.5
}

// A tube stage solved once, in prepare(), into a table: grid volts (signal) -> plate-current swing (A).
// DC point from the supply, the DC plate resistance and the cathode resistor; AC around it on the load line
// `rac`. Bypassed cathode: Vk held at its DC value. Unbypassed: Vk = Ik Rk every instant (local feedback).
// `cathodeRatio` = cathode current / plate current (screen current for a pentode).
struct Stage {
    static constexpr int N = 2049;
    double lo = -40, hi = 40, ipq = 0, vpq = 0, vkq = 0, gm = 0, rp = 0; std::vector<float> tab;
    template <class Dev>
    void build(Dev dev, double cathodeRatio, double vsup, double rdc, double rk, bool bypassed, double rac, double range, double gridLimit = 1.0) {
        lo = -range; hi = range; tab.assign(N, 0.f);
        double a = 0, b = vsup / std::max(1.0, rdc + rk);
        for (int i = 0; i < 70; i++) { double m = 0.5 * (a + b), vk = m * cathodeRatio * rk; ((dev(-vk, vsup - m * rdc - vk) - m) > 0 ? a : b) = m; }
        ipq = 0.5 * (a + b); vkq = ipq * cathodeRatio * rk; vpq = vsup - ipq * rdc;
        auto solve = [&](double vg) {
            double A = 0, B = ipq + vpq / std::max(1.0, rac) + 0.05;
            for (int it = 0; it < 56; it++) {
                double m = 0.5 * (A + B), vk = bypassed ? vkq : m * cathodeRatio * rk, vgk = vg - vk;
                if (vgk > 0) vgk = gridLimit * std::tanh(vgk / gridLimit);          // grid conduction
                ((dev(vgk, vpq - (m - ipq) * rac - vk) - m) > 0 ? A : B) = m;
            }
            return 0.5 * (A + B) - ipq;
        };
        double zero = solve(0.0);                                   // exactly 0 at rest: no DC offset into the tank
        for (int i = 0; i < N; i++) tab[i] = (float)(solve(lo + (hi - lo) * i / (N - 1)) - zero);
        ipq += zero;
        double d = 1e-3; gm = (solve(d) - solve(-d)) / (2 * d);
        rp = 2e-1 / std::max(1e-12, dev(-vkq, vpq - vkq + 0.1) - dev(-vkq, vpq - vkq - 0.1));
    }
    float operator()(double vg) const {
        double p = (vg - lo) / (hi - lo) * (N - 1);
        if (p <= 0) return tab[0]; if (p >= N - 1) return tab[N - 1];
        int i = (int)p; double f = p - i; return (float)(tab[i] + f * (tab[i + 1] - tab[i]));
    }
};

// ------------------------------------------------------------------------------------------------ the circuits
// Part values read off the factory drawings saved in schematics/ (springreverb-SOURCES.txt):
//  AB763 (Super Reverb / Deluxe Reverb, the same reverb circuit part for part): the send is the vibrato
//   channel's V2B plate after its .02 uF cap; 500 pF into a 1 Mohm grid resistor; 12AT7 V3, both triodes in
//   parallel, 2200 ohm / 25 uF shared cathode (+8.7 V Deluxe), plate +410 V through TR4-125A20B (Hammond 1750A:
//   22.8 k : 8 ohm); recovery V4A = half a 7025, 220 k grid resistor, 100 k plate from the 280 V node (+170 V),
//   820 ohm cathode bypassed 25 uF (shared with V4B, +1.3 V); .003 uF into the 100K-L REVERB pot; its wiper
//   through 470 k to V4B's grid (220 k to ground); the dry reaches that grid through 3.3 M || 10 pF.
//   Rob Robinette's bench reading of a Deluxe (robrobinette.com/How_The_AB763_Deluxe_Reverb_Works.htm): 2.7 V
//   at V2B's plate gave 115 mV of reverb at V4B's grid (the test checks it).
//  6G15 (H-FA): input 1 M; V1A 12AT7, 1500 / 25 uF cathode (+1.8 V), plate 100 k + 10 k to +250 V (+105 V); the
//   DWELL feed is the 100 k / 10 k junction, .01 uF into the 250K-L DWELL pot; V1B 12AT7, 1500 unbypassed
//   (+2 V), 100 k plate (+120 V); .002 uF into 220 k; 6K6GT, 1000 ohm / 25 uF cathode (+24 V), plate +285 V
//   through TR2-125A12A (Hammond 1750AX: 7.5 k : 8 ohm); recovery = half a 7025, grid straight from the tank,
//   1500 / 250 uF cathode, 100 k plate (+160 V); .1 uF into the 50K-L TONE pot whose far end goes to ground
//   through .01 uF (a treble cut on the wet); wiper through 250 pF to one end of the 250K-L MIXER pot; the dry
//   comes from the other 7025 half as a cathode follower (100 k cathode) through .1 uF to the pot's other end;
//   the MIXER wiper is the output (into the amp's 1 M input).
//  MODELLED: the transformers as ideal (turns from the impedance ratio, no core loss / saturation, no primary
//   inductance); the 12AT7 driver sees its load line resistively at 1 kHz and the coil's inductance is applied as
//   the current filter after it; pot wipers unloaded except where noted; Miller and wiring capacitance left out.
namespace parts {
inline constexpr double kCoilN763 = 53.38;                // sqrt(22.8k / 8)
inline constexpr double kCoilN6G15 = 30.62;               // sqrt(7.5k / 8)
inline constexpr double kDryToNode763 = 150e3 / (3.3e6 + 150e3);       // 3.3 M into 220 k || 470 k
inline constexpr double kWetToNode763 = 206.25e3 / (470e3 + 206.25e3); // 470 k into 220 k || 3.3 M
// Rob Robinette's bench reading of a Deluxe Reverb: 37 mV at the input jack -> 2.7 V at V2B's plate (the send). The
// plugin's Amp voice puts its input through this gain times Dwell / 10 (Dwell = the amp's VOLUME, which the AB763
// places before the send), and mixes the reverb at the amp's own wet/dry ratio as it stands at Dwell 5.
inline constexpr double kAmpSendGain = 2.7 / 0.037;
inline constexpr double kAmpDryRef = kDryToNode763 * kAmpSendGain * 0.5;
}

// a first-order section with two inputs and one shared pole: y = Hd(s) d + Hw(s) w, coefficients from analog
// (b0 + b1 s) / (a0 + a1 s) by the bilinear transform; recomputed per sample when a knob moves (stable: a0, a1 > 0)
struct TwoInput {
    double nd0 = 0, nd1 = 0, nw0 = 0, nw1 = 0, d1 = 0, xd = 0, xw = 0, y = 0;
    void setup(double K, double bd0, double bd1, double bw0, double bw1, double a0, double a1) {
        double D = a0 + a1 * K;
        nd0 = (bd0 + bd1 * K) / D; nd1 = (bd0 - bd1 * K) / D; nw0 = (bw0 + bw1 * K) / D; nw1 = (bw0 - bw1 * K) / D; d1 = (a0 - a1 * K) / D;
    }
    double tick(double d, double w) { double o = nd0 * d + nd1 * xd + nw0 * w + nw1 * xw - d1 * y; xd = d; xw = w; y = o; return o; }
    void clear() { xd = xw = y = 0; }
};

struct Engine {
    Design design;                     // modelled tank numbers (a test may change it before prepare)
    Tank tank;                         // public for the test (state inspection)
    int decim = 2; double fs = 44100, fi = 22050;

    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate; decim = std::max(1, (int)std::floor(fs / 22050.0)); fi = fs / decim;
        tank.prepare(fi, design);
        down = butterLP(fs, 0.36 * fi, 8); up = butterLP(fs, 0.36 * fi, 8);
        double p = 0;                  // average power gain of the spring loops, so rated drive gives ~6.5 mV RMS
        for (int s = 0; s < 2; s++) {
            double G = tank.lf.g[s] * std::abs(tank.lf.loss[s].response(2 * M_PI * 1000 / fi));
            p += tank.lf.gain[s] * tank.lf.gain[s] / std::max(1e-9, 1 - G * G);
        }
        tankScale = kOutRatedV / std::sqrt(std::max(p, 1e-12));
        buildAB763(); build6G15(); buildTone();
        reset();
    }
    void reset() {
        tank.clear(); down.clear(); up.clear(); phase = 0;
        for (Biquad *b : {&a.sendHP, &a.coil, &a.recHP, &g.dwellHP, &g.driveHP, &g.coil, &g.recHP, &g.tone}) b->reset();
        g.mixer.clear(); dwellS = dwellT; mixS = mixT; mixApplied = -1; snap = true;
    }
    void set(int id, float v) {
        switch (id) {
            case kDwell: dwellT = std::clamp(v, 0.f, 10.f); break;
            case kMix: mixT = std::clamp(v, 0.f, 10.f); break;
            case kTone: { float t = std::clamp(v, 0.f, 10.f); if (t != toneK) { toneK = t; toneDirty = true; } } break;
            case kVoice: { int nv = std::clamp((int)std::lround(v), 0, kVoices - 1); if (nv != voice) { voice = nv; voiceChanged = true; } } break;
        }
    }
    int latency() const { return 0; }
    double tail() const { return 1.3 * design.rt60; }

    // The plugin (see LEVELS at the top): in = the guitar in volts. AB763: send = in x kAmpSendGain x Dwell / 10,
    // out = in + (reverb at V4B's grid) / kAmpDryRef. 6G15: out = the MIXER wiper's real voltage.
    void process(float *L, float *R, int n) { run(L, n, Plugin); if (R != L) for (int i = 0; i < n; i++) R[i] = L[i]; }
    // For the blackface amp: in = volts at V2B's .02 node (the AB763 send), out = the REVERB'S contribution in
    // volts at V4B's grid (add your dry through 3.3 M || 10 pF). Ignores Voice (always the AB763 circuit).
    void processWet(float *io, int n) { run(io, n, Wet); }
    // Tank only, for an amp with its own driver and recovery: in = AMPS in the input coil (kDriveFullScale =
    // rated), out = VOLTS across the output coil (kTankOutAtFullScale at rated drive). No tubes, no knobs.
    void processTank(float *io, int n) { run(io, n, TankOnly); }

    // inspection (test)
    struct Probe { double ipq, vkq, vpq, gm, rp; };
    Probe driverAB763() const { return {a.drv.ipq, a.drv.vkq, a.drv.vpq, a.drv.gm, a.drv.rp}; }
    Probe recoveryAB763() const { return {a.rec.ipq, a.rec.vkq, a.rec.vpq, a.rec.gm, a.rec.rp}; }
    Probe inputStage6G15() const { return {g.v1a.ipq, g.v1a.vkq, g.v1a.vpq, g.v1a.gm, g.v1a.rp}; }
    Probe secondStage6G15() const { return {g.v1b.ipq, g.v1b.vkq, g.v1b.vpq, g.v1b.gm, g.v1b.rp}; }
    Probe driver6G15() const { return {g.drv.ipq, g.drv.vkq, g.drv.vpq, g.drv.gm, g.drv.rp}; }
    Probe recovery6G15() const { return {g.rec.ipq, g.rec.vkq, g.rec.vpq, g.rec.gm, g.rec.rp}; }
    double coilAmpsPerGridVolt763() const { return std::fabs(a.drv.gm) * a.coilGain; }   // small signal, at DC of the coil filter
    double recoveryGain763() const { return a.recGain; }
    double lastCoilAmps() const { return lastCoil; }

  private:
    struct AB763 { Stage drv, rec; Biquad sendHP, coil, recHP; double coilGain = 1, recGain = 1; } a;
    struct G6G15 { Stage v1a, v1b, drv, rec; Biquad dwellHP, driveHP, coil, recHP, tone; TwoInput mixer;
                   double coilGain = 1, recGain = 1, follower = 1, recRsrc = 40e3; } g;

    void buildAB763() {
        a.sendHP = onePoleHP(fs, 1 / (2 * M_PI * 500e-12 * 1e6));                        // 500 pF into 1 M: 318 Hz
        auto t12at7x2 = [](double vgk, double vpk) { return 2 * koren(k12AT7, vgk, vpk); };
        a.drv.build(t12at7x2, 1.0, 410 + 8.7, 0.0, 2200, true, 22.8e3, 40.0, 1.0);      // plate +410: supply 410 + Vk
        double n = parts::kCoilN763, rs = a.drv.rp / (n * n), zp = 22.8e3;
        a.coilGain = n * ((a.drv.rp + zp) / (n * n)) / (rs + kInCoilOhmDC);               // A of coil per A of plate swing at DC
        a.coil = onePoleLP(fs, (rs + kInCoilOhmDC) / (2 * M_PI * kInCoilH));
        auto t12ax7 = [](double vgk, double vpk) { return koren(k12AX7, vgk, vpk); };
        // V4A: 100 k from the 280 V node, cathode 820 shared with V4B (+1.3 V there): bias it at the drawing's 1.3 V
        double rpot = 1 / (1 / 100e3 + 1 / 676.25e3), rl = 1 / (1 / 100e3 + 1 / rpot);    // plate load at mid band
        a.rec.build(t12ax7, 1.0, 280, 100e3, 1.3 / 1.1e-3, true, rl, 2.0);
        double rsrc = 1 / (1 / a.rec.rp + 1 / 100e3);
        a.recGain = a.rec.gm * rl;                                                       // gm here is on the load line
        a.recHP = onePoleHP(fs, 1 / (2 * M_PI * 3e-9 * (rsrc + rpot)));                    // .003 uF
    }
    void build6G15() {
        auto t12at7 = [](double vgk, double vpk) { return koren(k12AT7, vgk, vpk); };
        auto t12ax7 = [](double vgk, double vpk) { return koren(k12AX7, vgk, vpk); };
        g.v1a.build(t12at7, 1.0, 250, 110e3, 1500, true, 110e3, 12.0);
        g.dwellHP = onePoleHP(fs, 1 / (2 * M_PI * 0.01e-6 * 250e3));                     // .01 uF into 250 k
        g.v1b.build(t12at7, 1.0, 250, 100e3, 1500, false, 1 / (1 / 100e3 + 1 / 220e3), 12.0);
        double rsrcB = 1 / (1 / g.v1b.rp + 1 / 100e3);
        g.driveHP = onePoleHP(fs, 1 / (2 * M_PI * 0.002e-6 * (220e3 + rsrcB)));          // .002 uF into 220 k
        g.drv.build(pentode6K6, 1 + k6K6ScreenRatio, 295, 370, 1000, true, 7.5e3, 60.0, 2.0);
        double n = parts::kCoilN6G15, rs = k6K6Rp / (n * n), zp = 7.5e3;
        g.coilGain = n * ((k6K6Rp + zp) / (n * n)) / (rs + kInCoilOhmDC);
        g.coil = onePoleLP(fs, (rs + kInCoilOhmDC) / (2 * M_PI * kInCoilH));
        const double rlG = 1 / (1 / 100e3 + 1 / 50e3);                                    // 100 k plate, the 50 k TONE pot
        g.rec.build(t12ax7, 1.0, 250, 100e3, 1500, true, rlG, 2.0);
        g.recRsrc = 1 / (1 / g.rec.rp + 1 / 100e3);
        g.recGain = g.rec.gm * rlG;
        g.recHP = onePoleHP(fs, 1 / (2 * M_PI * 0.1e-6 * (g.recRsrc + 50e3)));
        // the dry cathode follower at its drawn point: +130 V across the 100 k cathode resistor (1.3 mA), plate
        // +250 V (Vpk 120 V). Its Vgk is whatever gives 1.3 mA there (the drawn +120 V grid is a meter reading on
        // a 1.1 Mohm divider node, read low). Gain = gm Rk / (1 + gm Rk + Rk / rp), gm and rp from Koren there.
        double lo = -4, hi = 0;
        for (int i = 0; i < 60; i++) { double m = 0.5 * (lo + hi); (koren(k12AX7, m, 120) > 1.3e-3 ? hi : lo) = m; }
        double vgkF = 0.5 * (lo + hi);
        double gmF = (koren(k12AX7, vgkF + 1e-3, 120) - koren(k12AX7, vgkF - 1e-3, 120)) / 2e-3;
        double rpF = 0.2 / std::max(1e-12, koren(k12AX7, vgkF, 120.1) - koren(k12AX7, vgkF, 119.9));
        g.follower = gmF * 100e3 / (1 + gmF * 100e3 + 100e3 / rpF);
    }
    void buildTone() {    // TONE 50K-L: knob 10 = wiper at the coupling end (flat), 0 = at the .01 uF end
        double t = 1 - toneK / 10.0, r2 = std::max(50.0, (1 - t) * 50e3);
        g.tone = firstOrder(fs, 1 / (2 * M_PI * r2 * 0.01e-6), 1 / (2 * M_PI * 50e3 * 0.01e-6), r2 / 50e3);
    }
    void setMixer(double mix) {     // MIXER 250K-L: knob 10 = wiper at the wet end
        double m = std::clamp(1 - mix / 10.0, 0.002, 0.998), R = 250e3, C = 250e-12, Gd = 1 / ((1 - m) * R), GL = 1 / 1e6;
        g.mixer.setup(2 * fs, Gd, Gd * C * m * R, 0, C, Gd + GL, C * (1 + m * R * (Gd + GL)));
    }

    enum Mode { Plugin, Wet, TankOnly };
    void run(float *io, int n, Mode mode) {
        const bool wetOnly = mode != Plugin, tankOnly = mode == TankOnly;
        FlushDenormals ftz(design.flushDenormals);
        int v = wetOnly ? (int)AmpTank : voice;
        if (voiceChanged) { voiceChanged = false; tank.clear(); up.clear(); down.clear(); mixApplied = -1; }
        if (toneDirty) { toneDirty = false; double y = g.tone.z1; buildTone(); g.tone.z1 = y; }
        const double sm = 1 - std::exp(-1.0 / (0.02 * fs));              // 20 ms knob smoothing
        if (snap) { dwellS = dwellT; mixS = mixT; snap = false; }        // the host pushes knobs AFTER prepare(): no glide
        for (int i = 0; i < n; i++) {
            dwellS += sm * (dwellT - dwellS); mixS += sm * (mixT - mixS);
            double x = io[i], icoil;
            if (tankOnly) {
                icoil = x;
            } else if (v == AmpTank) {
                double send =wetOnly ? x : x * parts::kAmpSendGain * (dwellS / 10);   // processWet: x IS the send
                double vg = a.sendHP.run(send);
                icoil = a.coil.run(a.drv(vg)) * a.coilGain;
            } else {
                double p1 = -g.v1a(x) * 110e3 * (10.0 / 110.0);       // V1A plate swing at the 10 k tap
                double vg2 = g.dwellHP.run(p1) * (dwellS / 10);           // 250K-L: linear
                double p2 = -g.v1b(vg2) * (1 / (1 / 100e3 + 1 / 220e3));
                double vg3 = g.driveHP.run(p2);
                icoil = g.coil.run(g.drv(vg3)) * g.coilGain;
            }
            lastCoil = icoil;
            double u = down.tick(icoil / kInCoilRatedA);                    // 1 = rated drive current
            double t = 0;
            if (phase == 0) t = tank.tick((float)u) * decim;
            if (++phase >= decim) phase = 0;
            double vout = up.tick(t) * tankScale;                           // volts at the output coil
            double y;
            if (tankOnly) {
                y = vout;
            } else if (v == AmpTank) {
                double wet = a.recHP.run(vout * a.recGain) * (mixS / 10) * parts::kWetToNode763;   // 100K-L: linear
                y = wetOnly ? wet : x + wet / parts::kAmpDryRef;
            } else {
                double rec = g.tone.run(g.recHP.run(vout * g.recGain));
                if (mixS != mixApplied) { setMixer(mixS); mixApplied = mixS; }
                y = g.mixer.tick(x * g.follower, rec);
            }
            io[i] = (float)y;
        }
    }

    Cascade down, up; double tankScale = 1, lastCoil = 0;
    int voice = AmpTank, phase = 0; bool voiceChanged = false, toneDirty = false, snap = true;
    float dwellT = 5, mixT = 3, toneK = 6; double dwellS = 5, mixS = 3, mixApplied = -1;
};

}  // namespace springreverb
