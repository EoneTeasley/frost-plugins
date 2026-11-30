// THE OFFLINE REFERENCE for the Frost Blackface head: the AB763 amps solved part by part (DK method, Newton on the
// tube ports every sample, dk.hpp). It is what src/blackface.hpp was before his ruling of 2026-11-22
// ("use the circuits as guides ... so many can run at once": FrostSuite/SUITE.md) and it NEVER ships in the plugin:
// only tools/blackfacetest.cpp includes it, to grade the light engine in blackface.hpp against the full circuit.
// Every value is read off the schematics (schematics/AB763-NOTES.md); estimates are marked where they are set.
// Circuit rate about 96 kHz; ~12-23% of a core, which is why it is the reference and not the plugin.
#pragma once
#include "blackface.hpp"
#include "dk.hpp"                     // FrostAmps' one solver (was tubes_blackface.hpp, now attic/)

namespace blackface {
using namespace dk;

// ------------------------------------------------------------------ one amp's circuits
struct Amp {
    const AmpModel *m = nullptr;
    // pre[c]: input -> first stage -> stack -> volume -> second stage -> its coupling. Inputs: IN, D. Output: Normal =
    // the mix node with the phase inverter unplugged (Thevenin voltage); Vibrato = node "N" after the .02 (dry + send).
    Net pre[2]; StackIds stack[2];
    int preOutP1[2], preOutVW[2], preOutP2[2];
    int preVRevTop = -1, preVRevBot = -1;
    // drv: 500 pF -> 12AT7 x2 -> TR4 -> tank coil. Inputs: N, B. Outputs: coil volts, coil current (volts over 1 ohm)
    Net drv; int drvCoilI = -1, drvPlate = -1;
    // rec: tank return -> V4A -> .003 -> Reverb pot -> 470k; dry 3.3M // 10 pF -> V4B -> .1 -> node T (Intensity,
    // LDR) -> 220k -> mix. Inputs: N, RET, D. Output: the mix node with the phase inverter unplugged
    Net rec; int recRevTop = -1, recRevBot = -1, recIntTop = -1, recIntBot = -1, recLdr = -1, recOutMix = -1, recG4 = -1, recPB = -1;
    // pwr: Thevenin of the mix -> .001 -> phase inverter -> power tubes -> output transformer -> load; the supply.
    // Inputs: MIXTH, HV, BIAS. Outputs: speaker, A, B, C, D, PI grid, PI plates
    Net pwr; int oSpk, oA, oB, oC, oD, oGrid, oPP1, oPP2, oGA1, pwrLoadD = -1, pwrLoadB = -1, pwrHv = -1;
    double rMix = 0;   // the mix node's source resistance, seen from the phase inverter
    // osc: V5A phase-shift oscillator + V5B lamp driver + neon. Inputs: B, NEG. Outputs: V5A plate, lamp current x 100k
    Net osc; int oscSpeed = -1, oscPedal = -1, oscPlate = -1, oscLampV = -1, oscB = -1, oscKickCap = -1;
    double hvNoLoad = 0;
    double dcA = 0, dcB = 0, dcC = 0, dcD = 0;

