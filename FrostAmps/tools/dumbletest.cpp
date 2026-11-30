// Checks for the Dumble SSS #002 engine (src/dumble.hpp). Built and run by au/build-dumble.sh (TEST=1), or:
//   cd tools && clang++ -std=c++17 -O2 -arch arm64 dumbletest.cpp -o ../au/build-dumble/dumbletest && ../au/build-dumble/dumbletest
// Modes (no argument = all):
//   ops      operating points vs the drawing's annotated voltages
//   stack    tone stack + VOLUME/BRIGHT/DEEP/MIC: engine vs a small-signal solve of the drawing's OWN netlist
//   filter   HIGH x LOW, all 49 positions, same reference
//   preamp   V1A grid -> phase-inverter grid, the whole preamp with both local feedback loops
//   control  the same comparisons with one engine part deliberately wrong: they MUST fail
//   power    clean headroom: THD vs input level through the whole engine; the 100 W fit of the plate load
//   cpu      cost at FL's 208-sample buffer sliced 2..208, steady and with a knob moving every slice
//   safety   silence, huge input, NaN, sample rates
#include "../src/dumble.hpp"
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>

using cd = std::complex<double>;
using namespace dumble;
static int fails = 0;
static bool quiet = false;
#define CHECK(cond, ...) do { bool c_ = (cond); if (!c_) fails++; if (!c_ || !quiet) { printf(c_ ? "  ok:   " : "  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static std::string here;   // directory of this source, for the netlist path

// ------------------------------------------------------------------ small-signal numbers of a triode at a current
struct SS { double gm, rp; };
static SS ssAt(const parts::Triode &t, double vpk, double ip) {
    double vgk = parts::rootInc([&](double v) { return parts::triodeIp(t, vpk, v) - ip; }, -40, 5), h = 1e-3;
    double gm = (parts::triodeIp(t, vpk, vgk + h) - parts::triodeIp(t, vpk, vgk - h)) / (2 * h);
    double gp = (parts::triodeIp(t, vpk + h, vgk) - parts::triodeIp(t, vpk - h, vgk)) / (2 * h);
    return {gm, 1 / gp};
}
static SS ssStage(const parts::Stage &s) { return {s.gm, s.rp}; }

// ------------------------------------------------------------------ reference: the drawing's netlist, small signal
struct Knobs { double vol = 5, treb = 5, mid = 5, bass = 5; int bright = 0, deep = 0, mic = 0, high = 1, low = 1; };

