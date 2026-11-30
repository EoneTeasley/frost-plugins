// TAPE ECHO -- the Maestro Echoplex EP-3 (moving record head), with the Roland RE-201 Space Echo's echo-only
// multi-head modes as a Machine choice. Frost suite pedal shape (FrostSuite/kit/pedal.hpp): this ONE engine is the
// standalone FL plugin (au/TapeEchoAU.cpp) and the pedal any chain holds by #include.
//
// Sources (all saved with their links in schematics/echoplex-ep3-SOURCE.txt):
//  - schematics/echoplex-ep3-12961-28591.png: "ECHOPLEX EP-3 SCHEMATIC DIAGRAM - SERIAL NO. 12961 TO 28591",
//    Maestro owner/service manual. Every part value below with a part name is read off that drawing.
//  - the same manual's circuit description: 22 V Zener supply, input gain "16.5dB (6.7X)", wow and flutter
//    "less than 0.3%", ECHO SUSTAIN "from one echo ... to continuous regeneration", ECHO VOLUME "shunts the
//    unwanted signal to ground", delay set "by positioning the Record/Erase Head".
//  - delay range 80-800 ms: Guitar World ("about 80 to 800 milliseconds ... can vary from one unit to another").
//  - RE-201 heads 69-177 / 131-337 / 189-489 ms: Universal Audio's RE-201 manual. No RE-201 schematic was used.
//
// What is part by part (EP-3):
//  - INPUT .047u -> 100K -> gate (1M and 100pF to ground): 3.1 Hz high-pass, divider 1M/1.1M, 17.5 kHz low-pass.
//  - Q5 TIS58 common-source stage: 22K drain to the 22 V Zener rail, 3.3K unbypassed source. The JFET is the
//    square law (Shichman-Hodges) solved in CLOSED FORM, no solver or iteration in the audio path. TIS58
//    numbers (Vto -1.5 V, Beta 2.08 mA/V^2) are picked to sit on the drawing's printed bias (source 1.1 V, drain
//    14.4 V +-20%): this gives a 14.7 V drain and ~15 dB of gain; the manual's 16.5 dB is the 22K/3.3K limit.
//    It clips only near +-1.5 V in, and it INVERTS (one common-source stage), as the real EP-3 does.
//  - the output: drain -> .1u -> node X (RECORD LEVEL 500K to ground) -> 100K -> one end of ECHO VOL 500K, the
//    echo (head amp via .02u, 220K) to the other end, wiper to ground, each end -> 100K -> OUTPUT. Solved exactly
//    as a resistor network (Mix = the wiper position, linear pot, 1M amp input as the load). This is the
//    "Echoplex preamp" players left in the chain: on this drawing it nets only about +2 dB with Mix at 0 (Q5's 5.6x
//    less the network's loss), a "very mild gain" buffer whose colour is the JFET's even harmonics and the
//    100K/100pF top cut; the +11 / +20 dB of modern EP boosters is their own gain knob, not this circuit.
//  - record pre-emphasis: the .002u across RECORD LEVEL into 47K, a zero at 1.69 kHz (the manual's 2.2 kHz is an
//    earlier board), placed BEFORE the tape so treble saturates first, as on tape; undone after playback.
//  - the echo feedback (ECHO SUSTAIN 500K wiper -> 100pF to ground -> .0015u + 470K into the record amp): a
//    first-order high-pass at 1/(2 pi (470K + pot) .0015u) = 178-226 Hz and a 100pF low-pass, so every repeat
//    loses lows as well as highs. Repeats = the sustain wiper.
// What is a DESIGN value (no published number found; each is named here so nobody mistakes it for a measurement):
//  - the tape + head bandwidth: 2nd-order low-pass at 6.0 kHz on new tape falling to 2.2 kHz at Tape age 100%;
//    head bump +1.5 dB at 90 Hz; 35 Hz low cut. RE-201: 8.0 kHz at its fastest speed, scaled with tape speed.
//  - the tape's saturation curve x/sqrt(1+x^2), set so a 0 dBu (0.775 V) 1 kHz note records at half the limit;
//    older tape saturates up to 1.8x sooner.
//  - levels: a single echo equals the dry level with Mix at 50% (stands in for the manual's "ADJUST FOR 20dB
//    OUTPUT" step, whose reference is not readable); Repeats 100% = loop gain 1.25 at 1 kHz, so the top of the
//    knob runs away into self-oscillation ("continuous regeneration") and the tape's saturation holds it.
//  - wow 0.6 Hz and flutter 6.2 Hz (RE-201: 0.8 Hz and capstan flutter scaled with tape speed), 70/30 split,
//    with a slow random swing of +-15%. Wow/Flutter 50% = 0.3% peak speed error (the manual's limit), 100% = 0.9%.
// Not modelled: the SOS (sound on sound) head, the echo on/off footswitch, tape hiss, the bias oscillator, the
//  RE-201's preamp/EQ (its dry path is unity here) and its spring reverb (modes 5-12 need it; mode 11's heads are
//  offered without the spring). Both real machines are MONO: one output, so this is a MonoIn pedal.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"   // frost::Biquad: the suite's one biquad
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <vector>

