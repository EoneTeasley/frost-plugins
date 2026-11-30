#pragma once
// FROST PEDAL -- the one doorway between the pedal program and the rig.
//
// The rig is Frost Cab's own engine, included from its own folder (FrostSuite/SUITE.md: one owner per piece, never a
// copy). Everything the page shows -- every name, knob, unit, choice and preset -- is read from that engine's table.
//
// Two engines live here:
//   shadow  the control side's copy. Never makes sound. It holds what every knob is set to, and it is what the page
//           reads. Loading a preset is the engine's own load() run on it.
//   live    the one the audio thread runs. It only ever hears about a knob through the queue, so the audio thread
//           never waits on the web server.
// Piece 2 (versions) swaps the build behind this doorway; nothing outside this file names frostcab::Engine.
#include "../../FrostCab/src/frostcab.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace frostpedal {

struct Change { unsigned id; float value; };
inline constexpr unsigned kResetId = 0xFFFFFFFFu;   // "clear every piece's state" travelling the same queue

// One writer (the control side), one reader (the audio thread). No locks, no allocation.
class ChangeQueue {
public:
    bool push(Change c) {
        unsigned h = head.load(std::memory_order_relaxed), n = (h + 1) % kSize;
        if (n == tail.load(std::memory_order_acquire)) return false;
        buf[h] = c; head.store(n, std::memory_order_release); return true;
    }
    bool pop(Change &c) {
        unsigned t = tail.load(std::memory_order_relaxed);
        if (t == head.load(std::memory_order_acquire)) return false;
        c = buf[t]; tail.store((t + 1) % kSize, std::memory_order_release); return true;
    }
private:
    static constexpr unsigned kSize = 8192;
    Change buf[kSize];
    std::atomic<unsigned> head{0}, tail{0};
};

using ParamDesc = frostcab::ParamDesc;
using Preset = frostcab::Preset;

class Rig {
public:
    // ------------------------------------------------------------ set-up (before any audio runs)
    void prepare(double sampleRate, int maxBlock) {
        sr = sampleRate; block = std::max(1, maxBlock);
        live.prepare(sr, block);
        for (auto &d : shadow.table()) live.set(d.id, shadow.get(d.id));
        L.assign((size_t)block, 0.f); R.assign((size_t)block, 0.f);
        fadeStep = (float)(1.0 / (0.005 * sr));   // on <-> straight through crosses over in 5 ms
        mix = bypass.load() ? 1.f : 0.f;
    }
    // queued(true): knob changes travel the queue and the audio thread applies them (a running pedal, and the checks).
    // queued(false): nothing is running the audio side, so a change is applied on the spot.
    void setQueued(bool q) { queued = q; }
    double sampleRate() const { return sr; }
    int blockSize() const { return block; }

    // ------------------------------------------------------------ the control side (one thread at a time)
    const std::vector<ParamDesc> &table() const { return shadow.table(); }
    static const std::vector<Preset> &presets() { return frostcab::presets(); }
    float get(unsigned id) const { return shadow.get(id); }
    void set(unsigned id, float v) {
        float before = shadow.get(id);
        shadow.set(id, v);
        float now = shadow.get(id);
        if (now != before) send({id, now});
    }
    // the engine's own preset load, run on the shadow; only the knobs that moved are sent on
    int load(const Preset &p) {
        std::vector<float> before = snapshot();
        int missed = shadow.load(p);
        sendMoved(before);
        return missed;
    }
    // every knob back to its default and every pedal off (the start of loading a saved sound)
    void defaults() {
        std::vector<float> before = snapshot();
        for (auto &d : shadow.table()) shadow.set(d.id, d.p.def);
        sendMoved(before);
    }
    int find(const char *code, const char *knob) const { return shadow.find(code, knob); }
    void clearState() { send({kResetId, 0.f}); }

