// FROST SYNTH BASS's engine. Header-only, no SDK: the Audio Unit and the tools include it. WHICH sound is a row of
// sounds.hpp. One voice, as the synth basses of the 1970s were: one note at a time, the last key pressed wins.
//   keys -> the PITCH (it can slide from the last note to the new one: Glide)
//        -> TWO OSCILLATORS: the note's own (sawtooth and/or pulse) and one an octave under it, a few cents apart
//        -> a FOUR-POLE RESONANT LOW-PASS that every new note sweeps from START up to OPEN and that then falls back to REST
//           (and, on a sound that asks for it, a high-pass that travels with it: together a band that sweeps)
//        -> the note's loudness (on, held, let go) -> the low end rolled away as the record's is (Weight gives it
//           back, through the suite's one biquad) -> drive -> volume
// "Circuits are guides" (FrostSuite SUITE.md): the filter is four one-pole stages with the feedback solved in closed
// form each sample (the suite's kit/ladder.hpp); nothing iterates. process(), noteOn() and noteOff() never allocate or lock.
#pragma once
#include "sounds.hpp"
#include "../../FrostSuite/kit/biquad.hpp"   // frost::Biquad, the suite's one biquad (SUITE.md rule 6)
#include "../../FrostSuite/kit/ladder.hpp"   // frost::Ladder and frost::softDrive, the suite's one ladder filter and its drive
#include "../../FrostSuite/kit/saw.hpp"      // frost::saw and frost::sawJump, the suite's one sawtooth
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fsyn {

constexpr double kTau = 6.283185307179586;
constexpr int kLowKey = 12, kHighKey = 84;   // C0 ... C6

struct Knobs {
    float volumeDb = 0;   // -36..+12
    float glide = 0;      // seconds of slide added to the sound's own, 0..1
    float cutoff = 0;     // octaves either side of where the filter rests, -2..+2
    float peak = 1;       // 0 no resonance, 1 the sound's own, 2 just short of whistling
    float sweep = 1;      // 0..3 x how far a new note throws the filter open (0 = it never moves)
    float fall = 0;       // octaves of time either side of how long it takes to fall back, -2..+2 (+1 = twice as long)
    float under = 0;      // dB added to the oscillator an octave under, -24..+12
    float apart = 0;      // cents added between the two oscillators, 0..40
    float drive = 1;      // 0..2 x the sound's own
    float weight = 0;     // 0 the low end as thin as the record's ... 1 all of it
    float release = 0;    // octaves of time either side of the sound's own let-go, -2..+4
    float tune = 0;       // cents, -100..+100 (the record sits 31 cents above concert pitch)
};

// the sawtooth is the suite's one (kit/saw.hpp: its jump rounded over one sample either side, polyBLEP); a pulse is two
// of those rounded jumps, one at the start of the cycle and one at `width`
inline float sawAt(float p, float dp) { return frost::saw(p, dp); }
inline float pulseAt(float p, float dp, float width) {
    float q = p + 1 - width; if (q >= 1) q -= 1;
    return (p < width ? 1.0f : -1.0f) + frost::sawJump(p, dp) - frost::sawJump(q, dp) - (2 * width - 1);
}

class Engine {
public:
    Knobs knobs;
    float keyLevel[128] = {};
    float cutoffNow = 0;    // where the filter stands, Hz
    float pitchNow = -1;    // the key the pitch is on right now, with fractions while it slides (-1: nothing played yet)

    void prepare(double sampleRate, int index = 0) { sr = sampleRate; cur = std::min(kNumSounds - 1, std::max(0, index)); reset(); }
    void setSound(int index) { index = std::min(kNumSounds - 1, std::max(0, index)); if (index != cur) { cur = index; reset(); } }
    int sound() const { return cur; }
    const Sound &row() const { return trial ? *trial : kSounds[cur]; }
    void tryRow(const Sound *s) { trial = s; }   // tools only: a row that is not in the list yet (the fit)
    // everything a note, an oscillator or the filter remembers is cleared: after it the engine plays as a fresh one
    void reset() {
        held = 0; gate = false; pitch = target = -1; pitchNow = -1; phaseOwn = 0; phaseUnder = 0.25f;
#ifndef SB_STALE_RESET_CONTROL   // (the reset check's failing control leaves the filter as the last note left it)
        ladder.reset();
#endif
        contour = 0; fresh = true; rising = false; thrown = 1; loud = 0; ease = 0; sagNow = 0; hard = 1; dc = 0; hzOwn = 0; count = 0;
        thin[0].reset(); thin[1].reset(); thinAt = -1; cutoffNow = 0; band[0].reset(); band[1].reset(); dip.reset(); dipAt = -1; sinkNow = 0; slideTimes = 1;
        wheel = 0; wheelNow = 0;
        for (float &k : keyLevel) k = 0;
    }
    static double keyHz(double key) { return 440.0 * std::pow(2.0, (key - 69) / 12.0); }

    void noteOn(int key, int vel) {
        if (key < kLowKey || key > kHighKey) return;
        if (vel <= 0) { noteOff(key); return; }
        const Sound &s = row();
        const bool overAnother = held > 0;
        drop(key); if (held == kStack) { for (int i = 1; i < kStack; i++) stack[i - 1] = stack[i]; held--; }
        stack[held++] = key;
        target = key; if (pitch < 0) pitch = key;   // the very first note has nowhere to slide from
#ifndef SB_ALWAYS_SLIDE_CONTROL   // (the joined-up-slide check's failing control: every note slides, as before the field)
        if (s.glideHeld >= 0.5f && !overAnother) pitch = key;   // a sound that slides only between joined-up notes: after a gap it starts on its pitch
#endif
        // a joined-up note's velocity sets how fast it slides there (a sound with glideTouch; 1 = the row's own speed)
        slideTimes = overAnother ? (float)std::pow(2.0, s.glideTouch * (std::min(127, vel) - 96) / 32.0) : 1.0f;
        if (!overAnother || s.fresh >= 0.5f) {
            sinkNow = 0;   // and a held note's slow sink starts over
            // a new strike: the filter is thrown open, harder for a harder key, and the note's sag starts over
            const float v = std::min(1.0f, vel / 127.0f);
            thrown = 1 - s.touch * (1 - v); hard = std::pow(10.0f, -9.0f * s.touch * (1 - v) / 20);
            rising = true; sagNow = 0;
        }
        gate = true;
    }
    void noteOff(int key) {
        drop(key);
        if (held > 0) target = stack[held - 1];   // back to the key still held, without a new strike
        else gate = false;
    }
    // the pitch wheel: -1 (full down) ... 0 ... +1 (full up); the sound's own bendKeys says how far that is
    void bend(float amount) { wheel = std::min(1.0f, std::max(-1.0f, amount)); }
    void allOff() { held = 0; gate = false; loud = 0; ease = 0; for (float &k : keyLevel) k = 0; }
    bool sounding() const { return gate || loud > 1e-4f; }

    void process(float *L, float *R, int n) {
        const Sound &s = row();
        for (float &k : keyLevel) k = 0;
        const float vol = (float)std::pow(10.0, (knobs.volumeDb + s.trimDb) / 20.0);
        // the slide: the pitch closes on the new key, 95% of the way in the glide time
        const double glideS = 0.001 * s.glideMs + std::min(1.0f, std::max(0.0f, knobs.glide));
        const double slide = glideS > 0.0005 ? 1 - std::exp(-3.0 / (glideS * sr)) : 1;
        // (a sound with a steady slide: so many keys every eighth sample; the Glide knob adds its seconds to an octave's time)
        const double steady = s.glideRate > 0 ? 12.0 / (12.0 / s.glideRate + std::min(1.0f, std::max(0.0f, knobs.glide))) * 8 / sr : 0;
        const double wheelK = 1 - std::exp(-8.0 / (sr * 0.005));
        const double sinkK = 1 - std::exp(-8.0 / (sr * 0.001 * std::max(10.0f, s.sinkMs)));
        const double tune = std::pow(2.0, std::min(100.0f, std::max(-100.0f, knobs.tune)) / 1200.0);
        // (the lower oscillator sits FLAT of a true octave under: on the record the upper one reads sharp of it)
        const double apart = std::pow(2.0, -(s.apartCents + std::min(40.0f, std::max(0.0f, knobs.apart))) / 1200.0);
        const float underGain = std::pow(10.0f, (s.underDb + std::min(12.0f, std::max(-24.0f, knobs.under))) / 20);
        // the filter's two places, on this sound and these knobs
        const double rest = restOf(s, knobs.cutoff), open = openOf(s, knobs.cutoff, knobs.sweep), start = startOf(s, knobs.cutoff, knobs.sweep);
        // (the filter's place is kept in octaves over REST: START is at or under 0, OPEN over it)
        const double startAt = std::log2(start / rest), openAt = std::log2(open / rest);
        const double k4 = 4.0 * peakOf(s, knobs.peak);                       // the ladder's feedback: 4 is where it whistles
        const double makeUp = 1 + (1 - std::min(1.0f, std::max(0.0f, s.bassLoss))) * k4;
        const double up = (openAt - startAt) / (sr * 0.001 * std::max(0.2f, s.riseMs));   // a straight climb, octaves a sample: on the record the top end is still arriving 150 ms into a note
        const double down = std::exp(-1.0 / (sr * 0.001 * s.fallMs * timesOf(knobs.fall, -2, 2)));
        const float onK = 1 - (float)std::exp(-1.0 / (sr * 0.001 * std::max(0.2f, s.onMs)));
#ifndef SB_SNAP_CONTROL
        const float offK = 1 - (float)std::exp(-1.0 / (sr * 0.001 * s.offMs * timesOf(knobs.release, -2, 4)));
#else   // the click check's failing control: a let-go note is cut off in one sample
        const float offK = 1;
#endif
#ifndef SB_SNAP_CONTROL
        const float easeK = 1 - (float)std::exp(-1.0 / (sr * 0.002));
#else
        const float easeK = 1;
#endif
        const float sagTo = 1 - std::pow(10.0f, -std::max(0.0f, s.sag) / 20), sagK = 1 - (float)std::exp(-1.0 / (sr * 0.001 * std::max(1.0f, s.sagMs)));
        // Drive: up to 100% the sound's own gentle push; past it the push grows six times over, so the top half of
        // the knob is heard (it used to add 0.5 dB and nothing else, which a review measured)
        const float driveKnob = std::min(2.0f, std::max(0.0f, knobs.drive));
        const float push = (1 + 4 * s.drive * std::min(1.0f, driveKnob)) * (1 + 5 * std::max(0.0f, driveKnob - 1));
        const float dcK = 1 - (float)std::exp(-kTau * 12 / sr);
        // the record's thin low end, and how much of it Weight gives back
        // (at 100% it stops at 28 Hz, not lower: under that a low key's lower oscillator is a rumble nobody hears,
        // 38% of the level on the riff's low D, which a review measured)
        // (a row whose own cut is already under 56 Hz, PANIC!!!'s 15.9, gets a floor of half its cut, or Weight would do nothing)
        const double floorHz = std::min(28.0, 0.5 * s.thinHz), thinHz = floorHz + (s.thinHz - floorHz) * (1 - std::min(1.0f, std::max(0.0f, knobs.weight)));
        // (four poles, as the record's low end falls: two of the suite's biquads with a Butterworth's two Qs)
        if (thinHz != thinAt) { thin[0].highpass(thinHz, 0.5412, sr); thin[1].highpass(thinHz, 1.3066, sr); thinAt = thinHz; }
        if (s.dipHz > 0 && s.dipHz + s.dipDb * 1e-3 + s.dipQ * 1e-6 != dipAt) { dip.peak(s.dipHz, s.dipQ, s.dipDb, sr); dipAt = s.dipHz + s.dipDb * 1e-3 + s.dipQ * 1e-6; }
        if (fresh) { contour = startAt; fresh = false; }   // a fresh or reset engine waits at START
        float most = 0;
        for (int i = 0; i < n; i++) {
            if ((count++ & 7) == 0) {   // the slow things, every eighth sample
                if (pitch >= 0) {
                    if (steady > 0) { const double v = steady * slideTimes; pitch += std::min(v, std::max(-v, target - pitch)); }   // a slide at a steady speed
                    else pitch += (target - pitch) * (1 - std::pow(1 - slide, 8.0));
                }
                wheelNow += (wheel * s.bendKeys - wheelNow) * wheelK;                             // the pitch wheel, eased over 5 ms
                hzOwn = pitch >= 0 ? keyHz(pitch + wheelNow) * tune : 0;
                // where the filter stands: between rest and open by the contour, and following the keyboard
                const double follow = pitch >= 0 ? std::pow(2.0, s.follow * (pitch - kTrackKey) / 12.0) : 1;
#ifndef SB_NO_SINK_CONTROL   // (the sink check's failing control: the filter never sinks under rest)
                if (s.sinkOct > 0 && gate) sinkNow += (-s.sinkOct - sinkNow) * sinkK;          // a held note's slow sink under REST
#endif
                const double hz = std::min(0.45 * sr, rest * std::pow(2.0, contour + sinkNow) * follow);
                cutoffNow = (float)hz; ladder.place(hz, sr);
                if (s.bandLow > 0) {   // the high-pass that travels with it (two of the suite's biquads, a Butterworth's two Qs)
                    const double low = std::max(10.0, hz * s.bandLow);
                    band[0].highpass(low, 0.5412, sr); band[1].highpass(low, 1.3066, sr);
                }
            }
            // the filter's own motion: a straight climb from where it stands to OPEN (riseMs from START), then back to REST (fallMs)
            if (rising) { const double top = openAt * thrown; contour += up; if (contour >= top) { contour = top; rising = false; } }
            else if (gate) contour *= down;                                   // held: back to REST
            else contour = startAt + (contour - startAt) * down;              // let go: on down to START, where the next note begins
            // ---- the two oscillators
            const float dOwn = (float)(hzOwn / sr), dUnder = (float)(0.5 * hzOwn * apart / sr);
            phaseOwn += dOwn; if (phaseOwn >= 1) phaseOwn -= 1;
            phaseUnder += dUnder; if (phaseUnder >= 1) phaseUnder -= 1;
            float x = 0;
            if (s.saw > 0) x += s.saw * sawAt(phaseOwn, dOwn);
            if (s.pulse > 0) x += s.pulse * pulseAt(phaseOwn, dOwn, s.width);
            if (underGain > 0.002f) x += underGain * ((1 - s.underSquare) * sawAt(phaseUnder, dUnder) + s.underSquare * 0.6f * pulseAt(phaseUnder, dUnder, 0.5f));
            // ---- the four-pole ladder (the suite's own, kit/ladder.hpp): fed a little under full level, with as much of
            // the low end made up as the sound keeps, and a soft ceiling so a high Peak sings and does not run away
            double y = ladder.run(0.35 * x * makeUp, k4, 0.15);
#ifndef SB_NO_BAND_CONTROL   // (the high-pass check's failing control: the travelling high-pass is never applied)
            if (s.bandLow > 0) y = band[1].run(band[0].run(y));
#endif
            // ---- the note's loudness: on, a slow sag while held, off
            // (the key's on/off is rounded over 2 ms first: a note let go straight into its fall has a corner in it,
            // which read as a tick above 6 kHz, 26 dB over the held note's own top end)
            ease += ((gate ? 1.0f : 0.0f) - ease) * easeK;
            loud += (ease - loud) * (gate ? onK : offK);
            if (gate) sagNow += (sagTo - sagNow) * sagK;
            float out = (float)y * loud * (1 - sagNow) * hard;
            out = (float)thin[1].run(thin[0].run(out));
            out = frost::softDrive(out, push);
            if (s.dipHz > 0 && s.dipDb != 0) out = (float)dip.run(out);   // PANIC!!!'s fixed middle cut (0 = skipped)
            dc +=(out - dc) * dcK; out -= dc;
            most = std::max(most, std::fabs(out));
            L[i] = out * vol; if (R) R[i] = out * vol;
        }
        if (!gate && loud < 1e-5f) { loud = 0; ease = 0; contour = startAt; }
        pitchNow = (float)(pitch >= 0 ? pitch + wheelNow : pitch);
        if (sounding() && target >= 0 && target < 128) keyLevel[(int)target] = std::min(1.0f, 0.15f + most * 3);
    }

private:
    enum { kStack = 16 };
    void drop(int key) { int w = 0; for (int i = 0; i < held; i++) if (stack[i] != key) stack[w++] = stack[i]; held = w; }

    double sr = 48000; int cur = 0; const Sound *trial = nullptr;
    int stack[kStack] = {}, held = 0; bool gate = false, rising = false, fresh = true;
    double pitch = -1, target = -1, hzOwn = 0, contour = 0, thinAt = -1; frost::Ladder ladder;
    float phaseOwn = 0, phaseUnder = 0.25f, thrown = 1, hard = 1, loud = 0, ease = 0, sagNow = 0, dc = 0; unsigned count = 0;
    frost::Biquad thin[2], band[2], dip; double dipAt = -1;
    double sinkNow = 0; float slideTimes = 1;   // the held note's sink under rest (octaves), and its slide's speed against the row's
    float wheel = 0; double wheelNow = 0;
};

}  // namespace fsyn
