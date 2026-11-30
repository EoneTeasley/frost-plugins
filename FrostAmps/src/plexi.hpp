// The Marshall Super Lead 100, model 1959 ("plexi"), Hendrix's amp head, as a LIGHT engine: built from the 1959's
// schematic but with no circuit solved per sample (his ruling of 2026-11-22, FrostSuite/SUITE.md "Circuits are guides,
// not the engine"). HEAD ONLY: the output is the voltage on the 16 ohm tap into a 16 ohm resistor; Frost Cab supplies
// the 4x12. 0 dBFS out = 100 V at the speaker terminals, so 100 W of sine into 16 ohms (56.6 V peak) is -4.9 dBFS.
// Guitar in: 0 dBFS = 1 V at the input jack, times Input level.
//
// The circuit itself is src/plexi_circuit.hpp (every part, solved by dk.hpp, FrostAmps' one DK solver, at 24 % of a core);
// tools/plexitest.cpp grades this engine against it. Schematic: Unicord drawing 70-6-11 rev B, July 1970
// (schematics/marshall-1959-unicord-1970.gif); part values are listed in plexi_circuit.hpp.
//
// Signal path, every piece taken from the schematic's parts (2x oversampled to 96 kHz):
//   jack -> High Treble / Normal grids (Jumpered picks which)
//   -> each V1 half: its cathode's bypass as a first-order shelf (2.7k || 0.68u is a shelf at 87-240 Hz; 820 || 250u
//      is flat) -> a lookup table of the 12AX7's plate voltage against grid voltage on its own 100k load line, with
//      grid current through the input resistor (tables built from the tube model when the plugin starts)
//   -> the volume pots, bright cap, coupling caps, 470k mixer and V2a's Miller capacitance: a fixed linear filter
//      (5th-order state-space IIR, recomputed from those parts when a Volume knob moves)
//   -> V2a's cathode shelf (820 || 0.68u) -> one table for V2a and the DC-coupled V2b cathode follower together
//      (the follower's grid current is where a plexi's preamp clips)
//   -> the tone stack: Duncan's TSC transfer function for the 1959's parts (3rd-order IIR, exact)
//   -> phase inverter coupling (22n into its 1M grid leak, bootstrapped from the tail): the PI grid conducts above
//      +7 V, so hard playing charges the cap and shifts the PI's bias (the plexi's "blocking"; its depth fitted)
//   -> power section: the closed-loop gain with the 47k feedback and the Presence network (first-order shelf whose
//      constants were fitted to the circuit), a soft ceiling at the EL34s' swing that falls as the B+ sags, the
//      output transformer's DC block, and the sag itself (B+ drop from the average output current, ~10 ms attack,
//      25 ms release)
// Not modelled: hum, ripple, the EL34 grid coupling caps' own blocking, the PI's own clipping (folded into the power
// ceiling), OT core saturation, the speaker's impedance. Measured against the circuit (plexitest 7): past full drive
// the circuit's THD falls back as its PI bias shifts and this engine's does not, up to ~13 points more THD here.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../PedalCircuits/src/audio.hpp"   // audio::StreamOversampler, the suite's one oversampler
#include "dk.hpp"                             // the linear filter compiler (FrostAmps' one solver); its tubes.hpp has the 12AX7
#include <complex>
#include <iterator>

