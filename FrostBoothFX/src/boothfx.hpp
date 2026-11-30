// The DJ booth's three effects as plugin engines: FROST REVERB, FROST CHORUS and FROST DELAY (the echo), taken from
// ClaudeVoice/booth/deck.js THE PLUGINS (makeStrip, applyFx, buildRoom, echoTimes) and its windows' table
// (booth/plugins.js PLUGS). Every knob is the booth's own 0..1 value with the booth's own mapping, so a setting read
// off the booth means the same here. What the booth's mixer knob did (the send) is WET here, scaled as the booth
// scales it (reverb x1.1 into the room, echo x0.8 into the delays, chorus x0.85 out of the voices); DRY is the
// track itself, which the booth always kept at full.
// One change from the booth: its rooms were made from Math.random noise, a new room every time; here the noise is
// seeded, so the same knobs always make the same room (a saved project sounds the same when it is opened).
#pragma once
#include "webaudio.hpp"
#include "conv.hpp"
#include <memory>
#include <atomic>
#include <cstdint>

namespace boothfx {

// ---------------------------------------------------------------- REVERB (like Fruity Reverb 2)
struct ReverbKnobs { double pre = 0.04, size = 0.5, diff = 1, decay = 0.5396, damp = 1, locut = 0, hicut = 1, er = 0.3, sep = 1; };

inline bool sameRoom(const ReverbKnobs &a, const ReverbKnobs &b) {
    return a.size == b.size && a.diff == b.diff && a.decay == b.decay && a.damp == b.damp && a.er == b.er && a.sep == b.sep;
}

// booth deck.js buildRoom: noise dying away by 60 dB over DECAY, swelling in over ROOM SIZE, sparse at low DIFFUSION,
// its highs dying faster with HIGH DAMP, EARLY reflections spaced by ROOM SIZE, its two sides apart by SEP. Then the
// level the browser's ConvolverNode gives it (normalize = true, Chromium's reverb.cc: 1 / RMS, -58 dB, x 44100/rate).
inline std::unique_ptr<Convolver> buildRoom(double sr, const ReverbKnobs &r) {
    double decay = 0.2 * std::pow(100.0, r.decay);
    size_t n = (size_t)std::llround(sr * std::min(12.0, decay * 1.25 + 0.05));
    std::vector<float> L(n), R(n);
    double p = 0.004 + 0.996 * r.diff * r.diff, amp = 1 / std::sqrt(p);
    long build = std::max(1L, (long)std::llround(sr * (0.004 + r.size * 0.07)));
    double fall = std::exp(-6.9078 / (decay * sr)), e = 1, sep = r.sep, damp = r.damp < 0.995 ? wa::expo(1000, 20000, r.damp) : 0;
    double yl = 0, yr = 0, k = 0, kStep = damp ? std::pow(damp / 20000, 1 / (decay * sr)) : 1, fc = 20000, w = -2 * wa::kPi / sr;
    uint64_t s = 0x9E3779B97F4A7C15ull;
    auto rnd = [&s]() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (double)(s >> 11) * (1.0 / 9007199254740992.0); };
    for (size_t i = 0; i < n; i++) {
        double a = rnd() < p ? (rnd() * 2 - 1) * amp : 0, q = rnd() < p ? (rnd() * 2 - 1) * amp : 0;
        double l = a, rr = (1 - sep) * a + sep * q;
        if (damp) { if ((i & 63) == 0) k = std::exp(w * std::max(damp, fc)); fc *= kStep; yl = (1 - k) * l + k * yl; yr = (1 - k) * rr + k * yr; l = yl; rr = yr; }
        double g = e * ((long)i < build ? (double)i / build : 1); e *= fall;
        L[i] = (float)(l * g); R[i] = (float)(rr * g);
    }
    if (r.er > 0.005) {                                     // EARLY: eight reflections off the walls
        double gap = 0.004 + r.size * 0.05, lvl = r.er * 0.35 * std::sqrt(decay * sr / 13.8);
        const double T[8] = {0.4, 0.7, 1, 1.3, 1.7, 2.1, 2.6, 3.2};
        for (int j = 0; j < 8; j++) {
            size_t at = (size_t)std::llround(T[j] * gap * sr); if (at >= n) break;
            double v = lvl * std::pow(0.82, j) * (j % 2 ? -1 : 1), side = j % 2 ? sep : -sep;
            L[at] += (float)(v * (1 - std::max(0.0, side) * 0.7)); R[at] += (float)(v * (1 + std::min(0.0, side) * 0.7));
        }
    }
    double pw = 0;
    for (size_t i = 0; i < n; i++) pw += (double)L[i] * L[i] + (double)R[i] * R[i];
    pw = std::sqrt(pw / (2.0 * n));
    if (!std::isfinite(pw) || pw < 0.000125) pw = 0.000125;
    double scale = 1 / pw * std::pow(10.0, -58.0 / 20.0) * 44100.0 / sr;
    for (size_t i = 0; i < n; i++) { L[i] = (float)(L[i] * scale); R[i] = (float)(R[i] * scale); }
    return std::make_unique<Convolver>(L.data(), R.data(), n);
}

