// The Shin-ei Uni-Vibe (Univox, 1968-), the pedal on Hendrix's "Machine Gun" and "Message to Love" that Stevie Ray
// Vaughan also used, as a Frost suite pedal (../../FrostSuite/kit/pedal.hpp shape).
//
// LIGHT ENGINE (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling 2026-11-22): nothing here
// solves the circuit while it plays. The whole circuit, part by part on the solver, is src/univibe_circuit.hpp, an
// offline reference: tools/univibetest.cpp checks THAT against the sources and grades THIS against it.
//   AUDIO  the preamp as its measured gain and Q3's clipping; each phase stage as a cubic IIR whose coefficients come
//          from its parts (Cp, the 1 uF + LDR + 4.7K leg, the splitter's collector/emitter ratio, the bootstrapped
//          100K bias) and its LDR's resistance now; each follower's Vbe from its bias current and load (a table);
//          Q3's dry-leg current solved inside the sample; the mixer's two coupling caps as two biquads; the Volume pot.
//   SWEEP  at 8 kHz: one cycle of the lamp current, baked from the circuit's LFO + Intensity pot + driver at 9 x 5
//          knob points (`univibetest bake`), played back; the lamp's filament temperature (its thermal lag); the
//          light; four CdS LDRs with their fast-on / slow-off. That lag and that asymmetry are why the throb is not a
//          plain sine.
//
// SOURCES (saved under schematics/, see schematics/univibe-SOURCES.txt):
//  * R.G. Keen, "The Technology of the Univibe", geofex.com (1998-2010): the circuit block by block; the phase
//    capacitors "0.015uF, 0.22uF, 470pF, and 0.0047uF"; the preamp's 22K/47K input, 1.2M loads, 6.8K, 4.7K and split
//    emitter; the 100K/47K bias + bootstrap of each stage; the mixer's two 100K (chorus) and 47K/220K (vibrato); the
//    LFO's three caps, 220K/4.7K/100K-pot legs and diodes across the centre cap; the lamp: "nominal 28V, 40ma bulb.
//    The cold resistance is just over 100 ohms"; the lamp driver's 150 ohm emitter resistor in some originals.
//  * R.G. Keen, "NeoVibe, a Univibe Workalike" (geofex.com, schematics/univibe-geofex-neovibe.pdf, schematic page 6,
//    parts list page 4): "This unit replicates the circuit of the old original as manufactured by Unicord". Every
//    designator and value (R1..R50, C1..C23) is that schematic's. The NeoVibe's own changes are NOT taken: its 7815
//    regulator (the original was RC-filtered), its true bypass, its 68 ohm + trimmer (the original's fixed 150 ohm).
//  * C. Darabundit, R. Wedelich, P. Bischoff, "Digital Grey Box Model of the Uni-Vibe Effects Pedal", DAFx-19
//    (schematics/univibe-dafx2019-darabundit.pdf), measured on an original unit: the supplies "+17VDC" (signal) and
//    "+21VDC" (LFO and lamp) of its Figure 2; Table 1, each LDR's measured min / max resistance (used to calibrate
//    the four LDRs, below); "From toe-to-heel the Speed traverses approximately 0 Hz to 7.6 Hz" (sec. 2.1; the 0 Hz
//    end is the heel's cancel switch); the LDR curves' "increasing asymmetry as intensity increases due to the LDRs
//    having different turn-on and turn-off times" (sec. 4.2).
//
// WHAT IS NOT FROM A SOURCE (stated, chosen, and tested only for its effect):
//  * the lamp's thermal model: tungsten resistance ~ T^1.21 (fits the handbook resistivity of tungsten 300-3000 K to
//    a few %), rated 28 V / 40 mA (Keen) at a filament temperature of 2400 K (a typical miniature lamp). The
//    miniature-lamp laws lamp makers print (current ~ V^0.55, light ~ V^3.5 near the rating) make the steady loss
//    ~ T^4.17. That puts the idle lamp (Intensity 0) near 1280 K, the "dim orange glow" Keen and the NeoVibe notes
//    set the bias to; it makes the cold filament 55 ohm where Keen measured "just over 100 ohms" (a cooler-running
//    filament would fit his reading but not the orange idle glow; the glow was kept). The light the CdS cells see:
//    Wien's law at 600 nm, exp(-hc / (lambda k T)) (the lamp idles far below its rating, where the lamp laws' light
//    exponent stops holding). Thermal time constant 10 ms at the rated point: a ~10 um tungsten wire long enough for
//    700 ohm hot holds about 2e-5 J/K against a loss slope of 2e-3 W/K (Keen: at 60 Hz the bulb "responds ... only to
//    the average"). The loss law makes it slower when dim (~T^-3.17, ~75 ms at the idle glow): it heats fast and
//    cools slowly.
//  * the LDR model: photoconductor recombination dn/dt = (G tau0 - n^(1/gamma)) / tau0, conductance ~ n, gamma 0.8
//    (CdS cells are 0.55-0.9; 0.7 could not reach Table 1's widest swing), tau0 6 ms (-> ~4 ms turn-on near the bright
//    end, ~40 ms let-go near the dark end). Each LDR's sensitivity and conductance scale are FIT to DAFx Table 1's
//    min / max at full Intensity, 4 Hz (the speed of their Figure 8) by `univibetest calibrate`: kLdr below.
//  * the transistors (no published SPICE models): src/parts.hpp k2SC539 Bf 180, k2SC828 Bf 250, Is 15 fA.
//  * measured on the circuit reference, where the parts give no closed form: the preamp's gain (2.52), Q3's
//    emitter's swing room (-3.12 / +4.25 V), the followers' quiescent emitter voltages (4.3 V, Q10 6.2 V).
//  * the guitar: an ideal source, 1 V at 0 dBFS in; 1 V out = 0 dBFS. The second input jack is left unplugged. The
//    amp input after the Volume pot: 1 Mohm.
// Not modelled: the power supply's half-wave ripple, the cancel switch (Speed 0 % is the slowest the pot goes, not
// 0 Hz; FL's bypass does the cancelling), the light shield's reflections beyond the four fitted sensitivities, and,
// past 0 dBFS, the stages' own saturation (the engine compresses less than the circuit there; see the test).
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"   // frost::Biquad: the suite's one biquad
#include "parts.hpp"
#include <array>
#include <cmath>
#include <algorithm>
#include <iterator>