struct Ref {
    struct E { std::string name, kind, value, spice; std::vector<std::pair<std::string, std::string>> pins; };
    std::vector<E> els;
    std::map<std::string, SS> tube;
    void load(const std::string &path) {
        std::ifstream f(path); std::string line;
        if (!f) { printf("cannot open %s\n", path.c_str()); exit(2); }
        while (std::getline(f, line)) {
            std::vector<std::string> col; std::string c; std::istringstream ss(line);
            while (std::getline(ss, c, '\t')) col.push_back(c);
            if (col.size() < 5) continue;
            E e{col[0], col[1], col[2], col[3], {}};
            std::istringstream ps(col[4]); std::string t;
            while (ps >> t) { auto q = t.find('='); e.pins.push_back({t.substr(0, q), t.substr(q + 1)}); }
            els.push_back(e);
        }
    }
    // a value with LTspice suffixes, and the drawing's unit slips fixed (see schematics/dumble-sss-002/SOURCE.md)
    static double num(std::string s, char kind) {
        for (size_t p; (p = s.find("\xC2\xB5")) != std::string::npos;) s.replace(p, 2, "u");
        size_t i = 0; double v = std::stod(s, &i); std::string suf = s.substr(i);
        for (auto &ch : suf) ch = (char)tolower(ch);
        if (suf.rfind("meg", 0) == 0) return v * 1e6;
        if (suf.empty()) { if (kind == 'C' && v < 1) return v * 1e-6; return v; }      // ".047" means 0.047 uF
        switch (suf[0]) {
            case 'k': return v * 1e3;
            case 'm': return kind == 'R' ? v * 1e6 : v * 1e-3;                            // "1m" resistor means 1 MOhm
            case 'u': return v * 1e-6; case 'n': return v * 1e-9; case 'p': return v * 1e-12;
        }
        return v;
    }
    static std::string field(const std::string &s, const std::string &key) {
        size_t p = 0;
        for (;; p++) { p = s.find(key + "=", p); if (p == std::string::npos) return ""; if (p == 0 || s[p - 1] == ' ' || s[p - 1] == '{') break; }
        p += key.size() + 1; auto q = s.find_first_of(" }", p);
        std::string v = s.substr(p, q - p); if (!v.empty() && v[0] == '{') v = v.substr(1);
        return v;
    }
    // node voltages at f for a 1 V source on the guitar input
    std::map<std::string, cd> solve(double f, const Knobs &k) const {
        std::map<std::string, int> id; std::vector<std::string> grounded = {"GND", "HT1", "HT2", "HT3", "HT4", "HT6", "HT-A", "BIAS", "OUTPUT"};
        auto node = [&](const std::string &n) -> int {
            for (auto &g : grounded) if (n == g) return -1;
            auto it = id.find(n); if (it != id.end()) return it->second;
            int i = (int)id.size(); id[n] = i; return i;
        };
        struct St { int a, b; cd y; }; std::vector<St> ys;
        struct Gm { int p, k, g, kk; double gm; }; std::vector<Gm> gms;
        std::string inNode; int extra = 0;
        cd s(0, 2 * M_PI * f);
        auto Y = [&](const std::string &a, const std::string &b, cd y) { ys.push_back({node(a), node(b), y}); };
        auto wip = [&](const std::string &w) -> double {
            if (w == "TREB") return k.treb / 10; if (w == "BASS") return k.bass / 10; if (w == "MID") return k.mid / 10;
            if (w == "VOL") return k.vol / 10; if (w == "REVSEND") return 1; if (w == "REVRET") return 1; if (w == "BIAS") return 0.4;
            return std::stod(w);
        };
        auto set = [&](const std::string &v) -> int {
            std::string n = field(v, "SET");
            if (n == "BRIGHT") return k.bright; if (n == "DEEP") return k.deep ? 0 : 1;   // drawing: 0 = Deep On
            if (n == "GUITARMIC") return k.mic; if (n == "REV") return 1;                // reverb OFF (tank not modelled)
            if (n == "ACCENT") return 0; return 0;
        };
        for (auto &e : els) {
            auto pin = [&](const std::string &p) { for (auto &q : e.pins) if (q.first == p) return q.second; return std::string(); };
            const std::string &K = e.kind;
            if (K == "res") Y(e.pins[0].second, e.pins[1].second, 1.0 / num(e.value, 'R'));
            else if (K == "cap") Y(e.pins[0].second, e.pins[1].second, s * num(e.value, 'C'));
            else if (K == "ind") {
                double L = num(e.value, 'L'), rs = 0; std::string sp = field(e.spice, "Rser"); if (!sp.empty()) rs = num(sp, 'R');
                std::string mid = "_" + e.name; Y(e.pins[0].second, mid, 1.0 / (s * L)); Y(mid, e.pins[1].second, rs > 0 ? cd(1 / rs) : cd(1e6));
            } else if (K == "potentiometer_standard") {
                double rt = num(field(e.value, "Rtot"), 'R'), w = std::min(0.99999, std::max(1e-5, wip(field(e.value, "wiper"))));
                bool pw = e.spice.find("Rtap") != std::string::npos;
                double rwb = pw ? rt * std::pow(w, std::log(num(field(e.spice, "Rtap"), 'R') / rt) / std::log(num(field(e.spice, "tap"), 'X'))) : rt * w;
                Y(pin("A"), pin("W"), 1.0 / std::max(1e-3, rt - rwb)); Y(pin("W"), pin("B"), 1.0 / std::max(1e-3, rwb));
            } else if (K == "spst") { if (set(e.value) == 1) Y(e.pins[0].second, e.pins[1].second, 1e3); }
            else if (K == "spdt") { int S = set(e.value); Y(pin("c"), S ? pin("2") : pin("3"), 1e3); }
            else if (K == "dpdt") { int S = set(e.value); Y(pin("1a"), S ? pin("2a") : pin("3a"), 1e3); Y(pin("1b"), S ? pin("2b") : pin("3b"), 1e3); }
            else if (K == "Switch7Pos1Pole") { int pos = e.name == "High" ? k.high : k.low; Y(pin("com"), pin(std::to_string(pos)), 1e3); }
            else if (K == "voltage") { if (e.value.find("SINE") != std::string::npos) inNode = e.pins[0].second; }
            else if (K == "triode") {
                auto it = tube.find(e.name); SS t = it != tube.end() ? it->second : SS{0, 1e9};
                std::string P = pin("P"), G = pin("G"), Kk = pin("K");
                Y(P, Kk, 1 / t.rp); gms.push_back({node(P), node(Kk), node(G), node(Kk), t.gm});
                Y(G, Kk, s * 2.3e-12); Y(G, P, s * 2.4e-12); Y(P, Kk, s * 0.9e-12);   // Koren CCG, CGP, CCP (5751 = 7025)
            }
            // bv, transformers, tetrodes, the bias pot: the reverb tank and power stage, not part of these checks
        }
        int in = node(inNode); (void)extra;
        int n = (int)id.size();
        std::vector<cd> A(n * (n + 1), 0.0);
        auto at = [&](int r, int c) -> cd & { return A[r * (n + 1) + c]; };
        for (int i = 0; i < n; i++) at(i, i) += 1e-12;
        for (auto &y : ys) { if (y.a >= 0) at(y.a, y.a) += y.y; if (y.b >= 0) at(y.b, y.b) += y.y;
                             if (y.a >= 0 && y.b >= 0) { at(y.a, y.b) -= y.y; at(y.b, y.a) -= y.y; } }
        for (auto &g : gms) {   // current gm*(vg - vk) flows plate -> cathode inside the tube
            if (g.p >= 0) { if (g.g >= 0) at(g.p, g.g) += g.gm; if (g.kk >= 0) at(g.p, g.kk) -= g.gm; }
            if (g.k >= 0) { if (g.g >= 0) at(g.k, g.g) -= g.gm; if (g.kk >= 0) at(g.k, g.kk) += g.gm; }
        }
        at(in, in) += 1e6; at(in, n) = 1e6;                 // ideal 1 V source on the input node
        for (int c = 0; c < n; c++) {
            int p = c; for (int r = c + 1; r < n; r++) if (std::abs(at(r, c)) > std::abs(at(p, c))) p = r;
            if (p != c) for (int j = 0; j <= n; j++) std::swap(at(p, j), at(c, j));
            for (int r = c + 1; r < n; r++) { cd q = at(r, c) / at(c, c); if (q != 0.0) for (int j = c; j <= n; j++) at(r, j) -= q * at(c, j); }
        }
        std::vector<cd> x(n);
        for (int i = n - 1; i >= 0; i--) { cd t = at(i, n); for (int j = i + 1; j < n; j++) t -= at(i, j) * x[j]; x[i] = t / at(i, i); }
        std::map<std::string, cd> v; for (auto &q : id) v[q.first] = x[q.second];
        return v;
    }
    std::string grid(const std::string &tubeName) const {
        for (auto &e : els) if (e.name == tubeName) for (auto &p : e.pins) if (p.first == "G") return p.second;
        return "";
    }
};

