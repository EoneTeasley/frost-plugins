// THE FROST SUITE'S PARTS LIST -- one owner for every device model's numbers (diodes, transistors, op-amps, JFETs).
// Both kinds of engine read it: the LIGHT plugin engines (a diode waveshaper needs Is and n) and the OFFLINE
// reference circuits in tests (parts_mna.hpp turns these into mna:: parts). Before 2026-11-22 the 1N914 die was
// typed in five files and moving one of them broke three pedals' builds.
// Owner: the FrostSuite session. Add a part HERE (with its source) instead of in your pedal; never copy a value out.
// Plain numbers only: no mna.hpp, no allocation, safe to include in any audio path.
#pragma once

namespace parts {

struct Diode { double Is, n, Rs; };                       // Shockley: saturation current (A), ideality, series ohms
struct BJT { double Is, Bf, Br; bool pnp; };              // Ebers-Moll transport form
struct JFET { double Vto, beta, lambda; };                // N-channel Shichman-Hodges
struct OpAmp { double A0, gbw, slew, outLo, outHi, rout; };  // open-loop gain, Hz, V/s, output rails on 9 V, ohms

// ---- diodes
inline constexpr Diode k1N914 = {2.52e-9, 1.752, 0};      // 1N914 die (the 1N4148 is the same die)
inline constexpr Diode k1N4148 = k1N914;
inline constexpr Diode k1S1588 = k1N914;                  // Toshiba small-signal switching diode: the 1N914 die's numbers
inline constexpr Diode k1N34A = {0.2e-6, 1.3, 50};        // germanium point-contact (the Octavia session's numbers, octavia.hpp)

// zener: Shockley forward plus a reverse breakdown at Vbr (mna::Diode's bv)
struct Zener { double Is, n, Vbr; };
inline constexpr Zener kZener5V1 = {1e-14, 1.0, 4.70};     // Phase 90 D2, the "5.1 V" zener (GGG script replica): this model
                                                          // breaks down at 4.70 V and, fed from 9 V through R16 10k, holds
                                                          // VZ at 5.146 V (the light Phase 90's VZ; bbp90test checks it)

// ---- transistors
inline constexpr BJT k2SC2240 = {99.13e-15, 352.8, 1.663, false};   // Toshiba-attributed SPICE set (DS-1)
inline constexpr BJT k2SC539 = {15e-15, 180, 5, false};             // Uni-Vibe
inline constexpr BJT k2SC828 = {15e-15, 250, 5, false};             // Uni-Vibe
inline constexpr BJT kMPS2222 = {14.34e-15, 255.9, 6.092, false};   // Blue Box / Phase 90
inline constexpr BJT k2N4125 = {1.41e-15, 180.7, 4.977, true};      // PNP, Blue Box / Phase 90
inline constexpr BJT k2N4401 = {26.03e-15, 100, 1.01, false};       // Tube Screamer: beta 100 matches GGG's voltage chart
inline constexpr BJT k2SC732 = {10e-15, 300, 1.0, false};          // 2SC732TM, CE-2: beta 300 = ElectroSmash's input-impedance working; Is a generic small-signal 10 fA
inline constexpr BJT k2SC945 = {10e-15, 200, 1.0, false};          // 2SC945, CE-2 (Q4 LFO follower, Q5 clock): beta 200 typical, Is a generic 10 fA
inline constexpr BJT kMPSA18 = {20e-15, 800, 1, false};            // Octavia (Tycobrahe Q1): hFE 800 (Central/ON datasheet 500 min at 1 mA), Is 20 fA = VBE 0.64 V at 1 mA (datasheet 0.7 V max); Br 1 generic
inline constexpr BJT k2N6519 = {50e-15, 100, 1, true};             // PNP, Octavia (Tycobrahe Q2/Q3): hFE 100 (datasheet 45 min at 10 mA), Is 50 fA; Br 1 generic
inline constexpr BJT k2N3906 = {1.41e-15, 180.7, 4.977, true};     // PNP, Octavia (Roger Mayer Q1): the Fairchild/LTspice standard 2N3906 model. k2N4125 carries the same set (circuits.hpp gives it no source), so both start from this model; kept separate so either can be corrected alone
inline constexpr BJT kMPSA13 = {6.734e-15, 100, 0.7371, false};    // ONE DIE of the MPSA13 Darlington (Octavia, Roger Mayer Q2-Q4): the 2N3904 standard model's Is/Br at Bf 100, so the pair is ~10,000 = the drawing's note
inline constexpr BJT kBC109B = {20e-15, 240, 5, false};            // Vox V846 wah (Q1/Q2): hFE 240 = "Helmholtz" (MEF 2021) measured on original V846 BC109Bs at the wah's 0.2-0.3 mA; Is 20 fA and Br 5 generic small-signal (the wah's bias feedback makes it insensitive to both)

// ---- JFETs
inline constexpr JFET k2N5952 = {-1.8, 1.3e-3, 0.002};             // Phase 90
inline constexpr double k2SK30A_on = 250.0;                         // switch JFET channel at Vgs = 0, ohms (DS-1)

// ---- op-amps (rails are for a 9 V supply)
inline constexpr OpAmp kRC4558 = {2e5, 3e6, 1.7e6, 1.2, 7.8, 75};    // A0 106 dB, GBW 3 MHz, 1.7 V/us
inline constexpr OpAmp kJRC4558D = {1e5, 3e6, 1.0e6, 1.2, 7.8, 75};  // datasheet: 100 dB, 3 MHz, 1 V/us
inline constexpr OpAmp kUPC4558 = {1e5, 3e6, 1.0e6, 1.2, 7.8, 75};   // NEC 4558 family: 100 dB, 3 MHz, 1 V/us
inline constexpr OpAmp kLM741 = {2e5, 1e6, 0.5e6, 1.5, 7.5, 75};     // GBW 1 MHz, 0.5 V/us
inline constexpr OpAmp kM5223 = {1e5, 1e6, 0.5e6, 0.05, 7.5, 75};    // LM358/NJM2904 class (DS-1)
inline constexpr OpAmp kTL022 = {1e4, 0.5e6, 0.5e6, 1.0, 8.0, 200};  // TI low-power dual, CE-2 LFO: 80 dB, 0.5 MHz, 0.5 V/us; output 1 V inside each rail ASSUMED (a bipolar low-power op-amp's usual swing, not read off a TL022 sheet)

inline constexpr double kVT = 0.025852;                   // thermal voltage at 27 C

}  // namespace parts
