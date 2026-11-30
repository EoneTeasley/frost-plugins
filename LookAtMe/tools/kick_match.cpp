// Frost Trap's kick (its own code) beside LOOK AT ME's KICK sounds on the key that gives the kit's pitch. Both are
// low-passed at 1 kHz (the click is noise: same recipe, different random numbers) and compared over the first 1.2 s.
// Prints the correlation and the level difference; the control plays the same sound with HOW IT IS MADE = REAL.
#include "../../FrostTrap/src/trap_kit.hpp"
#include <cstdio>
#include <string>
static const double SR = 48000;
static std::vector<double> lowpass(std::vector<double> x) { double a = 0, b = 0, k = 1 - std::exp(-2 * trap::kPi * 1000.0 / SR); for (auto &v : x) { a += k * (v - a); b += k * (a - b); v = b; } return x; }
int main() {
    const char *names[4] = {"KICK BOOM", "KICK PUNCH", "KICK HARD", "KICK SUB"};
    const double base[4] = {46, 52, 48, 41};
    int fails = 0;
    for (int y = 0; y < 4; y++) {
        trap::Voice tv; tv.start(trap::kKick, 1.0, 0, 1, nullptr, 12345, y);
        const int n = (int)(1.2 * SR);
        std::vector<double> kit(n); for (int i = 0; i < n; i++) kit[i] = tv.run(SR);
        int idx = -1; for (int i = 0; i < f808::kNumPresets; i++) if (std::string(f808::kPresets[i].name) == names[y]) idx = i;
        const double m = 69 + 12 * std::log2(base[y] / 440.0); const int note = (int)std::lround(m);
        double r[2], lv[2];
        for (int c = 0; c < 2; c++) {
            f808::Engine e; e.prepare(SR); f808::presetValues(idx, e.p); e.p[f808::kTune] = (float)(m - note);
            e.p[f808::kVolume] = (float)(std::string(f808::kPresets[idx].name) == "KICK HARD" ? -0.97 : 0.0);   // the kit's own level (the presets play 3 dB under it)
            if (c) e.p[f808::kMode] = 0;
            e.noteOn(note, 1.0f);
            std::vector<double> ours(n); for (int i = 0; i < n; i++) ours[i] = e.next();
            // the 808 engine's output runs ~1 sample late through its 4x filter; line up on the best lag up to 2 ms
            auto a = lowpass(kit), b = lowpass(ours); double best = -2; int bl = 0;
            for (int lag = 0; lag < 96; lag++) { double sab = 0, saa = 0, sbb = 0; for (int i = 0; i + lag < n; i++) { sab += a[i] * b[i + lag]; saa += a[i] * a[i]; sbb += b[i + lag] * b[i + lag]; } double rr = sab / std::sqrt(saa * sbb); if (rr > best) { best = rr; bl = lag; } }
            double ea = 0, eb = 0; for (int i = 0; i + bl < n; i++) { ea += a[i] * a[i]; eb += b[i + bl] * b[i + bl]; }
            r[c] = best; lv[c] = 10 * std::log10(eb / ea);
        }
        const bool ok = r[0] > 0.98 && std::fabs(lv[0]) < 1.0 && !(r[1] > 0.98 && std::fabs(lv[1]) < 1.0);
        fails += !ok;
        printf("%-11s note %d tune %+.2f  KICK: match %.4f, level %+.2f dB   control REAL: match %.4f, level %+.2f dB   %s\n", names[y], note, m - note, r[0], lv[0], r[1], lv[1], ok ? "ok" : "FAIL");
    }
    return fails;
}