// small-signal numbers for every triode in the drawing, from the engine's own operating points
static void tubesFor(Ref &r) {
    const Amp &a = Amp::get();
    r.tube["U1"] = ssStage(a.v1a); r.tube["U4"] = ssStage(a.v1b); r.tube["U37"] = ssStage(a.v2a);
    r.tube["U20"] = ssStage(a.rev20); r.tube["U28"] = ssStage(a.rev28); r.tube["U39"] = ssStage(a.rev39);
    r.tube["U38"] = ssAt(parts::k7025, a.ht4 - a.v2a.vp - 1.5, (a.v2a.vp + 1.5) / 100e3);
    r.tube["U40"] = ssAt(parts::k7025, a.ht4 - a.rev39.vp - 1.5, (a.rev39.vp + 1.5) / 100e3);
    double it, vp1, vp2; a.piSolve(0, vp1, vp2, it);
    double vk = 19090 * it;
    r.tube["U6"] = ssAt(parts::k7025, vp1 - vk, it / 2); r.tube["U7"] = ssAt(parts::k7025, vp2 - vk, it / 2);
    r.tube["U12"] = ssAt(parts::k7025, a.ht2 + 45, 0.00134); r.tube["U13"] = r.tube["U12"];
    // U25/U26 (reverb drive into the tank transformer) are left dead: the tank is not part of these checks
}