namespace tapeecho {

inline constexpr const char *kMachines[] = {
    "Echoplex EP-3", "RE-201 mode 1 (head 1)", "RE-201 mode 2 (head 2)", "RE-201 mode 3 (head 3)",
    "RE-201 mode 4 (heads 2+3)", "RE-201 heads 1+2+3 (mode 11, no spring)"};

enum { kTime = 0, kRepeats, kMix, kWow, kAge, kMachine };

inline constexpr frost::Param kParams[] = {
    {"Time", 0, 100, 40, frost::Unit::Percent},
    {"Repeats", 0, 100, 35, frost::Unit::Percent},
    {"Mix", 0, 100, 35, frost::Unit::Percent},
    {"Wow/Flutter", 0, 100, 35, frost::Unit::Percent},
    {"Tape age", 0, 100, 30, frost::Unit::Percent},
    {"Machine", 0, 5, 0, frost::Unit::Indexed, kMachines},
};
inline constexpr frost::PedalInfo kInfo = {"Tape Echo", "TpEc", "TapeEcho", kParams, std::size(kParams),
                                           frost::Io::MonoIn};

// ---- published / drawn numbers ----
inline constexpr double kEp3MinMs = 80, kEp3MaxMs = 800;                 // Guitar World
inline constexpr double kReMinMs[3] = {69, 131, 189}, kReMaxMs[3] = {177, 337, 489};   // UA RE-201 manual
inline constexpr double kReRatio[3] = {1.0, 1.90, 2.75};                // fixed head spacing: the mean of min/max

// First-order designs at this pedal's own prewarp (2 fs tan), into the kit's frost::Biquad (transposed direct form II,
// double). The second-order ones (lowpass, highpass, peak) are the kit's own RBJ designs.
inline double warp(double f, double fs) { return 2 * fs * std::tan(M_PI * std::min(f, 0.49 * fs) / fs); }
inline void firstOrder(frost::Biquad &q, double B0, double B1, double A0, double A1) {
    q.b0 = B0 / A0; q.b1 = B1 / A0; q.b2 = 0; q.a1 = A1 / A0; q.a2 = 0;
}
// (1 + s/wz) / (1 + s/wp), corners prewarped. lp1: wz = inf; hp1 = s/wp / (1 + s/wp).
inline void zeroPole(frost::Biquad &q, double fz, double fp, double fs) {
    double K = 2 * fs, wz = warp(fz, fs), wp = warp(fp, fs);
    firstOrder(q, 1 + K / wz, 1 - K / wz, 1 + K / wp, 1 - K / wp);
}
inline void lp1(frost::Biquad &q, double fc, double fs) { double K = 2 * fs, wp = warp(fc, fs); firstOrder(q, 1, 1, 1 + K / wp, 1 - K / wp); }
inline void hp1(frost::Biquad &q, double fc, double fs) { double K = 2 * fs, wp = warp(fc, fs); firstOrder(q, K / wp, -K / wp, 1 + K / wp, 1 - K / wp); }

// The EP-3 output network (ECHO VOL), node voltages for unit sources. Nodes X, D, E, O.
struct MixGains { double xFromDry, outFromDry, outFromEcho, xFromEcho; };
inline MixGains ep3Network(double mix) {
    const double Rdrain = 22e3, Rrec = 500e3, Rdry = 100e3, Recho = 230e3 /* Q2 ~10K + 220K */, Rout = 100e3,
                 Rpot = 500e3, Rload = 1e6, Rend = 50;   // pot end resistance
    double p = std::clamp(mix, 0.0, 1.0), Ra = std::max(Rend, Rpot * p), Rb = std::max(Rend, Rpot * (1 - p));
    auto solve = [&](double vdry, double vecho, double &X, double &O) {
        double A[4][5] = {
            {1 / Rdrain + 1 / Rrec + 1 / Rdry, -1 / Rdry, 0, 0, vdry / Rdrain},
            {-1 / Rdry, 1 / Rdry + 1 / Rb + 1 / Rout, 0, -1 / Rout, 0},
            {0, 0, 1 / Recho + 1 / Ra + 1 / Rout, -1 / Rout, vecho / Recho},
            {0, -1 / Rout, -1 / Rout, 2 / Rout + 1 / Rload, 0}};
        for (int c = 0; c < 4; c++) {
            int piv = c; for (int r = c + 1; r < 4; r++) if (std::fabs(A[r][c]) > std::fabs(A[piv][c])) piv = r;
            for (int k = 0; k < 5; k++) std::swap(A[c][k], A[piv][k]);
            for (int r = 0; r < 4; r++) if (r != c) { double f = A[r][c] / A[c][c]; for (int k = c; k < 5; k++) A[r][k] -= f * A[c][k]; }
        }
        X = A[0][4] / A[0][0]; O = A[3][4] / A[3][3];
    };
    MixGains g; solve(1, 0, g.xFromDry, g.outFromDry); solve(0, 1, g.xFromEcho, g.outFromEcho);
    return g;
}

class Engine {
public:
    struct TestHooks { bool linearTape = false; } test;   // tools/tapeechotest only: the control for "bounded"

    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        size_t need = (size_t)(1.25 * fs) + 16, n = 1; while (n < need) n <<= 1;
        buf.assign(n, 0.f); mask = n - 1;
        // gate network and the 0.1u drain coupling into ~100K
        hp1(inHP, 1 / (2 * M_PI * 0.047e-6 * 1.1e6), fs);
        lp1(inLP, 1 / (2 * M_PI * 100e-12 * (100e3 * 1e6 / 1.1e6)), fs);
        hp1(drainHP, 1 / (2 * M_PI * 0.1e-6 * 100e3), fs);
        idBias = 1.1 / Rs; vdBias = solveDrain(0.0, idBias);
        double i1 = idBias, i2 = idBias, vdp = solveDrain(1e-3, i1), vdm = solveDrain(-1e-3, i2);
        jfetGain = (vdp - vdm) / 2e-3;   // negative: it inverts
        reset();
        dirty = true; update(); snap();
    }
    void reset() {
        std::fill(buf.begin(), buf.end(), 0.f); wpos = 0;
        for (frost::Biquad *b : {&inHP, &inLP, &drainHP, &pre, &de, &tapeLP, &bump, &lowcut, &fbHP, &fbLP}) b->reset();
        fresh = true; id = idBias; E = 0; phW = 0; phF = 0.25; rnd = 0; rndState = 0x9E3779B9u;
        if (fs > 0) snap();
    }
    void set(int which, float value) {
        if (which < 0 || which >= (int)std::size(kParams)) return;
        if (p[which] != value) { p[which] = value; dirty = true; }
    }
    void process(float *L, float *R, int n) {
        if (dirty) update();
        if (fresh) { snap(); fresh = false; }   // first block after load: no head swoop from the defaults
        const bool ep3 = machine == 0;
        for (int i = 0; i < n; i++) {
            // smoothing (20 ms for levels, ~120 ms for the head: moving it bends the pitch, like the real slider)
            for (int k = 0; k < 3; k++) D[k] += (Dt[k] - D[k]) * kHead;
            gX += (tX - gX) * kLev; gD += (tD - gD) * kLev; gE += (tE - gE) * kLev; gXE += (tXE - gXE) * kLev;
            s += (st - s) * kLev; dev += (devT - dev) * kLev;

            // wow & flutter: pitch error a*cos -> delay offset a/(2 pi f) * sin
            phW += fW / fs; if (phW >= 1) phW -= 1;
            phF += fF / fs; if (phF >= 1) phF -= 1;
            rndState = rndState * 1664525u + 1013904223u;
            rnd += (((double)(rndState >> 8) / 8388608.0 - 1.0) - rnd) * kRnd;
            double sw = 1 + 0.15 * std::clamp(rnd * 6, -1.0, 1.0);
            double mod = fs * dev * sw * (0.7 * std::sin(2 * M_PI * phW) / (2 * M_PI * fW) + 0.3 * std::sin(2 * M_PI * phF) / (2 * M_PI * fF));

            // playback: the selected heads, summed, then the tape + head response
            double tape = 0;
            for (int k = 0; k < 3; k++) if (heads & (1 << k)) tape += read(D[k] + mod);
            tape = lowcut.run(bump.run(tapeLP.run(de.run(tape))));
            E = Kh * tape;

            const double vin = L[i];
            double out, X;
            if (ep3) {
                double vg = inLP.run(inHP.run(vin)) * (1e6 / 1.1e6);
                double vd = solveDrain(vg, id) - vdBias;   // updates id
                vd = drainHP.run(vd);
                X = gX * vd + gXE * E;
                out = gD * vd + gE * E;
            } else {
                X = vin;
                out = vin + gE * E;
            }
            double rec = Ain * X + Gfb * s * fbLP.run(fbHP.run(E));
            double t = pre.run(rec) * drive;
            double w = test.linearTape ? t : t / std::sqrt(1 + t * t);
            buf[wpos] = (float)(w / drive);
            wpos = (wpos + 1) & mask;
            if (!std::isfinite(out)) { reset(); out = 0; }
            L[i] = (float)out;
        }
        if (R && R != L) std::copy(L, L + n, R);
    }
    int latency() const { return 0; }
    double tail() const { return 10.0; }

