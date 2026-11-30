// FROST SYNTH (first piece): the voice behind LOOK AT ME's TRAP SOUNDS, and the seed of the main Frost synth
// (oscillators, a filter, envelopes, an LFO, a pitch envelope, an echo). Header-only C++17, no plugin SDK.
//
//     fsyn::Engine e; e.prepare(48000); fsyn::presetValues(i, e.p);
//     e.noteOn(60, 1.0f); e.noteOff(60); e.next(L, R);      // one stereo sample
//
// Each voice: two oscillators (SINE, TRIANGLE, SAW, SQUARE, PULSE, SUPERSAW) + NOISE, B can bend A's phase (FM, for
// bells); a pitch envelope (FROM: starts off the note and lands; TO: leaves the note and goes, for risers, falls and
// tape stops); a filter (LOW, BAND, HIGH, or VOWEL: three formants that morph OO-OH-AH-EE for the choir); two ADSRs
// (volume, filter); one LFO (sine, square, saw) on pitch, filter and volume; DRIVE; then an ECHO after the voices.
// Runs at 4x and is filtered down (the saw and square are each sample's exact average, the Frost Chip trick).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>

namespace fsyn {

static const double kPi = 3.14159265358979323846;
static const int kVoices = 8;

enum Param {
    kAWave = 0, kAOct, kASemi, kAFine, kALevel,
    kBWave, kBOct, kBSemi, kBFine, kBLevel,
    kNoise, kUnison, kDetune, kFM, kPulseWidth,
    kPEnvAmt, kPEnvTime, kPEnvMode,
    kFiltType, kCutoff, kReso, kFiltEnv, kKeyTrack, kVowel,
    kAAtt, kADec, kASus, kARel,
    kFAtt, kFDec, kFSus, kFRel,
    kLfoShape, kLfoRate, kLfoPitch, kLfoFilter, kLfoAmp,
    kDrive, kGlide, kEchoTime, kEchoFeedback, kEchoMix, kWidth, kVolume,
    kStereoDelay,                          // appended 2026-11-20: the right side a few ms late (the DEAD CENTER drone's width)
    kSwell, kSwellFrom,                    // appended 2026-11-20: after the attack the volume keeps creeping up (the drone's bloom)
    kReed, kReedOct, kReedTone,            // appended 2026-11-20: a bagpipe-like reed drone layered on, past the main filter
    kNumParams
};
enum { pkKnob = 0, pkChoice };
struct ParamSpec { const char *name; float min, max, def; int kind; const char *unit; const char *choices[6]; };
static const char *const kWaves[6] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "PULSE", "SUPERSAW"};
static const ParamSpec kParams[kNumParams] = {
    {"A wave", 0, 5, 2, pkChoice, "", {"SINE", "TRIANGLE", "SAW", "SQUARE", "PULSE", "SUPERSAW"}},
    {"A octave", -3, 3, 0, pkKnob, "oct", {}}, {"A semitone", -12, 12, 0, pkKnob, "st", {}}, {"A fine", -100, 100, 0, pkKnob, "ct", {}}, {"A level", 0, 1, 0.8f, pkKnob, "", {}},
    {"B wave", 0, 5, 0, pkChoice, "", {"SINE", "TRIANGLE", "SAW", "SQUARE", "PULSE", "SUPERSAW"}},
    {"B octave", -3, 3, 0, pkKnob, "oct", {}}, {"B semitone", -12, 12, 0, pkKnob, "st", {}}, {"B fine", -100, 100, 0, pkKnob, "ct", {}}, {"B level", 0, 1, 0, pkKnob, "", {}},
    {"Noise", 0, 1, 0, pkKnob, "", {}}, {"Unison", 1, 7, 1, pkKnob, "", {}}, {"Detune", 0, 100, 15, pkKnob, "ct", {}},
    {"FM (B bends A)", 0, 10, 0, pkKnob, "", {}}, {"Pulse width", 0.05f, 0.5f, 0.25f, pkKnob, "", {}},
    {"Pitch env", -48, 48, 0, pkKnob, "st", {}}, {"Pitch env time", 5, 8000, 100, pkKnob, "ms", {}},
    {"Pitch env mode", 0, 2, 0, pkChoice, "", {"FROM (curve)", "FROM (straight)", "TO (straight)"}},
    {"Filter", 0, 3, 0, pkChoice, "", {"LOW", "BAND", "HIGH", "VOWEL"}},
    {"Cutoff", 30, 18000, 8000, pkKnob, "Hz", {}}, {"Resonance", 0, 1, 0.1f, pkKnob, "", {}},
    {"Filter env", -1, 1, 0, pkKnob, "", {}}, {"Key track", 0, 1, 0.5f, pkKnob, "", {}}, {"Vowel", 0, 1, 0, pkKnob, "", {}},
    {"Attack", 0, 8000, 2, pkKnob, "ms", {}}, {"Decay", 1, 8000, 300, pkKnob, "ms", {}}, {"Sustain", 0, 1, 0.7f, pkKnob, "", {}}, {"Release", 1, 8000, 200, pkKnob, "ms", {}},
    {"F attack", 0, 8000, 2, pkKnob, "ms", {}}, {"F decay", 1, 8000, 300, pkKnob, "ms", {}}, {"F sustain", 0, 1, 0, pkKnob, "", {}}, {"F release", 1, 8000, 200, pkKnob, "ms", {}},
    {"LFO shape", 0, 2, 0, pkChoice, "", {"SINE", "SQUARE", "SAW DOWN"}},
    {"LFO rate", 0.05f, 30, 5, pkKnob, "Hz", {}}, {"LFO pitch", 0, 24, 0, pkKnob, "st", {}}, {"LFO filter", 0, 1, 0, pkKnob, "", {}}, {"LFO volume", 0, 1, 0, pkKnob, "", {}},
    {"Drive", 0, 1, 0, pkKnob, "", {}}, {"Glide", 0, 1000, 0, pkKnob, "ms", {}},
    {"Echo time", 20, 1000, 330, pkKnob, "ms", {}}, {"Echo feedback", 0, 0.9f, 0.35f, pkKnob, "", {}}, {"Echo mix", 0, 1, 0, pkKnob, "", {}},
    {"Width", 0, 1, 0.5f, pkKnob, "", {}}, {"Volume", -36, 6, -6, pkKnob, "dB", {}},
    {"Stereo delay", 0, 20, 0, pkKnob, "ms", {}},
    {"Swell", 0, 20000, 0, pkKnob, "ms", {}}, {"Swell from", -40, 0, -12, pkKnob, "dB", {}},
    {"Reed", 0, 1, 0, pkKnob, "", {}}, {"Reed octave", -2, 3, 1, pkKnob, "oct", {}}, {"Reed tone", 300, 4000, 1200, pkKnob, "Hz", {}},
};
static inline void defaults(float out[kNumParams]) { for (int i = 0; i < kNumParams; i++) out[i] = kParams[i].def; }