// ------------------------------------------------------------------ engine side: complex ratio between two probes
static void applyKnobs(Engine &e, const Knobs &k) {
    e.set(pVolume, k.vol); e.set(pTreble, k.treb); e.set(pMiddle, k.mid); e.set(pBass, k.bass);
    e.set(pBright, k.bright); e.set(pDeep, k.deep); e.set(pInput, k.mic); e.set(pHigh, k.high - 1); e.set(pLow, k.low - 1);
}
// run a small sine at f through a fresh engine; return the probe phasors (g1, g2, g3, pi)
typedef void (*Mutator)(Engine &);
static std::array<cd, 4> engineAt(double f, const Knobs &k, Mutator mut = nullptr, double fs = 48000) {
    Engine e; e.prepare(fs, 256); applyKnobs(e, k);
    float dummy = 0; e.process(&dummy, &dummy, 0);            // apply knobs
    if (mut) mut(e);
    double fs2 = 2 * fs; int settle = (int)(0.25 * fs), cycles = std::max(20, (int)(0.1 * f));
    int meas = (int)std::lround(cycles * fs / f);             // base samples
    std::vector<double> pb((size_t)(settle + meas + 8) * 2 * 4);
    e.probe = pb.data(); e.probeCap = (int)pb.size();
    std::vector<float> x(settle + meas);
    for (size_t i = 0; i < x.size(); i++) x[i] = (float)(1e-4 * std::sin(2 * M_PI * f * i / fs));
    for (size_t i = 0; i < x.size(); i += 208) e.process(&x[i], &x[i], (int)std::min<size_t>(208, x.size() - i));
    std::array<cd, 4> out{};
    int h0 = settle * 2, hn = meas * 2;
    for (int i = 0; i < hn; i++) {
        cd w = std::polar(1.0, -2 * M_PI * f * (h0 + i) / fs2);
        for (int c = 0; c < 4; c++) out[c] += pb[(size_t)(h0 + i) * 4 + c] * w;
    }
    return out;
}
static double db(cd v) { return 20 * std::log10(std::abs(v) + 1e-300); }
static const double FREQS[] = {31.5, 50, 80, 125, 200, 315, 500, 800, 1250, 2000, 3150, 5000, 8000, 12500};

