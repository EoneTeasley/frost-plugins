// The grade for a re-cut of his checkerboard Hagstrom's 17-minute take: every one-shot against the 189 the 2026-11-23
// scripts made (reference/hagstrom-2026-11-23/cut-report.txt). tools/cuttest.cpp (the cutter alone, told which part of
// the take is which note) and tools/sessiontest.cpp (the take played into the recording session as if live) are both
// graded by this one file, so "the same one-shots" means the same seven checks.
#pragma once
#include "../src/cutter.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace hagstrom {

inline int ok = 0, bad = 0;
inline void check(bool c, const std::string &what) { if (c) ok++; else { bad++; printf("FAIL %s\n", what.c_str()); } }

// where the take is (the one-shots in his library were cut from it)
inline std::string takePath() {
    return std::string(getenv("HOME")) + "/Music/FL Samples/My Acoustic Guitar/0 Full takes/Take 4 - the whole list, 17 min (the one-shots are cut from this).wav";
}
// the reference, beside the tool that is running
inline std::string referencePath(const char *argv0) {
    const std::string self = argv0, dir = self.rfind('/') == std::string::npos ? "." : self.substr(0, self.rfind('/'));
    return dir + "/../reference/hagstrom-2026-11-23/cut-report.txt";
}

// The two plucks a re-cut is allowed to add: real ones the scripts dropped because their one reading 120 ms in heard
// another note. 469.68 s is an E4 (read A2; Frost Tuner's three readings: A2, E4, E4; its spectrum peaks at 328 Hz).
// 667.82 s is a soft E5 (read A2, the sixth below; the three readings: A2, E5; its spectrum peaks at 661 Hz with
// 1320 Hz above it, the same as the E5s at 675 and 681 s), and the scripts' table of times began the E5 part at 668 s,
// 0.18 s after it. Any other extra fails.
inline constexpr double kAllowedExtra[] = {469.68, 667.82};
// soft / medium / hard are thirds of a group, so a group that gained a pluck re-ranks. The expected changes, and no
// others: the E4 at 471.26 s medium -> soft, and the E5 at 685.77 s soft -> medium.
struct WordChange { const char *group; double start; const char *was, *now; };
inline constexpr WordChange kWordChanges[] = {{"E4", 471.26, "medium", "soft"}, {"E5", 685.77, "soft", "medium"}};

// Two plucks the scripts kept are refused by the note judge, because the pitch finder never reads their note in its
// own octave: a C#5 at 654.85 s (read C#4, B1, C#4) and a weak B5 harmonic at 994.08 s (15 clear readings, G and A
// mostly, the name B only as B3 and B1). The 2026-11-23 scripts did not check octaves, nor a harmonic's note at all. Both
// tools keep these two BY HAND and say so: tools/cuttest in its table, tools/sessiontest by pressing +1 TAKE ("count it
// anyway") on seeing these words. Everything else he played passes by itself, the weak E5 harmonic at 963.35 s
// included (read every 20 ms, E5 turns up in 4 of its 17 clear readings).
struct ByHand { double at; const char *what; const char *words; };
inline constexpr ByHand kKeptByHand[] = {
    {654.85, "C#5 (read an octave low: C#4, B1, C#4)", "HEARD C#4, an octave under C#5: not counted."},
    {994.08, "Harmonic B5 (never read as B5: B3 and B1)", "HEARD B3, 2 octaves under B5: not counted."},
};
inline const ByHand *keptByHand(double t) { for (const ByHand &k : kKeptByHand) if (std::fabs(t - k.at) < 0.03) return &k; return nullptr; }

