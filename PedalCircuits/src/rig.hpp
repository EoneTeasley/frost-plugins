// The one plugin: three sections in a row, the way pedals sit on a board, each with its own footswitch:
//   OCTAVES (dry, -1, -2, +1, +2 levels, POLY or MONO; src/octaver.hpp) -> FUZZ (the Blue Box's fuzz, its Output)
//   -> PHASE (Phase 90)
// (his ask, 2026-11-18: "the octave needs its own section too so i can change the mix of -1 -2 +1 +2 and add the fuzz
// as its own thing"; order octaves -> fuzz -> phase was his pick. The octaves are digital and polyphonic since the
// same day, his pick "Digital poly + MONO switch"; the fuzz and the Phase 90 are circuit simulations.)
// Works in volts end to end: guitar volts in, each section's output volts straight into the next one's input, and the
// same volts-to-full-scale on the way out as on the way in, so with every switch off the plugin passes the guitar
// through unchanged (true bypass), only delayed.
//
// A switch crossfades over 10 ms against a delay of the same latency, so it neither clicks nor jumps in time. Once
// a section is fully faded out it stops being worked out (it costs nothing while off) and picks up where it left off.
#pragma once
#include "engine.hpp"
#include "octaver.hpp"
#include <memory>

namespace pedals {

// One section's footswitch: its circuit (none for the octaves), the crossfade and the matching dry delay.
struct Stage {
    std::vector<std::unique_ptr<Engine>> eng;
    bool on = true; double g = 1; std::vector<double> d; int i = 0;
    Stage() = default;
    explicit Stage(Kind k) { eng.push_back(std::make_unique<Engine>(k)); }
    Engine &e0() { return *eng[0]; }
    int latency() const { return eng.empty() ? 0 : eng[0]->latency(); }
    void reset() { d.assign(latency() + 1, 0.0); i = 0; g = on; }
    bool running() const { return on || g > 0; }
    double mix(double v, double wet, double step) {                // footswitch crossfade against the delayed dry
        d[i] = v; i = (i + 1) % (int)d.size(); double dry = d[i];          // v from latency() samples ago
        g = on ? std::min(1.0, g + step) : std::max(0.0, g - step);
        return dry + g * (wet - dry);
    }
    double process(double v, double step) { return mix(v, running() ? eng[0]->processV(v) : 0.0, step); }
};

struct Rig {
    Octaver octaver; Stage oct, fuzz{Kind::Fuzz}, phase{Kind::Phase90};
    double inputVolts = 5.5;                        // guitar volts at 0 dBFS (in and out)
    double step = 0;                                // crossfade step per sample
    double gain[kVoices] = {0, 0, 0, 0, 0};         // each octave voice's slider through its audio taper
    bool prepared = false, octLive = false;

    void prepare(double fs, const double *levels, double fuzzOutput, double speed, bool mono = false) {
        octaver.prepare(fs); octaver.mono = mono; setLevels(levels); octLive = false;
        fuzz.e0().prepare(fs, fuzzOutput, 0); phase.e0().prepare(fs, speed, 0);
        oct.reset(); fuzz.reset(); phase.reset(); step = 1.0 / (0.010 * fs);
        prepared = true;
    }
    int latency() const { return fuzz.latency() + phase.latency(); }   // the octaver adds none (its bands only ring)
    void knobs(const double *levels, double fuzzOutput, double speed, bool mono) {
        setLevels(levels); octaver.mono = mono;
        fuzz.e0().knobs(fuzzOutput, 0); phase.e0().knobs(speed, 0);
    }
    void clear() {
        octaver.clear();
        for (Stage *s : {&fuzz, &phase}) s->e0().clearFilters();
        for (Stage *s : {&oct, &fuzz, &phase}) std::fill(s->d.begin(), s->d.end(), 0.0);
    }
    // the octave section's output (volts): dry plus the four octave voices at their sliders. The octaver is not run
    // while the section is off or every octave slider is at zero, and starts clean when it comes back.
    double octave(double v) {
        if (!oct.running()) { octLive = false; return 0; }
        bool live = gain[kSub1V] > 0 || gain[kSub2V] > 0 || gain[kUp1V] > 0 || gain[kUp2V] > 0;
        double w = gain[kDryV] * v;
        if (!live) { octLive = false; return w; }
        if (!octLive) { octaver.clear(); octLive = true; }
        double s2, s1, u1, u2; octaver.process(v, &s2, &s1, &u1, &u2);
        return w + gain[kSub2V] * s2 + gain[kSub1V] * s1 + gain[kUp1V] * u1 + gain[kUp2V] * u2;
    }
    float process(float in) {
        double x = in * inputVolts;
        double v = oct.mix(x, octave(x), step);
        v = fuzz.process(v, step);
        v = phase.process(v, step);
        return (float)(v / inputVolts);
    }

private:
    void setLevels(const double *lv) { for (int k = 0; k < kVoices; k++) gain[k] = audioTaper(lv[k]); }
};

} // namespace pedals