// compare ratio probe[b]/probe[a] with ref V(nb)/V(na). Returns the worst error as a share of its limit: 1 dB up to
// 5 kHz, 2 dB above (the two local feedback loops run one 2x-rate sample late and the Miller loads are first-order, so
// the top two octaves get a looser line; measured: with the loops off the 8-12.5 kHz error falls from 1.5 to 1.1 dB).
static double compare(const Ref &r, const Knobs &k, int pa, int pb, const std::string &na, const std::string &nb, Mutator mut, std::string *detail) {
    double worst = 0, refMax = -1e9; std::vector<double> re, en;
    for (double f : FREQS) {
        auto v = r.solve(f, k); auto p = engineAt(f, k, mut);
        double R = db(v.at(nb) / v.at(na)), E = db(p[pb] / p[pa]);
        re.push_back(R); en.push_back(E); refMax = std::max(refMax, R);
    }
    char buf[64]; std::string d;
    for (size_t i = 0; i < re.size(); i++) {
        if (re[i] > refMax - 50) worst = std::max(worst, std::fabs(re[i] - en[i]) / (FREQS[i] > 5000 ? 2.0 : 1.0));
        snprintf(buf, sizeof buf, " %g:%+.1f/%+.1f", FREQS[i], re[i], en[i]); d += buf;
    }
    if (detail) *detail = d;
    return worst;
}

static Ref loadRef() { Ref r; r.load(here + "../schematics/dumble-sss-002/SSS-No-002.tsv"); tubesFor(r); return r; }

static std::string kname(const Knobs &k) {
    char b[160]; snprintf(b, sizeof b, "vol %g treb %g mid %g bass %g%s%s%s hi %d lo %d", k.vol, k.treb, k.mid, k.bass,
                          k.bright ? " BRIGHT" : "", k.deep ? " DEEP" : "", k.mic ? " MIC" : "", k.high, k.low);
    return b;
}
static std::vector<Knobs> stackSettings() {
    std::vector<Knobs> v; Knobs d; v.push_back(d);
    auto add = [&](double vol, double t, double m, double b, int br = 0, int dp = 0, int mic = 0) {
        Knobs k; k.vol = vol; k.treb = t; k.mid = m; k.bass = b; k.bright = br; k.deep = dp; k.mic = mic; v.push_back(k); };
    add(5, 10, 5, 5); add(5, 0, 5, 5); add(5, 5, 10, 5); add(5, 5, 0, 5); add(5, 5, 5, 10); add(5, 5, 5, 0);
    add(5, 10, 10, 10); add(5, 0, 0, 0); add(2, 5, 5, 5); add(8, 5, 5, 5); add(10, 5, 5, 5);
    add(3, 5, 5, 5, 1); add(5, 5, 5, 5, 0, 1); add(5, 5, 5, 5, 0, 0, 1); add(7, 6, 4, 7, 1, 1, 1);
    return v;
}

static int runStack(const Ref &r, Mutator mut, bool report) {
    int bad = 0; std::string g1 = r.grid("U1"), g2 = r.grid("U4");
    for (auto &k : stackSettings()) {
        std::string d; double w = compare(r, k, 0, 1, g1, g2, mut, &d);
        if (w > 1.0) bad++;
        if (report) CHECK(w <= 1.0, "stack %-48s worst %.2f of limit", kname(k).c_str(), w);
        if (report && w > 1.0) printf("        ref/engine dB:%s\n", d.c_str());
    }
    return bad;
}
static int runFilter(const Ref &r, Mutator mut, bool report) {
    int bad = 0, n = 0; double mx = 0; std::string g2 = r.grid("U4"), g3 = r.grid("U37");
    for (int hi = 1; hi <= 7; hi++) for (int lo = 1; lo <= 7; lo++) {
        Knobs k; k.high = hi; k.low = lo;
        std::string d; double w = compare(r, k, 1, 2, g2, g3, mut, &d);
        if (w > 1.0) bad++;
        n++; mx = std::max(mx, w);
        if (report) CHECK(w <= 1.0, "filter high %d low %d worst %.2f of limit", hi, lo, w);
        if (report && w > 1.0) printf("        ref/engine dB:%s\n", d.c_str());
    }
    if (report) printf("  %d positions compared, %d over the limit, worst %.2f of limit\n", n, bad, mx);
    return bad;
}