    void build(const AmpModel &model) {
        m = &model;
        for (int c = 0; c < 2; c++) buildPre(c);
        buildDrv(); buildRec(); buildPwr(); buildOsc();
    }
    void buildPre(int c) {
        Net &n = pre[c];
        n.V("IN", "0"); n.V("D", "0");
        n.R("IN", "G1", 34e3);                                   // jack 1: the two 68k in parallel [R1]
        addTriodeCaps(n, "G1", "P1", "K1");
        n.triode("G1", "P1", "K1", &k12AX7); n.R("K1", "0", 1500); n.C("K1", "0", 25e-6); n.R("P1", "D", 100e3);
        stack[c] = addToneStack(n, *m, c, "P1", "VW");
        addTriodeCaps(n, "VW", "P2", "KA");
        n.triode("VW", "P2", "KA", &k12AX7); n.R("P2", "D", 100e3);
        n.triode("0", "PX", "KA", &k12AX7); n.R("PX", "D", 100e3);   // the other channel's 2nd stage on the shared cathode
        n.R("KA", "0", 820); n.C("KA", "0", 25e-6);
        if (c == 0) {
            n.C("P2", "NO", 0.047e-6); n.R("NO", "MIX", 220e3);
            n.R("MIX", "T", 220e3); n.R("T", "0", 50e3);          // vibrato side: 220k to node T, Intensity pot's 50k
            n.C("T", "P4", 0.1e-6); n.R("P4", "0", kIdlePlateOhms);   // idle V4B plate
            preOutP1[c] = n.out("P1"); preOutVW[c] = n.out("VW"); preOutP2[c] = n.out("P2"); n.out("MIX");
        } else {
            n.C("P2", "N", 0.02e-6);
            n.C("N", "GD", 500e-12); n.R("GD", "0", 1e6);          // reverb driver input
            n.R("N", "G4", 3.3e6); n.C("N", "G4", 10e-12);          // dry feed to V4B
            n.R("G4", "0", 220e3); n.R("G4", "RW", 470e3);
            preVRevTop = n.R("RT", "RW", 50e3); preVRevBot = n.R("RW", "0", 50e3);   // Reverb 100k-L
            n.C("RT", "PA", 0.003e-6); n.R("PA", "0", kIdlePlateOhms);
            preOutP1[c] = n.out("P1"); preOutVW[c] = n.out("VW"); preOutP2[c] = n.out("P2"); n.out("N");
        }
    }
    void buildDrv() {
        Net &n = drv;
        n.V("N", "0"); n.V("B", "0");
        n.C("N", "GD", 500e-12); n.R("GD", "0", 1e6);
        n.triode("GD", "PD", "KD", &k12AT7, 2.0);                // both halves in parallel
        n.R("KD", "0", 2200); n.C("KD", "0", 25e-6);
        n.X("B", "PD", "S1", "0", std::sqrt(kTr4ZPrimary / 8.0)); // TR4 125A20B (ratio: ESTIMATE)
        n.L("B", "PD", kTr4PrimaryH);                             // its primary inductance (carries the plate's DC)
        n.R("B", "PD", kTr4CoreLossOhms);                         // its core loss: when the driver cuts off, the primary's
                                                                  // current decays through it (without it the plate rang at
                                                                  // Nyquist and the solve diverged: Deluxe Vibrato vol 10, 55 mV)
        n.R("S1", "S2", kTankCoilOhms); n.L("S2", "0", kTankCoilH);
        drvCoilI = n.out("S1", "S2"); drvPlate = n.out("PD");
    }
    void buildRec() {
        Net &n = rec;
        n.V("N", "0"); n.V("RET", "0"); n.V("D", "0");
        n.R("RET", "RO", kTankOutOhms); n.L("RO", "GA", kTankOutH); n.R("GA", "0", 220e3);   // the output coil
        addTriodeCaps(n, "GA", "PA", "KE");
        n.triode("GA", "PA", "KE", &k12AX7); n.R("PA", "D", 100e3);
        n.C("PA", "RT", 0.003e-6);
        recRevTop = n.R("RT", "RW", 50e3); recRevBot = n.R("RW", "0", 50e3);   // Reverb 100k-L
        n.R("RW", "G4", 470e3); n.R("G4", "0", 220e3);
        n.R("N", "G4", 3.3e6); n.C("N", "G4", 10e-12);
        addTriodeCaps(n, "G4", "PB", "KE");
        n.triode("G4", "PB", "KE", &k12AX7); n.R("PB", "D", 100e3);
        n.R("KE", "0", 820); n.C("KE", "0", 25e-6);
        n.C("PB", "T", 0.1e-6);
        recIntTop = n.R("T", "IW", 25e3); recIntBot = n.R("IW", "0", 25e3);   // Intensity 50k-RA
        recLdr = n.varG("IW", "0", 1e-7);                                     // the roach's LDR
        n.R("T", "MIX", 220e3); n.R("MIX", "NO", 220e3);
        n.C("NO", "P2N", 0.047e-6); n.R("P2N", "0", kIdlePlateOhms);         // idle Normal V1B plate
        recOutMix = n.out("MIX"); recG4 = n.out("G4"); recPB = n.out("PB");
    }
    void buildPwr() {
        Net &n = pwr;
        n.V("MIXTH", "0"); n.V("HV", "0"); n.V("BIAS", "0");
        // the mix node's source resistance: (220k + idle plate) || (220k + (50k || idle plate))
        const double zn = 220e3 + kIdlePlateOhms, zv = 220e3 + 50e3 * kIdlePlateOhms / (50e3 + kIdlePlateOhms);
        rMix = zn * zv / (zn + zv);
        n.R("MIXTH", "MIX", rMix);
        n.C("MIX", "G1", 0.001e-6);
        n.R("G1", "K", 1e6); n.R("G2", "K", 1e6);
        n.C("G2", "F", 0.1e-6);
        n.R("K", "F", 22e3); n.R("F", "0", m->nfbShunt); n.R("SPK", "F", 820);
        n.triode("G1", "PP1", "KT", &k12AT7); n.triode("G2", "PP2", "KT", &k12AT7);
        n.R("KT", "K", 470);
        n.R("PP1", "C", 82e3); n.R("PP2", "C", 100e3);
        for (int s = 1; s <= 2; s++) {
            const std::string S = std::to_string(s);
            n.C("PP" + S, "GA" + S, 0.1e-6); n.R("GA" + S, "BIAS", 220e3); n.R("GA" + S, "GG" + S, 1500);
            n.pentode("GG" + S, "SC" + S, "PA" + S, "0", m->tube); n.R("SC" + S, "B", 470);
            n.R("PA" + S, "PI" + S, kOtPrimaryOhms);
        }
        const double nHalf = 0.5 * std::sqrt(m->otZpp / m->load);
        n.X("PI1", "A", "SPK", "0", nHalf); n.X("A", "PI2", "SPK", "0", nHalf);
        n.L("PI1", "PI2", kOtMagnetizingH);
        n.R("SPK", "0", m->load);
        // supply: GZ34 (Thevenin) -> A -> choke -> B -> C -> D
        pwrHv = n.R("HV", "A", 300); n.C("A", "0", m->capA);
        n.L("A", "BL", m->chokeH); n.R("BL", "B", m->chokeR);
        n.C("B", "0", m->capBCD); n.R("B", "C", m->rBC); n.C("C", "0", m->capBCD); n.R("C", "D", m->rCD); n.C("D", "0", m->capBCD);
        pwrLoadB = n.R("B", "0", 1e6); pwrLoadD = n.R("D", "0", 1e6);   // the other stages' DC draw, set from their DC answers
        oSpk = n.out("SPK"); oA = n.out("A"); oB = n.out("B"); oC = n.out("C"); oD = n.out("D");
        oGrid = n.out("G1"); oPP1 = n.out("PP1"); oPP2 = n.out("PP2"); oGA1 = n.out("GA1");   // GA1: a power grid's coupling node
    }
    void buildOsc() {
        Net &n = osc;
        n.V("B", "0"); n.V("NEG", "0");
        n.R("P5", "B", 220e3);
        n.triode("C5", "P5", "K5", &k12AX7); n.R("K5", "0", 2700); n.C("K5", "0", 25e-6);
        oscKickCap = n.C("P5", "N1", 0.02e-6);
        oscSpeed = n.R("N1", "0", 100e3 + 1.5e6);                // 100k + Speed 3M-RA rheostat
        n.C("N1", "N2", 0.01e-6); n.R("N2", "PD", 1e6);
        n.C("N2", "C5", 0.01e-6); n.R("C5", "PD", 1e6);
        n.R("PD", "NEG", 2.2e6); oscPedal = n.R("PD", "0", 1.0);  // the pedal grounds this node (vibrato running)
        n.triode("N2", "P6", "K6", &k12AX7); n.R("K6", "0", 100e3); n.C("K6", "0", 25e-6);
        n.R("P6", "B", 10e6);
        n.R("B", "LB", 100e3); n.neon("LB", "P6", 58.0, 1.0 / 2000.0);   // neon: ~58 V maintaining (ESTIMATE, NE-2 class)
        oscPlate = n.out("P5"); oscLampV = n.out("B", "LB");
    }
};

// ------------------------------------------------------------------ the engine (pedal shape)
class CircuitEngine {
public:
    void prepare(double sampleRate, int maxBlock) {
        fs = sampleRate;
        R = std::max(1, (int)std::lround(96000.0 / fs));
        rate = fs * R; T = 1.0 / rate;
        oscDiv = std::max(1, (int)std::lround(rate / 3000.0)); To = oscDiv * T;
        h = audio::lowpass(48 * R + 1, 0.9 / R, 9.0); L = (int)h.size();
        xh.assign(2 * (L / R + 2), 0.0); yh.assign(2 * (L + R), 0.0); xi = yi = 0;
        for (int a = 0; a < 3; a++) { amps[a].build(kModels[a]); settle(amps[a]); }
        spring.prepare(rate, 1);
        (void)maxBlock;
        applyKnobs(true);
        reset();
    }
    void reset() {
        for (auto &a : amps) {
            for (auto &p : a.pre) p.restore();
            a.drv.restore(); a.rec.restore(); a.pwr.restore(); a.osc.restore();
            a.osc.kick(a.oscKickCap, 1e-9);
        }
        std::fill(xh.begin(), xh.end(), 0.0); std::fill(yh.begin(), yh.end(), 0.0);
        spring.reset();
        ldrG = kLdrDark; supD = amps[model].dcD; supB = amps[model].dcB; mixOC = 0;
        for (int a = 0; a < 3; a++) { lastD[a] = amps[a].dcD; lastB[a] = amps[a].dcB; }
    }
    void set(int id, float value) { if (id >= 0 && id < (int)std::size(kParams) && knobs[id] != value) { knobs[id] = value; knobsDirty = true; } }
    int latency() const { return (L - 1) / R; }   // the up and down filters, each (L-1)/2 circuit samples
    double tail() const { return spring.tail(); }

