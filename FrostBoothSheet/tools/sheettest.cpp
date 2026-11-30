// sheettest: the sheet and the hit finder without any Audio Unit. Plucked strings (Karplus-Strong) at the sheet's own
// notes and loudnesses go through HitFinder and the Frost Tuner's pitch finder; every pluck must be one hit, the note
// must judge right, and the controls must fail the way they should (quiet noise finds no hits, a wrong note is refused).
// Build: clang++ -std=c++17 -O2 -arch arm64 tools/sheettest.cpp -o tools/sheettest && tools/sheettest
#include "../src/booth_sheet.hpp"
#include "../../FrostTuner/src/frost_tuner.hpp"
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace boothsheet;
static int oks = 0, fails = 0;
static void check(bool ok, const std::string &what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); ok ? oks++ : fails++; }

static std::mt19937 rng(7);
// a plucked string at midi, peak about `amp`, ringing `secs`
static std::vector<float> pluck(double sr, int midi, float amp, double secs) {
    double f = 440 * std::exp2((midi - 69) / 12.0);
    int N = std::max(2, (int)std::lround(sr / f));
    std::vector<float> d(N); std::uniform_real_distribution<float> u(-1, 1);
    for (auto &x : d) x = u(rng);
    std::vector<float> out((size_t)(secs * sr));
    int p = 0; float peak = 0;
    for (size_t i = 0; i < out.size(); i++) {
        int q = (p + 1) % N; float y = 0.4985f * (d[p] + d[q]); d[p] = y; out[i] = y; p = q;
        peak = std::max(peak, std::fabs(y));
    }
    // a real string dies away: down 60 dB over the ring (he lets each one go quiet before the next)
    for (size_t i = 0; i < out.size(); i++) out[i] *= amp / peak * std::pow(10.f, -3.f * (float)i / (float)out.size());
    return out;
}

int main() {
    const double sr = 48000;
    // 1) every pluck of a session, soft/medium/hard, letting each ring 2.5 s, is ONE hit
    {
        HitFinder h; h.prepare(sr);
        std::vector<float> all;
        int plucks = 0;
        for (int line : {0, 2, 6, 12}) {
            for (int t = 0; t < 9; t++) {
                float amp = t < 3 ? 0.03f : t < 6 ? 0.12f : 0.45f;
                auto p = pluck(sr, kLines[line].midi, amp, 2.5); all.insert(all.end(), p.begin(), p.end()); plucks++;
            }
        }
        for (size_t i = 0; i < all.size(); i += 256) h.process(all.data() + i, nullptr, (int)std::min<size_t>(256, all.size() - i));
        check(h.hits.load() == (uint32_t)plucks, "36 plucks at three loudnesses give 36 hits (got " + std::to_string(h.hits.load()) + ")");
    }
    // 1b) control: quiet noise (-66 dBFS) and silence give no hits
    {
        HitFinder h; h.prepare(sr);
        std::vector<float> n((size_t)(5 * sr)); std::normal_distribution<float> g(0, 0.0005f);
        for (auto &x : n) x = g(rng);
        h.process(n.data(), nullptr, (int)n.size());
        std::vector<float> z((size_t)sr, 0.f); h.process(z.data(), nullptr, (int)z.size());
        check(h.hits.load() == 0, "quiet room noise and silence give no hits (got " + std::to_string(h.hits.load()) + ")");
    }
    // 1c) a pluck before the last one has died (he forgets to wait) is still a new hit, if it is louder
    {
        HitFinder h; h.prepare(sr);
        auto a = pluck(sr, 52, 0.05f, 0.8), b = pluck(sr, 52, 0.4f, 1.5);
        a.insert(a.end(), b.begin(), b.end());
        h.process(a.data(), nullptr, (int)a.size());
        check(h.hits.load() == 2, "a hard pluck over a ringing soft one is a second hit (got " + std::to_string(h.hits.load()) + ")");
    }
    // 1d) the hit's loudness: a hard take reads louder than a soft one
    {
        HitFinder h; h.prepare(sr);
        auto s = pluck(sr, 46, 0.03f, 1.0); h.process(s.data(), nullptr, (int)s.size()); float soft = h.lastPeakDb.load();
        auto l = pluck(sr, 46, 0.45f, 1.0); h.process(l.data(), nullptr, (int)l.size()); float hard = h.lastPeakDb.load();
        check(hard - soft > 18 && std::fabs(soft - (-30.5f)) < 3, "soft " + std::to_string(soft) + " dB, hard " + std::to_string(hard) + " dB");
    }
    // 2) every pitched line: a pluck of its note judges Counted; a pluck a fifth away judges WrongNote (the control)
    {
        int right = 0, wrong = 0, lines = 0;
        for (int i = 0; i < kLineCount; i++) {
            const Line &ln = kLines[i];
            if (ln.midi < 0) { check(judge(ln, 50) == Verdict::Counted && judge(ln, -1) == Verdict::Counted, std::string(ln.cue) + ": no pitch check, any hit counts"); continue; }
            lines++;
            for (int off : {0, -5}) {
                frosttune::Analyser a; a.prepare(sr); frosttune::Tracker tr;
                auto p = pluck(sr, ln.midi + off, 0.2f, 4.0); p.resize((size_t)(0.4 * sr));   // a 4 s ring, judged on its first 0.4 s
                frosttune::Tracker::Out o{};
                double t = 0;
                for (size_t k = 0; k < p.size(); k += 1600) {   // a window tick every 1/30 s
                    a.push(p.data() + k, nullptr, (int)std::min<size_t>(1600, p.size() - k)); t += 1.0 / 30;
                    if (t > 0.05) o = tr.update(a.analyse(), t);
                }
                int heard = o.pitched ? frosttune::nearest(o.hz, 440).midi : -1;
                Verdict v = judge(ln, heard);
                if (off == 0) right += v == Verdict::Counted;
                else wrong += v == Verdict::WrongNote;
                if ((off == 0) != (v == Verdict::Counted)) printf("      %s %+d: heard %d\n", ln.cue, off, heard);
            }
        }
        check(right == lines, "every pitched line's own note is counted (" + std::to_string(right) + "/" + std::to_string(lines) + ")");
        check(wrong == lines, "a note a fourth below is refused on every pitched line (" + std::to_string(wrong) + "/" + std::to_string(lines) + ")");
    }
    // 3) the sheet itself: 30 lines, 169 takes, dynamics in thirds
    check(kLineCount == 30 && totalTakes() == 169, "30 lines, " + std::to_string(totalTakes()) + " takes");
    check(loudFor(kLines[0], 2) == Loud::Soft && loudFor(kLines[0], 3) == Loud::Medium && loudFor(kLines[0], 8) == Loud::Hard
          && loudFor(kLines[13], 1) == Loud::Medium && loudFor(kLines[22], 0) == Loud::Any, "takes go soft, medium, hard");
    check(takesDone(1, 2) == 11 && takesDone(kLineCount, 0) == 169, "takes done counts lines before plus this line's");
    printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