static void modeOps() {
    printf("== ops: operating points\n");
    const Amp &a = Amp::get();
    printf("  supplies: HT1 %.1f  HT2 %.1f  HT3 %.1f  HT4 %.1f  HT-A %.1f V\n", a.ht1, a.ht2, a.ht3, a.ht4, a.hta);
    auto st = [](const char *n, const parts::Stage &s) { printf("  %-5s Ip %.2f mA  Vp %.1f  Vk %.2f  gm %.2f mA/V  rp %.1fk  gain %.1f\n", n, s.ip * 1e3, s.vp, s.vk, s.gm * 1e3, s.rp / 1e3, s.gainFixedK()); };
    st("V1A", a.v1a); st("V1B", a.v1b); st("V2A", a.v2a);
    double it, p1, p2; a.piSolve(0, p1, p2, it);
    printf("  PI tail %.2f mA, plates %.1f / %.1f V; 6L6 bias %.1f V for %.0f mA idle; driver follower gain %.3f\n", it * 1e3, p1, p2, a.vbias, a.idleMa, a.cfGainDrv);
    // drawing's .op annotations (PDF export): 348.79 V four times (the 100k plate-resistor supply) and
    // 208.84 / 207.05 V twice each (the 5751 plates)
    CHECK(std::fabs(a.v1a.vp - 208) < 0.12 * 208, "V1A plate %.1f V vs drawing's 207-209 V (12%%)", a.v1a.vp);
    CHECK(std::fabs(a.hta - 348.8) < 0.12 * 348.8, "V1 supply %.1f V vs drawing's 348.8 V (12%%)", a.hta);
    CHECK(a.vbias < -30 && a.vbias > -60, "6L6 grid bias %.1f V is in the 4x6L6 Fender-style range (-30..-60)", a.vbias);
}

static void modePower() {
    printf("== power: clean headroom\n");
    // 1. the static power stage alone: THD of a sine through the closed-loop curve, and the plate-load fit
    auto watts5 = [](const Amp &a, double thdTarget) {
        auto thd = [&](double A, double &w) {
            const int N = 1024; cd h[12] = {};
            for (int i = 0; i < N; i++) { double y = a.closedLoop(A * std::sin(2 * M_PI * i / N));
                for (int k = 1; k < 12; k++) h[k] += y * std::polar(1.0, -2 * M_PI * k * i / N); }
            double f1 = 2 * std::abs(h[1]) / N, rest = 0; for (int k = 2; k < 12; k++) rest += std::norm(2.0 * h[k] / (double)N);
            w = f1 * f1 / 2 / 8; return std::sqrt(rest) / f1;
        };
        double lo = 0.01, hi = 60, w = 0;
        for (int i = 0; i < 60; i++) { double m = std::sqrt(lo * hi); if (thd(m, w) < thdTarget) lo = m; else hi = m; }
        thd(lo, w); return w;
    };
    printf("  plate-to-plate load scan (watts into 8 ohms at 5%% THD):");
    for (double raa : {1200.0, 1500.0, 1700.0, 1900.0, 2100.0, 2500.0, 3000.0, 4000.0, 5000.0}) {
        Amp a = Amp::get(); a.raa = raa; a.buildPowerAmp(); printf(" %g:%.0f", raa, watts5(a, 0.05));
    }
    printf("\n");
    const Amp &a = Amp::get();
    double w5 = watts5(a, 0.05), w1 = watts5(a, 0.01);
    CHECK(std::fabs(w5 - 100) < 10, "power stage at the fitted %g ohm load: %.1f W at 5%% THD (documented 100 W)", a.raa, w5);
    printf("  power stage: %.1f W at 1%% THD\n", w1);

    // 2. the whole head: input level for 1% / 5% THD at several VOLUME settings
    for (double vol : {2.0, 4.0, 6.0, 8.0, 10.0}) {
        Knobs k; k.vol = vol;
        double at1 = -1, at5 = -1, w1v = 0, w5v = 0;
        for (double dbv = -50; dbv <= 20; dbv += 1) {
            Engine e; e.prepare(48000, 256); applyKnobs(e, k);
            double amp = std::pow(10, dbv / 20) * std::sqrt(2.0);
            int n = 48000 / 2; std::vector<float> x(n);
            for (int i = 0; i < n; i++) x[i] = (float)(amp * std::sin(2 * M_PI * 1000 * i / 48000.0));
            for (int i = 0; i < n; i += 208) e.process(&x[i], &x[i], std::min(208, n - i));
            const int N = 4800; cd h[16] = {};
            for (int i = 0; i < N; i++) { double y = x[n - N + i] * kSpeakerFS;
                for (int q = 1; q < 16; q++) h[q] += y * std::polar(1.0, -2 * M_PI * 1000 * q * i / 48000.0); }
            double f1 = 2 * std::abs(h[1]) / N, rest = 0; for (int q = 2; q < 16; q++) rest += std::norm(2.0 * h[q] / (double)N);
            double thd = std::sqrt(rest) / f1, w = f1 * f1 / 16;
            if (at1 < -0.5 && thd > 0.01) { at1 = dbv; w1v = w; }
            if (at5 < -0.5 && thd > 0.05) { at5 = dbv; w5v = w; break; }
        }
        printf("  VOLUME %4.1f: 1%% THD at %+5.0f dBV in (%5.1f W out), 5%% THD at %+5.0f dBV in (%5.1f W out)\n", vol, at1, w1v, at5, w5v);
        if (vol == 10.0) CHECK(w5v > 60, "VOLUME 10 reaches %.0f W before 5%% THD (a clean 100 W head clips in the power stage, not the preamp)", w5v);
    }
}

