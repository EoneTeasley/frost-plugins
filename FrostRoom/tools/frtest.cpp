// Checks for FROST ROOM's sound (src/frost_room.hpp), and its make-up gains.
//   clang++ -std=c++17 -O2 -I src tools/frtest.cpp -o frtest && ./frtest            all checks
//   ./frtest --calibrate     measure each thing's loudness and rewrite src/frost_room_gains.h (then rebuild and re-run)
//   ./frtest --renders DIR   write example WAVs (a made-up modern beat, dry and through rooms) into DIR
// Every check has a control: something that must FAIL it (or differ) when the thing it measures is missing.
#include "frost_room.hpp"
#include <cstdio>
#include <string>
#include <functional>

using namespace froom;
static int ok = 0, bad = 0;
static void check(bool c, const std::string &what) { if (c) ok++; else bad++; printf("%s %s\n", c ? "ok  " : "FAIL", what.c_str()); }

// ------------------------------------------------------------------ signals
struct Sig { std::vector<float> L, R; };
static Sig pink(double sr, double secs, float rmsDb, uint32_t seed = 5) {
    Sig s; int n = int(sr * secs); s.L.resize(n); s.R.resize(n); Rng r(seed);
    float b[2][7] = {};
    for (int i = 0; i < n; i++) for (int c = 0; c < 2; c++) {
        float w = r.bi(), *p = b[c];
        p[0] = 0.99886f * p[0] + w * 0.0555179f; p[1] = 0.99332f * p[1] + w * 0.0750759f; p[2] = 0.96900f * p[2] + w * 0.1538520f;
        p[3] = 0.86650f * p[3] + w * 0.3104856f; p[4] = 0.55000f * p[4] + w * 0.5329522f; p[5] = -0.7616f * p[5] - w * 0.0168980f;
        float v = p[0] + p[1] + p[2] + p[3] + p[4] + p[5] + p[6] + w * 0.5362f; p[6] = w * 0.115926f;
        (c ? s.R : s.L)[i] = v;
    }
    double e = 0; for (int i = 0; i < n; i++) e += s.L[i] * s.L[i] + s.R[i] * s.R[i];
    float g = dbToGain(rmsDb) / float(std::sqrt(e / (2.0 * n)));
    for (int i = 0; i < n; i++) { s.L[i] *= g; s.R[i] *= g; }
    return s;
}
// a made-up modern beat: 808 kick with a long tail, a snare, hats, a bright saw chord; peaks near -1 dBFS
static Sig beat(double sr, double secs) {
    Sig s; int n = int(sr * secs); s.L.assign(n, 0); s.R.assign(n, 0); Rng r(9);
    double bpm = 140, beatLen = 60 / bpm;
    for (int i = 0; i < n; i++) {
        double t = i / sr, pos = std::fmod(t, beatLen * 4), b = std::fmod(t, beatLen);
        double kick = 0; double kt = std::fmod(t, beatLen * 2);
        kick = std::sin(2 * kPi * (45 * kt + 60 * (1 - std::exp(-kt * 30)) / 30)) * std::exp(-kt * 2.2) * 0.7;
        double st = std::fmod(t + beatLen, beatLen * 2); double sn = (st < 0.25 ? r.bi() * std::exp(-st * 18) * 0.35 + std::sin(2 * kPi * 190 * st) * std::exp(-st * 25) * 0.3 : 0);
        double ht = std::fmod(t, beatLen / 2); double hat = r.bi() * std::exp(-ht * 60) * 0.12;
        int chord = int(pos / (beatLen * 2)) % 2; double f0 = chord ? 220 : 196, saw = 0;
        for (int k = 0; k < 3; k++) { double f = f0 * (k == 0 ? 1 : k == 1 ? 1.26 : 1.5); saw += 2 * std::fmod(t * f, 1.0) - 1; }
        saw *= 0.06 * (0.6 + 0.4 * std::exp(-b * 3));
        s.L[i] = float(kick + sn + hat * 0.8 + saw * 0.9); s.R[i] = float(kick + sn + hat * 1.2 + saw * 1.1);
    }
    float pk = 0; for (int i = 0; i < n; i++) pk = std::max(pk, std::max(std::fabs(s.L[i]), std::fabs(s.R[i])));
    for (int i = 0; i < n; i++) { s.L[i] *= 0.89f / pk; s.R[i] *= 0.89f / pk; }
    return s;
}
static Sig run(Engine &e, const Sig &in, int block = 256, std::function<void(int)> each = nullptr) {
    Sig o; int n = (int)in.L.size(); o.L.resize(n); o.R.resize(n);
    for (int i = 0; i < n; i += block) {
        if (each) each(i);
        int m = std::min(block, n - i);
        const float *ip[2] = {in.L.data() + i, in.R.data() + i}; float *op[2] = {o.L.data() + i, o.R.data() + i};
        e.process(ip, op, m);
    }
    return o;
}
// a rough loudness: lows below ~150 Hz count less, the presence region more (like a K-weighting)
static double loud(const Sig &s, double sr, int from = 0) {
    frost::BiquadF h[2], sh[2]; for (int c = 0; c < 2; c++) { h[c].highpass(150, 0.5, sr, 5); sh[c].highshelfS(1500, 1, 4, sr, 5); }
    double e = 0; int n = 0;
    for (int i = 0; i < (int)s.L.size(); i++) {
        float a = sh[0].run(h[0].run(s.L[i])), b = sh[1].run(h[1].run(s.R[i]));
        if (i >= from) { e += a * a + b * b; n++; }
    }
    return std::sqrt(e / std::max(1, 2 * n));
}
static float peakOf(const Sig &s, int from = 0, int to = -1) {
    if (to < 0) to = (int)s.L.size(); float p = 0;
    for (int i = from; i < to; i++) p = std::max(p, std::max(std::fabs(s.L[i]), std::fabs(s.R[i])));
    return p;
}
static bool finite(const Sig &s) { for (size_t i = 0; i < s.L.size(); i++) if (!std::isfinite(s.L[i]) || !std::isfinite(s.R[i])) return false; return true; }
static double db(double x) { return 20 * std::log10(std::max(x, 1e-12)); }