namespace univibe {

// ---------------- the pedal's face (suite contract) ----------------
inline constexpr const char *kModeNames[] = {"Chorus", "Vibrato"};
inline constexpr frost::Param kParams[] = {
    {"Speed", 0, 100, 40, frost::Unit::Percent},                 // the foot pedal (dual 100K log), toe = 100 %
    {"Intensity", 0, 100, 70, frost::Unit::Percent},             // 50K lin, LFO into the lamp driver
    {"Volume", 0, 100, 80, frost::Unit::Percent},                // 100K log
    {"Chorus/Vibrato", 0, 1, 0, frost::Unit::Indexed, kModeNames},
};
inline constexpr frost::PedalInfo kInfo = {"Uni-Vibe circuit", "UVib", "UniVibe", kParams, std::size(kParams), frost::Io::MonoIn};
enum { kSpeed = 0, kIntensity, kVolume, kMode };

// ---------------- part values ----------------
constexpr double kVsig = 17.0, kVlamp = 21.0;                                   // DAFx-19 Figure 2
constexpr double kCp[4] = {0.015e-6, 0.22e-6, 470e-12, 0.0047e-6};            // C5, C9, C12, C15 (Keen)
inline double taper(double x) { x = std::min(1.0, std::max(0.0, x)); return (std::pow(10.0, 2 * x) - 1) / 99.0; } // log pot, 10 % at mid

// ---------------- the lamp: a tungsten filament with a temperature ----------------
struct LampModel {
    // Rated 28 V / 40 mA (Keen). Tungsten R ~ T^1.21; the miniature-lamp laws (current ~ V^0.55, light ~ V^3.5 near
    // the rating) make the steady loss ~ T^4.17. The light the CdS cells see is Wien's at 600 nm, exp(-hc/(lambda k T)),
    // because this lamp idles far below its rating where the lamp law's light exponent no longer holds.
    double T0 = 293, Tr = 2400, Vr = 28, Ir = 0.040, expo = 1.21, lossExp = 4.17, lambda = 600e-9;
    double tauRated = 0.010;                         // thermal time constant at the rated point (see the header)
    double Rr = 0, Pr = 0, Cth = 0, theta = 0;
    void init() { Rr = Vr / Ir; Pr = Vr * Ir; Cth = tauRated * dLoss(Tr); theta = 1.4388e-2 / lambda; }
    double R(double T) const { return Rr * std::pow(T / Tr, expo); }
    double loss(double T) const { return Pr * (std::pow(T / Tr, lossExp) - std::pow(T0 / Tr, lossExp)); }
    double dLoss(double T) const { return Pr * lossExp / Tr * std::pow(T / Tr, lossExp - 1); }
    double light(double T) const { return std::exp(theta / Tr - theta / T); }   // 1 at the rated point
    double steadyT(double P) const {                 // loss(T) = P (for the no-lag instrument switch)
        double lo = T0, hi = 2 * Tr; if (P <= 0) return T0;
        for (int i = 0; i < 60; i++) { double m = 0.5 * (lo + hi); (loss(m) < P ? lo : hi) = m; }
        return 0.5 * (lo + hi);
    }
    // one step of the filament's heat balance: explicit, dt well under its time constant, at most 25 K a step
    double step(double T, double P, double dt, bool lag) const {
        if (!lag) return steadyT(P);
        double dT = dt * (P - loss(T)) / Cth, lim = 25;
        return std::max(T0, T + std::max(-lim, std::min(lim, dT)));
    }
};

// ---------------- the four LDRs: CdS photoconductors ----------------
struct LdrFit { double sens, gScale; };              // fit by `univibetest calibrate` to DAFx-19 Table 1
// Calibration constants (Intensity 100 %, ~4 Hz). See tools/univibetest.cpp `calibrate`.
inline constexpr LdrFit kLdr[4] = {{1.11583, 0.000610599}, {5.7984, 0.000292656}, {11.7816, 0.00014664}, {309.353, 1.29737e-05}};
constexpr double kLdrGamma = 0.8, kLdrTau0 = 0.006, kLdrDark = 1.0 / 20e6;

struct Ldr {
    double n = 0, sens = 1, gScale = 1.0 / 10e3; bool asym = true;
    double R() const { return 1.0 / (kLdrDark + gScale * n); }
    void step(double light, double dt) {             // light: the lamp's, 1 = rated
        double G = sens * light;                     // generation, in units of 1 / tau0
        if (!asym) { n = std::pow(G, kLdrGamma); return; }   // a test control: no on / off times at all, the steady value at once
        // local time constant gamma*tau0*n^(1-1/gamma): short when bright; sub-step so the explicit step stays stable
        double tl = n > 0 ? kLdrGamma * kLdrTau0 * std::pow(n, 1 - 1 / kLdrGamma) : kLdrTau0;
        int k = std::min(64, std::max(1, (int)std::ceil(4 * dt / tl))); double h = dt / k;
        for (int i = 0; i < k; i++) { n += h * (G - std::pow(n, 1.0 / kLdrGamma)) / kLdrTau0; if (n < 0) n = 0; }
    }
};

// ---------------- the lamp drive, baked from the circuit reference ----------------
// The LFO (a phase-shift oscillator on a darlington), the Intensity pot and the lamp driver Q13 are not run live:
// `univibetest bake` runs them part by part on src/univibe_circuit.hpp at 9 Speeds x 5 Intensities and stores, per
// point, the oscillator's frequency and one cycle of the lamp current as its mean and first harmonics (phase taken
// from the fundamental). The engine plays that cycle back, interpolated between the points.
constexpr int kDriveSpeeds = 9, kDriveInts = 5, kDriveHarm = 6;
struct DrivePoint { double hz, dc, re[kDriveHarm], im[kDriveHarm]; };
inline constexpr DrivePoint kDrive[kDriveSpeeds][kDriveInts] = {   // `univibetest bake`, from src/univibe_circuit.hpp
    {{0.852737, 0.0157534, {7.7146e-08, -9.8703e-11, 2.1425e-09, -2.096e-12, 2.2572e-10, -8.1013e-13}, {-9.9262e-24, -8.557e-13, 1.8896e-09, -7.6381e-12, 3.7311e-10, -1.5357e-12}},
     {0.852647, 0.015751, {0.00072236, -3.4405e-06, 6.7883e-06, -9.0807e-08, -1.6134e-06, 4.4441e-09}, {4.0658e-20, 1.1037e-06, 2.2227e-05, -1.216e-07, 3.138e-06, -2.7911e-08}},
     {0.852432, 0.0157463, {0.0012368, -9.8432e-06, 1.1052e-05, -3.3295e-07, -2.9822e-06, 9.1061e-09}, {-8.1315e-20, 3.3752e-06, 3.9351e-05, -3.5334e-07, 5.5095e-06, -7.1683e-08}},
     {0.851945, 0.0157393, {0.001741, -1.9179e-05, 3.4683e-05, -9.7332e-07, 7.0371e-07, -8.7915e-08}, {1.0842e-19, 8.3981e-06, 5.5918e-05, -4.2564e-07, 1.0288e-05, -1.3559e-07}},
     {0.850943, 0.0157299, {0.0022472, -3.2658e-05, 0.00010022, -1.9941e-06, 1.7922e-05, -2.8516e-07}, {2.1684e-19, 2.1819e-05, 6.0765e-05, 1.0338e-06, 9.0106e-06, 1.2898e-07}}},
    {{1.04792, 0.0157534, {1.2306e-07, -2.3697e-10, 1.1253e-11, 1.0322e-11, -8.8314e-10, 5.5023e-12}, {-1.3235e-23, -1.8828e-11, 5.2909e-09, -2.052e-11, 2.0835e-10, 1.7564e-12}},
     {1.04789, 0.015748, {0.0011037, -6.9717e-06, -2.1647e-05, 5.2643e-08, -5.4936e-06, 4.4173e-08}, {1.0842e-19, 2.9904e-06, 3.7091e-05, -3.545e-07, -4.8791e-06, 4.0029e-08}},
     {1.0478, 0.0157373, {0.0019002, -1.9988e-05, -3.8243e-05, -8.1632e-08, -1.0005e-05, 1.4268e-07}, {1.0842e-19, 9.7504e-06, 6.5739e-05, -1.1147e-06, -8.4021e-06, 6.0571e-08}},
     {1.04729, 0.0157193, {0.0027626, -3.9704e-05, -2.6156e-05, -1.2773e-06, -2.1509e-05, 3.2977e-07}, {2.1684e-19, 2.4304e-05, 0.00012092, -2.3385e-06, -1.7637e-06, -1.3878e-07}},
     {1.04543, 0.0156902, {0.0037609, -6.7145e-05, 8.4517e-05, -5.9694e-06, -1.7575e-05, -3.2014e-07}, {-8.6736e-19, 6.5973e-05, 0.00021227, -8.139e-07, 3.8722e-05, -6.8832e-07}}},
    {{1.30991, 0.0157534, {1.9055e-07, -5.8005e-10, -5.9831e-09, 6.3524e-11, -1.576e-10, -5.575e-12}, {-1.9852e-23, -1.3946e-10, 6.1329e-09, -1.8992e-11, -1.5895e-09, 1.5222e-11}},
     {1.3101, 0.015742, {0.0016424, -1.2928e-05, -6.606e-05, 5.6425e-07, 8.7569e-06, -9.9607e-08}, {-2.1684e-19, 6.8884e-06, 2.2324e-05, -4.4186e-07, -9.5069e-06, 9.9437e-08}},
     {1.31053, 0.0157192, {0.0028453, -3.6362e-05, -0.00011736, 9.7782e-07, 1.445e-05, -9.5461e-08}, {1.0842e-19, 2.4379e-05, 4.2981e-05, -1.8447e-06, -1.7921e-05, 2.9662e-07}},
     {1.31053, 0.0156761, {0.0042755, -7.203e-05, -0.00016256, -3.5227e-07, 1.8957e-06, 3.5933e-07}, {-2.1684e-19, 6.113e-05, 0.00012944, -5.1387e-06, -3.8273e-05, 5.3984e-07}},
     {1.30766, 0.0155896, {0.0062199, -0.00010934, -8.7518e-05, -1.1481e-05, -7.4704e-05, 9.0302e-07}, {-6.5052e-19, 0.0001666, 0.00039062, -5.6731e-06, -1.9881e-05, -1.0733e-06}}},
    {{1.65203, 0.0157534, {2.7578e-07, -1.2963e-09, -1.236e-08, 1.6301e-10, 2.3666e-09, -4.9282e-11}, {0, -5.7304e-10, 1.7296e-09, 8.1222e-11, -6.621e-10, -1.2658e-11}},
     {1.65276, 0.0157323, {0.0023053, -2.1108e-05, -9.8299e-05, 1.325e-06, 1.8106e-05, -2.9084e-07}, {1.0842e-19, 1.1499e-05, -2.4773e-05, 2.8235e-07, 8.1208e-06, -2.1686e-07}},
     {1.65452, 0.0156895, {0.004013, -5.6921e-05, -0.00017839, 2.9336e-06, 3.315e-05, -6.699e-07}, {0, 4.587e-05, -3.5456e-05, -1.0646e-06, 1.1521e-05, -1.1763e-07}},
     {1.65649, 0.0156008, {0.0061932, -0.00011128, -0.00030467, 2.8845e-06, 5.5638e-05, -9.6186e-07}, {-4.3368e-19, 0.0001174, 3.8907e-05, -5.8034e-06, -1.5253e-05, 7.3767e-07}},
     {1.65388, 0.0153826, {0.0096372, -0.00013998, -0.0004076, -1.3603e-05, -1.6224e-05, 6.9192e-07}, {0, 0.00031384, 0.00046686, -9.4483e-06, -0.0001162, 7.8363e-07}}},
    {{2.08059, 0.0157534, {3.6412e-07, -2.3957e-09, -1.5288e-08, 1.7013e-10, 2.3515e-09, -1.4199e-11}, {0, -1.6487e-09, -6.1829e-09, 3.7216e-10, 2.3477e-09, -1.2044e-10}},
     {2.0824, 0.0157204, {0.0029847, -2.97e-05, -0.00010277, 1.2733e-06, 6.3007e-06, 2.1716e-07}, {0, 1.1701e-05, -8.4142e-05, 2.3446e-06, 2.5958e-05, -8.1244e-07}},
     {2.08683, 0.0156526, {0.0052076, -7.541e-05, -0.00019064, 4.0774e-06, 1.5211e-05, -1.6599e-07}, {0, 6.0867e-05, -0.00013658, 2.8166e-06, 4.425e-05, -1.4068e-06}},
     {2.09353, 0.0155043, {0.0081679, -0.0001472, -0.00037263, 7.8758e-06, 5.7643e-05, -1.8596e-06}, {8.6736e-19, 0.00016338, -0.00011743, 4.0241e-07, 4.8871e-05, -1.4668e-06}},
     {2.09611, 0.0150797, {0.013401, -0.00015505, -0.00073845, 1.0078e-06, 0.00010754, -2.9034e-06}, {8.6736e-19, 0.00042594, 0.00034319, -4.3305e-06, -9.6552e-05, 1.8348e-06}}},
    {{2.58172, 0.0157534, {4.379e-07, -3.584e-09, -1.4251e-08, -7.6413e-11, 1.8224e-10, 1.5356e-10}, {1.6544e-24, -3.4378e-09, -1.3851e-08, 7.3428e-10, 3.9789e-09, -1.5645e-10}},
     {2.58523, 0.0157094, {0.0035513, -3.645e-05, -8.4709e-05, -6.9057e-07, -1.1893e-05, 1.3828e-06}, {0, 3.0675e-06, -0.00013439, 4.7418e-06, 2.9584e-05, -6.7112e-07}},
     {2.59398, 0.0156189, {0.0061978, -8.6853e-05, -0.00016093, 1.8548e-06, -1.5728e-05, 1.8311e-06}, {0, 5.5432e-05, -0.0002234, 7.8666e-06, 5.3025e-05, -1.6659e-06}},
     {2.60901, 0.0154161, {0.00979, -0.00016932, -0.00035222, 8.9642e-06, 1.6315e-05, 5.3046e-07}, {4.3368e-19, 0.00016773, -0.00026999, 1.0998e-05, 8.6496e-05, -3.7584e-06}},
     {2.62708, 0.0148862, {0.016314, 0.00013591, -0.0011762, 0.00021798, 2.4352e-05, 7.685e-05}, {2.6021e-18, 0.00043554, 9.7038e-05, -2.9953e-05, 5.7403e-05, -4.0564e-05}}},
    {{3.10954, 0.0157534, {4.8844e-07, -4.4871e-09, -1.1304e-08, -5.0415e-10, -1.8075e-09, 3.0568e-10}, {-2.647e-23, -5.5306e-09, -1.9059e-08, 9.59e-10, 3.9373e-09, -5.7325e-11}},
     {3.11524, 0.0157016, {0.0039406, -4.0239e-05, -5.9237e-05, -3.9249e-06, -2.4132e-05, 2.2153e-06}, {4.3368e-19, -1.2004e-05, -0.00016628, 6.0133e-06, 2.4778e-05, 2.641e-07}},
     {3.12954, 0.0155956, {0.0068731, -9.052e-05, -0.00011658, -3.1988e-06, -3.7325e-05, 3.4799e-06}, {1.0842e-19, 3.2192e-05, -0.00027927, 1.0803e-05, 4.6267e-05, -3.7641e-07}},
     {3.1558, 0.0153579, {0.010879, -0.00017498, -0.00028849, 4.0659e-06, -2.2914e-05, 3.9987e-06}, {1.7347e-18, 0.00013407, -0.00037548, 1.8475e-05, 9.0251e-05, -3.4024e-06}},
     {3.19906, 0.0149935, {0.017621, 0.00092394, -0.0016838, 0.00043382, 1.6009e-05, -4.8056e-05}, {8.6736e-19, 0.00028998, -3.8844e-05, -0.0001212, 0.00019864, -1.5664e-05}}},
    {{3.59686, 0.0157534, {5.1827e-07, -4.9597e-09, -8.4037e-09, -9.2284e-10, -2.8968e-09, 3.6739e-10}, {0, -7.3629e-09, -2.1843e-08, 9.975e-10, 3.3633e-09, 7.7013e-11}},
     {3.60481, 0.0156972, {0.0041712, -4.1418e-05, -3.7586e-05, -6.9725e-06, -2.9639e-05, 2.4029e-06}, {-3.7947e-19, -2.7306e-05, -0.00018237, 6.0391e-06, 1.9196e-05, 1.2291e-06}},
     {3.6249, 0.0155829, {0.0072704, -8.9551e-05, -7.8405e-05, -8.4194e-06, -4.7315e-05, 4.0372e-06}, {-1.0842e-18, 4.4865e-06, -0.00030774, 1.1254e-05, 3.7336e-05, 1.1955e-06}},
     {3.66304, 0.015328, {0.011509, -0.00017042, -0.00022596, -2.8299e-06, -4.4865e-05, 5.9893e-06}, {0, 8.7576e-05, -0.00043248, 2.0751e-05, 8.1679e-05, -1.6232e-06}},
     {3.73405, 0.015007, {0.018145, 0.0014014, -0.0018828, 0.00044148, 0.00011066, -0.00012404}, {8.6736e-19, 0.00021087, -3.7628e-05, -6.7139e-05, 0.00029081, 8.9688e-05}}},
    {{3.98888, 0.0157534, {5.3437e-07, -5.1442e-09, -6.3156e-09, -1.2116e-09, -3.3591e-09, 3.6969e-10}, {5.294e-23, -8.6797e-09, -2.3093e-08, 9.4708e-10, 2.8629e-09, 1.7067e-10}},
     {3.99876, 0.0156949, {0.0042959, -4.1228e-05, -2.2999e-05, -9.0987e-06, -3.1485e-05, 2.2908e-06}, {2.1684e-19, -3.918e-05, -0.00018906, 5.4946e-06, 1.5445e-05, 1.8639e-06}},
     {4.02381, 0.0155765, {0.0074841, -8.6656e-05, -5.2673e-05, -1.2177e-05, -5.0836e-05, 3.976e-06}, {2.7105e-19, -1.8175e-05, -0.00031973, 1.0416e-05, 3.1151e-05, 2.3116e-06}},
     {4.07222, 0.0153147, {0.011843, -0.00016248, -0.00018137, -8.5142e-06, -5.4453e-05, 6.6336e-06}, {8.6736e-19, 4.7777e-05, -0.00045824, 2.0173e-05, 7.3426e-05, -6.711e-09}},
     {4.16762, 0.015023, {0.018399, 0.001663, -0.0019416, 0.00042551, 0.00015861, -0.00015589}, {0, 0.00014415, -5.601e-05, -2.8258e-05, 0.00032499, 0.00013471}}}
};

// ---------------- the light engine (suite contract) ----------------
class Engine {
public:
    // instrument switches for tests (not knobs): the lamp's thermal lag and the LDRs' fast-on / slow-off
    bool lampLag = true, ldrAsym = true;
    bool symDrive = false;                               // the lamp current made time-symmetric about its peak (a test control)
    double voltsPerFS = 1.0;
    std::array<double, 4> sens{}, gScale{}, cp{};
    Engine() { for (int i = 0; i < 4; i++) { sens[i] = kLdr[i].sens; gScale[i] = kLdr[i].gScale; cp[i] = kCp[i]; } }

    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        D = std::max(1, (int)std::lround(fs / 8000.0)); dtS = D / fs; cnt = 0;
        lm.init(); T = lm.T0; phase = 0;
        // the followers: darlingtons Q4/5, Q6/7, Q8/9 (two Vbe) at ~4.3 V over 4.7K into 4.7K || the bootstrapped divider;
        // Q10 (one Vbe) at ~6.2 V over 22K into 22K || its divider || the mixer (vibrato ~71K, chorus ~95K)
        for (int k = 0; k < 3; k++) { follow[k].build(2, 4.3 / 4.7e3, 1 / (1 / 4.7e3 + 1 / kBiasZ[k])); fol[k] = &follow[k]; }
        for (int v = 0; v < 2; v++) q10[v].build(1, 6.2 / 22e3, 1 / (1 / 22e3 + 1 / kBiasZ[3] + 1 / (v ? 71e3 : 95e3)));
        fol[3] = &q10[0];                                                     // applyKnobs picks the mode's
        kInHP = std::exp(-2 * M_PI * 1.0 / fs);                               // C1 1u into the preamp's ~1M: ~1 Hz
        reset();
    }
    // ALL state back to a fresh start (SUITE.md rule 3): the lamp cold, the LFO at phase 0, the LDRs dark, the stages
    // and the mixer empty. The lamp's warm-up runs at the start of the next process() (or stepSweep()) with the knobs
    // set by then, so a reset engine and a fresh one render the same samples whatever order the knobs came in.
    void reset() {
        hpIn = 0; mixD.reset(); mixW.reset(); for (auto &s : st) s[0] = s[1] = s[2] = 0; stc[0] = stc[1] = stc[2] = 0; xPrev = wetPrev = 0;
        cnt = 0; settled = false;
    }
    void set(int id, float value) { if (id >= 0 && id < 4) knob[id] = value; }
    void process(float *L, float *R, int n) {
        settle();
        applyKnobs(false);
        const double inv = 1.0 / voltsPerFS;
        for (int i = 0; i < n; i++) {
            if (++cnt >= D) { cnt = 0; sweepStep(dtS); if (!frozen) setStages(); }
            double x = std::isfinite(L[i]) ? L[i] * voltsPerFS : 0.0;
            // input coupling (C1 1u into the preamp), then the preamp's gain and where Q3's emitter runs out of room
            double hx = x - xPrev + kInHP * hpIn; xPrev = x; hpIn = hx;
            double e = preClip(kPreGain * hx), dry = e;
            // Q3's emitter also feeds the dry leg (C18, R35) into the mixer node, which the wet signal pulls on, so its
            // collector carries that current too. That closes a loop through the four stages: guess it from the last
            // sample's wet, run the stages without keeping their state, solve the loop's small-signal line, run for real.
            const double kd = -kAlpha * 4.7e3 / 100e3;
            double dc = kd * (dry * (1 - nDry) - nWet * wetPrev);
            double w1 = chain(e, dc, false);
            dc = (kd * (dry * (1 - nDry) - nWet * (w1 - loopS * dc))) / (1 + kd * nWet * loopS);
            e = chain(e, dc, true); wetPrev = e;
            double y = mixD.run(dry) + mixW.run(e);                            // the mixer, coupling caps and all
            y *= inv;
            L[i] = std::isfinite(y) ? (float)y : 0.0f;
        }
        if (R && R != L) for (int i = 0; i < n; i++) R[i] = L[i];
    }
    int latency() const { return 0; }
    double tail() const { return 0.3; }