// The room is rebuilt on a helper thread (the plugin's) when its knobs settle; the audio thread is handed the new one
// and crossfades to it over ~0.1 s as the booth did (setTargetAtTime 0.04), then hands the old one back to be freed.
class Reverb {
public:
    void setup(double rate, size_t maxFrames) {
        sr = rate; pre.setup(sr, 1.0); mono.assign(maxFrames, 0.0f); wl.assign(maxFrames, 0.0f); wr.assign(maxFrames, 0.0f);
        for (auto *g : {&preT, &loF, &hiF}) g->setup(sr, 0.03);
        gNew.setup(sr, 0.04); gOld.setup(sr, 0.04);
        set(k, true); clear();
    }
    void set(const ReverbKnobs &kn, bool now = false) {
        k = kn;
        preT.target = k.pre * 0.3;
        loF.target = k.locut <= 0.005 ? 10 : wa::expo(20, 1000, k.locut);
        hiF.target = k.hicut >= 0.995 ? 22000 : wa::expo(1000, 20000, k.hicut);
        if (now) { preT.jump(preT.target); loF.jump(loF.target); hiF.jump(hiF.target); filters(); }
    }
    // audio thread: a finished room from the helper thread (only once the last fade is over: canTake)
    bool canTake() const { return old == nullptr; }
    void take(Convolver *c) {
        old = cur; cur = c; c->clear();
        if (old) { gNew.jump(0); gNew.target = 1; gOld.jump(gCur()); gOld.target = 0; oldLeft = (long)(0.5 * sr); }
        else { gNew.jump(1); gNew.target = 1; }
    }
    // in: the send (already scaled by wet x 1.1), one channel, the browser's speakers down-mix of the track
    void process(const float *in, float *outL, float *outR, size_t n) {
        for (size_t i = 0; i < n; i++) {
            pre.write(in[i]);
            mono[i] = pre.readAfterWrite(preT.next() * sr);
        }
        std::fill(wl.begin(), wl.begin() + n, 0.0f); std::fill(wr.begin(), wr.begin() + n, 0.0f);
        double g0 = gNew.v; gNew.stepN((int)n);
        if (cur) cur->process(mono.data(), wl.data(), wr.data(), n, (float)(0.5 * (g0 + gNew.v)));
        if (old) {
            double o0 = gOld.v; gOld.stepN((int)n);
            old->process(mono.data(), wl.data(), wr.data(), n, (float)(0.5 * (o0 + gOld.v)));
            oldLeft -= (long)n;
            if (oldLeft <= 0 && !retired.load()) { retired.store(old); old = nullptr; }
        }
        for (size_t i = 0; i < n; i++) {
            if ((cnt++ & 15) == 0) { loF.stepN(16); hiF.stepN(16); filters(); }
            outL[i] = (float)hi[0].runRawOut(lo[0].runRawOut(wl[i])); outR[i] = (float)hi[1].runRawOut(lo[1].runRawOut(wr[i]));
        }
    }
    void clear() {
        pre.clear(); for (int c = 0; c < 2; c++) { lo[c].reset(); hi[c].reset(); }
        if (cur) cur->clear();
        if (old && !retired.load()) { retired.store(old); old = nullptr; }
    }
    Convolver *takeRetired() { return retired.exchange(nullptr); }        // the helper thread frees these
    Convolver *current() const { return cur; }
    void dropAll() { delete cur; delete old; delete retired.exchange(nullptr); cur = old = nullptr; }
    ReverbKnobs k;

private:
    double gCur() const { return gNew.v; }
    void filters() {
        for (int c = 0; c < 2; c++) { lo[c].webHighpass(loF.v, 1.0, sr); hi[c].webLowpass(hiF.v, 1.0, sr); }
    }
    double sr = 48000; unsigned cnt = 0; long oldLeft = 0;
    wa::Delay pre; wa::Glide preT, loF, hiF, gNew, gOld; frost::BiquadDF1 lo[2], hi[2];
    Convolver *cur = nullptr, *old = nullptr;
    std::atomic<Convolver *> retired{nullptr};
    std::vector<float> mono, wl, wr;
};

