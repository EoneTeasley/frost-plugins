// FROST CAB: the speaker cabinets and the microphone in front of them. LIGHT, per his ruling of 2026-11-22
// (FrostSuite/SUITE.md "Circuits are guides"): no impulse-response convolution and no cone simulation, just a short
// chain of filters per cabinet whose corners are the speaker makers' published numbers, plus three early reflections
// for the room. About a dozen multiply-adds per filter per sample.
//
// THE CABINETS (his pick, 2026-11-22: "Artist cabs"). Each row says where its numbers come from. A number marked
// ASSUMED was not found in a maker's sheet and is a typical value for that kind of speaker or box; correct it here.
//   Marshall 1960A 4x12, closed back, Celestion G12M Greenback: Fs 75 Hz, range 75-5000 Hz (Celestion's sheet).
//     Closed 4x12 raises the low corner to about 95 Hz with a bump (ASSUMED box tuning), the Greenback's upper-mid
//     hump about 2.5 kHz (ASSUMED height +4 dB), and nothing above 5 kHz.
//   Fender Vibroverb 1x15, open back, Electro-Voice EVM15L (the speaker SRV fitted): 60 Hz - 6 kHz (a seller's
//     listing, not EV's sheet; the EVM15L's Fs was not found). Open back, no bump.
//   Fender Super Reverb 4x10, open back, Jensen P10R: Fs 97-99 Hz (Jensen's sheet), usable to about 6 kHz
//     (a retailer's figure). Bright, presence about 3 kHz (ASSUMED +4 dB).
//   Fender Deluxe Reverb 1x12, open back, Jensen C12K: Fs 102-107 Hz (Jensen-style sheets; databases say 113-115),
//     upper range ASSUMED 5.5 kHz.
//   Dumble 4x12, closed back, Electro-Voice EVM12L: Fs 55 Hz, 80 Hz - 7 kHz at -10 dB (EV's page). Flat and wide.
// THE MIC is a dynamic cardioid of the SM57 kind: a presence rise about 5.5 kHz (ASSUMED +3 dB). Position 0 % is the
// dust cap (brightest), 100 % the cone's edge (darkest); distance brings the proximity bass boost in close and the
// room's reflections in far.
#pragma once
#include "../../FrostSuite/kit/biquad.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace cabinet {

struct Model {
    const char *name;       // what the menu shows
    const char *speaker;    // the speaker it is drawn from
    bool closedBack;
    double lowHz, lowQ;     // the low corner (a 2nd-order high-pass) and its Q: a closed box's bump is a Q over 0.707
    double midHz, midDb;    // a broad scoop or push in the mids
    double presHz, presDb;  // the speaker's upper-mid hump
    double topHz;           // where the cone stops (two 2nd-order low-passes, the second an octave up)
    double levelDb;         // evens the five out so switching cabinets keeps the loudness
};

inline constexpr Model kModels[] = {
    {"Marshall 1960A 4x12", "Celestion G12M Greenback", true, 95, 1.2, 450, -2.0, 2500, 4.0, 5000, 0},
    {"Fender Vibroverb 1x15", "Electro-Voice EVM15L", false, 62, 0.75, 600, -1.0, 3500, 2.0, 6000, -1},
    {"Fender Super Reverb 4x10", "Jensen P10R", false, 98, 0.65, 500, -2.5, 3000, 4.0, 6000, 0},
    {"Fender Deluxe Reverb 1x12", "Jensen C12K", false, 105, 0.7, 800, 1.5, 2000, 3.0, 5500, 0},
    {"Dumble 4x12", "Electro-Voice EVM12L", true, 80, 1.0, 500, -1.0, 3000, 2.0, 6500, -1},
};
inline constexpr int kModelCount = (int)std::size(kModels);

