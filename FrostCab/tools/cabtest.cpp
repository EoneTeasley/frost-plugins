// FROST CAB's checks. Silent: numbers only, nothing is played (nobody has listened to Frost Cab).
//   1  the parameter table is the pieces' own names and knobs (nothing retyped), ids unique, slots never overlap
//   2  every preset names real knobs (and a misspelled knob IS caught: the control)
//   3  a pedal on the board is the SAME code as its own plugin: the board's output equals the standalone Engine's
//      sample for sample (control: a different knob value makes them differ)
//   4  the five cabinets have their makers' shape: low corner, top end, closed-back bump (control: a wrong corner fails)
//   5  every preset runs a 2 s pluck without NaN, silence or runaway level
//   6  CPU: share of one core at 48 kHz in FL's 208-sample buffers, per preset
// Build: tools/build-cabtest.sh
#include "../src/frostcab.hpp"
#include <chrono>
#include <cstdio>
#include <set>

static int ok = 0, bad = 0;
static std::string k0(const std::vector<std::pair<const char *, float>> &k) { std::string s; for (auto &p : k) s += std::string(p.first) + " "; return s; }
static void check(bool c, const char *what, const std::string &detail = "") {
    if (c) ok++; else bad++;
    std::printf("%s  %s%s%s\n", c ? "ok  " : "FAIL", what, detail.empty() ? "" : "  -- ", detail.c_str());
}

static std::vector<float> pluck(double sr, double sec, double hz, float peak) {   // a decaying sawtooth, guitar volts
    std::vector<float> x((size_t)(sr * sec));
    double ph = 0;
    for (size_t i = 0; i < x.size(); i++) {
        double t = i / sr;
        ph += hz / sr; if (ph >= 1) ph -= 1;
        x[i] = (float)(peak * (2 * ph - 1) * std::exp(-t * 1.8) * std::min(1.0, t * 2000));
    }
    return x;
}

// his presets (what FL lists) and the checks' own test rigs: every check runs over both
static const std::vector<frostcab::Preset> &allRigs() {
    static std::vector<frostcab::Preset> a = [] { auto v = frostcab::presets(); for (auto &r : frostcab::testRigs()) v.push_back(r); return v; }();
    return a;
}