// ---------------------------------------------------------------- CHORUS (like Fruity Chorus)
struct ChorusKnobs { double delay = 0.448, depth = 0.35, stereo = 0.7, lfo1 = 0.6006, lfo2 = 0.6751, lfo3 = 0.5284, wave = 0, xtype = 1, cross = 0; };

// three short delays, each swayed by its own LFO, spread across the sides; the CROSS filter picks which part of the
// song is doubled. Output is the voices only (x 0.7 each), as the booth's chorus send was.
class Chorus {
public:
    void setup(double rate) {
        sr = rate;
        for (auto &v : V) { v.dl[0].setup(sr, 0.1); v.dl[1].setup(sr, 0.1); v.base.setup(sr, 0.03); v.depth.setup(sr, 0.03); v.freq.setup(sr, 0.03); v.pan.setup(sr, 0.03); }
        xf.setup(sr, 0.03);
        set(k, true); clear();
    }
    void set(const ChorusKnobs &kn, bool now = false) {
        k = kn;
        double base = (1 + 29 * k.delay) / 1000, depth = 10 * k.depth / 1000, lfo[3] = {k.lfo1, k.lfo2, k.lfo3};
        const double mul[3] = {1, 1.5, 1.25}, side[3] = {-1, 1, 0};
        tri = k.wave >= 0.5;
        for (int i = 0; i < 3; i++) {
            V[i].base.target = std::max(mul[i] * base, depth + 0.0008); V[i].depth.target = depth;
            V[i].freq.target = wa::expo(0.02, 5, lfo[i]); V[i].pan.target = side[i] * k.stereo;
            if (now) { V[i].base.jump(V[i].base.target); V[i].depth.jump(depth); V[i].freq.jump(V[i].freq.target); V[i].pan.jump(V[i].pan.target); }
        }
        bool hp = k.xtype >= 0.5;
        if (hp != high) { high = hp; for (auto &f : x) f.reset(); }
        xf.target = wa::expo(20, 20000, k.cross);
        if (now) xf.jump(xf.target);
        filters();
    }
    void process(const float *inL, const float *inR, float *outL, float *outR, size_t n) {
        for (size_t i = 0; i < n; i++) {
            if ((cnt++ & 15) == 0) { xf.stepN(16); filters(); }
            double l = x[0].runRawOut(inL[i]), r = x[1].runRawOut(inR[i]), oL = 0, oR = 0;
            for (auto &v : V) {
                double b = v.base.next(), d = v.depth.next(), f = v.freq.next(), p = v.pan.next();
                double o = tri ? (v.ph < 0.25 ? 4 * v.ph : v.ph < 0.75 ? 2 - 4 * v.ph : 4 * v.ph - 4) : std::sin(2 * wa::kPi * v.ph);
                v.ph += f / sr; if (v.ph >= 1) v.ph -= 1;
                double fr = std::max(0.0, b + d * o) * sr;
                v.dl[0].write((float)l); v.dl[1].write((float)r);
                double yl = 0.7 * v.dl[0].readAfterWrite(fr), yr = 0.7 * v.dl[1].readAfterWrite(fr), pl, pr;
                wa::pan(p, yl, yr, pl, pr); oL += pl; oR += pr;
            }
            outL[i] = (float)oL; outR[i] = (float)oR;
        }
    }
    void clear() { for (auto &v : V) { v.dl[0].clear(); v.dl[1].clear(); v.ph = 0; } for (auto &f : x) f.reset(); }
    ChorusKnobs k;

private:
    void filters() { for (auto &f : x) { if (high) f.webHighpass(xf.v, 1.0, sr); else f.webLowpass(xf.v, 1.0, sr); } }
    struct Voice { wa::Delay dl[2]; wa::Glide base, depth, freq, pan; double ph = 0; };
    Voice V[3]; frost::BiquadDF1 x[2]; wa::Glide xf;
    double sr = 48000; bool tri = false, high = true; unsigned cnt = 0;
};