class Cabinet {
public:
    void prepare(double sampleRate) {
        sr = sampleRate;
        room.assign((size_t)(0.04 * sr) + 4, 0.f);
        design();
        reset();
    }
    void reset() {
        for (auto &b : f) b.reset();
        std::fill(room.begin(), room.end(), 0.f);
        w = 0; lp = 0;   // the reflections' lowpass too (cabtest 3b: reset after playing == a fresh cabinet)
    }
    // model 0..kModelCount-1; position and roomAmt 0..1; distance in cm
    void set(int m, double position, double distanceCm, double roomAmt) {
        m = std::clamp(m, 0, kModelCount - 1);
        if (m == model && position == pos && distanceCm == dist && roomAmt == roomMix) return;
        model = m; pos = std::clamp(position, 0.0, 1.0); dist = std::clamp(distanceCm, 1.0, 60.0); roomMix = std::clamp(roomAmt, 0.0, 1.0);
        design();
    }
    void process(float *x, int n) {
        const size_t N = room.size();
        for (int i = 0; i < n; i++) {
            double y = x[i];
            for (auto &b : f) y = b.run(y);
            // the room: the direct sound plus a floor bounce and two walls, each a delayed, darker copy
            room[w] = (float)y;
            double r = 0;
            for (int k = 0; k < 3; k++) r += tapGain[k] * room[(w + N - tap[k]) % N];
            lp = lp + lpK * (r - lp);
            w = (w + 1) % N;
            x[i] = (float)((y + roomMix * lp) * outGain);
        }
    }
    // the cabinet + mic filter's gain at f, without the room (tests, and the window's response curve)
    double response(double hz) const { double g = outGain; for (auto &b : f) g *= b.magnitude(hz, sr); return g; }
    int modelIndex() const { return model; }

private:
    void design() {
        if (sr <= 0) return;
        const Model &M = kModels[model];
        double top = M.topHz * (1.0 - 0.3 * pos);                    // off the cap the cone's top end is lost
        f[0].highpass(M.lowHz, M.lowQ, sr);
        if (M.closedBack) f[1].identity(); else f[1].onepoleHigh(M.lowHz * 0.7, sr);   // open back: the back wave cancels the deep lows
        f[2].peak(M.midHz, 0.8, M.midDb, sr);
        f[3].peak(M.presHz, 1.4, M.presDb, sr);
        f[4].lowpass(top, 0.8, sr);
        f[5].lowpass(std::min(top * 2, 0.45 * sr), 0.6, sr);
        f[6].peak(5500, 1.2, 3.0 * (1 - pos), sr);                   // the mic's presence rise, felt most on the cap
        f[7].highshelf(2500, 0.7, 2.0 - 8.0 * pos, sr);              // cap = bright, edge = dark
        double prox = std::clamp((12.0 - dist) / 11.0, 0.0, 1.0);     // proximity effect: up to +6 dB at 1 cm, gone by 12 cm
        f[8].lowshelf(180, 0.7, 6.0 * prox, sr);
        outGain = std::pow(10.0, M.levelDb / 20.0) * std::pow(10.0, -0.25 * prox * 6.0 / 20.0);
        // reflections: mic and speaker centre 0.35 m off the floor, back wall 1.5 m, side wall 2 m (ASSUMED room)
        const double c = 343.0, d = dist / 100.0;
        const double paths[3] = {std::sqrt(d * d + 0.7 * 0.7), d + 3.0, std::sqrt(d * d + 4.0 * 4.0)};
        const double att[3] = {0.5, 0.3, 0.25};
        for (int k = 0; k < 3; k++) {
            double extra = std::max(paths[k] - d, 0.001);
            tap[k] = std::clamp((size_t)(extra / c * sr), (size_t)1, room.size() - 1);
            tapGain[k] = att[k] * std::min(1.0, d / paths[k] * 4.0);  // farther mic: the reflections are nearer the direct sound's level
        }
        lpK = 1.0 - std::exp(-2 * M_PI * 3000.0 / sr);              // the walls are darker than the speaker
    }

    double sr = 0;
    int model = 0;
    double pos = 0.3, dist = 3, roomMix = 0.15, outGain = 1;
    frost::Biquad f[9];
    std::vector<float> room;
    size_t w = 0, tap[3] = {1, 1, 1};
    double tapGain[3] = {0, 0, 0}, lp = 0, lpK = 0.3;
};

}  // namespace cabinet