int main() {
    const double sr = 48000;
    const int fl = 208;

    // ---- 1 the table
    {
        frostcab::Engine e;
        auto &t = e.table();
        size_t expect = frostcab::kRigCount;
        for (auto &r : frostcab::kBoard) expect += 1 + r.info.paramCount;
        for (auto &r : frostcab::kAmps) expect += r.info.paramCount;
        expect += frostcab::kRotary.info.paramCount;
        check(t.size() == expect, "1 table holds every piece's every knob", std::to_string(t.size()) + " of " + std::to_string(expect));
        std::set<unsigned> ids; bool namesOwn = true, fits = true; std::string firstBad;
        for (auto &d : t) {
            ids.insert(d.id);
            if (d.owner >= 0 && d.index >= 0) {
                const frost::PedalInfo &I = d.owner < frostcab::kBoardCount ? frostcab::kBoard[d.owner].info
                                          : d.owner < 200 ? frostcab::kAmps[d.owner - 100].info : frostcab::kRotary.info;
                std::string want = std::string(I.name) + ": " + I.params[d.index].name;
                float def = I.params[d.index].def;
                for (auto &cd : frostcab::kCabDefaults) if (!std::strcmp(cd.code, I.subtype) && cd.index == d.index) def = cd.value;
                if (d.name != want || d.p.min != I.params[d.index].min || d.p.max != I.params[d.index].max || d.p.def != def) {
                    namesOwn = false; if (firstBad.empty()) firstBad = d.name; }
                if (I.paramCount > 98) fits = false;
            }
        }
        check(ids.size() == t.size(), "1 every parameter id is unique");
        int cdHit = 0;
        for (auto &cd : frostcab::kCabDefaults) {
            for (auto &d : t) if (d.owner >= 100 && d.owner < 200 && d.index == cd.index &&
                                  !std::strcmp(frostcab::kAmps[d.owner - 100].info.subtype, cd.code) && d.p.def == cd.value) cdHit++;
            for (auto &d : t) if (d.owner >= 0 && d.owner < frostcab::kBoardCount && d.index == cd.index &&
                                  !std::strcmp(frostcab::kBoard[d.owner].info.subtype, cd.code) && d.p.def == cd.value) cdHit++;
        }
        check(cdHit == (int)std::size(frostcab::kCabDefaults), "1 every cab-only default lands on its own piece's knob (Bassbreaker 15: Head only)",
              std::to_string(cdHit) + " of " + std::to_string(std::size(frostcab::kCabDefaults)));
        check(namesOwn, "1 every board/amp knob is the piece's own name, range and default", firstBad);
        check(fits, "1 every piece fits its 100-id slot");
        std::set<int> slots;
        for (auto &r : frostcab::kBoard) slots.insert(r.slot);
        for (auto &r : frostcab::kAmps) slots.insert(r.slot);
        slots.insert(frostcab::kRotary.slot);
        check(slots.size() == (size_t)frostcab::kBoardCount + frostcab::kAmpCount + 1 && !slots.count(0), "1 slot numbers unique and not 0 (the rig's)");
    }

    // ---- 2 presets resolve
    {
        frostcab::Engine e;
        for (auto &p : allRigs()) {
            int miss = e.load(p);
            check(miss == 0, ("2 preset resolves: " + std::string(p.name)).c_str(), std::to_string(miss) + " unknown knob(s)");
        }
        frostcab::Preset typo{"control", {{"FzFc", "Fuzzz", 50}, {"XXXX", "Drive", 1}}};
        check(e.load(typo) == 2, "2 control: a misspelled knob and an unknown pedal are both caught");
    }

    // ---- 3 the board's pedal is the plugin's own engine
    {
        auto x = pluck(sr, 1.0, 110, 0.4f);
        frostcab::Engine e;
        e.set(frostcab::kAmp, 0); e.set(frostcab::kCab, frostcab::kCabNone);
        e.set(frostcab::kOutputDb, 0);   // the rig's default output is -6 dB of headroom; the pedal alone is compared at unity
        e.prepare(sr, 512);
        int fz = e.find("FzFc", "Fuzz");
        e.set(e.table()[fz].id, 70);
        int fzB = 0; for (int b = 0; b < frostcab::kBoardCount; b++) if (!std::strcmp(frostcab::kBoard[b].info.subtype, "FzFc")) fzB = b;
        e.set(frostcab::slotBase(frostcab::kBoard[fzB].slot) + frostcab::kOnId, 1);   // the Fuzz Face, found by its code
        e.reset();
        std::vector<float> a = x, ar(x.size());
        e.process(a.data(), ar.data(), (int)a.size());

        auto standalone = [&](float fuzz) {
            fuzzface::Engine s; s.prepare(sr, 512);
            for (size_t k = 0; k < fuzzface::kInfo.paramCount; k++) s.set((int)k, fuzzface::kParams[k].def);
            s.set(0, fuzz); s.reset();
            std::vector<float> b = x;
            for (size_t at = 0; at < b.size(); at += 512) s.process(b.data() + at, b.data() + at, (int)std::min<size_t>(512, b.size() - at));
            return b;
        };
        auto b = standalone(70), c = standalone(40);
        double d1 = 0, d2 = 0;
        for (size_t i = 0; i < x.size(); i++) { d1 = std::max(d1, (double)std::fabs(a[i] - b[i])); d2 = std::max(d2, (double)std::fabs(a[i] - c[i])); }
        check(std::strcmp(frostcab::kBoard[fzB].info.subtype, "FzFc") == 0, "3 the Fuzz Face is on the board (test wiring)");
        check(d1 == 0.0, "3 Fuzz Face on the board == the Fuzz Face plugin's engine, sample for sample", "max diff " + std::to_string(d1));
        check(d2 > 1e-3, "3 control: a different Fuzz setting differs", "max diff " + std::to_string(d2));
    }

    // ---- 3b every piece's reset() returns it to a fresh start: run it, reset, run again == a never-used one
    // (a host reset or a preset change must not carry the last sound's state into the next; cab_check found it)
    {
        auto x = pluck(sr, 0.5, 110, 0.4f), noise = pluck(sr, 0.7, 73.4, 0.6f);
        auto same = [&](auto makeA, auto makeB, const std::string &name) {
            auto a = makeA(), b = makeB();
            std::vector<float> nL = noise, nR(noise.size()), aL = x, aR(x.size()), bL = x, bR(x.size());
            for (size_t at = 0; at < nL.size(); at += 512) a->process(nL.data() + at, nR.data() + at, (int)std::min<size_t>(512, nL.size() - at));
            a->reset(); b->reset();
            for (size_t at = 0; at < x.size(); at += 512) {
                int m = (int)std::min<size_t>(512, x.size() - at);
                a->process(aL.data() + at, aR.data() + at, m); b->process(bL.data() + at, bR.data() + at, m);
            }
            double d = 0; size_t first = x.size();
            for (size_t i = 0; i < x.size(); i++) { double e = std::fabs(aL[i] - bL[i]) + std::fabs(aR[i] - bR[i]); if (e > 0 && first == x.size()) first = i; d = std::max(d, e); }
            check(d == 0.0, ("3b " + name + ": reset() after playing == a fresh one").c_str(),
                  "max diff " + std::to_string(d) + (d > 0 ? ", first at sample " + std::to_string(first) : ""));
        };
        auto prep = [&](auto mk) { return [mk, sr = sr]() { auto p = mk(); p->prepare(sr, 512); return p; }; };
        for (auto &r : frostcab::kBoard) same(prep(r.make), prep(r.make), r.info.name);
        for (auto &r : frostcab::kAmps) same(prep(r.make), prep(r.make), r.info.name);
        same(prep(frostcab::kRotary.make), prep(frostcab::kRotary.make), frostcab::kRotary.info.name);
        for (int m = 0; m < cabinet::kModelCount; m++) {
            struct C { cabinet::Cabinet c; void process(float *L, float *, int n) { c.process(L, n); } void reset() { c.reset(); } };
            auto mk = [&, m]() { auto c = std::make_unique<C>(); c->c.prepare(sr); c->c.set(m, 0.3, 3, 0.4); return c; };
            same(mk, mk, std::string("cabinet ") + cabinet::kModels[m].name);
        }
    }

    // ---- 3c a knob set before prepare() == the same knob set after it (then reset): the offline rig hands knobs in
    // before prepare, the plugin hands them in after (a preset picked, a host reset), and the pedal contract says set()
    // works any time. Every knob of every piece goes to a value 37% up its range (not its default) for this.
    {
        auto x = pluck(sr, 0.5, 110, 0.4f);
        auto order = [&](auto mk, const frost::PedalInfo &info) {
            auto a = mk(), b = mk();
            for (size_t k = 0; k < info.paramCount; k++) { const auto &p = info.params[k]; a->set((int)k, p.min + 0.37f * (p.max - p.min)); }
            a->prepare(sr, 512); a->reset();
            b->prepare(sr, 512);
            for (size_t k = 0; k < info.paramCount; k++) { const auto &p = info.params[k]; b->set((int)k, p.min + 0.37f * (p.max - p.min)); }
            b->reset();
            std::vector<float> aL = x, aR(x.size()), bL = x, bR(x.size());
            for (size_t at = 0; at < x.size(); at += 512) {
                int m = (int)std::min<size_t>(512, x.size() - at);
                a->process(aL.data() + at, aR.data() + at, m); b->process(bL.data() + at, bR.data() + at, m);
            }
            double d = 0; size_t first = x.size();
            for (size_t i = 0; i < x.size(); i++) { double e = std::fabs(aL[i] - bL[i]) + std::fabs(aR[i] - bR[i]); if (e > 0 && first == x.size()) first = i; d = std::max(d, e); }
            check(d == 0.0, ("3c " + std::string(info.name) + ": knobs set before prepare == set after it").c_str(),
                  "max diff " + std::to_string(d) + (d > 0 ? ", first at sample " + std::to_string(first) : ""));
        };
        for (auto &r : frostcab::kBoard) order(r.make, r.info);
        for (auto &r : frostcab::kAmps) order(r.make, r.info);
        order(frostcab::kRotary.make, frostcab::kRotary.info);
    }

    // ---- 4 cabinets
    {
        auto db = [](double g) { return 20 * std::log10(std::max(g, 1e-12)); };
        for (int m = 0; m < cabinet::kModelCount; m++) {
            const auto &M = cabinet::kModels[m];
            cabinet::Cabinet c; c.prepare(sr); c.set(m, 0.3, 12, 0);   // 12 cm: no proximity boost
            double ref = c.response(1000);
            double low = db(c.response(M.lowHz * 0.5) / ref), top = db(c.response(M.topHz * 1.6) / ref);
            char buf[160]; std::snprintf(buf, sizeof buf, "%.1f dB at %.0f Hz, %.1f dB at %.0f Hz", low, M.lowHz * 0.5, top, M.topHz * 1.6);
            check(low < -6, ("4 " + std::string(M.name) + ": an octave under its low corner is down").c_str(), buf);
            check(top < -12, ("4 " + std::string(M.name) + ": past its top end is down").c_str(), buf);
        }
        cabinet::Cabinet closed, open; closed.prepare(sr); open.prepare(sr);
        closed.set(0, 0.3, 12, 0); open.set(2, 0.3, 12, 0);
        double bumpC = db(closed.response(110) / closed.response(1000)), bumpO = db(open.response(110) / open.response(1000));
        check(bumpC > bumpO + 2, "4 the closed 4x12 holds more low end at 110 Hz than the open 4x10",
              std::to_string(bumpC) + " vs " + std::to_string(bumpO) + " dB");
        cabinet::Cabinet edge, capc; edge.prepare(sr); capc.prepare(sr); edge.set(0, 1.0, 12, 0); capc.set(0, 0.0, 12, 0);
        check(db(capc.response(3500) / capc.response(1000)) > db(edge.response(3500) / edge.response(1000)) + 4,
              "4 the mic on the dust cap is brighter than at the cone's edge");
        cabinet::Cabinet near, far; near.prepare(sr); far.prepare(sr); near.set(0, 0.3, 1, 0); far.set(0, 0.3, 30, 0);
        check(db(near.response(150) / near.response(1000)) > db(far.response(150) / far.response(1000)) + 3,
              "4 close miking lifts the lows (proximity)");
        // control: the same low-corner test on a filter whose corner is an octave too high must NOT pass as the Greenback
        cabinet::Cabinet wrong; wrong.prepare(sr); wrong.set(3, 0.3, 12, 0);   // the Deluxe (105 Hz) is not the Dumble (80 Hz)
        double at60D = db(wrong.response(60) / wrong.response(1000)), at60E;
        { cabinet::Cabinet d; d.prepare(sr); d.set(4, 0.3, 12, 0); at60E = db(d.response(60) / d.response(1000)); }
        check(at60E > at60D + 3, "4 control: the cabinets are told apart (Dumble EVM12L reaches lower than the Deluxe C12K)",
              std::to_string(at60E) + " vs " + std::to_string(at60D) + " dB at 60 Hz");
    }

    // ---- 7 the clean boost does something in the rig: the boost preset against the same preset with the Micro Amp
    // left off (its own control). Louder, and the amp is pushed: the crest factor (peak over rms) drops as it compresses.
    {
        auto x = pluck(sr, 2.0, 82.4, 0.2f);   // a single-coil's level: a hotter guitar already pushes this amp on its own
        auto run = [&](bool boost, double &rmsDb, double &crest) {
            frostcab::Preset p{};
            for (auto &q : allRigs()) if (std::string(q.name) == "Boost: Micro Amp into a clean Deluxe") p = q;
            if (!boost) { std::vector<frostcab::Setting> k; for (auto &s : p.settings) if (std::string(s.code) != "MAmp") k.push_back(s); p.settings = k; }
            frostcab::Engine e; e.load(p); e.prepare(sr, 512); e.reset();
            std::vector<float> L = x, R(x.size());
            for (size_t at = 0; at < L.size(); at += fl) { int m = (int)std::min<size_t>(fl, L.size() - at); e.process(L.data() + at, R.data() + at, m); }
            double pk = 0, rms = 0; size_t n0 = (size_t)(0.2 * sr), n1 = (size_t)(0.7 * sr);
            for (size_t i = n0; i < n1; i++) { pk = std::max(pk, (double)std::fabs(L[i])); rms += (double)L[i] * L[i]; }
            rms = std::sqrt(rms / (n1 - n0)); rmsDb = 20 * std::log10(rms + 1e-12); crest = 20 * std::log10(pk / (rms + 1e-12));
        };
        double rOn, cOn, rOff, cOff; run(true, rOn, cOn); run(false, rOff, cOff);
        char buf[200]; std::snprintf(buf, sizeof buf, "rms %.1f vs %.1f dBFS off, crest %.1f vs %.1f dB off", rOn, rOff, cOn, cOff);
        check(rOn > rOff + 3, "7 the Micro Amp in the boost preset makes the rig louder", buf);
        check(cOn < cOff - 0.5, "7 ... and pushes the amp (it compresses: a lower crest factor)", buf);
    }

    // ---- 8 the heads play at one level: on the clean rigs, switching only the head, the Bassbreaker 15 lands inside the
    // other three heads' spread (owner 2026-11-26, "Match its level"). Control: the same run without its trim is far under.
    {
        auto x = pluck(sr, 2.0, 82.4, 0.15f);
        auto rmsOf = [&](const char *preset, int head, bool trim) {
            frostcab::Preset p{};
            for (auto &q : allRigs()) if (std::string(q.name) == preset) p = q;
            p.settings.push_back({"rig", "Amp", (float)head});
            frostcab::Engine e; e.load(p); e.prepare(sr, 512); e.reset();
            std::vector<float> L = x, R(x.size());
            for (size_t at = 0; at < L.size(); at += fl) { int m = (int)std::min<size_t>(fl, L.size() - at); e.process(L.data() + at, R.data() + at, m); }
            double rms = 0; for (size_t i = (size_t)(0.2 * sr); i < L.size(); i++) rms += (double)L[i] * L[i];
            double db = 10 * std::log10(rms / (L.size() - (size_t)(0.2 * sr)) + 1e-30);
            return trim ? db : db - e.trimDb(head - 1);
        };
        for (const char *pr : {"Clean: Super Reverb", "Khruangbin: chorus and tape echo, clean Deluxe"}) {
            double lo = 1e9, hi = -1e9;
            for (int h = 1; h <= 3; h++) { double d = rmsOf(pr, h, true); lo = std::min(lo, d); hi = std::max(hi, d); }
            double bb = rmsOf(pr, 4, true), raw = rmsOf(pr, 4, false);
            char buf[220]; std::snprintf(buf, sizeof buf, "%s: Bassbreaker %.1f dBFS, the other heads %.1f to %.1f, without its trim %.1f", pr, bb, lo, hi, raw);
            check(bb > lo - 3 && bb < hi + 3 && raw < lo - 10, "8 the Bassbreaker 15 plays at the other heads' level (control: without its trim it is far under)", buf);
        }
    }

    // ---- 8b ... and turned UP it stays with them. A six-note chord through the Deluxe 1x12, all else at defaults, over the
    // whole Gain x Master x the head's Input level x the cab's Input grid: fully up it peaks no more than 2 dB over the
    // loudest other head at Volume 10; nothing peaks over +3 dBFS; and no step up any of the four knobs is quieter by more
    // than 0.5 dB. Two controls, each the same render times the dB its trim differs by (the trim is a pure gain before a
    // linear cab): the flat +18 of c0264d55d0 must fail the peaks, and the per-knob falls of 0523e8f39b must fail the steps.
    {
        const size_t N = (size_t)(2.0 * sr);
        std::vector<float> chord(N);
        for (size_t i = 0; i < N; i++) { double t = i / sr, e = std::exp(-2 * std::fmod(t, 1.0)), v = 0;
            for (double f : {82.4, 123.5, 164.8, 207.7, 246.9, 329.6}) v += std::sin(2 * M_PI * f * t + f);
            chord[i] = (float)(0.15 * e * v / 3); }
        auto oldFalls = [](float g, float m, float in) {   // 0523e8f39b's trim, for the control only
            auto lerp = [](float v, std::initializer_list<std::pair<float, float>> pts) {
                auto it = pts.begin(); if (v <= it->first) return it->second;
                for (auto p = it, q = it + 1; q != pts.end(); p++, q++) if (v <= q->first) return p->second + (q->second - p->second) * (v - p->first) / (q->first - p->first);
                return (pts.end() - 1)->second; };
            return 18 + lerp(m, {{4, 0}, {6, -3}, {8, -5.4f}, {10, -6.6f}}) + lerp(g, {{5, 0}, {7.5f, -1.6f}, {10, -2.4f}}) + lerp(in, {{0, 0}, {12, -3}, {24, -6}}); };
        struct Out { double rms, pk, flatPk, fallsRms; };
        auto play = [&](int head, std::vector<std::pair<const char *, float>> knobs, float rigIn = 0) {
            frostcab::Preset p{};
            p.settings.push_back({"rig", "Amp", (float)head});
            p.settings.push_back({"rig", "Cabinet", 3});
            p.settings.push_back({"rig", "Input", rigIn});
            const char *code = frostcab::kAmps[head - 1].info.subtype;
            for (auto &k : knobs) p.settings.push_back({code, k.first, k.second});
            frostcab::Engine e; int missed = e.load(p); e.prepare(sr, 512); e.reset();
            if (missed) check(false, "8b every knob named in the sweep is real", k0(knobs));
            std::vector<float> L = chord, R(N);
            for (size_t at = 0; at < N; at += fl) { int m = (int)std::min<size_t>(fl, N - at); e.process(L.data() + at, R.data() + at, m); }
            double pk = 0, rms = 0; size_t n0 = (size_t)(0.05 * sr);
            for (size_t i = n0; i < N; i++) { pk = std::max(pk, (double)std::fabs(L[i])); rms += (double)L[i] * L[i]; }
            double pkDb = 20 * std::log10(pk + 1e-12), rmsDb = 10 * std::log10(rms / (N - n0) + 1e-30), tr = e.trimDb(head - 1);
            float g = 5, m = 4, in = 0; for (auto &k : knobs) { if (!std::strcmp(k.first, "Gain")) g = k.second; if (!std::strcmp(k.first, "Master")) m = k.second; if (!std::strcmp(k.first, "Input level")) in = k.second; }
            return Out{rmsDb, pkDb, pkDb + frostcab::kAmpTrim[head - 1].db - tr, rmsDb + (head == 4 ? oldFalls(g, m, in) - tr : 0)};
        };
        double others = -1e9;
        others = std::max(others, play(1, {{"Volume I (High Treble)", 10}}).pk);
        others = std::max(others, play(2, {{"Volume", 10}}).pk);
        others = std::max(others, play(3, {{"Volume", 10}}).pk);
        Out top = play(4, {{"Gain", 10}, {"Master", 10}});
        char buf[300]; std::snprintf(buf, sizeof buf, "Bassbreaker Gain 10 / Master 10: %.1f rms / %.1f peak dBFS; loudest other head at Volume 10 peaks %.1f; flat +18 would peak %.1f", top.rms, top.pk, others, top.flatPk);
        check(top.pk <= others + 2 && top.flatPk > others + 2, "8b fully up, the Bassbreaker 15 peaks with the other heads fully up (control: a flat +18 peaks far over)", buf);
        const float G[] = {0, 2.5f, 5, 7.5f, 10}, M[] = {0, 2, 4, 6, 8, 10}, I[] = {-12, 0, 12, 24}, C[] = {0, 12, 24};
        static Out o[5][6][4][3];
        double worst = -1e9, worstFlat = -1e9; std::string where;
        for (int g = 0; g < 5; g++) for (int m = 0; m < 6; m++) for (int i = 0; i < 4; i++) for (int c = 0; c < 3; c++) {
            Out &x = o[g][m][i][c] = play(4, {{"Gain", G[g]}, {"Master", M[m]}, {"Input level", I[i]}}, C[c]);
            if (x.pk > worst) { worst = x.pk; std::snprintf(buf, sizeof buf, "Gain %.1f Master %.0f Input %.0f, cab Input %.0f", G[g], M[m], I[i], C[c]); where = buf; }
            worstFlat = std::max(worstFlat, x.flatPk);
        }
        int drops = 0, oldDrops = 0; double worstDrop = 0; std::string dropAt;
        auto step = [&](const Out &lo, const Out &hi, const char *what) {
            if (hi.rms < lo.rms - 0.5) { drops++; if (lo.rms - hi.rms > worstDrop) { worstDrop = lo.rms - hi.rms; dropAt = what; } }
            if (hi.fallsRms < lo.fallsRms - 0.5) oldDrops++; };
        for (int g = 0; g < 5; g++) for (int m = 0; m < 6; m++) for (int i = 0; i < 4; i++) for (int c = 0; c < 3; c++) {
            if (g) step(o[g - 1][m][i][c], o[g][m][i][c], "Gain up");
            if (m) step(o[g][m - 1][i][c], o[g][m][i][c], "Master up");
            if (i) step(o[g][m][i - 1][c], o[g][m][i][c], "its Input level up");
            if (c) step(o[g][m][i][c - 1], o[g][m][i][c], "the cab's Input up");
        }
        std::snprintf(buf, sizeof buf, "360 settings: loudest peak %.1f dBFS (%s); flat +18 would peak %.1f", worst, where.c_str(), worstFlat);
        check(worst <= 3 && worstFlat > 3, "8b no Gain x Master x Input x cab Input setting of the Bassbreaker 15 peaks over +3 dBFS (control: a flat +18 does)", buf);
        std::snprintf(buf, sizeof buf, "%d steps quieter by over 0.5 dB%s%s (control: 0523e8f39b's falls make %d)", drops, drops ? ", worst " : "", drops ? (std::to_string(worstDrop).substr(0, 4) + " dB turning " + dropAt).c_str() : "", oldDrops);
        check(drops == 0 && oldDrops > 0, "8b turning any of the Bassbreaker 15's Gain, Master, Input level or the cab's Input up never makes it quieter", buf);
        /* a boost in front: the Micro Amp at full, its preset, only the head switched. The Bassbreaker lands within 2 dB of the
           loudest other head, rms and peak. Control: the trim the knobs alone give (the full +18 at its defaults) is 4 dB or
           more over (review 2026-11-26: +4.5 before the board's gain was measured). */
        {
            Out h[5];
            for (int head = 1; head <= 4; head++) {
                frostcab::Preset p{};
                for (auto &q : allRigs()) if (std::string(q.name) == "Boost: Micro Amp into a clean Deluxe") p = q;
                p.settings.push_back({"rig", "Amp", (float)head});
                p.settings.push_back({"MAmp", "Gain", 100});
                frostcab::Engine e; int missed = e.load(p); e.prepare(sr, 512); e.reset();
                std::vector<float> L = chord, R(N);
                for (size_t at = 0; at < N; at += fl) { int m = (int)std::min<size_t>(fl, N - at); e.process(L.data() + at, R.data() + at, m); }
                double pk = 0, rms = 0; size_t n0 = (size_t)(0.5 * sr);
                for (size_t i = n0; i < N; i++) { pk = std::max(pk, (double)std::fabs(L[i])); rms += (double)L[i] * L[i]; }
                double knobsOnly = head == 4 ? frostcab::kAmpTrim[3].db - e.trimDb(3) : 0;
                h[head] = Out{10 * std::log10(rms / (N - n0) + 1e-30), 20 * std::log10(pk + 1e-12), 0, 0};
                h[head].flatPk = h[head].pk + knobsOnly; h[head].fallsRms = h[head].rms + knobsOnly;
                if (missed) check(false, "8b the Micro Amp's Gain is a real knob", "");
            }
            double hiR = std::max({h[1].rms, h[2].rms, h[3].rms}), hiP = std::max({h[1].pk, h[2].pk, h[3].pk});
            std::snprintf(buf, sizeof buf, "Micro Amp at full: Bassbreaker %.1f rms / %.1f peak, loudest other head %.1f / %.1f; on its knobs alone it would be %.1f / %.1f", h[4].rms, h[4].pk, hiR, hiP, h[4].fallsRms, h[4].flatPk);
            check(h[4].rms <= hiR + 2 && h[4].pk <= hiP + 2 && h[4].fallsRms >= hiR + 4, "8b a boost pedal at full into the Bassbreaker 15 lands with the other heads (control: on its knobs alone it is 4 dB over)", buf);
        }
        /* ---- 8c every rig, its head switched to each of the four: the Bassbreaker 15 sits within 0.6 dB of the other three heads'
           spread (rms after the first half second), the drive rigs too (owner, 2026-11-27, "Match all three": the Octavia rig was 6.0 dB
           under, the Fuzz Face rig 2.2 and the SRV Tube Screamer rig 2.3). Control: the same render without the drive lift (a pure gain
           before a linear cab, as above) leaves the Octavia rig more than 0.6 dB under. */
        {
            double worstOut = 0, octCtl = 0; std::string worstAt;
            for (auto &q : allRigs()) {
                double r[5] = {0}, lift = 0;
                for (int head = 1; head <= 4; head++) {
                    frostcab::Preset p = q; p.settings.push_back({"rig", "Amp", (float)head});
                    frostcab::Engine e; e.load(p); e.prepare(sr, 512); e.reset();
                    std::vector<float> L = chord, R(N);
                    for (size_t at = 0; at < N; at += fl) { int m = (int)std::min<size_t>(fl, N - at); e.process(L.data() + at, R.data() + at, m); }
                    double s = 0; size_t n0 = (size_t)(0.5 * sr);
                    for (size_t i = n0; i < N; i++) s += (double)L[i] * L[i];
                    r[head] = 10 * std::log10(s / (N - n0) + 1e-30);
                    if (head == 4 && e.boardGain() != 0) lift = frostcab::kDriveLift * std::clamp(1.f - std::max(0.f, e.boardGain() - frostcab::kBoardDead) / frostcab::kLiftFade, 0.f, 1.f);
                }
                const double lo = std::min({r[1], r[2], r[3]}), hi = std::max({r[1], r[2], r[3]}), out = std::max(lo - r[4], r[4] - hi);
                if (out > worstOut) { worstOut = out; worstAt = q.name; }
                if (std::string(q.name).find(octavia::kInfo.name) != std::string::npos) octCtl = lo - (r[4] - lift);
            }
            std::snprintf(buf, sizeof buf, "worst %.1f dB outside the other heads (%s); without the drive lift the Octavia rig is %.1f dB under", worstOut, worstAt.empty() ? "none" : worstAt.c_str(), octCtl);
            check(worstOut <= 0.6 && octCtl > 0.6, "8c every rig, the Octavia, Fuzz Face and Tube Screamer rigs too, puts the Bassbreaker 15 within 0.6 dB of the other heads (control: without the drive lift the Octavia rig is not)", buf);
        }
    }

    // ---- 5 + 6 every preset runs, and what it costs
    {
        auto x = pluck(sr, 2.0, 82.4, 0.5f);
        for (auto &p : allRigs()) {
            frostcab::Engine e; e.load(p); e.prepare(sr, 512); e.reset();
            std::vector<float> L = x, R(x.size());
            for (size_t at = 0; at < L.size(); at += fl) { int m = (int)std::min<size_t>(fl, L.size() - at); e.process(L.data() + at, R.data() + at, m); }
            double pk = 0, rms = 0; bool finite = true;
            for (size_t i = 0; i < L.size(); i++) { if (!std::isfinite(L[i]) || !std::isfinite(R[i])) finite = false;
                pk = std::max(pk, (double)std::max(std::fabs(L[i]), std::fabs(R[i]))); rms += (double)L[i] * L[i]; }
            rms = std::sqrt(rms / L.size());
            char buf[200]; std::snprintf(buf, sizeof buf, "peak %.2f (%.1f dBFS), rms %.1f dBFS, latency %d", pk, 20 * std::log10(pk + 1e-12),
                                         20 * std::log10(rms + 1e-12), e.latency());
            check(finite && pk > 0.01 && pk < 8, ("5 runs: " + std::string(p.name)).c_str(), buf);

            // CPU: 10 s at FL's 208 in fresh blocks
            std::vector<float> y = pluck(sr, 10.0, 82.4, 0.5f), yr(y.size());
            auto t0 = std::chrono::steady_clock::now();
            for (size_t at = 0; at < y.size(); at += fl) { int m = (int)std::min<size_t>(fl, y.size() - at); e.process(y.data() + at, yr.data() + at, m); }
            double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("      cpu  %-48s %5.2f %% of one core\n", p.name, 100.0 * s / 10.0);
        }
    }

    std::printf("\n%d ok, %d failed\n", ok, bad);
    return bad ? 1 : 0;
}