    // ---- readouts for the test tool ----
    const Ldr &ldrState(int i) const { return ldr[i]; }
    double lampT() const { return T; }
    double lampI() const { return I; }
    double light() const { return lm.light(T); }
    double lfo() const { return std::cos(2 * M_PI * phase); }
    double sweepDt() const { return dtS; }
    double driveHz() const { return hz; }
    void stepSweep() { settle(); sweepStep(dtS); }
    // the warm-up: from cold, 3 s of lamp and LDRs at the knobs now, the first 2.5 s in 1 ms steps (the lamp's
    // shortest time constant is 10 ms; the LDRs sub-step themselves), the last 0.5 s at the sweep's own rate
    void settle() {
        if (settled) return;
        settled = true;
        applyKnobs(true);
        T = lm.T0; I = 0; phase = 0;
        for (int i = 0; i < 4; i++) { ldr[i] = Ldr(); ldr[i].sens = sens[i]; ldr[i].gScale = gScale[i]; ldr[i].asym = ldrAsym; }
        for (int i = 0; i < 2500; i++) sweepStep(1e-3);
        for (long i = 0, n = (long)(0.5 / dtS); i < n; i++) sweepStep(dtS);
        if (!frozen) setStages();
    }
    void sweepStep(double dt) {
        phase += hz * dt; phase -= std::floor(phase);
        I = std::max(0.0, drive(phase));
        T = lm.step(T, I * I * lm.R(T), dt, lampLag);
        double li = lm.light(T);
        for (auto &l : ldr) l.step(li, dt);
    }
    void freezeLdrs(const std::array<double, 4> &ohms) { frozen = true; frozenR = ohms; for (int i = 0; i < 4; i++) setStage(i, ohms[i]); }
    bool frozen = false, settled = false;

private:
    // ---- constants: from the parts, or measured on the circuit reference where the parts give no closed form ----
    static constexpr double kPreGain = 2.5197;            // IN -> Q3's emitter: the R1/R3 pad and the Q1-Q2 feedback pair (measured, flat 3 Hz-20 kHz)
    static constexpr double kClipLo = 3.12, kClipHi = 4.25, kClipKnee = 8;   // Q3's emitter swing room below / above its 4.25 V (measured)
    static constexpr double kAlpha = parts::k2SC828.Bf / (parts::k2SC828.Bf + 1);   // the splitters' 2SC828
    static constexpr double kVt = parts::kVT;            // thermal voltage
    // Each stage's base sits on 100K (R13/R19/R25/R32) to a bias divider (100K/47K; the last stage 68K/47K) that a
    // 1 uF cap (C7/C10/C13/C16) bootstraps onto the stage's own emitter
    static constexpr double kBiasZ[4] = {1 / (1 / 100e3 + 1 / 47e3), 1 / (1 / 100e3 + 1 / 47e3), 1 / (1 / 100e3 + 1 / 47e3), 1 / (1 / 68e3 + 1 / 47e3)};
    // An emitter follower: e + n Vt ln(1 + e / Eeff) = base, Eeff = its quiescent emitter current x its AC load. It is
    // what keeps a follower under unity (0.986 for the darlingtons) and what cuts it off on big negative swings.
    struct Follower {
        double nVt = 2 * kVt, Eeff = 3.75, q = 1e-3, lo = -10, step = 1, inv = 1; std::array<float, 2049> t{};
        void build(double n, double Iq, double Rac) {       // Iq: quiescent emitter current, Rac: AC load
            double E = Iq * Rac; nVt = n * kVt; Eeff = E; q = Iq; lo = -12; step = 24.0 / 2048; inv = 1 / step; double e = 0;
            for (int i = 0; i <= 2048; i++) {                        // solve once per grid point (Newton from the last)
                double v = lo + i * step; if (i == 0) e = -0.999 * E;
                for (int it = 0; it < 60; it++) { double f = e + nVt * std::log1p(e / E) - v, d = 1 + nVt / (E + e); double en = e - f / d; e = std::max(-E * (1 - 1e-12), en); if (std::fabs(f) < 1e-12) break; }
                t[i] = (float)e;
            }
        }
        double gain() const { return 1 / (1 + nVt / Eeff); }
        double out(double v) const {
            double x = (v - lo) * inv; if (x <= 0) return t[0]; if (x >= 2048) return t[2048] + (v - (lo + 24)) ;
            int i = (int)x; double f = x - i; return t[i] + f * (t[i + 1] - t[i]);
        }
    };
    Follower follow[3], q10[2]; const Follower *fol[4] = {};
    double B[4][4] = {}, A[4][4] = {};
    double kInHP = 1;
    frost::Biquad mixD, mixW;                             // the kit's one biquad (DF2T)
    static void trapezoid(frost::Biquad &q, const double n[3], const double d[3], double K) {   // analog n0 + n1 s + n2 s^2 over d..
        static const double P[3][3] = {{1, 2, 1}, {1, 0, -1}, {1, -2, 1}};
        double nz[3] = {}, dz[3] = {}, Ki = 1;
        for (int i = 0; i < 3; i++, Ki *= K) for (int j = 0; j < 3; j++) { nz[j] += n[i] * Ki * P[i][j]; dz[j] += d[i] * Ki * P[i][j]; }
        q.b0 = nz[0] / dz[0]; q.b1 = nz[1] / dz[0]; q.b2 = nz[2] / dz[0]; q.a1 = dz[1] / dz[0]; q.a2 = dz[2] / dz[0];
    }

