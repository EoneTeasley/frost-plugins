// fxtest: the three effects against the booth itself. It renders one fixed test sound (two tone bursts and a click,
// 3 s, 48 kHz) through each effect at a list of settings and prints, per setting, each side's level in 20 ms windows
// and 24 raw samples, as JSON. tools/webaudio-twin.js renders the same sound through the SAME graph the booth builds,
// in the browser's own Web Audio (an OfflineAudioContext: nothing is played), and prints the same JSON; tools/compare.mjs
// grades one against the other. The chorus and the echo should agree sample for sample; the reverb's rooms are noise
// (the booth's Math.random, ours seeded), so for it only the level window by window is graded.
//   ./fxtest [cases...] > ours.json
#include "../src/boothfx.hpp"
#include <cstdio>
#include <string>
#include <functional>

using namespace boothfx;
static const double SR = 48000; static const size_t N = 3 * 48000;

static void signal(std::vector<float> &L, std::vector<float> &R) {
    L.assign(N, 0); R.assign(N, 0);
    for (size_t i = 0; i < N; i++) {
        double t = i / SR, env = t < 0.3 ? 0.5 * (1 - std::cos(2 * wa::kPi * t / 0.3)) : 0;
        L[i] = (float)(0.5 * env * std::sin(2 * wa::kPi * 220 * t)); R[i] = (float)(0.5 * env * std::sin(2 * wa::kPi * 330 * t + 0.3));
    }
    L[24000] += 0.8f; R[24000] += -0.6f;
}

static void dump(const char *name, const std::vector<float> &L, const std::vector<float> &R, bool first) {
    printf("%s\"%s\":{", first ? "" : ",\n", name);
    for (int c = 0; c < 2; c++) {
        const std::vector<float> &x = c ? R : L;
        printf("\"rms%s\":[", c ? "R" : "L");
        for (size_t w = 0; w < N / 960; w++) { double s = 0; for (size_t i = w * 960; i < (w + 1) * 960; i++) s += (double)x[i] * x[i]; printf("%s%.7g", w ? "," : "", std::sqrt(s / 960)); }
        printf("],\"s%s\":[", c ? "R" : "L");
        for (int j = 0; j < 24; j++) printf("%s%.7g", j ? "," : "", x[1000 + j * 5731]);
        printf("]%s", c ? "" : ",");
    }
    printf("}");
}

// the convolver against a plain sum, fed in uneven slices (FL hands a plugin 2..208 samples at a time)
static int convcheck() {
    uint64_t s = 12345; auto rnd = [&s]() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (double)(s >> 11) / 9007199254740992.0 * 2 - 1; };
    int worst = 0;
    for (size_t len : {1ul, 200ul, 256ul, 257ul, 3000ul, 9000ul}) {
        std::vector<float> hL(len), hR(len), x(7000), yL(7000, 0), yR(7000, 0);
        for (auto &v : hL) v = (float)rnd(); for (auto &v : hR) v = (float)rnd(); for (auto &v : x) v = (float)rnd();
        Convolver c(hL.data(), hR.data(), len);
        const size_t slices[] = {1, 7, 208, 300, 2, 513};
        for (size_t at = 0, k = 0; at < x.size(); k++) { size_t n = std::min(slices[k % 6], x.size() - at); c.process(x.data() + at, yL.data() + at, yR.data() + at, n, 1.0f); at += n; }
        double err = 0, peak = 0;
        for (size_t t = 0; t < x.size(); t++) {
            double a = 0, b = 0; for (size_t m = 0; m < len && m <= t; m++) { a += hL[m] * x[t - m]; b += hR[m] * x[t - m]; }
            err = std::max(err, std::max(std::fabs(a - yL[t]), std::fabs(b - yR[t]))); peak = std::max(peak, std::fabs(a));
        }
        bool ok = err < 1e-4 * std::max(1.0, peak);
        printf("convolver, room %5zu taps (%zu pieces): largest error %.2e against a plain sum of peak %.1f  %s\n", len, c.pieces(), err, peak, ok ? "ok" : "FAIL");
        if (!ok) worst = 1;
    }
    return worst;
}

