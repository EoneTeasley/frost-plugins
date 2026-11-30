#include <cstdio>
#include <cmath>
#include <vector>
#include <string>
// prints an SVG: his amp's measured line-out response (solid) against the schematic's prediction (dashed), three takes
int main(int argc, char **argv) {
    const double fr[] = {100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000};
    std::vector<std::vector<double>> v; double x;
    FILE *f = fopen(argv[1], "r"); std::vector<double> row; int c = 0;
    while (fscanf(f, "%lf", &x) == 1) { row.push_back(x); if (++c == 23) { v.push_back(row); row.clear(); c = 0; } }
    const char *names[] = {"TAKE 1: everything at noon", "TAKE 4: BRIGHT in", "TAKE 5: Bass, Middle, Treble all the way up"};
    const double W = 1700, H = 1700, L = 110, R = 40, ph = 420, gap = 90, top = 140;
    printf("<svg xmlns='http://www.w3.org/2000/svg' width='%.0f' height='%.0f' viewBox='0 0 %.0f %.0f'><rect width='100%%' height='100%%' fill='#101114'/>", W, H, W, H);
    printf("<text x='%.0f' y='60' fill='#fff' font-family='Avenir Next Condensed' font-weight='800' font-size='44'>YOUR BASSBREAKER 15 AGAINST FENDER'S OWN SCHEMATIC</text>", L);
    printf("<text x='%.0f' y='104' fill='#f3ead3' font-family='Avenir Next Condensed' font-weight='600' font-size='26'>Thick solid = your amp, recorded.  Thin dashed = predicted from the service manual's part values, nothing adjusted.  Structure LOW, line out.</text>", L);
    auto X = [&](double hz) { return L + (W - L - R) * std::log(hz / 100) / std::log(160); };
    for (int p = 0; p < 3; p++) {
        const double y0 = top + p * (ph + gap), lo = -22, hi = 20; auto Y = [&](double db) { return y0 + ph * (hi - db) / (hi - lo); };
        printf("<rect x='%.0f' y='%.0f' width='%.0f' height='%.0f' fill='#17181c' stroke='#555'/>", L, y0, W - L - R, ph);
        for (double db = -20; db <= 20; db += 10) printf("<line x1='%.0f' x2='%.0f' y1='%.1f' y2='%.1f' stroke='#444'/><text x='%.0f' y='%.1f' fill='#ddd' font-family='Avenir Next Condensed' font-size='22' text-anchor='end'>%+.0f dB</text>", L, W - R, Y(db), Y(db), L - 10, Y(db) + 7, db);
        for (double hz : {100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0}) printf("<line x1='%.1f' x2='%.1f' y1='%.0f' y2='%.0f' stroke='#444'/><text x='%.1f' y='%.0f' fill='#ddd' font-family='Avenir Next Condensed' font-size='22' text-anchor='middle'>%s</text>", X(hz), X(hz), y0, y0 + ph, X(hz), y0 + ph + 28, hz >= 1000 ? (std::to_string((int)(hz / 1000)) + " kHz").c_str() : (std::to_string((int)hz) + " Hz").c_str());
        std::string m, q; double worst = 0, sum = 0;
        for (int i = 0; i < 23; i++) { char b[64]; snprintf(b, 64, "%s%.1f,%.1f", i ? " L" : "M", X(fr[i]), Y(v[2 * p][i])); m += b; snprintf(b, 64, "%s%.1f,%.1f", i ? " L" : "M", X(fr[i]), Y(v[2 * p + 1][i])); q += b;
            worst = std::max(worst, std::fabs(v[2 * p][i] - v[2 * p + 1][i])); sum += std::fabs(v[2 * p][i] - v[2 * p + 1][i]); }
        printf("<path d='%s' fill='none' stroke='#ffffff' stroke-width='7' stroke-linejoin='round'/>", m.c_str());
        printf("<path d='%s' fill='none' stroke='#ffd27a' stroke-width='3.5' stroke-dasharray='14 9'/>", q.c_str());
        printf("<text x='%.0f' y='%.0f' fill='#fff' font-family='Avenir Next Condensed' font-weight='700' font-size='30'>%s</text>", L + 18, y0 + ph - 56, names[p]);
        printf("<text x='%.0f' y='%.0f' fill='#f3ead3' font-family='Avenir Next Condensed' font-weight='600' font-size='26' >on average %.1f dB apart, at worst %.1f dB</text>", L + 18, y0 + ph - 20, sum / 23, worst);
    }
    printf("</svg>\n");
}