static void modeCpu() {
    printf("== cpu\n");
    auto t0 = std::chrono::steady_clock::now();
    Amp::get();
    double initMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::mt19937 rng(7); std::uniform_int_distribution<int> slice(2, 208);
    for (int automate = 0; automate < 2; automate++) {
        Engine e; t0 = std::chrono::steady_clock::now(); e.prepare(48000, 208);
        double prepMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const int secs = 20, n = 48000 * secs; std::vector<float> x(n);
        for (int i = 0; i < n; i++) x[i] = (float)(0.3 * std::sin(2 * M_PI * 196 * i / 48000.0) * std::exp(-((i % 48000) / 12000.0)));
        t0 = std::chrono::steady_clock::now();
        int i = 0, calls = 0;
        while (i < n) {
            int m = (calls % 4 == 3) ? slice(rng) : 208; m = std::min(m, n - i);
            if (automate) { e.set(pVolume, (float)(5 + 4 * std::sin(calls * 0.01))); e.set(pTreble, (float)(5 + 4 * std::cos(calls * 0.013))); }
            e.process(&x[i], &x[i], m); i += m; calls++;
        }
        double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        double pct = 100 * sec / secs;
        printf("  %s: %.3f %% of one core (%d calls, prepare %.2f ms)\n", automate ? "VOLUME + TREBLE moving every slice" : "steady knobs", pct, calls, prepMs);
        CHECK(pct < (automate ? 3.0 : 1.5), "real-time cost %.3f %% under %.1f %%", pct, automate ? 3.0 : 1.5);
    }
    printf("  first-instance table build (once per FL process): %.0f ms\n", initMs);
    CHECK(initMs < 1500, "table build %.0f ms under 1.5 s", initMs);
}

static void modeSafety() {
    printf("== safety\n");
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        Engine e; e.prepare(fs, 512);
        std::vector<float> z(4096, 0.f); e.process(z.data(), z.data(), 4096);
        double mx = 0; for (float v : z) mx = std::max(mx, (double)std::fabs(v));
        CHECK(mx < 1e-6, "%g Hz: silence in -> %.2g out", fs, mx);
        std::vector<float> big(8192); bool finite = true; double peak = 0;
        for (int i = 0; i < 8192; i++) big[i] = (float)(20 * std::sin(2 * M_PI * 440 * i / fs));
        e.set(pVolume, 10); e.process(big.data(), big.data(), 8192);
        for (float v : big) { finite = finite && std::isfinite(v); peak = std::max(peak, (double)std::fabs(v)); }
        CHECK(finite && peak < 4, "%g Hz: 20 V input at VOLUME 10 stays finite, peak %.2f FS", fs, peak);
    }
}