    void setBypass(bool on) { bypass.store(on, std::memory_order_relaxed); }
    bool bypassed() const { return bypass.load(std::memory_order_relaxed); }
    void setMasterDb(float db) {
        masterDb = std::clamp(db, -60.f, 6.f);
        master.store((float)std::pow(10.0, masterDb / 20.0), std::memory_order_relaxed);
    }
    float masterDbValue() const { return masterDb; }

    // the piece a table row belongs to, by its own code ("rig" for the rig's own knobs)
    static const char *ownerCode(const ParamDesc &d) {
        if (d.owner < 0) return "rig";
        if (d.owner < frostcab::kBoardCount) return frostcab::kBoard[d.owner].info.subtype;
        if (d.owner < 200) return frostcab::kAmps[d.owner - 100].info.subtype;
        return frostcab::kRotary.info.subtype;
    }

    // counters a muted run can be judged by
    unsigned long long blocksDone() const { return blocks.load(std::memory_order_relaxed); }
    float inPeak() const { return peakIn.load(std::memory_order_relaxed); }
    float outPeak() const { return peakOut.load(std::memory_order_relaxed); }

    // ------------------------------------------------------------ the audio side
    // in: n mono samples of guitar. outL/outR: the rig, or the guitar untouched when straight through. n <= maxBlock.
    void process(const float *in, float *outL, float *outR, int n) {
        Change c;
        while (q.pop(c)) { if (c.id == kResetId) live.reset(); else live.set(c.id, c.value); }
        std::memcpy(L.data(), in, sizeof(float) * (size_t)n);
        live.process(L.data(), R.data(), n);
        const float g = master.load(std::memory_order_relaxed);
        const float target = bypass.load(std::memory_order_relaxed) ? 1.f : 0.f;
        float pin = 0.f, pout = 0.f;
        for (int i = 0; i < n; i++) {
            if (mix < target) mix = std::min(target, mix + fadeStep);
            else if (mix > target) mix = std::max(target, mix - fadeStep);
            const float d = in[i];
            float l, r;
            if (mix <= 0.f) { l = L[i] * g; r = R[i] * g; }
            else if (mix >= 1.f) { l = d; r = d; }
            else { l = L[i] * g * (1.f - mix) + d * mix; r = R[i] * g * (1.f - mix) + d * mix; }
            outL[i] = l; outR[i] = r;
            pin = std::max(pin, std::fabs(d)); pout = std::max(pout, std::max(std::fabs(l), std::fabs(r)));
        }
        // meters fall back slowly so a page that looks twice a second still sees a note
        peakIn.store(std::max(pin, peakIn.load(std::memory_order_relaxed) * 0.97f), std::memory_order_relaxed);
        peakOut.store(std::max(pout, peakOut.load(std::memory_order_relaxed) * 0.97f), std::memory_order_relaxed);
        blocks.fetch_add(1, std::memory_order_relaxed);
    }

private:
    std::vector<float> snapshot() const {
        std::vector<float> v; v.reserve(shadow.table().size());
        for (auto &d : shadow.table()) v.push_back(shadow.get(d.id));
        return v;
    }
    void sendMoved(const std::vector<float> &before) {
        const auto &t = shadow.table();
        for (size_t i = 0; i < t.size(); i++) { float now = shadow.get(t[i].id); if (now != before[i]) send({t[i].id, now}); }
    }
    void send(Change c) {
        if (!queued) { if (c.id == kResetId) live.reset(); else live.set(c.id, c.value); return; }
        while (!q.push(c)) { /* full only if the audio thread stalled; wait for it */ }
    }

    frostcab::Engine shadow, live;
    ChangeQueue q;
    std::vector<float> L, R;
    double sr = 48000;
    int block = 64;
    bool queued = false;
    float fadeStep = 0.004f, mix = 0.f, masterDb = 0.f;
    std::atomic<float> master{1.f}, peakIn{0.f}, peakOut{0.f};
    std::atomic<bool> bypass{false};
    std::atomic<unsigned long long> blocks{0};
};

}  // namespace frostpedal