    void process(float *Lb, float *Rb, int n) {
        if (knobsDirty) applyKnobs(false);
        Amp &a = amps[model];
        // histories are kept twice over (index i and i + size) so a window is always one contiguous run, newest last
        const int nx = (int)xh.size() / 2, ny = (int)yh.size() / 2;
        for (int s = 0; s < n; s++) {
            xi = xi + 1 == nx ? 0 : xi + 1;
            xh[xi] = xh[xi + nx] = Lb[s] * kInVoltsFS;
            const double *xw = &xh[xi + nx];            // xw[-m] = the input m samples ago
            for (int ph = 0; ph < R; ph++) {
                double u = 0;
                for (int k = ph, mm = 0; k < L; k += R, mm++) u += h[k] * xw[-mm];
                yi = yi + 1 == ny ? 0 : yi + 1;
                yh[yi] = yh[yi + ny] = tick(a, u * R);
            }
            double o = 0; const double *yw = &yh[yi + ny];   // yw[-k] = the circuit output k steps ago
            for (int k = 0; k < L; k++) o += h[k] * yw[-k];
            Lb[s] = (float)(o / kOutVoltsFS);
            if (Rb != Lb) Rb[s] = Lb[s];
        }
    }

    // one circuit-rate step (public for the test tool): guitar volts in, speaker volts out
    double tick(Amp &a, double vin) {
        // vibrato oscillator and the roach, at ~3 kHz
        if (++oscCount >= oscDiv) {
            oscCount = 0;
            double u[2] = {supB, a.m->bias * 1.6};               // NEG: the raw bias supply before its divider (ESTIMATE)
            a.osc.step(u);
            lampI = std::max(0.0, a.osc.y[a.oscLampV] / 100e3);
        }
        // LDR: conductance follows the lamp current (CdS: fast to light, slow back to dark)
        const double target = kLdrDark + kLdrLit * std::pow(lampI / 0.2e-3, kLdrGamma);
        ldrG += (target - ldrG) * (target > ldrG ? ldrRise : ldrFall);
        // preamp
        const int c = channel;
        double up[2] = {vin, supD};
        a.pre[c].step(up);
        if (c == 0) mixOC = a.pre[0].y[3];
        else {
            const double nDry = a.pre[1].y[3];
            double ud[2] = {nDry, supB};
            a.drv.step(ud);
            const double coilI = a.drv.y[a.drvCoilI] / kTankCoilOhms;
            const double ret = tankReturn(coilI);
            a.rec.setG(a.recLdr, ldrG);
            double ur[3] = {nDry, ret, supD};
            a.rec.step(ur);
            mixOC = a.rec.y[a.recOutMix];
        }
        double uw[3] = {mixOC, a.hvNoLoad, a.m->bias};
        a.pwr.step(uw);
        supD = a.pwr.y[a.oD]; supB = a.pwr.y[a.oB];
        return a.pwr.y[a.oSpk];
    }
    // THE REVERB: tank input coil current in amps -> the output coil's open-circuit volts (behind its own R and L in
    // the recovery circuit). The tank is springreverb.hpp's, at this circuit rate, one sample per call.
    double tankReturn(double coilAmps) { if (!tankPlugged) return 0.0; float s = (float)coilAmps; spring.processTank(&s, 1); return s; }
    bool tankPlugged = true;   // false = the tank's RCA leads pulled (the test's control)
    springreverb::Engine spring;