    static double preClip(double u) {                    // a hard-kneed limit at each side of Q3's emitter
        double L = u >= 0 ? kClipHi : kClipLo, r = std::fabs(u) / L;
        return u / std::pow(1 + std::pow(r, kClipKnee), 1.0 / kClipKnee);
    }
    double drive(double ph) const;
    double chain(double e, double dc, bool keep) {        // the four stages and their followers; dc: Q3's dry-leg current
        for (int k = 0; k < 4; k++) {
            const double *b = B[k], *a = A[k]; double *z = st[k];
            double in = b[0] * e + z[0];                  // the stage's base node (cubic, DF2T)
            if (k == 0) {                                 // + that collector current through C5
                double ic = Bc[0] * dc + stc[0];
                if (keep) { stc[0] = Bc[1] * dc - a[1] * ic + stc[1]; stc[1] = Bc[2] * dc - a[2] * ic + stc[2]; stc[2] = Bc[3] * dc - a[3] * ic; }
                if (keep) { z[0] = b[1] * e - a[1] * in + z[1]; z[1] = b[2] * e - a[2] * in + z[2]; z[2] = b[3] * e - a[3] * in; }
                in += ic;
            } else if (keep) { z[0] = b[1] * e - a[1] * in + z[1]; z[1] = b[2] * e - a[2] * in + z[2]; z[2] = b[3] * e - a[3] * in; }
            e = fol[k]->out(in);                          // its follower, Vbe and all
        }
        return e;
    }
    void setLoop() {                                      // d(wet) / d(dry-leg current) within one sample
        loopS = Bc[0]; for (int k = 0; k < 4; k++) loopS *= fol[k]->gain() * (k ? B[k][0] : 1.0);
    }
    void setStage(int k, double ldrOhms) {
        // The DAFx-19 / Keen stage. The base node In is fed from the splitter's collector (-g e) through Cp and from its
        // emitter (e) through 1 uF + LDR + 4.7K, and leaks through the bootstrapped 100K:
        //   y1 = s Cp,  y2 = s C / (1 + s C R'),  y3 = k3 (1 + s beta) / (1 + s tau),   In / e = (-g y1 + y2) / (y1 + y2 + y3)
        // with g = alpha Rc (1/Re + 1/Z) for the darlington splitters (their emitter carries the bias divider Z too);
        // stage 1's splitter is Q3, whose emitter is also the preamp's feedback tap: its g is measured on the reference.
        // Cubic over cubic, mapped by the trapezoid rule (as the circuit solver integrates, no prewarp).
        double C = 1e-6, Cp = cp[k], Rp = ldrOhms + 4.7e3, Cb = 1e-6, Rb = 100e3, Z = kBiasZ[k], Zp = 1 / (1 / Z + 1 / Rb);
        // g = alpha Rc / Re: Q3 (stage 1) over its split emitter R9 3.3K + R8 1.2K (its dry-leg current is added in
        // process()); the darlingtons over 4.7K and the bias divider their emitter bootstraps
        double g = k == 0 ? kAlpha * 4.7e3 / 4.5e3 : kAlpha * 4.7e3 * (1 / 4.7e3 + 1 / kBiasZ[k - 1]), a = fol[k]->gain();
        double k3 = Zp / (Rb * Z), beta = Cb * Z * (1 - a), tau = Cb * Zp;
        if (k == 3) {                                     // Q10 is one transistor, not a darlington: its base draws Ie / (Bf + 1)
            double yb = a / ((parts::k2SC828.Bf + 1) * fol[3]->Eeff / fol[3]->q);
            beta = (k3 * beta + yb * tau) / (k3 + yb); k3 += yb;
        }
        double A1 = C - g * Cp, A2 = -g * Cp * C * Rp, B1 = C + Cp, B2 = Cp * C * Rp;
        double n[4] = {0, A1, A1 * tau + A2, A2 * tau};
        double d[4] = {k3, B1 + k3 * (beta + C * Rp), B1 * tau + B2 + k3 * beta * C * Rp, B2 * tau};
        static const double P[4][4] = {{1, 3, 3, 1}, {1, 1, -1, -1}, {1, -1, -1, 1}, {1, -3, 3, -1}};
        double K = 2 * fs, nz[4] = {}, dz[4] = {}, Ki = 1;
        for (int i = 0; i < 4; i++, Ki *= K) for (int j = 0; j < 4; j++) { nz[j] += n[i] * Ki * P[i][j]; dz[j] += d[i] * Ki * P[i][j]; }
        for (int j = 0; j < 4; j++) { B[k][j] = nz[j] / dz[0]; A[k][j] = dz[j] / dz[0]; }
        if (k == 3) setLoop();
        if (k == 0) {                                     // stage 1 also takes a collector current: In = y1 / (y1 + y2 + y3) x it
            double m[4] = {0, Cp, Cp * (C * Rp + tau), Cp * C * Rp * tau}, mz[4] = {}; Ki = 1;
            for (int i = 0; i < 4; i++, Ki *= K) for (int j = 0; j < 4; j++) mz[j] += m[i] * Ki * P[i][j];
            for (int j = 0; j < 4; j++) Bc[j] = mz[j] / dz[0];
        }
    }
    void setStages() { for (int k = 0; k < 4; k++) setStage(k, ldr[k].R()); }
    void applyKnobs(bool force) {
        if (force || knob[kSpeed] != applied[kSpeed] || knob[kIntensity] != applied[kIntensity]) pickDrive();
        if (force || knob[kVolume] != applied[kVolume] || knob[kMode] != applied[kMode]) {
            vibrato = knob[kMode] >= 0.5f;
            if (fol[3] != &q10[vibrato]) {            // Q10's AC load is the mixer, so it changes with the switch
                fol[3] = &q10[vibrato]; if (!frozen) setStages(); else for (int k = 0; k < 4; k++) setStage(k, frozenR[k]);
            }
            // the switch's throw seen as a Thevenin source (chorus: R35 || R36 = 50K; vibrato: R37 || R38) into the
            // Volume pot (100K log) and the amp's 1M
            double t = taper(knob[kVolume] / 100.0), Ra = std::max(1.0, 100e3 * (1 - t)), Rb = std::max(1.0, 100e3 * t);
            double Rl = 1 / (1 / Rb + 1 / 1e6), kr = Rl / (Ra + Rl);
            // The mixer: Q3's emitter E3 -> C18 1u -> Dr -> R35 100K -> N; Q10's E10 -> C17 1u -> W -> R36 100K -> N;
            // W -> R37 47K -> Mv -> R38 220K. Chorus throws N to the Volume pot (Ra + Rl), vibrato throws Mv. Solved for
            // W and Dr (N, Mv resistive), each source's path is a quadratic over a quadratic in s.
            const double C = 1e-6, gr = 1 / 100e3;
            double nD[3], nW[3], d[3];
            if (vibrato) {
                double Rm = 1 / (1 / 220e3 + 1 / (Ra + Rl)), gw = 1 / (47e3 + Rm), g1 = gr / 2, kv = Rm / (47e3 + Rm) * kr;
                // det = (sC + g1 + gw)(sC + g1) - g1^2;  W = sC [E10 (sC + g1) + g1 E3] / det;  OUT = kv W
                d[0] = g1 * gw; d[1] = C * (2 * g1 + gw); d[2] = C * C;
                nW[0] = 0; nW[1] = kv * C * g1; nW[2] = kv * C * C; nD[0] = 0; nD[1] = kv * C * g1; nD[2] = 0;
            } else {
                double yPot = 1 / (Ra + Rl), q = gr / (2 * gr + yPot), gw2 = 1 / 267e3, b = gr * q;
                // a11 = sC + gr(1-q) + gw2, a22 = sC + gr(1-q); OUT = kr q (Dr + W)
                double u1 = gr * (1 - q) + gw2, u2 = gr * (1 - q);
                d[0] = u1 * u2 - b * b; d[1] = C * (u1 + u2); d[2] = C * C;
                nD[0] = 0; nD[1] = kr * q * C * (u1 + b); nD[2] = kr * q * C * C;
                nW[0] = 0; nW[1] = kr * q * C * (u2 + b); nW[2] = kr * q * C * C;
            }
            trapezoid(mixD, nD, d, 2 * fs); trapezoid(mixW, nW, d, 2 * fs);
            // the mixer node N that Q3's dry leg (R35 100K) feeds, in the audio band: chorus, R35 / R36 / the pot;
            // vibrato, the middle of R35 + R36
            if (vibrato) { nDry = 0.5; nWet = 0.5; }
            else { nDry = nWet = gr / (2 * gr + 1 / (Ra + Rl)); }
        }
        for (int i = 0; i < 4; i++) applied[i] = knob[i];
    }
    void pickDrive();
    LampModel lm; std::array<Ldr, 4> ldr{};
    double fs = 48000, dtS = 1.0 / 8000; int D = 6, cnt = 0;
    double T = 293, I = 0, phase = 0, hz = 1;
    DrivePoint cur{};                                    // the interpolated drive for the knobs now
    double Bc[4] = {}, stc[3] = {}, nDry = 0.5, nWet = 0.5, wetPrev = 0, loopS = 0;
    double st[4][3] = {}, hpIn = 0, xPrev = 0;
    bool vibrato = false; std::array<double, 4> frozenR{};
    float knob[4] = {kParams[0].def, kParams[1].def, kParams[2].def, kParams[3].def};
    float applied[4] = {-1, -1, -1, -1};
};

