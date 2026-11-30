// FROST TRAP's pattern player (plays a library rhythm in time with the host's song position) and its MIDI writer
// (the same rhythm as a .mid file, for dragging into FL). Header-only, no plugin SDK.
#pragma once
#include "trap_library.h"
#include "trap_kit.hpp"
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>
#include <cmath>

namespace trap {

// A hit's place in beats after SWING (0..1: the off sixteenths pushed late, up to a triplet feel at 1).
inline double eventBeat(const TrapEvent &e, double swing) {
    double tick = e.tick;
    if (swing > 0 && e.tick % 48 == 24) tick += swing * 8.0;
    return tick / kTrapPPQ;
}

// The 808's MIDI note for a lane event: the song's KEY (0 = C .. 11 = B) on the octave from C at MIDI 36. A rhythm taken
// from a record has its 808 line's own note (root): its octave is the C at or below root, and picking the rhythm sets KEY
// to root's (defaultKey), so it plays at the record's pitch and KEY still moves it (2026-11-23: it played in C before).
inline int base808(int pattern) { if (pattern < 0 || pattern >= kTrapNumPatterns) return 36; int r = kTrapPatterns[pattern].root; return r ? r - r % 12 : 36; }
inline int defaultKey(int pattern) { if (pattern < 0 || pattern >= kTrapNumPatterns) return 0; int r = kTrapPatterns[pattern].root; return r ? r % 12 : 0; }
inline int note808(const TrapEvent &e, int key, int base = 36) { return std::max(0, std::min(127, base + key + e.pitch)); }
// The key a drum hit is written on in MIDI: the lane's key, or the tuned hat strip (60..84) for a slid hat.
inline int drumKey(const TrapEvent &e) {
    if (e.lane == kHat && e.pitch != 0) return std::max(60, 84 + e.pitch);
    return kTrapLaneKeys[e.lane];
}

// how long an 808 note is held, in ticks (also what the dragged MIDI writes)
inline uint32_t bassLen(const TrapEvent &e) { return std::max<uint32_t>(6, e.len); }

// One cue of the player: sounds it on the kit. 808 notes go to the Frost 808 engine on the song's KEY.
inline void playCue(Kit &kit, const TrapEvent &e, bool end, int key, int base = 36) {
    if (e.lane == k808) { int note = note808(e, key, base); if (end) kit.bassOff(note); else kit.bassOn(note, e.vel / 127.0); }
    else if (!end) kit.hit(e.lane, e.vel / 127.0, e.lane == kHat ? e.pitch : 0);
}
// at the same sample a note that lets go comes before one that starts (a new hit, not a slide)
template <class C> inline bool cueBefore(const C &a, const C &b) { return a.off != b.off ? a.off < b.off : (a.end && !b.end); }

struct Player {
    int pattern = 0; double swing = 0; int key = 0;
    long hits = 0, bass = 0;                 // counters, for the checks
    // Calls sink(sampleOffset, event, end) for every hit that falls in [b0, b1) beats of the song, at its sample in an
    // n-sample buffer, and (end = true) where each 808 note lets go. NOT in time order: sort with cueBefore.
    template <class Sink> void run(double b0, double b1, int n, Sink &&sink) {
        if (pattern < 0 || pattern >= kTrapNumPatterns || b1 <= b0) return;
        const TrapPattern &p = kTrapPatterns[pattern];
        double L = p.bars * 4.0;
        // a hit sounds on the first sample at or after its time: sample i of this buffer is at beat b0 + i * d
        double d = (b1 - b0) / n;
        long k0 = (long)std::floor((b0 - d) / L), k1 = (long)std::floor((b1 + d) / L);
        auto at = [&](double t) { double x = std::ceil((t - b0) / d - 1e-6); return x >= 0 && x < n ? (int)x : -1; };
        for (long k = k0 - 1; k <= k1; k++)          // from one loop back: a long 808 can let go in the next loop round
            for (int i = 0; i < p.count; i++) {
                const TrapEvent &e = kTrapEvents[p.first + i];
                double t = k * L + eventBeat(e, swing);
                int off = k >= k0 ? at(t) : -1;
                if (off >= 0) { sink(off, e, false); if (e.lane == k808) bass++; else hits++; }
                if (e.lane == k808) { int end = at(t + bassLen(e) / (double)kTrapPPQ); if (end >= 0) sink(end, e, true); }
            }
    }
};

// ---------------------------------------------------------------- a pattern as a Standard MIDI File
// part: 0 = drums only, 1 = 808 only, 2 = both on two tracks. Repeats the pattern `times` times. 96 ticks a beat.
// mask: the instruments to write (bit per lane), all by default. withTempo: false by default -- a tempo in the
// file makes FL change the song's tempo to it on a drop (his Left 4 Dead loop went from 65 to 70 BPM, 2026-11-20).
// The 808 is written on MIDI channel 2 (Frost Trap plays channel-2 notes on its 808), drums on channel 10.
inline std::vector<unsigned char> patternMidi(int pattern, int part, int key, double swing, double bpm, int times = 1, unsigned mask = ~0u, bool withTempo = false) {
    std::vector<unsigned char> f;
    auto put32 = [&](std::vector<unsigned char> &v, uint32_t x) { for (int s = 24; s >= 0; s -= 8) v.push_back((x >> s) & 255); };
    auto vlq = [](std::vector<unsigned char> &v, uint32_t x) { unsigned char b[5]; int n = 0; b[n++] = x & 127; while (x >>= 7) b[n++] = 128 | (x & 127); while (n) v.push_back(b[--n]); };
    const TrapPattern &p = kTrapPatterns[pattern];
    struct N { uint32_t at; int on; int key, vel, ch; };
    auto track = [&](bool drums, bool bass808, bool tempo, const char *name) {
        std::vector<N> ns;
        uint32_t L = p.bars * 4 * kTrapPPQ;
        for (int r = 0; r < times; r++)
            for (int i = 0; i < p.count; i++) {
                const TrapEvent &e = kTrapEvents[p.first + i];
                bool is808 = e.lane == k808; if ((is808 && !bass808) || (!is808 && !drums) || !(mask >> e.lane & 1)) continue;
                uint32_t at = r * L + (uint32_t)std::lround(eventBeat(e, swing) * kTrapPPQ);
                uint32_t len = is808 ? bassLen(e) : 20;
                int k = is808 ? note808(e, key, base808(pattern)) : drumKey(e), ch = is808 ? 1 : 9;
                ns.push_back({at, 1, k, e.vel, ch}); ns.push_back({at + len, 0, k, 0, ch});
            }
        std::stable_sort(ns.begin(), ns.end(), [](const N &a, const N &b) { return a.at != b.at ? a.at < b.at : a.on < b.on; });
        std::vector<unsigned char> t;
        vlq(t, 0); t.push_back(0xFF); t.push_back(0x03); vlq(t, (uint32_t)strlen(name)); for (const char *c = name; *c; c++) t.push_back(*c);
        if (tempo && withTempo) { uint32_t us = (uint32_t)std::lround(60e6 / bpm); vlq(t, 0); t.insert(t.end(), {0xFF, 0x51, 0x03, (unsigned char)(us >> 16), (unsigned char)(us >> 8), (unsigned char)us});
                     vlq(t, 0); t.insert(t.end(), {0xFF, 0x58, 0x04, 4, 2, 24, 8}); }
        uint32_t now = 0;
        for (auto &n : ns) { vlq(t, n.at - now); now = n.at; t.push_back((n.on ? 0x90 : 0x80) | n.ch); t.push_back(n.key); t.push_back(n.on ? n.vel : 64); }
        vlq(t, std::max<uint32_t>(0, times * p.bars * 4 * kTrapPPQ - now)); t.insert(t.end(), {0xFF, 0x2F, 0x00});
        f.insert(f.end(), {'M', 'T', 'r', 'k'}); put32(f, (uint32_t)t.size()); f.insert(f.end(), t.begin(), t.end());
    };
    int ntr = part == 2 ? 2 : 1;
    f.insert(f.end(), {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, (unsigned char)(ntr > 1 ? 1 : 0), 0, (unsigned char)ntr, 0, (unsigned char)kTrapPPQ});
    if (part == 0) track(true, false, true, "Frost Trap Drums");
    else if (part == 1) track(false, true, true, "Frost Trap 808");
    else { track(true, false, true, "Frost Trap Drums"); track(false, true, false, "Frost Trap 808"); }
    return f;
}

// the instruments a rhythm plays, in the window's order (drums, then the 808)
inline std::vector<int> lanesUsed(int pattern) {
    bool on[kTrapNumLanes] = {}; const TrapPattern &p = kTrapPatterns[pattern];
    for (int i = 0; i < p.count; i++) on[kTrapEvents[p.first + i].lane] = true;
    std::vector<int> v; for (int l = 0; l < kTrapNumLanes; l++) if (on[l]) v.push_back(l); return v;
}
// one instrument's notes as written into FL: tick (kTrapPPQ a beat, swing applied), length, key, velocity, MIDI channel
struct LaneNote { uint32_t tick, len; int key, vel, ch; };
inline std::vector<LaneNote> laneNotes(int pattern, int lane, int key, double swing) {
    std::vector<LaneNote> v; const TrapPattern &p = kTrapPatterns[pattern];
    for (int i = 0; i < p.count; i++) { const TrapEvent &e = kTrapEvents[p.first + i]; if (e.lane != lane) continue;
        bool is808 = e.lane == k808;
        v.push_back({(uint32_t)std::lround(eventBeat(e, swing) * kTrapPPQ), is808 ? bassLen(e) : 20u, is808 ? note808(e, key, base808(pattern)) : drumKey(e), (int)e.vel, is808 ? 1 : 9}); }
    return v;
}
// The rhythm bounced as it sounds on this kit: one loop of it at bpm, lane -1 = every instrument, else that one only.
// The loop is played twice and the SECOND pass kept, so what rang over the loop's end (an 808, a crash) is heard at its
// start: laid end to end in FL's playlist, the clips join with no gap or cut. Stereo, sr samples a second.
inline void bounceLoop(Kit &kit, int pattern, int lane, int key, double swing, double bpm, double sr, std::vector<float> &L, std::vector<float> &R) {
    kit.prepare(sr);
    Player pl; pl.pattern = pattern; pl.swing = swing; pl.key = key;
    const TrapPattern &p = kTrapPatterns[pattern];
    const long n = (long)std::lround(p.bars * 4 * 60.0 / bpm * sr); const double per = bpm / 60.0 / sr;
    L.assign(n, 0); R.assign(n, 0);
    double beat = 0; const int block = 512;
    for (long s = 0; s < 2 * n; s += block) {
        int m = (int)std::min<long>(block, 2 * n - s);
        struct H { int off; bool end; TrapEvent e; }; std::vector<H> hs;
        pl.run(beat, beat + m * per, m, [&](int off, const TrapEvent &e, bool end) { if (lane < 0 || e.lane == lane) hs.push_back({off, end, e}); });
        std::stable_sort(hs.begin(), hs.end(), [](const H &a, const H &b) { return cueBefore(a, b); });
        size_t k = 0;
        for (int i = 0; i < m; i++) {
            while (k < hs.size() && hs[k].off <= i) { const auto &h = hs[k++]; playCue(kit, h.e, h.end, key, base808(pattern)); }
            double a, b; kit.process(a, b);
            if (s + i >= n) { L[s + i - n] = (float)a; R[s + i - n] = (float)b; }
        }
        beat += m * per;
    }
}

inline bool patternHas808(int pattern) {
    const TrapPattern &p = kTrapPatterns[pattern];
    for (int i = 0; i < p.count; i++) if (kTrapEvents[p.first + i].lane == k808) return true;
    return false;
}

} // namespace trap