    Amp amps[3];
    int model = 0, channel = 1;
    double rate = 96000, T = 1.0 / 96000;
    double lampI = 0, ldrG = kLdrDark;
    static constexpr double kLdrDark = 1.0 / 10e6;   // ESTIMATE: CdS cell dark resistance ~10 Mohm
    static constexpr double kLdrLit = 1.0 / 6e3;     // ESTIMATE: ~6 kohm at 0.2 mA of neon current
    static constexpr double kLdrGamma = 0.9;         // ESTIMATE: CdS conductance ~ light^0.9
    double ldrRise = 0, ldrFall = 0;

private:
    double fs = 48000; int R = 2, oscDiv = 32, oscCount = 0; double To = 1.0 / 3000;
    std::vector<double> h, xh, yh; int L = 0, xi = 0, yi = 0;
    float knobs[std::size(kParams)] = {};
    bool knobsDirty = true;
    double supD = 0, supB = 0, mixOC = 0, lastD[3] = {}, lastB[3] = {};

    void applyKnobs(bool all) {
        const int newModel = (int)std::lround(std::min(2.0f, std::max(0.0f, knobs[pModel])));
        const int newChannel = knobs[pChannel] >= 0.5f ? 1 : 0;
        if (!all && (newModel != model || newChannel != channel)) {   // a different amp or channel starts from its idle
            Amp &na = amps[newModel];
            if (newModel != model) {
                for (auto &p : na.pre) p.restore();
                na.drv.restore(); na.rec.restore(); na.pwr.restore(); na.osc.restore(); na.osc.kick(na.oscKickCap, 1e-9);
                supD = na.dcD; supB = na.dcB;
            } else na.pre[newChannel].restore();
        }
        model = newModel; channel = newChannel;
        for (int ai = 0; ai < 3; ai++) {
            if (!all && ai != model) continue;
            Amp &a = amps[ai];
            for (int c = 0; c < 2; c++) {
                setStack(a.pre[c], a.stack[c], *a.m, c, knobs[pVolume], knobs[pTreble], knobs[pMiddle], knobs[pBass], knobs[pBright] >= 0.5f);
            }
            const double rv = knob(knobs[pReverb]);                // Reverb 100k-L
            a.pre[1].setR(a.preVRevTop, potR(100e3 * (1 - rv))); a.pre[1].setR(a.preVRevBot, potR(100e3 * rv));
            a.rec.setR(a.recRevTop, potR(100e3 * (1 - rv))); a.rec.setR(a.recRevBot, potR(100e3 * rv));
            const double iv = tapRA(knob(knobs[pIntensity]));    // Intensity 50k-RA: wiper toward node T as it turns up
            a.rec.setR(a.recIntTop, potR(50e3 * (1 - iv))); a.rec.setR(a.recIntBot, potR(50e3 * iv));
            a.osc.setR(a.oscSpeed, 100e3 + potR(3e6 * tapA(1 - knob(knobs[pSpeed]))));   // Speed 3M-RA: less resistance = faster
            a.osc.setR(a.oscPedal, knobs[pVibrato] >= 0.5f ? 1.0 : 1e12);
            for (auto *nn : {&a.pre[0], &a.pre[1], &a.drv, &a.rec, &a.pwr}) if (nn->dirty) nn->compile(T);
            if (a.osc.dirty) a.osc.compile(To);
        }
        ldrRise = 1.0 - std::exp(-T / 0.005);   // ESTIMATE: CdS ~5 ms toward light
        ldrFall = 1.0 - std::exp(-T / 0.040);   // ESTIMATE: ~40 ms back toward dark
        knobsDirty = false;
    }