// ---- the trap sounds (his picks: melody sounds, hits and stabs, air horn / siren / gun cock, risers / falls / tape stop,
//      dark pads and choir). All made here, no samples, no preset copied from a real plugin. ----
enum Group { gMelody = 0, gHits, gDJ, gRisers, gPads, kNumGroups };
static const char *const kGroupNames[kNumGroups] = {"MELODY", "HITS + STABS", "DJ NOISES", "RISERS + FALLS", "PADS + CHOIR"};
struct Set { int id; float v; };
struct Preset { const char *name; int group; Set s[24]; };
#define FS_END {-1, 0}
static const Preset kPresets[] = {
    // MELODY
    {"DARK BELL", gMelody, {{kAWave, 0}, {kBWave, 0}, {kBOct, 1}, {kBSemi, 7}, {kFM, 3.0f}, {kADec, 1800}, {kASus, 0}, {kARel, 900}, {kCutoff, 6000}, {kEchoMix, 0.25f}, {kVolume, -2}, FS_END}},
    {"MUSIC BOX", gMelody, {{kAWave, 0}, {kAOct, 1}, {kBWave, 0}, {kBOct, 3}, {kFM, 1.2f}, {kADec, 900}, {kASus, 0}, {kARel, 600}, {kEchoMix, 0.3f}, {kEchoTime, 280}, {kVolume, -2}, FS_END}},
    {"PLUCK KEY", gMelody, {{kAWave, 2}, {kBWave, 3}, {kBLevel, 0.5f}, {kBFine, 8}, {kCutoff, 600}, {kFiltEnv, 0.7f}, {kFDec, 250}, {kADec, 500}, {kASus, 0}, {kARel, 300}, {kReso, 0.25f}, {kVolume, -5}, FS_END}},
    {"FLUTE LEAD", gMelody, {{kAWave, 1}, {kNoise, 0.06f}, {kCutoff, 3000}, {kAAtt, 60}, {kASus, 0.85f}, {kARel, 250}, {kLfoPitch, 0.25f}, {kLfoRate, 5.5f}, {kGlide, 60}, {kEchoMix, 0.2f}, {kVolume, -2}, FS_END}},
    {"GLASS KEYS", gMelody, {{kAWave, 0}, {kBWave, 0}, {kBOct, 2}, {kFM, 1.8f}, {kADec, 1400}, {kASus, 0.15f}, {kARel, 700}, {kLfoAmp, 0.15f}, {kLfoRate, 4.5f}, {kVolume, -1}, FS_END}},
    {"WIDE LEAD", gMelody, {{kAWave, 5}, {kUnison, 7}, {kDetune, 22}, {kCutoff, 4500}, {kASus, 0.8f}, {kARel, 300}, {kGlide, 40}, {kEchoMix, 0.2f}, {kWidth, 0.9f}, {kVolume, -14}, FS_END}},
    // HITS + STABS
    {"BRASS STAB", gHits, {{kAWave, 2}, {kUnison, 3}, {kDetune, 12}, {kCutoff, 500}, {kFiltEnv, 0.65f}, {kFAtt, 15}, {kFDec, 220}, {kAAtt, 8}, {kADec, 350}, {kASus, 0}, {kARel, 150}, {kVolume, -10}, FS_END}},
    {"ORCHESTRA HIT", gHits, {{kAWave, 5}, {kUnison, 5}, {kDetune, 25}, {kBWave, 3}, {kBOct, -1}, {kBLevel, 0.5f}, {kNoise, 0.15f}, {kCutoff, 2500}, {kFiltEnv, 0.4f}, {kFDec, 300}, {kADec, 600}, {kASus, 0}, {kARel, 300}, {kWidth, 0.8f}, {kVolume, -17}, FS_END}},
    {"PIANO STAB", gHits, {{kAWave, 0}, {kBWave, 0}, {kBOct, 0}, {kFM, 2.2f}, {kNoise, 0.03f}, {kADec, 700}, {kASus, 0}, {kARel, 250}, {kCutoff, 7000}, {kVolume, -2}, FS_END}},
    {"ZAP PLUCK", gHits, {{kAWave, 3}, {kPEnvAmt, 24}, {kPEnvTime, 25}, {kCutoff, 2500}, {kReso, 0.5f}, {kADec, 200}, {kASus, 0}, {kARel, 80}, {kVolume, -4}, FS_END}},
    // DJ NOISES
    {"AIR HORN", gDJ, {{kAWave, 2}, {kBWave, 3}, {kBSemi, 7}, {kBLevel, 0.6f}, {kUnison, 3}, {kDetune, 18}, {kFiltType, 1}, {kCutoff, 1500}, {kReso, 0.3f}, {kDrive, 0.6f}, {kPEnvAmt, -3}, {kPEnvTime, 60}, {kLfoShape, 1}, {kLfoRate, 7}, {kLfoAmp, 1}, {kASus, 1}, {kARel, 120}, {kEchoMix, 0.3f}, {kEchoTime, 210}, {kVolume, -6}, FS_END}},
    {"SIREN", gDJ, {{kAWave, 3}, {kFiltType, 0}, {kCutoff, 3000}, {kLfoShape, 0}, {kLfoRate, 0.6f}, {kLfoPitch, 7}, {kASus, 1}, {kARel, 300}, {kDrive, 0.3f}, {kEchoMix, 0.15f}, {kVolume, -5}, FS_END}},
    {"GUN COCK", gDJ, {{kALevel, 0}, {kNoise, 1}, {kFiltType, 1}, {kCutoff, 2500}, {kReso, 0.6f}, {kKeyTrack, 0}, {kLfoShape, 1}, {kLfoRate, 9}, {kLfoAmp, 1}, {kADec, 260}, {kASus, 0}, {kARel, 40}, {kVolume, 4}, FS_END}},
    {"LASER", gDJ, {{kAWave, 3}, {kPEnvAmt, 36}, {kPEnvTime, 90}, {kCutoff, 6000}, {kADec, 350}, {kASus, 0}, {kARel, 60}, {kEchoMix, 0.35f}, {kEchoTime, 140}, {kEchoFeedback, 0.5f}, {kVolume, 2}, FS_END}},
    // RISERS + FALLS
    {"RISER", gRisers, {{kAWave, 5}, {kUnison, 5}, {kDetune, 30}, {kNoise, 0.35f}, {kPEnvAmt, 24}, {kPEnvTime, 4000}, {kPEnvMode, 2}, {kCutoff, 300}, {kFiltEnv, 0.9f}, {kFAtt, 4000}, {kFSus, 1}, {kAAtt, 3500}, {kASus, 1}, {kARel, 300}, {kWidth, 0.9f}, {kVolume, -3.5f}, FS_END}},
    {"FALL", gRisers, {{kAWave, 2}, {kUnison, 3}, {kDetune, 20}, {kNoise, 0.2f}, {kPEnvAmt, -24}, {kPEnvTime, 2000}, {kPEnvMode, 2}, {kCutoff, 6000}, {kFiltEnv, -0.6f}, {kFDec, 2000}, {kADec, 2000}, {kASus, 0}, {kARel, 300}, {kVolume, -1.5f}, FS_END}},
    {"TAPE STOP", gRisers, {{kAWave, 5}, {kUnison, 3}, {kBWave, 0}, {kBOct, -1}, {kBLevel, 0.7f}, {kPEnvAmt, -36}, {kPEnvTime, 900}, {kPEnvMode, 2}, {kCutoff, 5000}, {kFiltEnv, -0.8f}, {kFDec, 900}, {kADec, 1000}, {kASus, 0}, {kARel, 60}, {kVolume, -3.5f}, FS_END}},
    {"IMPACT", gRisers, {{kAWave, 0}, {kAOct, -2}, {kNoise, 0.6f}, {kPEnvAmt, 24}, {kPEnvTime, 60}, {kCutoff, 1200}, {kFiltEnv, 0.5f}, {kFDec, 400}, {kADec, 1600}, {kASus, 0}, {kARel, 400}, {kDrive, 0.5f}, {kEchoMix, 0.25f}, {kEchoTime, 450}, {kVolume, -4}, FS_END}},
    {"REVERSE SWELL", gRisers, {{kAWave, 5}, {kUnison, 5}, {kDetune, 18}, {kCutoff, 400}, {kFiltEnv, 0.8f}, {kFAtt, 1500}, {kFSus, 1}, {kAAtt, 1500}, {kASus, 1}, {kARel, 30}, {kWidth, 0.8f}, {kVolume, -10}, FS_END}},
    // PADS + CHOIR
    {"DARK PAD", gPads, {{kAWave, 5}, {kUnison, 7}, {kDetune, 14}, {kBWave, 0}, {kBOct, -1}, {kBLevel, 0.4f}, {kCutoff, 900}, {kReso, 0.15f}, {kLfoFilter, 0.3f}, {kLfoRate, 0.2f}, {kAAtt, 900}, {kASus, 0.9f}, {kARel, 1800}, {kWidth, 1}, {kVolume, -15}, FS_END}},
    {"GHOST CHOIR", gPads, {{kAWave, 2}, {kUnison, 5}, {kDetune, 12}, {kNoise, 0.08f}, {kFiltType, 3}, {kVowel, 0.15f}, {kLfoFilter, 0.25f}, {kLfoRate, 0.3f}, {kLfoPitch, 0.15f}, {kAAtt, 700}, {kASus, 0.9f}, {kARel, 1500}, {kWidth, 0.9f}, {kEchoMix, 0.2f}, {kVolume, -3}, FS_END}},
    {"BELL PAD", gPads, {{kAWave, 0}, {kBWave, 0}, {kBOct, 2}, {kBSemi, 0}, {kFM, 1.5f}, {kUnison, 3}, {kDetune, 10}, {kAAtt, 400}, {kADec, 3000}, {kASus, 0.5f}, {kARel, 2000}, {kEchoMix, 0.3f}, {kEchoTime, 420}, {kWidth, 0.8f}, {kVolume, -12}, FS_END}},
    // the bass pad under Left 4 Dead 2's Dead Center menu theme, measured off its bass stem (2026-11-20): an A1 drone, near a
    // pure sine (2nd -27 dB, 3rd -40), in over ~1 s to -7 dB then creeping to full over ~11 s (SWELL), breathing ~6% at 0.4 Hz,
    // the right side 63 degrees behind the left (3.2 ms = STEREO DELAY), -15 dB a second after letting go. A sine with a quiet saw
    // under a key-tracked low-pass. Appended last: the plugin saves a sound as its place in the list.
    {"DEAD CENTER BASS", gPads, {{kAWave, 0}, {kALevel, 0.8f}, {kBWave, 2}, {kBLevel, 0.11f}, {kFiltType, 0}, {kCutoff, 1300}, {kKeyTrack, 1}, {kReso, 0}, {kAAtt, 1000}, {kASus, 1}, {kARel, 4000}, {kSwell, 11000}, {kSwellFrom, -8}, {kLfoShape, 0}, {kLfoRate, 0.4f}, {kLfoAmp, 0.16f}, {kStereoDelay, 3.2f}, {kVolume, -2}, FS_END}},
    // V2 (his ask: "make a v2 keep og ... it should have a layer like a bagpipe"): the same pad plus a REED drone an octave up,
    // two buzzy reeds beating slowly with a nasal hump near 1.5 kHz, about 11 dB under the sub. Volume down 4 dB for the added reed.
    {"DEAD CENTER BASS V2", gPads, {{kAWave, 0}, {kALevel, 0.8f}, {kBWave, 2}, {kBLevel, 0.11f}, {kFiltType, 0}, {kCutoff, 1300}, {kKeyTrack, 1}, {kReso, 0}, {kAAtt, 1000}, {kASus, 1}, {kARel, 4000}, {kSwell, 11000}, {kSwellFrom, -8}, {kLfoShape, 0}, {kLfoRate, 0.4f}, {kLfoAmp, 0.16f}, {kStereoDelay, 3.2f}, {kReed, 0.35f}, {kReedOct, 1}, {kReedTone, 1500}, {kVolume, -6}, FS_END}},
};
static const int kNumPresets = (int)(sizeof(kPresets) / sizeof(kPresets[0]));
static inline void presetValues(int i, float out[kNumParams]) {
    defaults(out);
    if (i < 0 || i >= kNumPresets) return;
    for (const Set &s : kPresets[i].s) { if (s.id < 0) break; out[s.id] = s.v; }
}

