// The real-time path: one pedal circuit, streamed one host sample at a time through the same oversampling filters
// as the offline renders. Used by the Audio Unit (au/PedalAU.cpp) and checked against the offline render by
// `pedalsim plugin-path`.
#pragma once
#include "octaves.hpp"
#include <algorithm>
#include "audio.hpp"

namespace pedals {

enum class Kind { BlueBox, Phase90, Fuzz };            // the octaves are not a circuit any more (src/octaver.hpp)

struct Engine {
    Kind kind; Pedal *p = nullptr; int R = 4; audio::StreamOversampler os;   // the one streaming oversampler, 64 taps per R
    double voltsPerFS = 5.5, fsPerVolt = 0.5;                // guitar volts at 0 dBFS in; 2 V out = 0 dBFS
    double kv[kVoices] = {-1, -1, -1, -1, -1};                 // last knob values applied
    double rateHz = 0;                                         // circuit rate; 0 = the plugin's default for this pedal

    explicit Engine(Kind k) : kind(k) {}
    ~Engine() { drop(); }
    void drop() { if (p) { for (auto *e : p->c.parts) delete e; delete p; p = nullptr; } }
    int latency() const { return os.latency(); }              // base-rate samples (up + down filter group delays)

    void prepare(double fs, double knobA, double knobB) { double k[kVoices] = {knobA, knobB, 0, 0, 0}; prepare(fs, k); }
    void prepare(double fs, const double *k) {                // not real-time: builds and powers up the circuit
        drop();
        // run the circuit near the rate pedalsim's speed check proved against 16x: 88.2 kHz (2 x 44.1k) for the
        // Blue Box, 44.1 kHz for the Phase 90, whatever FL's own sample rate is. 2026-11-18 he heard the pedals lag his
        // Mac at 4x/2x; 2x/1x is about half the cost and within 0.25 dB of 16x in every third-octave band.
        // 2026-11-18, three sections: the Phase 90 runs at 44.1 kHz, the fuzz and the old Blue Box at 88.2 kHz; the fuzz
        // solves to a 1e-4 Newton tolerance (1e-3 put the old octave circuits 0.62 dB off at 100 Hz). The octaves are
        // digital since 2026-11-18 (src/octaver.hpp) and are no Engine.
        R = std::max(1, (int)std::lround((rateHz > 0 ? rateHz : defaultRate()) / fs));
        p = kind == Kind::BlueBox ? BlueBox(k[0], k[1]) : kind == Kind::Phase90 ? Phase90(k[0])
          : BlueBoxFuzz(k[0]);
        std::copy(k, k + kVoices, kv);
        os.prepare(R, 64);   // at R = 1 the shared loop is a plain wire (latency 0); the old copy ran a 65-tap filter there
        Circuit &c = p->c;
        c.be = true; c.dt = 2e-5; c.settle(4.0);              // power-up, as pedalsim does
        c.be = false; c.dt = 1.0 / (fs * R); c.settle(0.05);
        if (kind != Kind::Phase90 && kind != Kind::BlueBox) c.tol = 1e-4;
    }
    double defaultRate() const {
        return kind == Kind::Phase90 ? 44100.0 : 88200.0;
    }
    void knobs(double a, double b) { double k[kVoices] = {a, b, 0, 0, 0}; knobs(k); }
    void knobs(const double *k) {                             // cheap: a few resistor values and a re-stamp
        if (std::equal(k, k + kVoices, kv)) return;
        if (kind == Kind::BlueBox) setBlueBox(p, k[0], k[1]);
        else if (kind == Kind::Phase90) setPhase90(p, k[0]);
        else setBlueBoxFuzz(p, k[0]);
        std::copy(k, k + kVoices, kv);
    }
    void clearFilters() { os.reset(); }

    float process(float in) { return (float)(processV(in * voltsPerFS) * fsPerVolt); }

    double processV(double volts) {                         // guitar volts in, pedal output volts out
        return os.process(volts, [&](double u) { p->in->Vv = u; p->c.step(); return p->vout(); });
    }
};

} // namespace pedals
