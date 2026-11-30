// FROST: Bassbreaker 15 (namespace bassbreaker15): HIS amp (2026-11-23: "i have a bassbreaker 15"), the Fender Bassbreaker
// 15 (PR 3034), as a LIGHT engine: no circuit solved per sample (his ruling of 2026-11-22, FrostSuite/SUITE.md "Circuits
// are guides, not the engine"). Pedal shape: ../../FrostSuite/kit/pedal.hpp.
//
// Built from Fender's own service manual (schematics/bassbreaker-15/, every part in BB15-NOTES.md) and graded against 13
// recordings of his amp's LINE OUT (measure/README.md, tools/bassbreaker15test.cpp). Letters on the numbers below:
//   [S] read off the schematic.  [D] derived from the schematic's own test-point voltages.  [E] an estimate (the
//   manual does not say: the output transformer, the EL84s' curve, the reverb card's room, the box and the mic).
//
// Signal path (8x oversampled to 384 kHz at 48 kHz):
//   jack -> V5-A -> C56 -> BRIGHT / GAIN (the pot's network, exact) -> STRUCTURE:
//     LOW     -> V4-B                              (two stages)
//     MEDIUM  -> V4-A -> its treble-lifting divider -> V4-B          (three)
//     HIGH    -> V5-B -> V4-A -> V4-B              (four)
//   -> C64 -> the tone stack, R122 / C76 and MASTER (one network, exact) -> the reverb mixed in -> long-tail inverter
//   with the feedback from the 16 ohm tap (less of it in the bass, as drawn) -> two EL84s, each on its own cathode
//   resistor -> output transformer -> speaker volts, or the amp's own speaker with a mic on it, or the LINE OUT as the
//   amp gives it (tapped before the power amp, with or without the rear CABINET EMULATION filter).
// Each 12AX7 stage is a table (plate volts against grid volts on its own load line, grid current through what feeds it)
// built once from tubes.hpp's 12AX7; each network between stages is the schematic's own resistors and capacitors compiled
// to a small linear filter (dk::Net with no tube in it: a state-space filter, recompiled only when a knob moves).
// Output: speaker volts / 40 (15 W of sine into 8 ohms peaks at 15.5 V: -8.2 dBFS). Line out: volts at the MASTER's
// wiper / 5. Input: 1.0 = 1 V at the jack.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"     // frost::Biquad, the suite's one biquad (the speaker, the cabinet emulation)
#include "../../PedalCircuits/src/audio.hpp"   // audio::StreamOversampler, the suite's one oversampler
#include "plexi.hpp"                           // FrostAmps' light pieces by path: plexi::Table, Iir1, stage::Common (a 12AX7
                                               // on its load line); its dk.hpp is the linear-network compiler
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace bassbreaker15 {

// ---------------- the amp's digital reverb ---------------------------------------------------------------------------
// The 15's reverb is a digital hall on a daughter card [S: PN 0096569000], not a spring: one knob (how much), a fixed room. Fender
// publishes no algorithm, so this is a plain small hall of the kind such cards run [E]: a band-limited send, a short
// pre-delay, four all-pass diffusers and eight delay lines fed back through a Householder mix with the highs dying
// faster than the lows. No modulation and no noise, so reset() makes it exactly a fresh one. Runs at the plugin's own
// rate (one sample in, one out); the engine feeds it from inside the oversampled loop (Engine::reverb).
struct Hall {
    static constexpr int kLines = 8, kAps = 4;
    static constexpr double kPreDelayMs = 14.0;
    static constexpr double kLineMs[kLines] = {29.7, 33.1, 37.3, 41.9, 43.7, 47.9, 53.3, 59.1};
    static constexpr double kApMs[kAps] = {4.77, 3.59, 12.73, 9.31};
    static constexpr double kApGain[kAps] = {0.72, 0.72, 0.62, 0.62};
    struct Line { std::vector<float> buf; int w = 0, n = 1; double g = 0, lp = 0;
        void size(double ms, double fs) { n = std::max(2, (int)std::lround(ms * 1e-3 * fs)); buf.assign((size_t)n, 0.f); w = 0; lp = 0; }
        void clear() { std::fill(buf.begin(), buf.end(), 0.f); w = 0; lp = 0; }
        double read() const { return buf[(size_t)w]; }
        void write(double v) { buf[(size_t)w] = (float)v; if (++w == n) w = 0; } };
    Line pre, ap[kAps], dl[kLines];
    frost::Biquad lo, hi; double damp = 0.3;
    // decaySeconds: how long the lines take to fall 60 dB; dampHz: above it each pass round a line loses more; the
    // send hears only loHz..hiHz
    void prepare(double fs, double decaySeconds, double dampHz, double loHz, double hiHz) {
        pre.size(kPreDelayMs, fs);
        for (int i = 0; i < kAps; i++) ap[i].size(kApMs[i], fs);
        for (int i = 0; i < kLines; i++) { dl[i].size(kLineMs[i], fs); dl[i].g = std::pow(10.0, -3.0 * kLineMs[i] * 1e-3 / decaySeconds); }
        lo.highpass(loHz, 0.707, fs); hi.lowpass(std::min(hiHz, 0.45 * fs), 0.707, fs);
        damp = 1.0 - std::exp(-2 * M_PI * std::min(dampHz, 0.45 * fs) / fs);
        reset();
    }
    void reset() { pre.clear(); for (auto &a : ap) a.clear(); for (auto &d : dl) d.clear(); lo.reset(); hi.reset(); }
    double process(double x) {
        double v = pre.read(); pre.write(hi.run(lo.run(x)));
        for (int i = 0; i < kAps; i++) {                                // Schroeder all-passes: smear the attack
            const double d = ap[i].read(), u = v + kApGain[i] * d;
            ap[i].write(u); v = d - kApGain[i] * u;
        }
        double o[kLines], sum = 0, wet = 0;
        for (int i = 0; i < kLines; i++) {                              // each line's end, darker each time round
            dl[i].lp += damp * (dl[i].read() - dl[i].lp);
            o[i] = dl[i].g * dl[i].lp; sum += o[i];
            wet += (i & 1) ? -o[i] : o[i];
        }
        sum *= 2.0 / kLines;                                            // Householder: every line hears every other
        for (int i = 0; i < kLines; i++) dl[i].write(v + o[i] - sum);
        return 0.35 * wet;
    }
};

// ---------------- the amp's own speaker ------------------------------------------------------------------------------
// A combo: with Speaker on, the output is its 12-inch Celestion V-Type in its box with a dynamic mic on the cone, as a
// short chain of the suite's biquads (the same light kind of model as Frost Cab's cabinets, FrostCab/src/cabinet.hpp;
// if Frost Cab gains this speaker, the Output switch should hand over to it). Numbers: kSpeaker below.
struct SpeakerVoice {
    double lowHz, lowQ;                 // the box's low corner and its bump
    double dipHz, dipQ, dipDb;          // the cone's dip before its hump
    double presHz, presQ, presDb;       // the cone's upper-mid hump
    double airHz, airQ, airDb;          // the shoulder after it
    double topHz;                       // where the cone stops
    double micHz, micDb;                // the mic's own presence rise
    double levelDb;
};
struct Speaker {
    frost::Biquad f[7]; double gain = 1;
    void design(const SpeakerVoice &v, double fs) {
        f[0].highpass(v.lowHz, v.lowQ, fs);
        f[1].peak(v.dipHz, v.dipQ, v.dipDb, fs);
        f[2].peak(v.presHz, v.presQ, v.presDb, fs);
        f[3].peak(v.airHz, v.airQ, v.airDb, fs);
        f[4].lowpass(v.topHz, 0.9, fs);
        f[5].lowpass(std::min(1.15 * v.topHz, 0.45 * fs), 0.7, fs);
        f[6].peak(v.micHz, 1.2, v.micDb, fs);
        gain = std::pow(10.0, v.levelDb / 20.0);
    }
    void reset() { for (auto &b : f) b.reset(); }
    double run(double x) { for (auto &b : f) x = b.run(x); return x * gain; }
    double response(double hz, double fs) const { double g = gain; for (auto &b : f) g *= b.magnitude(hz, fs); return g; }
};
// Celestion V-Type 12 inch, 8 ohm [P, Celestion's sheet: 70 W, 98 dB, 70-5000 Hz, Fs 75 Hz; its response plot read by
// eye: flat 100 Hz-1 kHz, a dip of about 4 dB near 1.4 kHz, a hump of about 9 dB at 2.2-2.5 kHz staying 5-7 dB up to
// 4.5 kHz, a steep fall above 5 kHz (about -16 dB at 7 kHz), -6 dB at 60 Hz]. The box (mostly closed, two ports [P, a
// rear photo]) raising the corner to 95 Hz, the hump taken down 3 dB for a mic off the cap, and the mic's rise: [E].
inline constexpr SpeakerVoice kSpeaker = {95, 0.9, 1400, 2.0, -3.5, 2400, 1.6, 6.0, 3800, 1.5, 4.5, 4550, 5500, 1.5, 0};

// ---------------- parameters: the amp's top panel left to right [S, owner's manual], then what the top does not have --
// Saved projects keep values by index: only ever append.
inline constexpr const char *kStructureNames[] = {"Low", "Medium", "High"};
inline constexpr const char *kOutputNames[] = {"Own speaker, mic'd", "Head only", "Line out, cab emulation", "Line out, flat"};
inline constexpr frost::Param kParams[] = {
    {"Bright", 0, 1, 0, frost::Unit::Switch},
    {"Gain", 0, 10, 5, frost::Unit::Generic},
    {"Structure", 0, 2, 0, frost::Unit::Indexed, kStructureNames},
    {"Bass", 0, 10, 5, frost::Unit::Generic},
    {"Middle", 0, 10, 5, frost::Unit::Generic},
    {"Treble", 0, 10, 5, frost::Unit::Generic},
    {"Master", 0, 10, 4, frost::Unit::Generic},
    {"Reverb", 0, 10, 2, frost::Unit::Generic},
    {"Output", 0, 3, 0, frost::Unit::Indexed, kOutputNames},
    {"Input level", -24, 24, 0, frost::Unit::Decibels},
};
enum { pBright, pGain, pStructure, pBass, pMid, pTreb, pMaster, pReverb, pOutput, pInput, pCount };
enum { kSpeakerOut, kHeadOut, kLineCab, kLineFlat };
inline constexpr frost::PedalInfo kInfo = {"Bassbreaker 15", "BB15", "Bassbreaker15", kParams, std::size(kParams), frost::Io::MonoIn};

constexpr double kOutVolts = 40.0;     // speaker-terminal volts at 0 dBFS out
constexpr double kLineVolts = 5.0;     // volts at the MASTER's wiper at 0 dBFS, on the line outputs

// a pot's taper: the share of its track at rotation r (0..1), given the share at half a turn ("15A" = 15 % at half)
inline double taper(double r, double atHalf) {
    r = std::min(1.0, std::max(0.0, r));
    const double k = 2 * std::log(1 / atHalf - 1);
    return (std::exp(k * r) - 1) / (std::exp(k) - 1);
}
inline double k01(float knob) { return std::min(1.0, std::max(0.0, knob / 10.0)); }          // a 0-10 dial -> 0..1

// ---------------- THE CIRCUIT'S NUMBERS, in one place (letters: the top of this file) --------------------------------
struct Circuit {
    double vB4 = 257, Ra = 100e3;                                          // [S] all four preamp plates
    double aRk = 1.5e3, aCk = 2.2e-6, aStop = 10e3;                        // [S] V5-A
    double bRk = 2.2e3, bCk = 2.2e-6;                                      // [S] V5-B (HIGH)
    double cRk = 1.2e3, dRk = 1.2e3;                                       // [S] V4-A, V4-B: 47 uF across each, fully bypassed
    // V5-A's plate to the GAIN pot [S]
    double c56Fit = 1.3;                                                   // FITTED to his takes 1, 4, 5: his amp's lows sit as if C56 were 30 % larger
                                                                           // than drawn (80-630 Hz: 1.4 dB off as drawn, 0.4 dB with this)
    double c56 = 2.2e-9, rAfterC56 = 1.1e6, r115 = 47e3, gainPot = 250e3, gainTaper = 0.15, c69 = 470e-12, r116 = 4.7e6, wiperLeak = 1.65e6;
    double r3 = 510e3, r75 = 270e3, r129 = 270e3, r74 = 100e3;             // [S] V4-A's input: a 2:1 divider, then its stopper
    double r1r95 = 235e3, r96 = 68e3;                                      // [S] V4-B's input: R1 // R95, then its stopper
    double c68 = 1e-9, c67 = 2.2e-9, r104 = 110e3, r103r4 = 65e3;          // [S] out of V5-B
    double c55 = 10e-9, r69 = 470e3, c54 = 470e-12, r73 = 68e3, c81 = 470e-12, r2 = 470e3;   // [S] out of V4-A: lifts the treble
    // out of V4-B: the tone stack and MASTER [S]
    double c64 = 22e-9, r105 = 1e6, c75 = 470e-12, r121 = 47e3, c74 = 47e-9, c73 = 22e-9;
    double trebPot = 250e3, trebTaper = 0.30, bassPot = 1e6, bassTaper = 0.05, midPot = 25e3, midTaper = 0.10;
    double r122 = 270e3, c76 = 6.8e-9, r111 = 100e3, masterPot = 250e3, masterTaper = 0.15;
    double masterLoad = 1e6;                                               // [S] the receiver's R22
    double potEnd = 0.00015;                                               // a pot never reaches 0 ohms: what is left at its end, as a share of
                                                                           // the track. FITTED to his take 6 (tone knobs all down: 40 dB under noon at 440 Hz)
    double loadB = 150e3, loadC = 400e3, loadD = 110e3;                    // [E] what each plate works into, for its Miller capacitance
    double reverbWet = 0.28;                                               // [D] REVERB on 10: 25 mV wet beside 89 mV dry at the mix
    // the reverb card's room, FITTED to his take 13 (REVERB all the way up; the ring after the file's last chug, 350 Hz to
    // 5 kHz, read in 0.1 s steps: 1.1 dB from his amp on average. The first guess, 2.1 s and dark, was 14 dB off).
    // Below 350 Hz his amp's hum covers the ring, so the send's low corner is still a guess [E].
    double revDecay = 2.6, revDampHz = 14000, revLoHz = 180, revHiHz = 6000;
    double lineHpHz = 89, lineHpQ = 1.2;                                   // [D] CABINET EMULATION's high-pass, from its parts
    double lineLpHz = 5000, lineLpQ = 1.1;                                 // its low-pass: the parts give 4.47 kHz, Q 1.12; FITTED to his takes
                                                                           // (4-12.5 kHz: 2.2 dB off as drawn, 1.0 dB at 5 kHz)
    // ---- phase inverter [S: long-tail pair, 100k plates, 220k grid leaks] and the two EL84s
    double piGain = 26.2;                                                  // [D] each side, into the EL84 grid leaks
    double piMax = 5.5;                                                    // [E] the inverter's own limit, in units of the bias
    double bias = 10.2;                                                    // [S] cathode volts at idle
    double cutoff = 0.86, gamma = 1.5;                                     // [E] an EL84's grid swing to cutoff as a share of the bias; the 3/2 law
    double unitVolts = 5.67;                                               // [D] 1.06 V on the grids is 1.98 V on the 8 ohm tap
    double ceiling = 3.3;                                                  // [E] where the plates bottom, in idle currents
    double gridCc = 22e-9, gridLeak = 220e3, gridStop = 9.2e3;             // [S] C53 / C57, R100 / R90, R99 / R89 + the grid itself
    double piRout = 40e3;                                                  // [E]
    double cathodeTime = 0.006;                                            // [D] 240 ohm // 47 uF // the tube
    double feedback = 1.18;                                                // [D] loop gain above 520 Hz (18k + 10k//47n into 300, 16 ohm tap)
    double fbZeroHz = 339, fbPoleHz = 524;                                 // [S] R106 10k, C63 .047: less feedback in the bass
    double loopPoleHz = 12000.0;                                           // [E] the output transformer's top end, inside the loop
    double otHz = 40.0;                                                    // [E] the output transformer's low corner
    double sagMax = 0.10, sagPerUnit = 0.04, sagAttack = 0.008, sagRelease = 0.060;   // [E] bridge and choke: a little
    double resHz = 95.0, resDb = 3.0, riseHz = 2400.0, riseDb = 2.5;       // [E] the speaker as a load on a low-feedback output
};

// a stage's table: plate volts (AC) against grid volts (AC), grid current through Rs. A plate can only fall as its grid
// rises, and the table is held to that: plexi::stage::Common::plate() answers "plate at 0 V" for a tube driven fully
// off (its solve has no root once the model's leakage grid current is all that flows), which would fold the wave over.
// Held, a cut-off tube sits at its supply, as a real one. And the table reads exactly 0 at 0 (between two of its
// points it would read a few microvolts, which the gain after it turns into a thump when the amp starts).
inline void stageTable(plexi::Table &t, const plexi::stage::Common &st, double range, double Rs) {
    t.build(-range, range, 2048, [&](double a) { return st.plate(a, Rs); });
    for (int k = (int)t.y.size() - 2; k >= 0; k--) t.y[k] = std::max(t.y[k], t.y[k + 1]);
    const double idle = t(0.0);
    for (double &v : t.y) v -= idle;
}

// one of the schematic's networks between stages, run as its plain state-space filter (dk::Net compiles it and hands
// over the matrices: Net::linearMatrices; its own step() is general, and four of them at 384 kHz cost 3 % of a core).
// One input, up to 4 outputs, up to 6 capacitors. The capacitors keep their charge when a knob moves the matrices.
struct Lin {
    static constexpr int kX = 6, kO = 4;
    int nx = 0, no = 0; double A[kX][kX + 1] = {}, O[kO][kX + 1] = {}, x[kX] = {}, was[kX + 1] = {};
    void take(dk::Net &n, double T) {
        n.compile(T); std::vector<double> a, o; n.linearMatrices(a, o);
        nx = n.states(); no = n.outCount(); if (nx > kX || no > kO) std::abort();
        for (int k = 0; k < nx; k++) for (int j = 0; j <= nx; j++) A[k][j] = a[(size_t)k * (nx + 1) + j];
        for (int q = 0; q < no; q++) for (int j = 0; j <= nx; j++) O[q][j] = o[(size_t)q * (nx + 1) + j];
    }
    void zero() { for (double &v : x) v = 0; for (double &v : was) v = 0; }
    // one sample in; out(q) then reads output q for that sample (only the outputs asked for are worked out)
    void step(double u) {
        for (int j = 0; j < nx; j++) was[j] = x[j]; was[nx] = u;
        for (int k = 0; k < nx; k++) { double s = A[k][nx] * u; for (int j = 0; j < nx; j++) s += A[k][j] * was[j]; x[k] = s; }
    }
    double out(int q) const { double s = 0; for (int j = 0; j <= nx; j++) s += O[q][j] * was[j]; return s; }
};

class Engine {
public:
    Circuit c;                                   // the test may vary it before prepare()
    double circuitRate = 384000.0; int R = 8; double fc = 384000;
    float knob[pCount];

    Engine() { for (int i = 0; i < pCount; i++) knob[i] = kParams[i].def; }
    void prepare(double sampleRate, int maxBlock) {
        fs = sampleRate; (void)maxBlock;
        R = std::max(1, (int)std::lround(circuitRate / fs)); fc = fs * R;
        buildTables(); buildNets();
        os.prepare(R, 32, 10.0);
        hall.prepare(fs, c.revDecay, c.revDampHz, c.revLoHz, c.revHiHz);
        structure = (int)std::lround(knob[pStructure]);
        design();
        reset();
    }
    void reset() {                               // everything: afterwards it renders as a fresh one with the same knobs
        os.reset(); hall.reset(); spk.reset(); loadRes.reset(); loadRise.reset(); cabHP.reset(); cabLP.reset();
        for (plexi::Iir1 *f : {&lpIn, &shA, &shB, &piHP, &ot, &fbShelf}) f->z = 0;
        linA.zero(); linB.zero(); linC.zero(); linD.zero();
        sP = sN = kP = kN = fbLP = env = sag = 0;
        revAcc = 0; revPh = 0; wetPrev = wetCur = 0;
        fade = 1; snap = true;
    }
    void set(int id, float value) {
        if (id < 0 || id >= pCount || knob[id] == value) return;
        knob[id] = value; dirty = true;
    }
    void process(float *L_, float *R_, int n) {
        if (snap) { structure = (int)std::lround(knob[pStructure]); dirty = true; }
        if (dirty) design();
        if (snap) { rev = tRev; fade = 1; snap = false; }
        const int out = (int)std::lround(knob[pOutput]), want = (int)std::lround(knob[pStructure]);
        for (int k = 0; k < n; k++) {
            rev += glide * (tRev - rev);
            // STRUCTURE is a rotary switch: turned, the sound dips for a few milliseconds while the stages change over
            if (want != structure) { fade -= fadeStep; if (fade <= 0) { fade = 0; structure = want; design(); linB.zero(); linC.zero(); shB.z = 0; } }
            else if (fade < 1) fade = std::min(1.0, fade + fadeStep);
            double y = os.process(L_[k] * vin, [this, out](double u) { return step(u, out); });
            if (out >= kLineCab) { if (out == kLineCab) y = cabLP.run(cabHP.run(y)); }
            else { y = loadRise.run(loadRes.run(y)); if (out == kSpeakerOut) y = spk.run(y); }
            L_[k] = (float)y;
        }
        if (R_ && R_ != L_) for (int k = 0; k < n; k++) R_[k] = L_[k];
    }
    int latency() const { return os.latency(); }
    double tail() const { return 3.5; }          // the reverb (2.6 s to fall 60 dB, and its pre-delay)

    // ---- one step at the circuit rate: guitar volts in; speaker volts / 40, or the line out's volts / 5 ----
    double step(double x, int out) {
        const double s = reverb(fade * pre(x));
        return out >= kLineCab ? s / kLineVolts : power(s) / kOutVolts;
    }
    // the preamp: guitar volts in, volts at the MASTER's wiper out (what the inverter and the line out both get)
    double pre(double x) {
        const double pa = tA(shA.process(lpIn.process(x)));                          // V5-A's plate, open circuit
        linA.step(pa);                                                               // the GAIN pot's network: 0 the wiper, 2 and 3 the grids on it
        double g4b;
        if (structure == 0) g4b = linA.out(3);                                       // LOW: straight to V4-B's stopper
        else {
            double g4a;
            if (structure == 1) g4a = linA.out(2);                                   // MEDIUM: V4-A from the wiper, through its divider
            else { linB.step(tB(shB.process(linA.out(0)))); g4a = linB.out(0); }     // HIGH: V5-B first
            linC.step(tC(g4a)); g4b = linC.out(0);
        }
        linD.step(tD(g4b));
        return linD.out(0);
    }
    // the digital reverb hears the preamp and is mixed in before the power amp. It runs at the plugin's rate: every R
    // steps it takes their average and gives one sample, drawn as a straight line between its last two
    double reverb(double s) {
        revAcc += s;
        if (++revPh >= R) { wetPrev = wetCur; wetCur = hall.process(revAcc / R); revAcc = 0; revPh = 0; }
        return s + rev * (wetPrev + (wetCur - wetPrev) * (revPh + 1.0) / R);
    }
    // the power section: phase inverter input volts in, speaker volts out
    double power(double s) {
        // the long-tail pair: its gain, the feedback on its other grid (shelved: less in the bass), its own limit
        const double e = piClip(drive * piHP.process(s) - fbK * fbShelf.process(fbLP));
        // each EL84: its grid against its cathode. Past 0 V a grid conducts: it is held there by the inverter's output
        // resistance and charges its coupling cap, which holds the grid low until it drains. And the cathode
        // resistor's voltage follows the tube's average current, so hard playing biases it colder (cathode bias).
        double gp = e - sP - kP, gn = -e - sN - kN;
        if (gp > 1) { const double over = gp - 1; sP += over * chg; gp = 1 + over * stiff; }
        if (gn > 1) { const double over = gn - 1; sN += over * chg; gn = 1 + over * stiff; }
        sP *= dis; sN *= dis;
        const double ip = tTube(gp), in = tTube(gn);                                 // in units of the idle current
        kP += kA * (ip - 1 - kP); kN += kA * (in - 1 - kN);
        const double droop = 1 - sag, lim = c.ceiling * droop;
        const double i = lim * clipT((ip - in) * invCeiling);                        // push-pull, the plates' limit (droop / lim = 1 / ceiling)
        fbLP += fbA * (i - fbLP);
        env += envK * (std::fabs(i) - env);
        const double target = std::min(c.sagMax, c.sagPerUnit * env);
        sag += (target > sag ? atk : rel) * (target - sag);
        return ot.process(i * c.unitVolts);
    }
    // ---- for the test tool ----
    double biasShift() const { return std::max(sP + kP, sN + kN); }
    double sagNow() const { return sag; }
    double speakerResponse(double hz) const { return spk.response(hz, fs); }
    plexi::stage::Common stA, stB, stC, stD;
    double plateA() const { return linA.out(1); }   // V5-A's plate, loaded (the manual's TP23)
    double plateD() const { return linD.out(1); }   // V4-B's plate, loaded (TP26)
    double masterTop() const { return linD.out(2); }   // the top of MASTER (TP27)

private:
    static double rmin(double r) { return std::max(1.0, r); }
    double pot(double track, double share) const { return std::max(c.potEnd * track, track * share); }   // a pot's leg, never quite 0
    // a 12AX7 grid's capacitance: Cgp times (1 + the stage's gain into what its plate works into) + Cgk
    static double miller(const plexi::stage::Common &s, double load) { return 1.7e-12 * (1 + s.gm / (1 / s.rout() + 1 / load)) + 2.3e-12; }
    void buildTables() {
        stA = {c.vB4, c.Ra, c.aRk}; stB = {c.vB4, c.Ra, c.bRk}; stC = {c.vB4, c.Ra, c.cRk}; stD = {c.vB4, c.Ra, c.dRk};
        stA.idle(); stB.idle(); stC.idle(); stD.idle();
        stageTable(tA, stA, 30, c.aStop);
        stageTable(tB, stB, 60, 10e3 + c.gainPot / 5);                              // its stopper, behind the pot
        stageTable(tC, stC, 60, c.r74 + c.r75 * c.r129 / (c.r75 + c.r129));         // its stopper, behind its divider
        stageTable(tD, stD, 60, c.r96 + 60e3);                                       // its stopper, behind what feeds it
        // an EL84's current against its grid: 0 = idle, 1 = the grid at 0 V, -cutoff = no current (corner rounded)
        tTube.build(-10, 1.6, 4096, [&](double g) { const double k = 6.0; return std::pow(tubes::softplus(k * (1 + g / c.cutoff)) / k, c.gamma) / std::pow(tubes::softplus(k) / k, c.gamma); });
        clipT.build(-6, 6, 4096, [](double u) { const double a = std::fabs(u), y = a / std::pow(1 + std::pow(a, 4.0), 0.25); return u < 0 ? -y : y; });
        piClip.build(-40, 40, 4096, [&](double u) { const double a = std::fabs(u) / c.piMax, y = c.piMax * a / std::pow(1 + std::pow(a, 3.0), 1 / 3.0); return u < 0 ? -y : y; });
    }
    // the schematic's networks between the stages, laid out once; a knob only changes resistor values
    void buildNets() {
        netA = dk::Net(); netB = dk::Net(); netC = dk::Net(); netD = dk::Net();
        {   // V5-A's plate -> C56 -> R115 -> GAIN, BRIGHT across it, what hangs on the wiper
            dk::Net &n = netA; n.V("s", "0"); n.R("s", "p", stA.rout());
            n.C("p", "n1", c.c56 * c.c56Fit); n.R("n1", "0", c.rAfterC56); n.R("n1", "t", c.r115);
            aTop = n.R("t", "w", c.gainPot / 2); aBot = n.R("w", "0", c.gainPot / 2);
            n.C("n1", "b", c.c69); aBright = n.R("b", "w", c.r116);
            n.R("w", "0", c.wiperLeak); n.R("w", "gb", 10e3); n.C("gb", "0", miller(stB, c.loadB));   // V5-B's grid is always here [S: R84]
            // S1-A (LOW, MEDIUM): V4-A's divider and stopper.  S1-B (LOW): V4-B's leak and stopper
            aSwA = n.R("w", "xa", 1.0); n.R("xa", "0", c.r3); n.R("xa", "da", c.r75); n.R("da", "0", c.r129); n.R("da", "ga", c.r74); n.C("ga", "0", miller(stC, c.loadC));
            aSwB = n.R("w", "xb", 1.0); n.R("xb", "0", c.r1r95); n.R("xb", "gd", c.r96); n.C("gd", "0", miller(stD, c.loadD));
            n.out("w"); n.out("p"); n.out("ga"); n.out("gd");
        }
        {   // HIGH: V5-B's plate -> C67 -> R104 / R103 // R4 -> V4-A's divider and stopper
            dk::Net &n = netB; n.V("s", "0"); n.R("s", "p", stB.rout()); n.C("p", "0", c.c68);
            n.C("p", "x1", c.c67); n.R("x1", "x", c.r104); n.R("x", "0", c.r103r4); n.R("x", "0", c.r3);
            n.R("x", "d", c.r75); n.R("d", "0", c.r129); n.R("d", "g", c.r74); n.C("g", "0", miller(stC, c.loadC));
            n.out("g");
        }
        {   // MEDIUM and HIGH: V4-A's plate -> C55 -> (R69 // C54) over (R73 // C81) -> V4-B's stopper
            dk::Net &n = netC; n.V("s", "0"); n.R("s", "p", stC.rout()); n.C("p", "y0", c.c55);
            n.R("y0", "y", c.r69); n.C("y0", "y", c.c54); n.R("y", "0", c.r73); n.C("y", "0", c.c81);
            n.R("y", "0", c.r2); n.R("y", "0", c.r1r95); n.R("y", "g", c.r96); n.C("g", "0", miller(stD, c.loadD));
            n.out("g");
        }
        {   // V4-B's plate -> C64 -> the tone stack -> R122, C76 + R111 -> MASTER
            dk::Net &n = netD; n.V("s", "0"); n.R("s", "p", stD.rout()); n.C("p", "in", c.c64); n.R("in", "0", c.r105);
            n.C("in", "tt", c.c75); dT1 = n.R("tt", "tw", c.trebPot / 2); dT2 = n.R("tw", "tb", c.trebPot / 2);
            n.R("in", "sl", c.r121); n.C("sl", "tb", c.c74); dBass = n.R("tb", "mb", c.bassPot / 2);
            n.C("sl", "mb", c.c73); dMid = n.R("mb", "0", c.midPot / 2);
            n.R("tw", "mt", c.r122); n.C("mt", "x", c.c76); n.R("x", "0", c.r111);
            dM1 = n.R("mt", "mw", c.masterPot / 2); dM2 = n.R("mw", "0", c.masterPot / 2); n.R("mw", "0", c.masterLoad);
            n.out("mw"); n.out("p"); n.out("mt");
        }
    }
    void design() {
        dirty = false;
        vin = std::pow(10.0, knob[pInput] / 20.0);
        tRev = c.reverbWet * k01(knob[pReverb]);                                     // REVERB is a linear pot [S]
        lpIn.design(1, 0, 1, c.aStop * miller(stA, 250e3), fc);
        stA.shelf(shA, c.aCk, fc); stB.shelf(shB, c.bCk, fc);
        {   // GAIN, BRIGHT, and what the STRUCTURE switch hangs on the wiper
            const double g = taper(k01(knob[pGain]), c.gainTaper);
            netA.setR(aTop, pot(c.gainPot, 1 - g)); netA.setR(aBot, pot(c.gainPot, g));
            netA.setR(aBright, knob[pBright] >= 0.5f ? 1.0 : c.r116);
            netA.setR(aSwA, structure <= 1 ? 1.0 : 1e12); netA.setR(aSwB, structure == 0 ? 1.0 : 1e12);   // the rotary's two poles
            linA.take(netA, 1.0 / fc);
        }
        linB.take(netB, 1.0 / fc); linC.take(netC, 1.0 / fc);
        {   // the tone stack and MASTER. BASS and MIDDLE are rheostats (wiper tied to the top) [S]
            const double t = taper(k01(knob[pTreb]), c.trebTaper), b = taper(k01(knob[pBass]), c.bassTaper), m = taper(k01(knob[pMid]), c.midTaper),
                         v = taper(k01(knob[pMaster]), c.masterTaper);
            netD.setR(dT1, pot(c.trebPot, 1 - t)); netD.setR(dT2, pot(c.trebPot, t));
            netD.setR(dBass, pot(c.bassPot, b)); netD.setR(dMid, pot(c.midPot, m));
            netD.setR(dM1, pot(c.masterPot, 1 - v)); netD.setR(dM2, pot(c.masterPot, v));
            linD.take(netD, 1.0 / fc);
        }
        // power
        piHP.design(0, 1, 2 * M_PI * 2.0, 1, fc);                                    // C61 .1 uF into the bootstrapped 1M
        const double slope = 2 * c.gamma / c.cutoff;                                  // idle currents per unit of grid drive, at idle
        drive = c.piGain / c.bias; fbK = c.feedback / slope; invCeiling = 1.0 / c.ceiling;
        fbA = 1 - std::exp(-2 * M_PI * c.loopPoleHz / fc);
        {   // the feedback's shelf: (zero / pole) of it below the zero, all of it above the pole
            const double wz = 2 * M_PI * c.fbZeroHz, wp = 2 * M_PI * c.fbPoleHz;
            fbShelf.design(wz / wp, (wz / wp) / wz, 1, 1 / wp, fc);
        }
        chg = 1.0 / ((c.piRout + c.gridStop) * c.gridCc * fc); stiff = 1e3 / (c.piRout + c.gridStop);
        dis = std::exp(-1.0 / ((c.gridLeak + c.piRout) * c.gridCc * fc));
        kA = 1 - std::exp(-1 / (c.cathodeTime * fc));
        ot.design(0, 1, 2 * M_PI * c.otHz, 1, fc);
        envK = 1 - std::exp(-1 / (0.010 * fc)); atk = 1 - std::exp(-1 / (c.sagAttack * fc)); rel = 1 - std::exp(-1 / (c.sagRelease * fc));
        glide = 1 - std::exp(-1 / (0.020 * fs)); fadeStep = 1.0 / (0.004 * fs);
        // at the plugin's rate: the speaker as a load, the speaker itself, and the line out's CABINET EMULATION
        loadRes.peak(c.resHz, 1.2, c.resDb, fs); loadRise.highshelf(c.riseHz, 0.7, c.riseDb, fs);
        spk.design(kSpeaker, fs);
        cabHP.highpass(c.lineHpHz, c.lineHpQ, fs); cabLP.lowpass(c.lineLpHz, c.lineLpQ, fs);
    }

    double fs = 48000; audio::StreamOversampler os;
    bool dirty = true, snap = true; int structure = 0;
    plexi::Table tA, tB, tC, tD, tTube, clipT, piClip;
    plexi::Iir1 lpIn, shA, shB, piHP, ot, fbShelf;
    dk::Net netA, netB, netC, netD; Lin linA, linB, linC, linD; int aTop = 0, aBot = 0, aBright = 0, aSwA = 0, aSwB = 0, dT1 = 0, dT2 = 0, dBass = 0, dMid = 0, dM1 = 0, dM2 = 0;
    Hall hall; Speaker spk; frost::Biquad loadRes, loadRise, cabHP, cabLP;
    double vin = 1, invCeiling = 0.3, drive = 1, fbK = 0, fbA = 0.3, chg = 0, stiff = 0.02, dis = 1, kA = 0, envK = 0, atk = 0, rel = 0, glide = 1, fadeStep = 0.01;
    double tRev = 0, rev = 0, fade = 1;
    double sP = 0, sN = 0, kP = 0, kN = 0, fbLP = 0, env = 0, sag = 0, revAcc = 0, wetPrev = 0, wetCur = 0; int revPh = 0;
};

}  // namespace bassbreaker15