    // read-outs for the test tool
    double delayMs(int head) const { return D[head] / fs * 1000; }
    double jfetSmallSignalGain() const { return jfetGain; }
    double drainBiasVolts() const { return vdBias; }

private:
    // Q5, closed form (owner 2026-11-22: no per-sample circuit solver in a plugin). Square law in saturation:
    // Id = Beta u^2 with u = Vgs - Vto and Vs = Rs Id gives Beta Rs u^2 + u - (Vg - Vto) = 0, solved directly; the drain
    // is held off the triode edge (Vd >= Vs + u), which only a >1.5 V input reaches. idRef keeps the current for the
    // read-outs; no iteration anywhere.
    static constexpr double Vdd = 22.0, Rd = 22e3, Rs = 3.3e3, Vto = -1.5, Beta = 0.3333e-3 / 0.16;
    static double solveDrain(double vg, double &idRef) {
        double a = Beta * Rs, v = vg - Vto;
        double u = v > 0 ? (std::sqrt(1 + 4 * a * v) - 1) / (2 * a) : 0.0;
        double i = Beta * u * u, vs = Rs * i, vd = Vdd - Rd * i;
        idRef = i;
        return std::max(vd, vs + u);
    }

    float read(double d) const {   // 4-point Hermite, d samples behind the write head
        d = std::clamp(d, 2.0, (double)mask - 4);
        double pos = (double)wpos - d; long ip = (long)std::floor(pos); double f = pos - ip;
        auto at = [&](long k) { return (double)buf[(size_t)k & mask]; };
        double y0 = at(ip - 1), y1 = at(ip), y2 = at(ip + 1), y3 = at(ip + 2);
        double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        return (float)(((c3 * f + c2) * f + c1) * f + y1);
    }