namespace plexi {

inline constexpr const char *kJumperNames[] = {"No: guitar in High Treble", "No: guitar in Normal", "Yes: both channels"};
inline constexpr frost::Param kParams[] = {
    {"Presence", 0, 10, 5, frost::Unit::Generic},
    {"Bass", 0, 10, 5, frost::Unit::Generic},
    {"Middle", 0, 10, 5, frost::Unit::Generic},
    {"Treble", 0, 10, 5, frost::Unit::Generic},
    {"Volume I (High Treble)", 0, 10, 7, frost::Unit::Generic},
    {"Volume II (Normal)", 0, 10, 5, frost::Unit::Generic},
    {"Jumpered", 0, 2, 2, frost::Unit::Indexed, kJumperNames},
    {"Input level", -24, 24, 0, frost::Unit::Decibels},
};
enum { kPresence, kBass, kMiddle, kTreble, kVol1, kVol2, kJumper, kInput, kNumParams };
inline constexpr frost::PedalInfo kInfo = {"Plexi Super Lead 100", "Plx9", "Plexi", kParams, std::size(kParams), frost::Io::MonoIn};

constexpr double kOutVolts = 100.0;        // speaker-terminal volts at 0 dBFS out
inline double audioTaper(double pos) { pos = std::min(1.0, std::max(0.0, pos)); return (std::pow(81.0, pos) - 1) / 80.0; }   // 10 % at mid
inline double rmin(double r) { return std::max(1.0, r); }

// ---- supplies at idle, from the circuit's DC solve (plexitest prints them): V1 node, V2 node, main B+ --------------
constexpr double kV1 = 261.5, kV2 = 279.8, kBplus = 470.0;
// ---- power section, fitted to the circuit (plexitest grades it): closed-loop gain A / (1 + A beta(s)) with
// beta = kBeta * Z / (47k + Z), Z = the Presence network to ground; open-loop gain kAol; ceiling = swing * B+ with
// knee sharpness knee, past the ceiling a residual slope; sag dV = sagA e + sagB e^2 (at most sagMax) for e = the
// average |output| in volts; the PI grid conducts piClamp volts above its rest through piGrid ohms
constexpr double kAol = 38.15, kBeta = 1.047;
struct Fit {                                   // fitted to the circuit by tools/plexitest.cpp; the test may vary them
    double swing = 0.135, knee = 3.0, slope = 0.03, sagA = 0.10, sagB = 0.030, sagMax = 66.0;
    double piClamp = 7.0, piGrid = 3e3, piLeak = 8e6, otCorner = 5.0, envTime = 0.010, sagAttack = 0.005, sagRelease = 0.025;
};

// ---------------- small pieces ---------------------------------------------------------------------------------------
struct Table {                                  // y(x) on a uniform grid, linear between points, flat past the ends
    double x0 = 0, inv = 1; std::vector<double> y;
    template <class F> void build(double lo, double hi, int n, F f) {
        x0 = lo; inv = (n - 1) / (hi - lo); y.resize(n);
        for (int k = 0; k < n; k++) y[k] = f(lo + k / inv);
    }
    double operator()(double x) const {
        double t = (x - x0) * inv; int n = (int)y.size() - 1;
        if (t <= 0) return y[0];
        if (t >= n) return y[n];
        int i = (int)t; double f = t - i; return y[i] + f * (y[i + 1] - y[i]);
    }
};
struct Iir1 {                                   // first-order section from s-domain (b0 + b1 s) / (a0 + a1 s), bilinear
    double b0 = 1, b1 = 0, a1 = 0, z = 0;
    void design(double nb0, double nb1, double na0, double na1, double fs) {
        double K = 2 * fs, d = na0 + na1 * K;
        b0 = (nb0 + nb1 * K) / d; b1 = (nb0 - nb1 * K) / d; a1 = (na0 - na1 * K) / d;
    }
    double process(double x) { double y = b0 * x + z; z = b1 * x - a1 * y; return y; }
};
struct Iir3 {                                   // third-order section from s-domain polynomials, bilinear, DF2T
    double b[4] = {1, 0, 0, 0}, a[4] = {1, 0, 0, 0}, z[3] = {0, 0, 0};
    void design(const double *num, const double *den, double fs) {     // num[k], den[k]: coefficient of s^k
        double K = 2 * fs, B[4] = {0, 0, 0, 0}, A[4] = {0, 0, 0, 0};
        for (int k = 0; k <= 3; k++) {                 // s^k -> K^k (1 - z)^k (1 + z)^(3 - k), z = z^-1
            double p[4] = {1, 0, 0, 0}; int len = 1;
            for (int m = 0; m < 3; m++) {               // multiply by (1 - z) k times, then (1 + z)
                double sg = m < k ? -1 : 1; double q[4] = {0, 0, 0, 0};
                for (int j = 0; j < len; j++) { q[j] += p[j]; q[j + 1] += sg * p[j]; }
                len++; for (int j = 0; j < 4; j++) p[j] = q[j];
            }
            double Kk = std::pow(K, k);
            for (int j = 0; j < 4; j++) { B[j] += num[k] * Kk * p[j]; A[j] += den[k] * Kk * p[j]; }
        }
        for (int j = 0; j < 4; j++) { b[j] = B[j] / A[0]; a[j] = A[j] / A[0]; }
    }
    double process(double x) {
        double y = b[0] * x + z[0];
        z[0] = b[1] * x - a[1] * y + z[1]; z[1] = b[2] * x - a[2] * y + z[2]; z[2] = b[3] * x - a[3] * y;
        return y;
    }
    void clear() { z[0] = z[1] = z[2] = 0; }
};

// ---------------- the 12AX7 stages, solved once into tables ---------------------------------------------------------
namespace stage {
inline double cathodeI(double vgk, double vpk, double &ig) {     // cathode current and grid current of one 12AX7 half
    double v[2] = {vgk, vpk}, i[2], J[4]; tubes::triode(tubes::k12AX7, 1, v, i, J); ig = i[0]; return i[0] + i[1];
}
template <class F> double bisect(double lo, double hi, F f) {    // f(lo) < 0 < f(hi) or the reverse; 48 halvings (1e-14 of the bracket)
    double flo = f(lo);
    for (int k = 0; k < 48; k++) { double m = 0.5 * (lo + hi), fm = f(m); if ((fm < 0) == (flo < 0)) { lo = m; flo = fm; } else hi = m; }
    return 0.5 * (lo + hi);
}
// a common-cathode stage: supply Vs, plate resistor Ra, cathode resistor Rk (bypassed for audio). Idle point:
struct Common {
    double Vs, Ra, Rk, Vk0 = 0, Vp0 = 0, gm = 0, rp = 0, mu = 100;
    void idle() {
        double ip = bisect(0.0, Vs / (Ra + Rk), [&](double ip) { double ig; double ik = cathodeI(-Rk * ip, Vs - Ra * ip - Rk * ip, ig); return ik - ig - ip; });
        Vk0 = Rk * ip; Vp0 = Vs - Ra * ip;
        double v[2] = {-Vk0, Vp0 - Vk0}, i[2], J[4]; tubes::triode(tubes::k12AX7, 1, v, i, J);
        gm = J[2]; rp = 1 / J[3]; mu = gm * rp;
    }
    // the grid's voltage at the tube after grid current through a source resistance Rs (vs: grid-to-cathode at the source)
    static double gridAfterRs(double vs, double Rs) {
        if (vs < -0.5) return vs;
        return bisect(-0.5, vs, [&](double g) { double ig; cathodeI(g, 200, ig); return g + Rs * ig - vs; });
    }
    // open-circuit plate volts (AC) against grid volts (AC), cathode held at its idle voltage
    double plate(double a, double Rs) const {
        double g = gridAfterRs(a - Vk0, Rs);
        double ip = bisect(0.0, Vs / Ra, [&](double ip) { double ig; double ik = cathodeI(g, Vs - Ra * ip - Vk0, ig); return ik - ig - ip; });
        return Vs - Ra * ip - Vp0;
    }
    double rout() const { return 1.0 / (1.0 / rp + 1.0 / Ra); }        // Thevenin resistance at the plate
    // the cathode bypass as a shelf on the grid signal: (1 + s tau) / (1 + D + s tau), D = (mu + 1) Rk / (Ra + rp)
    void shelf(Iir1 &f, double Ck, double fs) const {
        double tau = Rk * Ck, D = (mu + 1) * Rk / (Ra + rp);
        f.design(1, tau, 1 + D, tau, fs);
    }
};
// V2a (common cathode, 100k plate) DC-coupled into V2b (cathode follower, 100k cathode resistor), both on the V2 node
struct Pair {
    Common a{kV2, 100e3, 820}; double Rkb = 100e3, Vkb0 = 0, rout = 1000;
    void idle() {
        a.idle();
        // V2b idle: its grid is V2a's plate (V2a's current plus V2b's grid current through the 100k)
        double vg = a.Vp0, vk = bisect(0.0, vg + 5, [&](double k) { double ig; return cathodeI(vg - k, kV2 - k, ig) - k / Rkb; });
        Vkb0 = vk;
        double v[2] = {vg - vk, kV2 - vk}, i[2], J[4]; tubes::triode(tubes::k12AX7, 1, v, i, J);
        double gk = J[0] + J[2] + J[3];                        // d(cathode current)/d(cathode volts), sign flipped
        rout = 1.0 / (gk + 1.0 / Rkb);
    }
    // V2b cathode volts (AC) against V2a grid volts (AC), V2a's cathode held at idle; Rs: the mixer's resistance
    double out(double x, double Rs, double &vpPrev, double &vkPrev) const {
        double g = Common::gridAfterRs(x - a.Vk0, Rs);
        // unknowns: V2a plate vp (= V2b grid) and V2b cathode vk. For a given vp, vk follows from V2b alone; then
        // KCL at V2a's plate: (V2 - vp)/100k = V2a plate current + V2b grid current
        auto kOf = [&](double vp) {
            return bisect(-5.0, vp + 50, [&](double k) { double ig; return cathodeI(vp - k, kV2 - k, ig) - k / Rkb; });
        };
        auto kcl = [&](double vp) {
            double k = kOf(vp), igb; cathodeI(vp - k, kV2 - k, igb);
            double iga; double ika = cathodeI(g, vp - a.Vk0, iga);
            return (kV2 - vp) / a.Ra - (ika - iga) - igb;
        };
        double vp = bisect(0.5, kV2, kcl);
        double vk = kOf(vp);
        vpPrev = vp; vkPrev = vk;
        return vk - Vkb0;
    }
};
}  // namespace stage

class Engine {
public:
    void prepare(double sampleRate, int maxBlock) {
        fs = sampleRate; (void)maxBlock;
        R = std::max(1, (int)std::lround(circuitRate / fs)); fc = fs * R;
        if (!tablesBuilt) buildTables();
        os.prepare(R, 32, 9.0);                           // the suite's one streaming oversampler (audio.hpp), the Plexi's own Kaiser beta 9
        design(true);
        reset();
    }
    void reset() {
        os.reset();
        shHT.z = shN.z = sh2.z = lpHT.z = lpN.z = pres.z = ot.z = 0; stack.clear(); piV = 0;
        mix.zero();
        env = 0; sag = 0;
    }
    void set(int id, float value) {
        if (id < 0 || id >= kNumParams || knob[id] == value) return;
        knob[id] = value; dirty = true;
        if (id == kVol1 || id == kVol2) dirtyMix = true;
    }
    void process(float *L_, float *R_, int n) {
        if (dirty) design(dirtyMix);
        double vin = std::pow(10.0, knob[kInput] / 20.0);
        for (int k = 0; k < n; k++) L_[k] = processSample(L_[k] * vin);
        if (R_ && R_ != L_) for (int k = 0; k < n; k++) R_[k] = L_[k];
    }
    int latency() const { return os.latency(); }
    double tail() const { return 0.5; }