// ---- waves, each sample the exact average over its slice (no aliasing from the steps and ramps) ----
static inline double areaSaw(double p) { return p * p - p; }
static inline double areaPulse(double p, double d) { double hi = 2 * (1 - d), lo = -2 * d; return p < d ? hi * p : hi * d + lo * (p - d); }
static inline double areaTri(double p) {                 // triangle from -1 at 0, +1 at 0.5 (zero mean); area of it from 0 to p
    return p < 0.5 ? (-p + 2 * p * p) : (3 * (p - 0.5) - 2 * (p * p - 0.25));
}
static inline double waveAvg(int w, double ph, double inc, double pw) {
    auto area = [&](double p) {
        switch (w) { case 1: return areaTri(p); case 2: case 5: return areaSaw(p); case 3: return areaPulse(p, 0.5); default: return areaPulse(p, pw); }
    };
    if (w == 0) return std::sin(2 * kPi * ph);
    double p1 = ph + inc; if (p1 >= 1) p1 -= 1;
    return inc > 1e-12 ? (area(p1) - area(ph)) / inc : 0.0;
}

static inline double waveRaw(int w, double p, double pw) {
    switch (w) { case 0: return std::sin(2 * kPi * p); case 1: return p < 0.5 ? -1 + 4 * p : 3 - 4 * p; case 2: case 5: return 2 * p - 1;
        case 3: return p < 0.5 ? 1 : -1; default: return p < pw ? 2 * (1 - pw) : -2 * pw; }
}