int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "convcheck") return convcheck();
    std::vector<float> L, R; signal(L, R);
    std::vector<float> mono(N), oL(N), oR(N), sL(N), sR(N);
    struct Case { const char *name; std::function<void()> run; };
    auto chorus = [&](ChorusKnobs k) { Chorus c; c.k = k; c.setup(SR); c.process(L.data(), R.data(), oL.data(), oR.data(), N);
        for (size_t i = 0; i < N; i++) { oL[i] *= 0.85f; oR[i] *= 0.85f; } };
    auto echo = [&](EchoKnobs k, double beat) { Echo e; e.k = k; e.beat = beat; e.setup(SR);
        for (size_t i = 0; i < N; i++) { sL[i] = L[i] * 0.8f; sR[i] = R[i] * 0.8f; }
        e.process(sL.data(), sR.data(), oL.data(), oR.data(), N); };
    auto reverb = [&](ReverbKnobs k) { Reverb r; r.k = k; r.setup(SR, 512); r.take(buildRoom(SR, k).release());
        for (size_t i = 0; i < N; i++) mono[i] = (float)(0.5 * (L[i] + R[i]) * 1.1);
        for (size_t at = 0; at < N; at += 512) { size_t n = std::min<size_t>(512, N - at); r.process(mono.data() + at, oL.data() + at, oR.data() + at, n); }
        r.dropAll(); };
    ChorusKnobs cw; cw.wave = 1; cw.xtype = 0; cw.cross = 0.6; cw.stereo = 1; cw.depth = 0.9; cw.lfo1 = 0.85;
    EchoKnobs pp; pp.mode = 1; pp.fb = 0.5;
    EchoKnobs inv; inv.mode = 0.5; inv.fb = 0.82; inv.cutoff = 0.5; inv.time = 7.0 / 15; inv.offset = 0.75;
    EchoKnobs hot; hot.fb = 1; hot.cutoff = 1; hot.time = 0;
    ReverbKnobs small; small.pre = 0.01; small.size = 0.15; small.decay = 0.2; small.damp = 0.6; small.er = 0.6;
    ReverbKnobs dark; dark.pre = 0.02; dark.size = 0.3; dark.decay = 0.55; dark.damp = 0.25; dark.hicut = 0.6; dark.er = 0;
    ReverbKnobs grainy; grainy.size = 0.6; grainy.diff = 0.15; grainy.decay = 0.6; grainy.er = 0.4;
    ReverbKnobs cut; cut.locut = 0.5; cut.hicut = 0.4; cut.sep = 0;
    std::vector<Case> cases = {
        {"chorus-default", [&] { chorus(ChorusKnobs{}); }},
        {"chorus-wild", [&] { chorus(cw); }},
        {"echo-default", [&] { echo(EchoKnobs{}, 0.5); }},
        {"echo-pingpong", [&] { echo(pp, 0.5); }},
        {"echo-inverted-long", [&] { echo(inv, 0.4); }},
        {"echo-hot", [&] { echo(hot, 0.5); }},
        {"reverb-default", [&] { reverb(ReverbKnobs{}); }},
        {"reverb-small", [&] { reverb(small); }},
        {"reverb-dark", [&] { reverb(dark); }},
        {"reverb-grainy", [&] { reverb(grainy); }},
        {"reverb-cut-mono", [&] { reverb(cut); }},
    };
    printf("{\n"); bool first = true;
    for (auto &c : cases) {
        bool want = argc < 2; for (int a = 1; a < argc; a++) if (std::string(argv[a]) == c.name) want = true;
        if (!want) continue;
        std::fill(oL.begin(), oL.end(), 0.0f); std::fill(oR.begin(), oR.end(), 0.0f);
        c.run(); dump(c.name, oL, oR, first); first = false;
    }
    printf("\n}\n");
}