// ---------------------------------------------------------------- DELAY / ECHO (like Fruity Delay 2)
struct EchoKnobs { double mode = 0, fb = 0.45, cutoff = 0.6215, time = 2.0 / 15, offset = 0.5; };

// a delay on each side fed back into itself (NORMAL) or across (INVERTED STEREO, PING PONG: the song goes in on the
// left only), through a tone filter with no resonant bump and a soft limiter that only ever takes level away: the
// booth's 2026-11-18 runaway fix (Q -3.01 dB, curve tanh(x), feedback at most 0.92).
class Echo {
public:
    void setup(double rate) {
        sr = rate; dl[0].setup(sr, 4); dl[1].setup(sr, 4);
        for (auto *g : {&iLL, &iRL, &iRR, &fLL, &fRR, &fLR, &fRL, &cut}) g->setup(sr, 0.03);
        tL.setup(sr, 0.08); tR.setup(sr, 0.08);
        set(k, beat, true); clear();
    }
    // beatSeconds: one beat of the song (the host's tempo), held to 0.2..2 s as the booth held it
    void set(const EchoKnobs &kn, double beatSeconds, bool now = false) {
        k = kn; beat = std::clamp(beatSeconds, 0.2, 2.0);
        int m = (int)std::lround(k.mode * 2); double fb = std::min(0.92, k.fb * 0.92);
        iLL.target = m == 2 ? 0.5 : 1; iRL.target = m == 2 ? 0.5 : 0; iRR.target = m == 2 ? 0 : 1;
        fLL.target = fRR.target = m == 0 ? fb : 0; fLR.target = fRL.target = m == 0 ? 0 : fb;
        cut.target = k.cutoff >= 0.995 ? 20000 : wa::expo(200, 20000, k.cutoff);
        int steps = 1 + (int)std::lround(k.time * 15);
        double base = std::clamp(beat * steps / 4, 0.03, 3.6), o = (k.offset - 0.5) * 2;
        tL.target = std::clamp(base * (1 - o * 0.25), 0.01, 3.9); tR.target = std::clamp(base * (1 + o * 0.25), 0.01, 3.9);
        if (now) { for (auto *g : {&iLL, &iRL, &iRR, &fLL, &fRR, &fLR, &fRL, &cut, &tL, &tR}) g->jump(g->target); filters(); }
    }
    // in: the send (already scaled by wet x 0.8)
    void process(const float *inL, const float *inR, float *outL, float *outR, size_t n) {
        for (size_t i = 0; i < n; i++) {
            if ((cnt++ & 15) == 0) { cut.stepN(16); filters(); }
            double yl = dl[0].read(tL.next() * sr), yr = dl[1].read(tR.next() * sr);
            double cl = sh.run(lp[0].runRawOut(yl)), cr = sh.run(lp[1].runRawOut(yr));
            double a = iLL.next(), b = iRL.next(), c = iRR.next(), d = fLL.next(), e = fRR.next(), f = fLR.next(), g = fRL.next();
            // what comes back round, timed as the browser times it: it pulls the left side first (the merger's input 0),
            // and a node met again while it is still being worked out hands over its LAST block. So the left limiter's
            // output is one block late everywhere it feeds back, and so is the right one's into the right delay; only
            // the right side crossing back to the left delay (inverted stereo, ping pong) arrives on time.
            double clLate = qL.push((float)cl), crLate = qR.push((float)cr);
            dl[0].write((float)(a * inL[i] + b * inR[i] + d * clLate + g * cr));
            dl[1].write((float)(c * inR[i] + e * crLate + f * clLate));
            outL[i] = (float)cl; outR[i] = (float)cr;
        }
    }
    void clear() { dl[0].clear(); dl[1].clear(); lp[0].reset(); lp[1].reset(); qL.clear(); qR.clear(); }
    EchoKnobs k; double beat = 0.5;

private:
    void filters() { for (auto &f : lp) f.webLowpass(cut.v, -3.0103, sr); }
    wa::Delay dl[2]; frost::BiquadDF1 lp[2]; wa::Shaper sh; wa::Quantum qL, qR;
    wa::Glide iLL, iRL, iRR, fLL, fRR, fLR, fRL, cut, tL, tR;
    double sr = 48000; unsigned cnt = 0;
};

} // namespace boothfx