    // DC operating point of a whole amp: supplies and loads iterated until they agree
    void settle(Amp &a) {
        const AmpModel &m = *a.m;
        double D = m.nodeA - 55, B = m.nodeA - 5;              // first guesses; replaced by the solved supply
        const double peak = m.hvAC * std::sqrt(2.0) - kGZ34Drop;
        a.hvNoLoad = peak;
        double rs = 300;
        for (int it = 0; it < 6; it++) {
            double iD = 0, iB = 0;
            for (int c = 0; c < 2; c++) { double u[2] = {0, D}; a.pre[c].operatingPoint(u); }
            // the Normal circuit holds V1A and BOTH second stages (they share a cathode); add only V2A from the other
            iD += a.pre[0].dcSourceCurrent(1) + (D - a.pre[1].dcNode("P1")) / 100e3;
            { double u[3] = {0, 0, D}; a.rec.operatingPoint(u); iD += a.rec.dcSourceCurrent(2); }
            { double u[2] = {0, B}; a.drv.operatingPoint(u); iB += a.drv.dcSourceCurrent(1); }
            { double u[2] = {B, m.bias * 1.6}; a.osc.operatingPoint(u); iB += a.osc.dcSourceCurrent(0); }
            a.pwr.setR(a.pwrLoadD, D / std::max(iD, 1e-6)); a.pwr.setR(a.pwrLoadB, B / std::max(iB, 1e-6));
            a.pwr.setR(a.pwrHv, rs);
            double u[3] = {0, peak, m.bias};
            a.pwr.operatingPoint(u);
            const double vA = a.pwr.dcNode("A"), iA = (peak - vA) / rs;
            // the rectifier's effective source resistance is chosen so node A idles at the schematic's voltage
            rs = std::max(20.0, (peak - m.nodeA) / std::max(iA, 1e-4));
            D = a.pwr.dcNode("D"); B = a.pwr.dcNode("B");
        }
        a.dcA = a.pwr.dcNode("A"); a.dcB = B; a.dcC = a.pwr.dcNode("C"); a.dcD = D;
        for (int c = 0; c < 2; c++) { a.pre[c].startFromDC(T); a.pre[c].snapshot(); }
        a.drv.startFromDC(T); a.drv.snapshot(); a.rec.startFromDC(T); a.rec.snapshot();
        a.pwr.startFromDC(T); a.pwr.snapshot(); a.osc.startFromDC(To); a.osc.snapshot();
    }

public:
    // for the test tool
    double supplyD() const { return supD; }
    double supplyB() const { return supB; }
    int circuitRate() const { return (int)rate; }
};

}  // namespace blackface