// each mutation counts the parts it changed; the control fails outright if a mutation found nothing to change
static int mutHits = 0;
static void mutTreble(Engine &e) {                                                                 // C1 360p -> 250p
    for (int i = 0; i < e.stack.ne; i++) if (e.stack.el[i].kind == parts::LinNet::C && e.stack.el[i].v == 360e-12) { e.stack.set(i, 250e-12); mutHits++; break; }
    e.stack.build(1 / e.fs2);
}
static void mutHighCap(Engine &e) {                                                                // HIGH pos 5: 2400p -> 1000p
    for (int i = 0; i < e.filt.ne; i++) if (e.filt.el[i].kind == parts::LinNet::C && e.filt.el[i].v == 2400e-12) { e.filt.set(i, 1000e-12); mutHits++; break; }
    e.filt.build(1 / e.fs2);
}
static void mutNoLoops(Engine &e) { (void)e; }

int main(int argc, char **argv) {
    here = argv[0]; here = __FILE__; here = here.substr(0, here.rfind('/') + 1);
    std::string mode = argc > 1 ? argv[1] : "all";
    bool all = mode == "all";
    if (all || mode == "ops") modeOps();
    if (all || mode == "stack" || mode == "filter" || mode == "preamp" || mode == "control") {
        Ref r = loadRef();
        if (all || mode == "stack") { printf("== stack: engine vs the drawing's netlist (V1A grid -> V1B grid), 31.5 Hz-12.5 kHz, 1 dB to 5 kHz, 2 dB above\n"); runStack(r, nullptr, true); }
        if (all || mode == "filter") { printf("== filter: HIGH x LOW (V1B grid -> V2A grid), 1 dB to 5 kHz, 2 dB above\n"); quiet = true; runFilter(r, nullptr, true); quiet = false; }
        if (all || mode == "preamp") {
            printf("== preamp: V1A grid -> PI grid, both local loops, 1.5 dB\n");
            std::string g1 = r.grid("U1"), pg = r.grid("U6");
            for (auto k : {Knobs{}, Knobs{10, 5, 5, 5}, Knobs{8, 7, 3, 6, 1, 1, 0, 4, 3}, Knobs{3, 5, 5, 5, 0, 0, 1, 7, 7}}) {
                std::string d; double w = compare(r, k, 0, 3, g1, pg, nullptr, &d);
                CHECK(w <= 1.5, "preamp %-48s worst %.2f of limit", kname(k).c_str(), w);
                if (w > 1.5) printf("        ref/engine dB:%s\n", d.c_str());
            }
        }
        if (all || mode == "control") {
            printf("== control: a wrong part in the engine must turn these checks red\n");
            mutHits = 0; int a = runStack(r, mutTreble, false); int ha = mutHits;
            mutHits = 0; int b = runFilter(r, mutHighCap, false); int hb = mutHits;
            CHECK(ha == (int)(stackSettings().size() * std::size(FREQS)) && a > 0, "treble cap 360p -> 250p (applied %d times): %d of %zu stack settings fail", ha, a, stackSettings().size());
            CHECK(hb == (int)(49 * std::size(FREQS)) && b >= 7, "HIGH 2400p -> 1000p (applied %d times): %d of 49 filter positions fail (the 7 at HIGH 5 should)", hb, b);
            int c = runStack(r, mutNoLoops, false);
            CHECK(c == 0, "the do-nothing mutation leaves the stack green (%d fail)", c);
        }
    }
    if (all || mode == "power") modePower();
    if (all || mode == "cpu") modeCpu();
    if (all || mode == "safety") modeSafety();
    printf("\n%s: %d failed\n", fails ? "RED" : "GREEN", fails);
    return fails ? 1 : 0;
}