    // ---- for the test tool ----
    double circuitRate = 96000.0; int R = 2; double fc = 96000;
    float knob[kNumParams] = {5, 5, 5, 5, 7, 5, 2, 0};
    double bplus() const { return kBplus - sag; }
    // one step at the circuit rate: guitar volts in, speaker volts out
    double step(double x) { return power(pre(x)); }
    // the preamp: guitar volts in, tone-stack output volts out
    double pre(double x) {
        double gHT = mode != 1 ? lpHT.process(inHT * x) : 0.0, gN = mode != 0 ? lpN.process(inN * x) : 0.0;
        double eHT = (mode == 2 ? tHTj : tHT)(shHT.process(gHT));
        double eN = (mode == 2 ? tNj : tN)(shN.process(gN));
        const double mu[2] = {eHT, eN}; mix.step(mu);
        return stack.process(t2(sh2.process(mix.y[0])));
    }
    // the power section: tone-stack volts in, speaker volts out
    double power(double s) {
        // the PI's 22n coupling cap into its 1M grid leak, the grid conducting above +piClamp through piGrid ohms:
        // on hard drive the cap charges and shifts the PI's bias (backward Euler, solved in closed form)
        double a = s * piOC - piV, g = a / (1 + piZ / fit.piLeak);  // piOC: the stack's output back to open circuit (TSC
        if (g > fit.piClamp) g = (a + piZ * fit.piClamp / fit.piGrid) / (1 + piZ / fit.piLeak + piZ / fit.piGrid);   // already loaded it with 1M)
        piV += (a - g) / piZ * piTC;
        double d = pres.process(g);
        double vc = fit.swing * (kBplus - sag), u = std::fabs(d) / vc, c = clip(u) + fit.slope * (u - clip(u));
        double y = ot.process(d >= 0 ? vc * c : -vc * c);    // the clipped wave, its DC (the shifted PI bias) blocked
        env += envK * (std::fabs(y) - env);                  // average |output| -> supply current -> B+ drop
        double target = std::min(fit.sagMax, fit.sagA * env + fit.sagB * env * env);
        sag += (target > sag ? atk : rel) * (target - sag);
        return y;
    }
    float processSample(float volts) {
        const double o = os.process(volts, [this](double u) { return step(u); });   // the core gets u x R
        return (float)(o / kOutVolts);
    }
    stage::Common v1HT{kV1, 100e3, 2.7e3}, v1N{kV1, 100e3, 820}; stage::Pair v2;
    double piVolts() const { return piV; }
    double piZ = 1e3, piTC = 1, piOC = 1;          // the PI coupling's source (the test may set an ideal one)
    Fit fit;

private:
    void buildTables() {
        v1HT.idle(); v1N.idle(); v2.idle();
        const int n = 2048;
        tHT.build(-40, 40, n, [&](double a) { return v1HT.plate(a, 34e3); });
        tHTj.build(-40, 40, n, [&](double a) { return v1HT.plate(a, 68e3); });
        tN.build(-40, 40, n, [&](double a) { return v1N.plate(a, 34e3); });
        tNj.build(-40, 40, n, [&](double a) { return v1N.plate(a, 102e3); });
        double vp, vk;
        t2.build(-60, 60, n, [&](double a) { return v2.out(a, 300e3, vp, vk); });   // the mixer's ~300k behind V2a
        clip.build(0, 8, 4096, [&](double u) { return u / std::pow(1 + std::pow(u, fit.knee), 1 / fit.knee); });
        buildMix();
        tablesBuilt = true;
    }
    void design(bool remix) {
        mode = (int)std::lround(knob[kJumper]);
        auto k01 = [&](int id) { return std::min(1.0, std::max(0.0, knob[id] / 10.0)); };
        v1HT.shelf(shHT, 0.68e-6, fc); v1N.shelf(shN, 250e-6, fc); v2.a.shelf(sh2, 0.68e-6, fc);
        {   // the input jacks: jumpered, the guitar reaches High Treble through 68k (its other 68k and the patch lead's
            // 1M load it) and Normal through 68k + 68k + 34k; each grid's Miller capacitance against that resistance
            double cHT = 1.7e-12 * (1 + v1HT.gm * v1HT.rout()), cN = 1.7e-12 * (1 + v1N.gm * v1N.rout());
            double rHT = mode == 2 ? 1 / (1 / 68e3 + 1 / 1.068e6) : 34e3, rN = mode == 2 ? 1 / (1 / 136e3 + 1 / 1e6) + 34e3 : 34e3;
            inHT = mode == 2 ? 1.068e6 / 1.136e6 : 1.0; inN = mode == 2 ? inHT * 1e6 / 1.068e6 : 1.0;
            lpHT.design(1, 0, 1, rHT * cHT, fc); lpN.design(1, 0, 1, rN * cN, fc);
        }
        if (remix) setMix(audioTaper(k01(kVol1)), audioTaper(k01(kVol2)));
        // the tone stack: TSC's Marshall transfer function, source = the cathode follower, load = the PI's 1M
        {
            const double RIN = v2.rout, R1 = 33e3, RL = 1e6, C1 = 500e-12, C2 = 22e-9, C3 = 22e-9;
            double t = k01(kTreble), b = k01(kBass), m = k01(kMiddle);
            double RT1 = rmin(250e3 * (1 - t)), RT2 = rmin(250e3 * t), RB = rmin(1e6 * b), RM1 = rmin(25e3 * (1 - m)), RM2 = rmin(25e3 * m);
            double num[4], den[4];
            tscMarshall(RIN, R1, RT1, RT2, RB, RM1, RM2, RL, C1, C2, C3, num, den);
            stack.design(num, den, fc);
            tscMarshall(RIN, R1, RT1, RT2, RB, RM1, RM2, 100e3, C1, C2, C3, stackNum, stackDen);
            for (int q = 0; q < 4; q++) { zNum[q] = num[q]; zDen[q] = den[q]; }
        }
        {   // the PI coupling: its source is the stack's own output impedance (from TSC: the drop from a 1M to a 100k load at 1 kHz)
            double rs = stackZout(); piTC = 1.0 / (fc * 22e-9); piZ = rs + piTC; piOC = (1 + rs / 1e6) * (1 + piZ / fit.piLeak) / (1 + piZ / 1e6);
        }
        {   // closed loop with the Presence network: Z = Ra + Rb / (1 + s Rb C)
            double p = k01(kPresence), Ra = rmin((1 - p) * 5e3), Rb = rmin(p * 5e3), C = 0.1e-6, Rf = 47e3;
            // Z = N / Dz, N = (Ra + Rb) + s Ra Rb C, Dz = 1 + s Rb C ; Acl = A (Rf Dz + N) / (Rf Dz + N + A k N)
            double n0 = Ra + Rb, n1 = Ra * Rb * C, d0 = 1, d1 = Rb * C;
            double top0 = Rf * d0 + n0, top1 = Rf * d1 + n1;
            pres.design(kAol * top0, kAol * top1, top0 + kAol * kBeta * n0, top1 + kAol * kBeta * n1, fc);
        }
        ot.design(0, 1, 2 * M_PI * fit.otCorner, 1, fc);   // the output transformer passes no DC
        atk = 1 - std::exp(-1 / (fit.sagAttack * fc)); rel = 1 - std::exp(-1 / (fit.sagRelease * fc)); envK = 1 - std::exp(-1 / (fit.envTime * fc));
        dirty = dirtyMix = false;
    }
    // the volumes, bright cap, coupling caps and mixer between the V1 plates and V2a's grid (a linear filter): the parts
    // are laid out once; a Volume knob only changes four resistor values and recompiles (no allocation)
    void buildMix() {
        dk::Net &n = mix;
        n.V("sHT", "0"); n.R("sHT", "pHT", v1HT.rout()); n.V("sN", "0"); n.R("sN", "pN", v1N.rout());
        n.C("pHT", "tHT", 2.2e-9); volHa = n.R("tHT", "wHT", 5e5); volHb = n.R("wHT", "0", 5e5); n.C("tHT", "wHT", 5e-9);
        n.C("pN", "tN", 22e-9); volNa = n.R("tN", "wN", 5e5); volNb = n.R("wN", "0", 5e5);
        n.R("wHT", "m", 470e3); n.C("wHT", "m", 500e-12); n.R("wN", "m", 470e3);
        double a2 = v2.a.gm * v2.a.rout();
        n.C("m", "0", 1.7e-12 * (1 + a2));                      // V2a's grid-plate capacitance, Miller-multiplied
        n.out("m");
    }
    void setMix(double f1, double f2) {
        mix.setR(volHa, rmin((1 - f1) * 1e6)); mix.setR(volHb, rmin(f1 * 1e6));
        mix.setR(volNa, rmin((1 - f2) * 1e6)); mix.setR(volNb, rmin(f2 * 1e6));
        mix.compile(1.0 / fc);                          // the caps keep their charge
    }
    // the stack's output impedance at 1 kHz, from its response into 1M and into 100k: H = Voc RL / (RL + Z)
    double stackZout() const {
        std::complex<double> s(0, 2 * M_PI * 1000);
        auto ev = [&](const double *c) { std::complex<double> r = 0, p = 1; for (int k = 0; k < 4; k++) { r += c[k] * p; p *= s; } return r; };
        std::complex<double> r = (ev(zNum) / ev(zDen)) / (ev(stackNum) / ev(stackDen));
        const double R1 = 1e6, R2 = 100e3;
        return std::abs(R1 * R2 * (1.0 - r) / (r * R2 - R1));
    }
public:
    // TSC (Duncan's Tone Stack Calculator; web port guitarscience.net/tsc/marshall.htm) Marshall stack: Vout/Vin as
    // polynomials in s, coefficients of s^0..s^3, copied term for term from that page's doCalc()
    static void tscMarshall(double RIN, double R1, double RT1, double RT2, double RB, double RM1, double RM2, double RL,
                            double C1, double C2, double C3, double *num, double *den);

private:
    double fs = 48000; audio::StreamOversampler os;
    bool tablesBuilt = false, dirty = true, dirtyMix = true; int mode = 2;
    Table tHT, tHTj, tN, tNj, t2, clip;
    Iir1 shHT, shN, sh2, lpHT, lpN, pres, ot; Iir3 stack; double inHT = 1, inN = 1, piV = 0, stackNum[4] = {}, stackDen[4] = {}, zNum[4] = {}, zDen[4] = {}; dk::Net mix; int volHa = 0, volHb = 0, volNa = 0, volNb = 0;
    double env = 0, sag = 0, atk = 0, rel = 0, envK = 0;
};

inline void Engine::tscMarshall(double RIN, double R1, double RT1, double RT2, double RB, double RM1, double RM2, double RL,
                                double C1, double C2, double C3, double *num, double *den) {
    den[3] = RM1*RM2*RT1*RT2*C1*C2*C3 + RB*RM2*RT1*RT2*C1*C2*C3 + RIN*RM1*RT1*RT2*C1*C2*C3 + R1*RM1*RT1*RT2*C1*C2*C3
     + RB*RIN*RT1*RT2*C1*C2*C3 + R1*RB*RT1*RT2*C1*C2*C3 + RL*RM1*RM2*RT2*C1*C2*C3 + RIN*RM1*RM2*RT2*C1*C2*C3
     + RB*RL*RM2*RT2*C1*C2*C3 + RB*RIN*RM2*RT2*C1*C2*C3 + RIN*RL*RM1*RT2*C1*C2*C3 + R1*RL*RM1*RT2*C1*C2*C3
     + R1*RIN*RM1*RT2*C1*C2*C3 + RB*RIN*RL*RT2*C1*C2*C3 + R1*RB*RL*RT2*C1*C2*C3 + R1*RB*RIN*RT2*C1*C2*C3
     + RL*RM1*RM2*RT1*C1*C2*C3 + RIN*RM1*RM2*RT1*C1*C2*C3 + R1*RM1*RM2*RT1*C1*C2*C3 + RB*RL*RM2*RT1*C1*C2*C3
     + RB*RIN*RM2*RT1*C1*C2*C3 + R1*RB*RM2*RT1*C1*C2*C3 + RIN*RL*RM1*RT1*C1*C2*C3 + R1*RL*RM1*RT1*C1*C2*C3
     + RB*RIN*RL*RT1*C1*C2*C3 + R1*RB*RL*RT1*C1*C2*C3 + R1*RL*RM1*RM2*C1*C2*C3 + R1*RIN*RM1*RM2*C1*C2*C3
     + R1*RB*RL*RM2*C1*C2*C3 + R1*RB*RIN*RM2*C1*C2*C3 + R1*RIN*RL*RM1*C1*C2*C3 + R1*RB*RIN*RL*C1*C2*C3;
    den[2] = RM2*RT1*RT2*C1*C2 + RM1*RT1*RT2*C1*C2 + RIN*RT1*RT2*C1*C2 + RB*RT1*RT2*C1*C2 + R1*RT1*RT2*C1*C2 + RL*RM2*RT2*C1*C2
     + RIN*RM2*RT2*C1*C2 + RL*RM1*RT2*C1*C2 + RIN*RM1*RT2*C1*C2 + RIN*RL*RT2*C1*C2 + RB*RL*RT2*C1*C2 + R1*RL*RT2*C1*C2
     + RB*RIN*RT2*C1*C2 + R1*RIN*RT2*C1*C2 + RL*RM2*RT1*C1*C2 + RIN*RM2*RT1*C1*C2 + R1*RM2*RT1*C1*C2 + RL*RM1*RT1*C1*C2
     + RIN*RM1*RT1*C1*C2 + R1*RM1*RT1*C1*C2 + RIN*RL*RT1*C1*C2 + RB*RL*RT1*C1*C2 + R1*RL*RT1*C1*C2 + RB*RIN*RT1*C1*C2
     + R1*RB*RT1*C1*C2 + R1*RL*RM2*C1*C2 + R1*RIN*RM2*C1*C2 + R1*RL*RM1*C1*C2 + R1*RIN*RM1*C1*C2 + R1*RIN*RL*C1*C2
     + R1*RB*RL*C1*C2 + R1*RB*RIN*C1*C2 + RM1*RM2*RT2*C2*C3 + RB*RM2*RT2*C2*C3 + RIN*RM1*RT2*C2*C3 + R1*RM1*RT2*C2*C3
     + RB*RIN*RT2*C2*C3 + R1*RB*RT2*C2*C3 + RL*RM1*RM2*C2*C3 + RIN*RM1*RM2*C2*C3 + R1*RM1*RM2*C2*C3 + RB*RL*RM2*C2*C3
     + RB*RIN*RM2*C2*C3 + R1*RB*RM2*C2*C3 + RIN*RL*RM1*C2*C3 + R1*RL*RM1*C2*C3 + RB*RIN*RL*C2*C3 + R1*RB*RL*C2*C3
     + RM2*RT1*RT2*C1*C3 + RIN*RT1*RT2*C1*C3 + R1*RT1*RT2*C1*C3 + RL*RM2*RT2*C1*C3 + RIN*RM2*RT2*C1*C3 + RIN*RL*RT2*C1*C3
     + R1*RL*RT2*C1*C3 + R1*RIN*RT2*C1*C3 + RM1*RM2*RT1*C1*C3 + RL*RM2*RT1*C1*C3 + RIN*RM2*RT1*C1*C3 + RB*RM2*RT1*C1*C3
     + R1*RM2*RT1*C1*C3 + RIN*RM1*RT1*C1*C3 + R1*RM1*RT1*C1*C3 + RIN*RL*RT1*C1*C3 + R1*RL*RT1*C1*C3 + RB*RIN*RT1*C1*C3
     + R1*RB*RT1*C1*C3 + RL*RM1*RM2*C1*C3 + RIN*RM1*RM2*C1*C3 + RB*RL*RM2*C1*C3 + R1*RL*RM2*C1*C3 + RB*RIN*RM2*C1*C3
     + R1*RIN*RM2*C1*C3 + RIN*RL*RM1*C1*C3 + R1*RL*RM1*C1*C3 + R1*RIN*RM1*C1*C3 + RB*RIN*RL*C1*C3 + R1*RIN*RL*C1*C3
     + R1*RB*RL*C1*C3 + R1*RB*RIN*C1*C3;
    den[1] = RM2*RT2*C2 + RM1*RT2*C2 + RIN*RT2*C2 + RB*RT2*C2 + R1*RT2*C2 + RL*RM2*C2 + RIN*RM2*C2
     + R1*RM2*C2 + RL*RM1*C2 + RIN*RM1*C2 + R1*RM1*C2 + RIN*RL*C2 + RB*RL*C2 + R1*RL*C2 + RB*RIN*C2 + R1*RB*C2 + RT1*RT2*C1 + RL*RT2*C1 + RIN*RT2*C1
     + RM2*RT1*C1 + RM1*RT1*C1 + RL*RT1*C1 + RB*RT1*C1 + RL*RM2*C1 + RIN*RM2*C1 + RL*RM1*C1 + RIN*RM1*C1 + RIN*RL*C1 + RB*RL*C1 + RB*RIN*C1
     + RM2*RT2*C3 + RIN*RT2*C3 + R1*RT2*C3 + RM1*RM2*C3 + RL*RM2*C3 + RIN*RM2*C3 + RB*RM2*C3  + R1*RM2*C3 + RIN*RM1*C3 + R1*RM1*C3
     + RIN*RL*C3 + R1*RL*C3 + RB*RIN*C3 + R1*RB*C3;
    den[0] = RT2 + RM2 + RM1 + RL + RB;
    num[3] = C1*C2*C3*RL*RM1*RM2*RT2 + C1*C2*C3*RB*RL*RM2*RT2
     + C1*C2*C3*R1*RL*RM1*RT2 + C1*C2*C3*R1*RB*RL*RT2 + C1*C2*C3*RL*RM1*RM2*RT1
     + C1*C2*C3*RB*RL*RM2*RT1 + C1*C2*C3*R1*RL*RM1*RM2 + C1*C2*C3*R1*RB*RL*RM2;
    num[2] = C1*C3*RL*RM2*RT2 + C1*C2*RL*RM2*RT2 + C1*C2*RL*RM1*RT2
     + C1*C2*RB*RL*RT2 + C1*C3*R1*RL*RT2 + C1*C2*R1*RL*RT2 + C1*C3*RL*RM2*RT1
     + C1*C2*RL*RM2*RT1 + C1*C2*RL*RM1*RT1 + C1*C2*RB*RL*RT1 + C2*C3*RL*RM1*RM2
     + C1*C3*RL*RM1*RM2 + C2*C3*RB*RL*RM2 + C1*C3*RB*RL*RM2 + C1*C3*R1*RL*RM2
     + C1*C2*R1*RL*RM2 + C1*C3*R1*RL*RM1 + C1*C2*R1*RL*RM1 + C1*C3*R1*RB*RL
     + C1*C2*R1*RB*RL;
    num[1] = C1*RL*RT2 + C3*RL*RM2 + C2*RL*RM2 + C1*RL*RM2 + C2*RL*RM1 + C1*RL*RM1 + C2*RB*RL + C1*RB*RL;
    num[0] = 0;
}

}  // namespace plexi