static std::unique_ptr<Engine> make(double sr, Params p) {
    auto e = std::make_unique<Engine>(); e->p = p; e->prepare(sr, 2); return e;
}
static Params only(int stage, int k) {   // 0 player, 1 console, 2 TV; the others off
    Params p; p.tvOn = stage == 2; p.consoleOn = stage == 1; p.playerOn = stage == 0;
    if (stage == 0) p.player = k; if (stage == 1) p.console = k; if (stage == 2) p.tv = k;
    return p;
}

static void writeWav(const std::string &path, const Sig &s, int sr) {
    FILE *f = fopen(path.c_str(), "wb"); if (!f) return;
    uint32_t n = (uint32_t)s.L.size(), data = n * 4;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); u32(36 + data); fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(sr); u32(sr * 4); u16(4); u16(16);
    fwrite("data", 1, 4, f); u32(data);
    for (uint32_t i = 0; i < n; i++) { int16_t a = (int16_t)std::lround(std::max(-1.f, std::min(1.f, s.L[i])) * 32767), b = (int16_t)std::lround(std::max(-1.f, std::min(1.f, s.R[i])) * 32767); fwrite(&a, 2, 1, f); fwrite(&b, 2, 1, f); }
    fclose(f);
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "";
    const double sr = 48000;

    if (mode == "--calibrate") {
        Sig in = pink(sr, 6, -18);
        double li = loud(in, sr, int(sr));
        auto measure = [&](int stage, int k) { Params p = only(stage, k); p.wear = 0.4f; auto e = make(sr, p);
            Sig o = run(*e, in); double lo = loud(o, sr, int(sr));
            float old = stage == 0 ? kPlayerGain[k] : stage == 1 ? kConsoleGain[k] : kTVGain[k];   // the gain already in the build
            return float(std::min(4.0, std::max(0.25, old * li / std::max(lo, 1e-9)))); };
        FILE *f = fopen("src/frost_room_gains.h", "w");
        fprintf(f, "// Made by tools/frtest --calibrate: each thing's make-up gain, so switching it on keeps about the same loudness\n"
                   "// (pink noise at -18 dBFS through it alone, measured with a rough loudness weighting). Do not edit by hand.\n");
        auto row = [&](const char *name, int stage, int count) {
            fprintf(f, "static const float %s[%d] = {", name, count);
            for (int k = 0; k < count; k++) { float g = measure(stage, k); fprintf(f, "%s%.4ff", k ? ", " : "", g); printf("%s %d: %+.1f dB\n", name, k, db(g)); }
            fprintf(f, "};\n");
        };
        row("kTVGain", 2, kTVs); row("kConsoleGain", 1, kConsoles); row("kPlayerGain", 0, kPlayers);
        fclose(f); printf("wrote src/frost_room_gains.h (rebuild frtest and run it again)\n"); return 0;
    }
    if (mode == "--renders") {
        std::string dir = argc > 2 ? argv[2] : "renders";
        Sig in = beat(sr, 8);
        writeWav(dir + "/00-dry.wav", in, (int)sr);
        struct Ex { const char *name; Params p; };
        auto P = [](bool tvOn, int tv, bool cOn, int c, bool pOn, int pl, float wear) { Params p; p.tvOn = tvOn; p.tv = tv; p.consoleOn = cOn; p.console = c; p.playerOn = pOn; p.player = pl; p.wear = wear; return p; };
        Ex ex[] = {
            {"01-crt-gamecube", P(true, 3, true, 5, false, 0, 0.4f)},
            {"02-crt-n64", P(true, 3, true, 4, false, 0, 0.4f)},
            {"03-wood-snes", P(true, 1, true, 2, false, 0, 0.4f)},
            {"04-arcade-nes", P(true, 2, true, 0, false, 0, 0.4f)},
            {"05-bw-gameboy", P(true, 0, true, 1, false, 0, 0.4f)},
            {"06-flat-ps1", P(true, 4, true, 3, false, 0, 0.4f)},
            {"07-laptop-xbox", P(true, 5, true, 6, false, 0, 0.4f)},
            {"08-vinyl-only", P(false, 3, false, 5, true, 0, 0.6f)},
            {"09-mixtape-only", P(false, 3, false, 5, true, 1, 0.7f)},
            {"10-cd-skipping", P(false, 3, false, 5, true, 2, 1.0f)},
            {"11-vinyl-wood-snes", P(true, 1, true, 2, true, 0, 0.5f)},
            {"12-mixtape-crt-ps1", P(true, 3, true, 3, true, 1, 0.5f)},
        };
        for (auto &x : ex) { auto e = make(sr, x.p); writeWav(dir + "/" + x.name + ".wav", run(*e, in), (int)sr); printf("wrote %s/%s.wav\n", dir.c_str(), x.name); }
        return 0;
    }

    // 1. the latency is what the host is told, everything off or on, and the dry sound lines up with it
    {
        Params p; p.tvOn = p.consoleOn = p.playerOn = false;
        auto e = make(sr, p);
        Sig in; in.L.assign(8000, 0); in.R.assign(8000, 0); in.L[1000] = in.R[1000] = 1;
        Sig o = run(*e, in);
        int at = -1; float best = 0; for (int i = 0; i < 8000; i++) if (std::fabs(o.L[i]) > best) { best = std::fabs(o.L[i]); at = i; }
        check(at == 1000 + e->latency() && e->latency() == Engine::latencyFor(sr), "everything off: the click comes out exactly the reported latency later (" + std::to_string(e->latency()) + " samples)");
        check(std::fabs(best - 1) < 1e-6, "everything off: the sound is untouched");
    }
    // 2. the console path lines up with the dry path to the sample: Xbox Series X (clean) at MIX 50 % nulls against dry
    {
        Sig in = pink(sr, 2, -18);
        Params p = only(1, 7); p.mix = 0.5f;
        auto e = make(sr, p); Sig o = run(*e, in);
        Params q = only(1, 7); q.consoleOn = false; q.mix = 0.5f;
        auto e2 = make(sr, q); Sig o2 = run(*e2, in);
        // with gain g on the wet half: out = dry*(0.5 + 0.5 g); a time slip would leave a residue
        double num = 0, den = 0; for (size_t i = 24000; i < in.L.size(); i++) { num += o.L[i] * o2.L[i]; den += o2.L[i] * o2.L[i]; }
        double g = num / den, res = 0, ref = 0;
        for (size_t i = 24000; i < in.L.size(); i++) { double d = o.L[i] - g * o2.L[i]; res += d * d; ref += o.L[i] * o.L[i]; }
        check(db(std::sqrt(res / ref)) < -80, "Xbox Series X lines up with the dry sound to the sample (residue " + std::to_string(db(std::sqrt(res / ref))) + " dB)");
        // control: the GameCube (32 kHz coded) does NOT null
        Params c = only(1, 5); c.mix = 0.5f; auto e3 = make(sr, c); Sig o3 = run(*e3, in);
        num = den = 0; for (size_t i = 24000; i < in.L.size(); i++) { num += o3.L[i] * o2.L[i]; den += o2.L[i] * o2.L[i]; }
        g = num / den; res = ref = 0; for (size_t i = 24000; i < in.L.size(); i++) { double d = o3.L[i] - g * o2.L[i]; res += d * d; ref += o3.L[i] * o3.L[i]; }
        check(db(std::sqrt(res / ref)) > -40, "control: the GameCube changes the sound (residue " + std::to_string(db(std::sqrt(res / ref))) + " dB)");
    }
    // 3. each console really lowers the top end to its own rate: energy above its Nyquist is gone
    {
        Sig in = pink(sr, 2, -18);
        for (int k : {0, 1, 2, 4}) {
            auto e = make(sr, only(1, k)); Sig o = run(*e, in);
            float ny = kConsoleSpecs[k].rate / 2;
            frost::BiquadF h1, h2; h1.highpass(ny * 1.25, 0.54, sr, 5); h2.highpass(ny * 1.25, 1.31, sr, 5);
            frost::BiquadF g1, g2; g1.highpass(ny * 1.25, 0.54, sr, 5); g2.highpass(ny * 1.25, 1.31, sr, 5);
            double eo = 0, ei = 0;
            for (size_t i = 0; i < o.L.size(); i++) { float a = h2.run(h1.run(o.L[i])), b = g2.run(g1.run(in.L[i])); if (i > 4800) { eo += a * a; ei += b * b; } }
            double drop = db(std::sqrt(eo / ei));
            bool hold = kConsoleSpecs[k].interp == kHold;   // the NES and Game Boy keep their raw steps (images above Nyquist)
            check(hold ? drop < 6 : drop < -18, std::string(kConsoleNames[k]) + ": above its " + std::to_string(int(ny)) + " Hz top " + (hold ? "only the raw steps' images " : "is gone ") + "(" + std::to_string(drop) + " dB)");
        }
    }
    // 4. every room: finite, no blow-up, about the same loudness as the dry sound
    {
        Sig in = beat(sr, 2.5);
        double li = loud(in, sr, int(sr * 0.5));
        int combos = 0, finiteN = 0, peakOk = 0, loudOk = 0; double worstPk = 0, worstLo = 0, worstHi = 0; std::string wPk, wLo, wHi;
        for (int t = -1; t < kTVs; t++) for (int c = -1; c < kConsoles; c++) for (int pl = -1; pl < kPlayers; pl++) {
            Params p; p.tvOn = t >= 0; p.tv = std::max(0, t); p.consoleOn = c >= 0; p.console = std::max(0, c); p.playerOn = pl >= 0; p.player = std::max(0, pl); p.wear = 0.6f;
            auto e = make(sr, p); Sig o = run(*e, in); combos++;
            std::string nm = std::string(t >= 0 ? kTVNames[t] : "no TV") + " / " + (c >= 0 ? kConsoleNames[c] : "no console") + " / " + (pl >= 0 ? kPlayerNames[pl] : "no player");
            if (finite(o)) finiteN++;
            float pk = peakOf(o, int(sr * 0.1)); if (pk < 2.0f) peakOk++; if (pk > worstPk) { worstPk = pk; wPk = nm; }
            double d = db(loud(o, sr, int(sr * 0.5)) / li);
            if (std::fabs(d) < 7) loudOk++;
            if (d < worstLo) { worstLo = d; wLo = nm; } if (d > worstHi) { worstHi = d; wHi = nm; }
        }
        check(finiteN == combos, "every room (" + std::to_string(combos) + " combinations incl. off): no NaN or infinity");
        check(peakOk == combos, "every room peaks under +6 dBFS from a -1 dBFS beat (worst " + std::to_string(db(worstPk)) + " dB: " + wPk + ")");
        check(loudOk == combos, "every room within 7 dB of the dry loudness (quietest " + std::to_string(worstLo) + " dB: " + wLo + "; loudest " + std::to_string(worstHi) + " dB: " + wHi + ")");
    }
    // 5. switching while it plays never bursts: through every TV, console and player, on and off. Each moment after a
    //    switch is held against the same moment played steadily by the old and the new thing (the beat itself moves)
    {
        Sig in = beat(sr, 14);
        const char *nm[3] = {"player", "console", "TV"};
        for (int stage = 0; stage < 3; stage++) {
            int count = stage == 0 ? kPlayers : stage == 1 ? kConsoles : kTVs, period = int(sr * 0.6);
            auto setK = [&](Params &q, int k) {
                if (stage == 0) { q.playerOn = k < count; if (k < count) q.player = k; }
                if (stage == 1) { q.consoleOn = k < count; if (k < count) q.console = k; }
                if (stage == 2) { q.tvOn = k < count; if (k < count) q.tv = k; }
            };
            std::vector<Sig> steady;
            for (int k = 0; k <= count; k++) { Params q; q.wear = 0.5f; setK(q, k); auto e = make(sr, q); steady.push_back(run(*e, in)); }
            Params p; p.wear = 0.5f; auto e = make(sr, p);
            std::vector<std::pair<int, std::pair<int, int>>> sw; int last = stage == 0 ? count : stage == 1 ? 5 : 3;   // the defaults
            if (stage == 0) last = count;   // the player starts off
            Sig o = run(*e, in, 256, [&](int i) {
                if (i % period >= 256) return;
                int k = (i / period) % (count + 1);
                setK(e->p, k); sw.push_back({i, {last, k}}); last = k;
            });
            float worst = 0;
            for (auto &x : sw) {
                int i = x.first, a = x.second.first, b = x.second.second, j = std::min((int)o.L.size(), i + int(sr * 0.1));
                float ref = std::max(peakOf(steady[a], i, j), peakOf(steady[b], i, j));
                worst = std::max(worst, peakOf(o, i, j) / std::max(ref, 1e-4f));
            }
            check(worst < 1.41f, std::string("switching ") + nm[stage] + "s while it plays: never more than +3 dB over the old or new one played steadily (worst " + std::to_string(db(worst)) + " dB)");
        }
    }
    // 6. silence after sound goes silent (hum, hiss, crackle, echo, reverb all stop)
    {
        Sig in = beat(sr, 2); int tail = int(sr * 12); in.L.resize(in.L.size() + tail, 0); in.R.resize(in.R.size() + tail, 0);
        for (int t = 0; t < kTVs; t++) for (int c = 0; c < kConsoles; c++) {
            Params p; p.tv = t; p.console = c; p.playerOn = true; p.player = c % 3; p.wear = 1;
            auto e = make(sr, p); Sig o = run(*e, in);
            int n = (int)o.L.size(); double s = 0; for (int i = n - int(sr); i < n; i++) s += o.L[i] * o.L[i];
            if (db(std::sqrt(s / sr)) > -100) { check(false, std::string("silent after the sound stops: ") + kTVNames[t] + " / " + kConsoleNames[c] + " " + std::to_string(db(std::sqrt(s / sr))) + " dB"); goto doneSilence; }
        }
        check(true, "every TV x console (with a worn player): under -100 dB 11 s after the sound stops");
        doneSilence:;
    }
    // 7. wear does what it says: vinyl crackles more, the mixtape drops out, a worn CD skips; a new one does not
    {
        Sig in = beat(sr, 20);
        auto counts = [&](int pl, float wear) { Params p = only(0, pl); p.wear = wear; auto e = make(sr, p); run(*e, in); Player &q = e->pl[pl]; return std::array<int, 3>{q.clicks, q.drops, q.skips}; };
        auto v0 = counts(0, 0), v1 = counts(0, 1), t0 = counts(1, 0), t1 = counts(1, 1), c0 = counts(2, 0), c1 = counts(2, 1);
        check(v1[0] > 4 * v0[0] && v0[0] > 0, "vinyl: worn crackles far more than new (" + std::to_string(v0[0]) + " -> " + std::to_string(v1[0]) + " clicks in 20 s)");
        check(t0[1] == 0 && t1[1] > 0, "mixtape: new never drops out, worn does (" + std::to_string(t1[1]) + " dropouts in 20 s)");
        check(c0[2] == 0 && c1[2] > 0, "CD: new never skips, worn does (" + std::to_string(c1[2]) + " skips in 20 s)");
    }
    // 8. other sample rates and a mono input
    for (double r2 : {44100.0, 96000.0}) {
        Sig in = beat(r2, 1.5); bool fin = true; float pk = 0;
        for (int c = 0; c < kConsoles; c++) { Params p; p.console = c; p.playerOn = true; p.player = c % 3; auto e = make(r2, p); Sig o = run(*e, in); fin &= finite(o); pk = std::max(pk, peakOf(o)); }
        check(fin && pk < 2.0f, "at " + std::to_string(int(r2)) + " Hz every console runs clean (peak " + std::to_string(db(pk)) + " dB)");
    }
    {
        Params p; auto e = std::make_unique<Engine>(); e->p = p; e->prepare(sr, 2); e->setInputChannels(1);
        Sig in = beat(sr, 1); std::vector<float> R(in.L.size(), 99.f); in.R = R;   // the right input must be ignored
        Sig o = run(*e, in);
        check(finite(o) && peakOf(o) < 2.0f, "a mono input plays out of both sides (the unused input is ignored)");
    }
    // 9. the OLD TELEPHONE and RADIO speakers (2026-11-23) have Frost EQ's own curve for FL's "Old Telephone" / "Radio":
    // quiet tones (so the drive and the squash stay out of it) through the speaker alone, against frosteq::curveDb.
    // Control: the CRT tube TV against the telephone's curve must NOT match.
    {
        auto tone = [&](int tv, double f) {
            Params p = only(2, tv); auto e = make(sr, p);
            int n = int(sr * 1.0); Sig in; in.L.resize(n); in.R.resize(n);
            for (int i = 0; i < n; i++) in.L[i] = in.R[i] = float(0.01 * std::sin(2 * kPi * f * i / sr));   // -40 dBFS
            Sig o = run(*e, in);
            double ci = 0, si = 0, co = 0, so = 0; int a = n / 2;   // the tone's own level (a single-bin DFT), after it settles
            for (int i = a; i < n; i++) { double w = 2 * kPi * f * i / sr; ci += in.L[i] * std::cos(w); si += in.L[i] * std::sin(w); co += o.L[i] * std::cos(w); so += o.L[i] * std::sin(w); }
            return db(std::sqrt(co * co + so * so) / std::sqrt(ci * ci + si * si)) - db(kTVGain[tv]);
        };
        auto worst = [&](int tv, const char *start) {
            int st = frosteq::startNamed(start); frosteq::Settings s; for (int i = 0; i < frosteq::kStarts[st].n; i++) s.band[i] = frosteq::kStarts[st].bands[i];
            double w = 0; for (double f : {150.0, 300.0, 600.0, 1000.0, 2000.0, 3000.0, 5000.0, 9000.0}) w = std::max(w, std::fabs(tone(tv, f) - frosteq::curveDb(s, f, sr, 0)));
            return w;
        };
        double wt = worst(6, "OLD TELEPHONE"), wr = worst(7, "RADIO"), wc = worst(3, "OLD TELEPHONE");
        check(wt < 1.0, "Old Telephone follows Frost EQ's OLD TELEPHONE curve, 150 Hz - 9 kHz (worst " + std::to_string(wt) + " dB)");
        check(wr < 1.0, "Radio follows Frost EQ's RADIO curve, 150 Hz - 9 kHz (worst " + std::to_string(wr) + " dB)");
        check(wc > 6.0, "control: the CRT tube TV does not (worst " + std::to_string(wc) + " dB off)");
    }
    printf("\n%d ok, %d failed\n", ok, bad);
    return bad ? 1 : 0;
}
