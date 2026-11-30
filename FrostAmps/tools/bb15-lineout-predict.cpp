// The Bassbreaker 15's LOW structure, small signal, straight from the service manual's parts (BB15-NOTES.md), solved by
// nodal analysis: input volts -> the LINE OUT's volts. Printed beside his recorded takes (dB, each re its own 1 kHz).
#include "~/RiderProjects/PedalCircuits/tools/testkit.hpp"
#include <cstdio>
#include <map>
#include <string>
using testkit::cd;
static double taper(double r, double atHalf) { double k = 2 * std::log(1 / atHalf - 1); return (std::exp(k * r) - 1) / (std::exp(k) - 1); }
struct K { double gain = .5, bass = .5, mid = .5, treb = .5, master = .5; bool bright = false, cab = true; };
struct Mna {                                    // tiny nodal builder: node names, admittances, current sources
    std::map<std::string, int> id; std::vector<std::vector<cd>> Y; std::vector<cd> I;
    int n(const std::string &s) { if (s == "0") return -1; auto it = id.find(s); if (it != id.end()) return it->second; int k = (int)id.size(); id[s] = k; for (auto &r : Y) r.push_back(0); Y.push_back(std::vector<cd>(k + 1, 0)); I.push_back(0); return k; }
    void y(const std::string &a, const std::string &b, cd g) { int i = n(a), j = n(b); if (i >= 0) Y[i][i] += g; if (j >= 0) Y[j][j] += g; if (i >= 0 && j >= 0) { Y[i][j] -= g; Y[j][i] -= g; } }
    void R(const std::string &a, const std::string &b, double r) { y(a, b, 1.0 / std::max(r, 1.0)); }
    void C(const std::string &a, const std::string &b, double c, cd s) { y(a, b, s * c); }
    void src(const std::string &a, cd e, cd z) { y(a, "0", 1.0 / z); I[n(a)] += e / z; }      // a voltage e behind impedance z
    cd solve(const std::string &out) { return testkit::csolve(Y, I)[n(out)]; }
};
// a 12AX7 stage: open-circuit gain and output impedance with a partly bypassed cathode
static void stage(cd s, double mu, double rp, double Ra, double Rk, double Ck, cd &A, cd &Z) {
    const cd Zk = Rk / (1.0 + s * Rk * Ck), d = Ra + rp + (mu + 1) * Zk; A = -mu * Ra / d; Z = Ra * (rp + (mu + 1) * Zk) / d;
}
static cd lineOut(double f, const K &k) {
    const cd s(0, 2 * M_PI * f); const double mu = 100, rp = 65e3, miller = 1.7e-12 * 58 + 2.3e-12;
    cd A1, Z1, A2, Z2; stage(s, mu, rp, 100e3, 1.5e3, 2.2e-6, A1, Z1); stage(s, mu, rp, 100e3, 1.2e3, 47e-6, A2, Z2);
    Mna a; a.src("P1", A1, Z1); a.C("P1", "N1", 2.2e-9, s); a.R("N1", "0", 1.1e6); a.R("N1", "T", 47e3);
    const double g = taper(k.gain, .15); a.R("T", "W", 250e3 * (1 - g)); a.R("W", "0", 250e3 * g);
    if (k.bright) a.C("N1", "W", 470e-12, s); else { a.C("N1", "BR", 470e-12, s); a.R("BR", "W", 4.7e6); }
    a.R("W", "0", 1.65e6);                                        // R117 // R5
    a.R("W", "G5", 10e3); a.C("G5", "0", miller, s);              // V5-B's grid, always on the wiper
    a.R("W", "0", 510e3); a.R("W", "D", 270e3); a.R("D", "0", 270e3); a.R("D", "G4A", 100e3); a.C("G4A", "0", miller, s);   // S1-A in LOW: V4-A's divider
    a.R("W", "0", 235e3); a.R("W", "G4B", 68e3); a.C("G4B", "0", miller, s);                                                 // S1-B in LOW: V4-B
    const cd vg = a.solve("G4B");
    Mna d; d.src("P2", A2 * vg, Z2); d.C("P2", "IN", 22e-9, s); d.R("IN", "0", 1e6);
    const double t = taper(k.treb, .30), b = taper(k.bass, .05), m = taper(k.mid, .10), v = taper(k.master, .15);
    d.C("IN", "TT", 470e-12, s); d.R("TT", "TW", 250e3 * (1 - t)); d.R("TW", "TB", 250e3 * t);
    d.R("IN", "S", 47e3); d.C("S", "TB", 47e-9, s); d.R("TB", "MB", 1e6 * b); d.C("S", "MB", 22e-9, s); d.R("MB", "0", 25e3 * m);
    d.R("TW", "MT", 270e3); d.C("MT", "X", 6.8e-9, s); d.R("X", "0", 100e3);
    d.R("MT", "MW", 250e3 * (1 - v)); d.R("MW", "0", 250e3 * v); d.R("MW", "0", 1e6);
    cd o = d.solve("MW") / 23.0;
    if (k.cab) { const double wh = 2 * M_PI * 89, wl = 2 * M_PI * 4500; o *= (s * s) / (s * s + s * wh / 1.2 + wh * wh) * (wl * wl) / (s * s + s * wl / 1.1 + wl * wl); }
    return o;
}
static double dB(double v) { return 20 * std::log10(std::max(v, 1e-12)); }
int main(int argc, char **) {
    const double fr[] = {50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000};
    // his takes' "sweep high" readings at the same frequencies (dB re the file), Structure LOW
    const double t1[] = {-42.6, -36.6, -33.5, -29.7, -27.9, -27.7, -28.1, -28.4, -29.1, -30.4, -31.8, -33.1, -34.1, -33.9, -33.0, -31.7, -30.5, -29.5, -28.7, -28.5, -29.8, -33.1, -37.7, -42.4, -47.1, -52.2};
    const double t3[] = {-38.9, -31.8, -26.6, -22.5, -20.9, -20.5, -20.6, -20.8, -21.4, -22.5, -23.7, -25.0, -25.9, -25.7, -24.8, -23.5, -22.4, -21.4, -20.7, -20.6, -22.1, -25.6, -30.4, -35.4, -40.5, -46.3};
    const double t4[] = {-42.4, -50.5, -34.0, -30.0, -28.7, -28.3, -28.8, -29.2, -29.8, -31.2, -32.5, -33.6, -34.2, -33.4, -31.7, -29.2, -26.9, -24.6, -22.5, -20.9, -21.0, -23.2, -26.9, -30.9, -35.2, -40.2};
    const double t5[] = {-39.7, -40.8, -29.9, -26.9, -26.4, -27.1, -27.7, -28.6, -29.3, -29.1, -28.6, -27.6, -26.1, -24.6, -23.1, -21.6, -20.2, -19.1, -18.1, -17.7, -18.8, -22.1, -26.7, -31.5, -36.4, -42.0};
    const double t12[] = {-41.7, -28.6, -22.3, -18.0, -16.5, -16.0, -16.2, -16.6, -17.5, -18.6, -20.0, -21.5, -22.5, -22.5, -21.5, -20.2, -19.0, -17.9, -17.0, -16.8, -18.1, -21.5, -26.2, -31.1, -36.2, -41.9};
    const double t2[] = {-46.1, -44.1, -49.5, -43.9, -39.7, -42.5, -41.3, -42.3, -43.5, -44.8, -46.0, -47.9, -49.1, -48.9, -47.9, -46.4, -45.1, -43.9, -43.0, -42.6, -43.8, -46.7, -51.2, -55.4, -58.5, -61.9};
    struct Row { const char *name; const double *take; K k; };
    K k1, k3, k4, k5, k12, k2; k3.gain = .8; k4.bright = true; k5.bass = k5.mid = k5.treb = 1; k12.master = .8; k2.gain = .2;
    const Row rows[] = {{"take 1  all at noon", t1, k1}, {"take 2  gain 9 o'clock", t2, k2}, {"take 3  gain 3 o'clock", t3, k3}, {"take 4  bright", t4, k4}, {"take 5  tones up", t5, k5}, {"take 12 master 3 o'clock", t12, k12}};
    const double ref = dB(std::abs(lineOut(1000, k1))), tref = t1[13];           // one offset for everything: take 1 at 1 kHz
    if (argc > 1) {                 // the chart's numbers: measured then predicted, takes 1, 4, 5, 100 Hz to 16 kHz
        for (int r : {0, 3, 4}) { for (int i = 3; i < 26; i++) printf("%.2f ", rows[r].take[i] - tref); printf("\n"); for (int i = 3; i < 26; i++) printf("%.2f ", dB(std::abs(lineOut(fr[i], rows[r].k))) - ref); printf("\n"); }
        return 0;
    }
    for (int cab = 1; cab >= 0; cab--) {
        printf("\nCABINET EMULATION %s in the model (all levels re take 1 at 1 kHz; amp measured / schematic predicted / difference)\n", cab ? "IN" : "OUT");
        for (auto &r : rows) {
            K k = r.k; k.cab = cab; double worst = 0, sum = 0; int n = 0; printf("%-26s", r.name);
            for (int i = 3; i < 26; i++) { const double meas = r.take[i] - tref, pred = dB(std::abs(lineOut(fr[i], k))) - ref + (cab ? 0 : dB(std::abs(lineOut(1000, k1))) - dB(std::abs(lineOut(1000, [&]{ K q = k1; q.cab = false; return q; }())))); worst = std::max(worst, std::fabs(meas - pred)); sum += std::fabs(meas - pred); n++;
                if (i % 3 == 0) printf(" %5.0f: %+5.1f/%+5.1f", fr[i], meas, pred); }
            printf("   | 100 Hz-16 kHz: mean %.1f dB off, worst %.1f\n", sum / n, worst);
        }
    }
}