// Seven checks. `shots` are named and levelled (nameOneShots), in the order played.
inline void grade(const std::vector<frostsampler::OneShot> &shots, double rate, const std::string &refPath) {
    // The reference: each of the scripts' one-shots, by folder, start, length, level (dBFS after its group's gain) and
    // soft/medium/hard. A cut is the same one-shot when it is in the same folder and starts within 10 ms of it.
    struct Ref { std::string folder, group, word; double start, len, db; bool hit = false; };
    std::vector<Ref> ref; std::ifstream f(refPath); std::string line;
    auto wordOf = [](const std::string &n) { for (const char *w : {"soft", "medium", "hard"}) if (n.find(std::string("(") + w + ")") != std::string::npos) return std::string(w); return std::string(); };
    while (std::getline(f, line)) {
        std::istringstream ss(line); std::string path, a, b, d;
        if (!std::getline(ss, path, '\t') || !std::getline(ss, a, '\t') || !std::getline(ss, b, '\t') || !std::getline(ss, d, '\t')) continue;
        size_t sl = path.rfind('/'); std::string folder = path.substr(0, sl), name = path.substr(sl + 1);
        std::string group = name; { size_t k = name.size(); for (size_t i = 0; i + 2 < name.size(); i++) if (name[i] == ' ' && isdigit(name[i + 1]) && isdigit(name[i + 2])) { k = i; } group = name.substr(0, k); }
        ref.push_back({folder, group, wordOf(name), atof(a.c_str()), atof(b.c_str()), atof(d.c_str())});
    }
    printf("reference: %zu one-shots\n", ref.size());
    check(ref.size() == 189, "the reference has its 189 one-shots");

    struct Mine { const frostsampler::OneShot *c; double start, len, db; const Ref *r = nullptr; };
    std::vector<Mine> mine;
    for (auto &c : shots) mine.push_back({&c, c.start / rate, (double)(c.end - c.start) / rate, 20 * std::log10(c.peak * c.gain)});
    for (auto &m : mine) for (auto &r : ref) if (!r.hit && r.folder == m.c->folder && std::fabs(r.start - m.start) <= 0.01) { r.hit = true; m.r = &r; break; }
    int matched = 0, extrasOk = 0, extrasBad = 0;
    for (auto &r : ref) if (r.hit) matched++; else printf("  missing: %s %s at %.2f s\n", r.folder.c_str(), r.group.c_str(), r.start);
    for (auto &m : mine) if (!m.r) {
        bool allowed = false; for (double t : kAllowedExtra) if (std::fabs(m.c->onset / rate - t) <= 0.02) allowed = true;
        printf("  %s: %s/%s at %.2f s\n", allowed ? "added (allowed)" : "ADDED", m.c->folder.c_str(), m.c->file.c_str(), m.start);
        (allowed ? extrasOk : extrasBad)++;
    }
    // A group's gain sets its loudest one-shot to -1 dBFS, so a group that gained a louder pluck moves every level in it
    // by the same amount: levels are compared after taking out each group's median offset.
    std::map<std::string, std::vector<double>> off;
    for (auto &m : mine) if (m.r) off[m.c->group].push_back(m.db - m.r->db);
    std::map<std::string, double> med;
    for (auto &[g, v] : off) { std::sort(v.begin(), v.end()); med[g] = v[v.size() / 2]; }
    int lenOk = 0, dbOk = 0, wordOk = 0, worded = 0; double worstLen = 0, worstDb = 0;
    for (auto &m : mine) if (m.r) {
        double dl = std::fabs(m.len - m.r->len), dd = std::fabs(m.db - m.r->db - med[m.c->group]);
        worstLen = std::max(worstLen, dl); worstDb = std::max(worstDb, dd);
        if (dl <= 0.01) lenOk++; else printf("  length off %.3f s: %s (%.2f vs %.2f)\n", dl, m.c->file.c_str(), m.len, m.r->len);
        if (dd <= 0.2) dbOk++; else printf("  level off %.2f dB: %s\n", dd, m.c->file.c_str());
        if (!m.r->word.empty()) { worded++; if (m.c->file.find("(" + m.r->word + ")") != std::string::npos) wordOk++; else printf("  now %s, was %s: %s at %.2f s\n", m.c->file.c_str(), m.r->word.c_str(), m.c->group.c_str(), m.start); }
    }
    for (auto &[g, v] : med) if (std::fabs(v) > 0.05) printf("  group %s moved %.2f dB (it gained a louder pluck)\n", g.c_str(), v);
    printf("matched %d/%zu, lengths within 10 ms %d, levels within 0.2 dB %d, soft/medium/hard the same %d/%d, added %d allowed + %d not\n",
           matched, ref.size(), lenOk, dbOk, wordOk, worded, extrasOk, extrasBad);
    printf("worst: length %.4f s, level %.3f dB\n", worstLen, worstDb);
    check(matched == (int)ref.size(), "every one of the scripts' one-shots is cut again, in its folder, within 10 ms of its start");
    check(extrasBad == 0, "no pluck added except the two known ones (an E4 at 469.68 s, an E5 at 667.82 s)");
    check(lenOk == matched, "every length within 10 ms (the reference is written to 10 ms)");
    check(dbOk == matched, "every level within 0.2 dB (after its group's offset)");
    int expected = 0; const int wanted = (int)(sizeof(kWordChanges) / sizeof(kWordChanges[0]));
    for (auto &m : mine) if (m.r && !m.r->word.empty() && m.c->file.find("(" + m.r->word + ")") == std::string::npos)
        for (const WordChange &w : kWordChanges)
            if (m.c->group == w.group && std::fabs(m.start - w.start) < 0.02 && m.r->word == w.was && m.c->file.find(std::string("(") + w.now + ")") != std::string::npos) expected++;
    check(wordOk == worded - wanted && expected == wanted, "soft/medium/hard the same but for the two expected changes (E4 at 471.26 s medium -> soft, E5 at 685.77 s soft -> medium)");
    double worstOff = 0; for (auto &[g, v] : med) worstOff = std::max(worstOff, std::fabs(v));
    check(worstOff <= 0.05, "no group's levels moved as a whole (worst " + std::to_string(worstOff) + " dB)");
}

}  // namespace hagstrom