    void update() {
        dirty = false;
        machine = std::clamp((int)std::lround(p[kMachine]), 0, 5);
        const double t = p[kTime] / 100, age = p[kAge] / 100, wow = p[kWow] / 100;
        st = p[kRepeats] / 100;
        const bool ep3 = machine == 0;
        double speed = 1;   // RE-201 tape speed relative to its fastest
        if (ep3) { heads = 1; Dt[0] = Dt[1] = Dt[2] = (kEp3MinMs + (kEp3MaxMs - kEp3MinMs) * t) * fs / 1000; }
        else {
            heads = machine == 1 ? 1 : machine == 2 ? 2 : machine == 3 ? 4 : machine == 4 ? 6 : 7;
            double invMin = 1 / kReMinMs[0], invMax = 1 / kReMaxMs[0];   // Repeat Rate drives motor speed
            double d1 = 1 / (invMin + (invMax - invMin) * t);
            speed = kReMinMs[0] / d1;
            for (int k = 0; k < 3; k++) Dt[k] = d1 * kReRatio[k] * fs / 1000;
        }
        // tape and heads (design values, see the header)
        double fcTape = (ep3 ? 6000.0 : 8000.0 * speed) * std::pow(2200.0 / 6000.0, age);
        tapeLP.lowpass(fcTape, M_SQRT1_2, fs);
        bump.peak(ep3 ? 90 : 90 * speed, 1.0, 1.5, fs);
        lowcut.highpass(35, M_SQRT1_2, fs);
        zeroPole(pre, 1690, 16000, fs);   // .002u x 47K
        zeroPole(de, 16000, 1690, fs);
        drive = 1 + 0.8 * age;
        // feedback: .0015u + 470K (+ the sustain pot's own Thevenin) and 100pF (EP-3); RE-201 design 120 Hz / 12 kHz
        double rpot = 500e3 * st * (1 - st);
        if (ep3) { hp1(fbHP, 1 / (2 * M_PI * (470e3 + rpot) * 0.0015e-6), fs); lp1(fbLP, 1 / (2 * M_PI * (rpot + 9.4e3) * 100e-12), fs); }
        else { hp1(fbHP, 120, fs); lp1(fbLP, 12000, fs); }
        // wow & flutter
        devT = 0.003 * std::pow(2 * wow, 1.585);
        fW = ep3 ? 0.6 : 0.8;
        fF = ep3 ? 6.2 : 9.0 * speed;
        // calibration (small signal, 1 kHz)
        const double f = 1000;
        double magPre = pre.magnitude(f, fs), chain = de.magnitude(f, fs) * tapeLP.magnitude(f, fs) * bump.magnitude(f, fs) * lowcut.magnitude(f, fs);
        frost::Biquad hp1s, lp1s;   // the feedback filters at Repeats 100% (pot Thevenin 0)
        if (ep3) { hp1(hp1s, 1 / (2 * M_PI * 470e3 * 0.0015e-6), fs); lp1(lp1s, 1 / (2 * M_PI * 9.4e3 * 100e-12), fs); }
        else { hp1s = fbHP; lp1s = fbLP; }
        double fbMag = hp1s.magnitude(f, fs) * lp1s.magnitude(f, fs);
        double mix = p[kMix] / 100;
        if (ep3) {
            MixGains half = ep3Network(0.5), now = ep3Network(mix);
            double inMag = inHP.magnitude(f, fs) * inLP.magnitude(f, fs) * (1e6 / 1.1e6) * drainHP.magnitude(f, fs);
            double xPerVin = std::fabs(jfetGain) * inMag * std::fabs(half.xFromDry);
            Ain = 0.5 / (xPerVin * 0.775 * magPre);   // 0 dBu at 1 kHz records at half the tape's limit
            Kh = std::fabs(half.outFromDry) * std::fabs(jfetGain) * inMag / (std::fabs(half.outFromEcho) * Ain * xPerVin * magPre * chain);
            Kh = -Kh;   // the head amp follows the dry path's sign: the whole EP-3 output is inverted
            tX = now.xFromDry; tD = now.outFromDry; tE = now.outFromEcho; tXE = now.xFromEcho;
        } else {
            Ain = 0.5 / (0.775 * magPre);
            Kh = 1 / (Ain * magPre * chain);
            tX = 1; tD = 1; tXE = 0; tE = 2 * mix;   // RE-201: ECHO VOLUME adds echo on top of the dry signal
        }
        int nHeads = (heads & 1) + ((heads >> 1) & 1) + ((heads >> 2) & 1);
        Gfb = 1.25 / (std::fabs(Kh) * magPre * chain * fbMag * nHeads);   // design: same runaway point in every mode
        if (Kh < 0) Gfb = -Gfb;   // keep the loop's sign positive
        kHead = 1 - std::exp(-1 / (0.12 * fs));
        kLev = 1 - std::exp(-1 / (0.02 * fs));
        kRnd = 1 - std::exp(-2 * M_PI * 0.3 / fs);
    }
    void snap() { for (int k = 0; k < 3; k++) D[k] = Dt[k]; gX = tX; gD = tD; gE = tE; gXE = tXE; s = st; dev = devT; }

    double fs = 0;
    float p[6] = {40, 35, 35, 35, 30, 0};
    bool dirty = true, fresh = true;
    int machine = 0, heads = 1;
    std::vector<float> buf; size_t mask = 0, wpos = 0;
    frost::Biquad inHP, inLP, drainHP, pre, de, tapeLP, bump, lowcut, fbHP, fbLP;
    double id = 0, idBias = 0, vdBias = 0, jfetGain = 0, E = 0;
    double D[3] = {}, Dt[3] = {}, gX = 0, gD = 0, gE = 0, gXE = 0, tX = 0, tD = 0, tE = 0, tXE = 0, s = 0, st = 0;
    double dev = 0, devT = 0, fW = 0.6, fF = 6.2, phW = 0, phF = 0.25, rnd = 0; uint32_t rndState = 0x9E3779B9u;
    double Ain = 1, Kh = 1, Gfb = 0, drive = 1, kHead = 0, kLev = 0, kRnd = 0;
};

}  // namespace tapeecho
