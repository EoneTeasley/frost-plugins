#pragma once
// FROST: DEEP VOICE -- the whole voice moved down (or up) by a set number of semitones, the way a slowed-down voice
// sounds on a dark record: no snapping to notes, no key. Pedal shape (FrostSuite/kit/pedal.hpp): its own FL plugin AND
// the DEEP block of Frost Vocals, one source.
// The shifter is Frost: Tune's own (src/tune.hpp, vocaltune::Engine with shiftOnly on): the voice read out of a short
// delay line slower or faster than it went in, hopping back one period of the voice at a time under a crossfade so
// the hop is not heard. It runs LIVE (the read point ~1.5 ms behind the mic): nothing for FL to line up.
// TONE darkens what comes out (a 24 dB high cut from 1.2 kHz at 0, open at 100); MIX blends it with the untouched
// voice, held back the same 1.5 ms so the two line up.
#include "tune.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace vocaldeep {

enum { kPitch, kTone, kMix, kNumParams };
inline constexpr frost::Param kParams[] = {
    {"Pitch", -12, 12, -5, frost::Unit::Generic},     // semitones; -5 is a fourth down
    {"Tone", 0, 100, 70, frost::Unit::Percent},       // 100 = nothing cut; 0 = everything over 1.2 kHz rolled off
    {"Mix", 0, 100, 100, frost::Unit::Percent},       // 100 = the deep voice only
};
inline constexpr frost::PedalInfo kInfo = {"Deep Voice", "FDep", "DeepVoice", kParams, std::size(kParams), frost::Io::Stereo};

// the high cut TONE sets, in Hz (100 = open: no filter at all)
inline double toneHz(double tone) { return 1200.0 * std::pow(16.0, std::clamp(tone, 0.0, 100.0) / 100.0); }

class Engine {
public:
    void prepare(double sampleRate, int /*maxBlock*/) {
        sr = sampleRate;
        shift.prepare(sr, 0);
        shift.shiftOnly = true; shift.set(vocaltune::kLive, 1);
        lag = std::max(1, (int)std::lround(0.0015 * sr));
        for (auto &d : dry) d.assign(lag + 1, 0.f);
        reset();
    }
    void reset() {
        shift.reset(); shift.shiftSemis = pitch;
        for (auto &d : dry) std::fill(d.begin(), d.end(), 0.f);
        w = 0; toneSm = tone; mixSm = mix; designed = -1;
        for (auto &c : lp) for (auto &b : c) b.reset();
    }
    void set(int id, float v) {
        switch (id) {
            case kPitch: pitch = std::clamp((double)std::lround(v), -12.0, 12.0); shift.shiftSemis = pitch; break;
            case kTone: tone = std::clamp((double)v, 0.0, 100.0); break;
            case kMix: mix = std::clamp(v * 0.01, 0.0, 1.0); break;
        }
    }
    int latency() const { return 0; }
    double tail() const { return 0.05; }
    double pitchNow() const { return pitch; }
    void process(float *L, float *R, int n) {
        toneSm += (tone - toneSm) * std::min(1.0, n / (0.02 * sr));   // TONE and MIX glide over ~20 ms
        const bool open = toneSm > 99.5;
        if (!open && std::fabs(toneSm - designed) > 0.05) {
            designed = toneSm; double f = std::min(toneHz(toneSm), 0.45 * sr);
            for (auto &c : lp) { c[0].lowpass(f, 0.5412, sr); c[1].lowpass(f, 1.3066, sr); }   // 4th-order Butterworth
        }
        const int sz = lag + 1;
        for (int i = 0; i < n; i += kStep) {
            const int m = std::min(kStep, n - i);
            float dL[kStep], dR[kStep];
            for (int k = 0; k < m; k++) {                              // the untouched voice, lag samples ago
                dry[0][w] = L[i + k]; dry[1][w] = R[i + k];
                int r = w + 1; if (r >= sz) r -= sz;                       // the ring holds lag+1: the next slot is the oldest
                dL[k] = dry[0][r]; dR[k] = dry[1][r]; w = r;
            }
            shift.process(L + i, R + i, m);
            for (int k = 0; k < m; k++) {
                mixSm += (mix - mixSm) * (1.0 / (0.02 * sr));
                double l = L[i + k], r = R[i + k];
                if (!open) { l = lp[0][1].run(lp[0][0].run(l)); r = lp[1][1].run(lp[1][0].run(r)); }
                L[i + k] = (float)(mixSm * l + (1 - mixSm) * dL[k]);
                R[i + k] = (float)(mixSm * r + (1 - mixSm) * dR[k]);
            }
        }
    }

private:
    static constexpr int kStep = 64;
    double sr = 48000; vocaltune::Engine shift; int lag = 72, w = 0;
    std::vector<float> dry[2];
    frost::Biquad lp[2][2];
    double pitch = -5, tone = 70, mix = 1, toneSm = 70, mixSm = 1, designed = -1;
};

}  // namespace vocaldeep