struct ADSR {
    int stage = 0; double v = 0;          // 0 off, 1 attack, 2 decay/sustain, 3 release
    void on() { stage = 1; }
    void off() { if (stage) stage = 3; }
    double step(double dt, double a, double d, double s, double r) {
        switch (stage) {
            case 1: v += a > 0.0005 ? dt / a : 1.0; if (v >= 1) { v = 1; stage = 2; } break;
            case 2: v = s + (v - s) * std::exp(-dt * 4.6 / std::max(0.001, d)); break;
            case 3: v *= std::exp(-dt * 6.9 / std::max(0.001, r)); if (v < 1e-5) { v = 0; stage = 0; } break;
            default: v = 0;
        }
        return v;
    }
};
struct SVF {                               // trapezoidal state-variable filter
    double ic1 = 0, ic2 = 0;
    void run(double x, double g, double k, double &lp, double &bp, double &hp) {
        double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2; lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

struct Voice {
    bool on = false, gate = false; int note = 60; float vel = 1; double t = 0; uint64_t age = 0;
    double pitch = 60, glideFrom = 60, glideT = 1e9;
    double phA[7] = {}, phB[7] = {}, phR[2] = {};
    uint32_t noise = 1;
    ADSR amp, flt;
    SVF fL[3], fR[3], fReed;
    double lfoPh = 0;
};

class Engine {
public:
    float p[kNumParams];
    double bend = 0;
    bool naive = false;   // checks only: plain stepped waves instead of each sample's average (the control for aliasing)
    Engine() { defaults(p); }
    void prepare(double sampleRate) {
        fs = sampleRate; fi = fs * os;
        // half-band style Kaiser FIR for the 2x -> 1x step
        taps = 24 * os; fir.assign(taps, 0.0); auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        double sum = 0, m = (taps - 1) / 2.0, fc = 0.5 / os;
        for (int i = 0; i < taps; i++) { double x = i - m, sinc = x == 0 ? 2 * fc : std::sin(2 * kPi * fc * x) / (kPi * x);
            fir[i] = sinc * i0(8.0 * std::sqrt(std::max(0.0, 1 - (x / m) * (x / m)))) / i0(8.0); sum += fir[i]; }
        for (auto &c : fir) c /= sum;
        hL.assign(2 * taps, 0.0); hR.assign(2 * taps, 0.0);
        echoL.assign((size_t)(fs * 1.1) + 4, 0.0f); echoR = echoL;
        sdR.assign((size_t)(fs * 0.021) + 4, 0.0);
        clear();
    }
    void clear() {
        for (auto &v : voice) v = Voice();
        std::fill(hL.begin(), hL.end(), 0.0); std::fill(hR.begin(), hR.end(), 0.0); hw = 0;
        std::fill(echoL.begin(), echoL.end(), 0.0f); std::fill(echoR.begin(), echoR.end(), 0.0f); ew = 0; std::fill(sdR.begin(), sdR.end(), 0.0); sdw = 0; lastNote = -1; dcxL = dcyL = dcxR = dcyR = 0;
    }
    bool silent() const { for (auto &v : voice) if (v.on) return false; return true; }
    void setBend(double s) { bend = s; }
    void noteOn(int note, float vel) {
        Voice *v = nullptr;
        for (auto &x : voice) if (x.on && x.note == note && x.gate) { v = &x; break; }
        if (!v) for (auto &x : voice) if (!x.on) { v = &x; break; }
        if (!v) { v = &voice[0]; for (auto &x : voice) if (x.age < v->age) v = &x; }
        const bool fresh = !v->on;
        v->on = true; v->gate = true; v->note = note; v->vel = std::max(0.0f, std::min(1.0f, vel)); v->t = 0; v->age = ++ages;
        v->glideFrom = (p[kGlide] > 0 && lastNote >= 0) ? lastNote : note; v->glideT = 0; v->pitch = v->glideFrom;
        if (fresh) { for (int i = 0; i < 7; i++) { v->phA[i] = (i * 0.137) - std::floor(i * 0.137); v->phB[i] = v->phA[i]; } for (int j = 0; j < 3; j++) { v->fL[j] = SVF(); v->fR[j] = SVF(); } v->fReed = SVF(); v->phR[0] = 0; v->phR[1] = 0.5; v->lfoPh = 0; v->noise = 0x9E3779B9u ^ (uint32_t)(note * 2654435761u); }
        v->amp.on(); v->flt.on();
        lastNote = note;
    }
    void noteOff(int note) { for (auto &v : voice) if (v.on && v.gate && v.note == note) { v.gate = false; v.amp.off(); v.flt.off(); } }
    void allOff() { for (auto &v : voice) { v.gate = false; v.amp.off(); v.flt.off(); } }

    void next(float &outL, float &outR) {
        for (int k = 0; k < os; k++) {
            double L = 0, R = 0;
            for (auto &v : voice) if (v.on) voiceSample(v, L, R);
            hL[hw] = hL[hw + taps] = L; hR[hw] = hR[hw + taps] = R; hw = (hw + 1) % taps;
        }
        double L = 0, R = 0; const double *a = &hL[hw], *b = &hR[hw];
        for (int i = 0; i < taps; i++) { L += fir[i] * a[i]; R += fir[i] * b[i]; }
        // STEREO DELAY: the right side a few ms behind the left. On a low held note that is a phase offset between the
        // sides (3.2 ms at 55 Hz = 63 degrees, the Dead Center drone's), so the sub sounds wide yet stays one note in mono.
        { const size_t n = sdR.size(); sdR[sdw] = R; const double d = std::min((double)n - 3, p[kStereoDelay] / 1000.0 * fs);
          if (d > 0) { double rp = (double)sdw - d; if (rp < 0) rp += n; const size_t i0 = (size_t)rp, i1 = (i0 + 1) % n; const double u = rp - i0; R = sdR[i0] + (sdR[i1] - sdR[i0]) * u; }
          sdw = (sdw + 1) % n; }
        // echo (ping-pong when WIDTH is up)
        const double mix = p[kEchoMix];
        if (mix > 0) {
            const size_t n = echoL.size(), d = std::min(n - 2, (size_t)(p[kEchoTime] / 1000.0 * fs));
            const size_t r = (ew + n - d) % n;
            double eL = echoL[r], eR = echoR[r], fb = p[kEchoFeedback], cross = p[kWidth];
            echoL[ew] = (float)(L + fb * ((1 - cross) * eL + cross * eR));
            echoR[ew] = (float)(R + fb * ((1 - cross) * eR + cross * eL));
            ew = (ew + 1) % n;
            L += mix * eL; R += mix * eR;
        }
        // DC blocker (5 Hz): drive on a lopsided wave leaves an offset that would push the speaker cone off centre
        const double rc = 1.0 - 2 * kPi * 5.0 / fs;
        const double oL = L - dcxL + rc * dcyL, oR = R - dcxR + rc * dcyR; dcxL = L; dcyL = oL; dcxR = R; dcyR = oR;
        const double vol = std::pow(10.0, p[kVolume] / 20.0);
        outL = (float)(oL * vol); outR = (float)(oR * vol);
    }

private:
    void voiceSample(Voice &v, double &L, double &R) {
        const double dt = 1.0 / fi;
        // pitch: glide, pitch envelope, LFO, bend
        const double gl = p[kGlide] / 1000.0;
        v.glideT += dt; v.pitch = gl > 0 && v.glideT < gl ? v.glideFrom + (v.note - v.glideFrom) * (v.glideT / gl) : v.note;
        const double pt = std::max(0.001, p[kPEnvTime] / 1000.0); double pe;
        switch ((int)std::lround(p[kPEnvMode])) {
            case 1: pe = p[kPEnvAmt] * std::max(0.0, 1 - v.t / pt); break;                  // FROM, straight
            case 2: pe = p[kPEnvAmt] * std::min(1.0, v.t / pt); break;                      // TO, straight (risers, falls, tape stop)
            default: pe = p[kPEnvAmt] * std::exp(-v.t / (pt / 3)); break;                    // FROM, a curve
        }
        // LFO
        double lfo;
        switch ((int)std::lround(p[kLfoShape])) { case 1: lfo = v.lfoPh < 0.5 ? 1 : -1; break; case 2: lfo = 1 - 2 * v.lfoPh; break; default: lfo = std::sin(2 * kPi * v.lfoPh); }
        v.lfoPh += p[kLfoRate] * dt; if (v.lfoPh >= 1) v.lfoPh -= 1;
        const double semis = v.pitch + pe + bend + p[kLfoPitch] * lfo;
        const double base = 440.0 * std::pow(2.0, (semis - 69) / 12.0);
        // oscillators
        const int uni = std::max(1, std::min(7, (int)std::lround(p[kUnison])));
        const double det = p[kDetune] / 100.0;
        const int wa = (int)std::lround(p[kAWave]), wb = (int)std::lround(p[kBWave]);
        const double fa = base * std::pow(2.0, p[kAOct] + (p[kASemi] + p[kAFine] / 100.0) / 12.0);
        const double fb = base * std::pow(2.0, p[kBOct] + (p[kBSemi] + p[kBFine] / 100.0) / 12.0);
        const double pw = p[kPulseWidth];
        double sL = 0, sR = 0;
        const int na = (wa == 5 ? std::max(uni, 3) : uni);
        for (int i = 0; i < na; i++) {
            const double off = na > 1 ? (2.0 * i / (na - 1) - 1.0) : 0.0;       // -1..1 across the stack
            const double f1 = fa * std::pow(2.0, off * det / 12.0), f2 = fb * std::pow(2.0, off * det / 12.0);
            const double i1 = std::min(0.45, f1 / fi), i2 = std::min(0.45, f2 / fi);
            double b = p[kBLevel] > 0 || p[kFM] > 0 ? waveAvg(wb, v.phB[i], i2, pw) : 0;
            double a;
            if (p[kFM] > 0) a = std::sin(2 * kPi * v.phA[i] + p[kFM] * b * std::exp(-v.t * 1.5));     // B bends A; the bend fades like a struck bell
            else a = naive ? waveRaw(wa, v.phA[i], pw) : waveAvg(wa, v.phA[i], i1, pw);
            v.phA[i] += i1; if (v.phA[i] >= 1) v.phA[i] -= 1;
            v.phB[i] += i2; if (v.phB[i] >= 1) v.phB[i] -= 1;
            const double s = (a * p[kALevel] + b * p[kBLevel]) / std::sqrt((double)na);
            const double pan = 0.5 + 0.5 * off * p[kWidth];
            sL += s * (1 - pan) * 2; sR += s * pan * 2;
        }
        if (na == 1) { sL *= 0.5; sR *= 0.5; }
        v.noise = v.noise * 1664525u + 1013904223u;
        const double nz = ((v.noise >> 8) / 8388607.5 - 1.0) * p[kNoise];
        sL += nz; sR += nz;
        // envelopes
        const double env = v.amp.step(dt, p[kAAtt] / 1000.0, p[kADec] / 1000.0, p[kASus], p[kARel] / 1000.0);
        const double fenv = v.flt.step(dt, p[kFAtt] / 1000.0, p[kFDec] / 1000.0, p[kFSus], p[kFRel] / 1000.0);
        // filter
        double fc = p[kCutoff] * std::pow(2.0, 7.0 * p[kFiltEnv] * fenv + 2.0 * p[kLfoFilter] * lfo + p[kKeyTrack] * (v.note - 60) / 12.0);
        fc = std::max(20.0, std::min(0.45 * fi, fc));
        const int ft = (int)std::lround(p[kFiltType]);
        // each side goes through its own filter, so a wide sound is darkened on both sides alike
        auto filt = [&](double x, SVF *f) {
            double y;
            if (ft == 3) {                    // VOWEL: three formant bands, OO -> OH -> AH -> EE as VOWEL rises (and with the LFO)
                static const double F[4][3] = {{300, 870, 2240}, {500, 900, 2400}, {730, 1090, 2440}, {270, 2290, 3010}};
                double vw = std::max(0.0, std::min(1.0, p[kVowel] + 0.3 * p[kLfoFilter] * lfo)) * 3.0; int i0 = std::min(2, (int)vw); double u = vw - i0;
                y = 0; const double gains[3] = {1.0, 0.6, 0.3};
                for (int j = 0; j < 3; j++) {
                    double ff = F[i0][j] + (F[i0 + 1][j] - F[i0][j]) * u, g = std::tan(kPi * std::min(0.45 * fi, ff) / fi), lp, bp, hp;
                    f[j].run(x, g, 0.12, lp, bp, hp); y += bp * gains[j] * 0.12;
                }
            } else {
                const double g = std::tan(kPi * fc / fi), k = 2.0 - 1.95 * p[kReso]; double lp, bp, hp;
                f[0].run(x, g, k, lp, bp, hp);
                y = ft == 1 ? bp : (ft == 2 ? hp : lp);
            }
            if (p[kDrive] > 0) { const double g = 1 + 12 * p[kDrive] * p[kDrive]; y = y + (std::tanh(g * y) / std::sqrt(g) * 1.6 - y) * std::min(1.0, (double)p[kDrive] * 3); }
            return y;
        };
        const double yL = filt(sL, v.fL), yR = filt(sR, v.fR);
        // REED: a bagpipe-like drone on top, REED OCTAVE from the note. Two buzzy reeds (narrow pulses) a hair out of tune
        // with each other beat slowly like a pipe's drones; a resonance at REED TONE gives the nasal voice. It skips the main
        // filter, so a dark sub can still wear a bright reed.
        double reed = 0;
        if (p[kReed] > 0) {
            const double fr = base * std::pow(2.0, (double)std::lround(p[kReedOct]));
            for (int j = 0; j < 2; j++) { const double inc = std::min(0.45, fr * (j ? 1.0012 : 0.9988) / fi);
                reed += 0.5 * waveAvg(4, v.phR[j], inc, 0.3); v.phR[j] += inc; if (v.phR[j] >= 1) v.phR[j] -= 1; }
            const double g = std::tan(kPi * std::min(0.45 * fi, (double)p[kReedTone]) / fi); double lp, bp, hp;
            v.fReed.run(reed, g, 0.5, lp, bp, hp);
            reed = (0.35 * lp + 0.55 * bp + 0.2 * reed) * p[kReed];      // + some raw reed: the buzz up top
        }
        // volume: envelope, velocity, LFO tremolo
        const double trem = 1.0 - p[kLfoAmp] * 0.5 * (1 - lfo);
        // SWELL: from the key down the note starts SWELL FROM under full and rises in a straight line to full over SWELL
        const double swT = p[kSwell] / 1000.0, swFrom = std::pow(10.0, p[kSwellFrom] / 20.0);
        const double swell = swT > 0.0005 ? swFrom + (1 - swFrom) * std::min(1.0, v.t / swT) : 1.0;
        const double amp = env * (0.35 + 0.65 * v.vel) * trem * swell;
        L += (yL + reed) * amp; R += (yR + reed) * amp;
        v.t += dt;
        if (v.amp.stage == 0 && v.t > 0.001) v.on = false;
    }

    double fs = 48000, fi = 192000; static const int os = 4; int taps = 96;
    Voice voice[kVoices];
    std::vector<double> fir, hL, hR; int hw = 0;
    std::vector<float> echoL, echoR; size_t ew = 0;
    std::vector<double> sdR; size_t sdw = 0;
    double dcxL = 0, dcyL = 0, dcxR = 0, dcyR = 0;
    uint64_t ages = 0; int lastNote = -1;
};

} // namespace fsyn