inline double Engine::drive(double ph) const {
    double s = cur.dc, w = 2 * M_PI * ph;
    for (int h = 0; h < kDriveHarm; h++) s += cur.re[h] * std::cos((h + 1) * w) - (symDrive ? 0.0 : cur.im[h] * std::sin((h + 1) * w));
    return s;
}
inline void Engine::pickDrive() {
    double sp = std::min(1.0, std::max(0.0, knob[kSpeed] / 100.0)) * (kDriveSpeeds - 1);
    double in = std::min(1.0, std::max(0.0, knob[kIntensity] / 100.0)) * (kDriveInts - 1);
    int i0 = std::min(kDriveSpeeds - 2, (int)sp), j0 = std::min(kDriveInts - 2, (int)in); double a = sp - i0, b = in - j0;
    const DrivePoint *p[4] = {&kDrive[i0][j0], &kDrive[i0 + 1][j0], &kDrive[i0][j0 + 1], &kDrive[i0 + 1][j0 + 1]};
    double w[4] = {(1 - a) * (1 - b), a * (1 - b), (1 - a) * b, a * b};
    DrivePoint d{}; double lhz = 0;
    for (int q = 0; q < 4; q++) {
        lhz += w[q] * std::log(p[q]->hz); d.dc += w[q] * p[q]->dc;
        for (int h = 0; h < kDriveHarm; h++) { d.re[h] += w[q] * p[q]->re[h]; d.im[h] += w[q] * p[q]->im[h]; }
    }
    d.hz = std::exp(lhz); cur = d; hz = d.hz;
}

} // namespace univibe
