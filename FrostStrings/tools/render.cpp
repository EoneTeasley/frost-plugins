// FROST STRINGS, offline: a list of notes through the engine into a WAV file. Nothing is played aloud.
//   render <notes.csv> <out.wav> [--sound id] [--tail s] [--rate hz] [--from s] [--set knob=value ...] [--row "name=value,name=value"]
// notes: "start_s,end_s,key,velocity" a line; a line that is not four numbers is skipped (headings, remarks). --from s:
// the list is in the record's own time and the file starts at that second of it. --set names a knob as au/fs_params.h does (its `key`). --row changes
// numbers of the sound's row for this render only (the fit uses it; the names are the fields of src/sounds.hpp, and
// band0..band9). 32-bit float stereo; prints the peak (over 0 dBFS clips in FL).
#include "../src/strings.hpp"
#include "../au/fs_params.h"
#include "row_fields.hpp"
#include "../../FrostSuite/kit/wav.hpp"   // the suite's one WAV writer
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

struct Stroke { long at; int key, vel; };

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "render <notes.csv> <out.wav> [--sound id] [--tail s] [--rate hz] [--from s] [--set knob=value] [--row name=value,...]\n"); return 2; }
    double rate = 48000, tail = 2.5, origin = 0; int which = 0; unsigned long long seedNo = 0; fstr::Knobs knobs; fstr::Sound row = fstr::kSounds[0]; std::string rowEdits;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string opt = argv[i], val = argv[i + 1];
        if (opt == "--tail") tail = atof(val.c_str());
        else if (opt == "--rate") rate = atof(val.c_str());
        else if (opt == "--from") origin = atof(val.c_str());
        else if (opt == "--row") rowEdits += (rowEdits.empty() ? "" : ",") + val;
        else if (opt == "--seed") seedNo = strtoull(val.c_str(), nullptr, 10);   // another seating of the players (0: the plugin's own)
        else if (opt == "--sound") {
            which = -1;
            for (int s = 0; s < fstr::kNumSounds; s++) if (val == fstr::kSounds[s].id) which = s;
            if (which < 0) { fprintf(stderr, "no sound called %s\n", val.c_str()); return 2; }
        } else if (opt == "--set") {
            const size_t eq = val.find('='); const FsParamSpec *hit = nullptr;
            for (const FsParamSpec &p : kFsParams) if (eq != std::string::npos && val.compare(0, eq, p.key) == 0 && eq == std::string(p.key).size()) hit = &p;
            if (!hit) { fprintf(stderr, "no knob in %s\n", val.c_str()); return 2; }
            knobs.*(hit->lands) = (float)atof(val.c_str() + eq + 1);
        } else { fprintf(stderr, "unknown option %s\n", opt.c_str()); return 2; }
    }
    row = fstr::kSounds[which];
    if (!rowEdits.empty()) { const std::string bad = fstr::editRow(row, rowEdits); if (!bad.empty()) { fprintf(stderr, "no row number in %s\n", bad.c_str()); return 2; } }
    fstr::Engine engine;
    if (!rowEdits.empty()) engine.tryRow(&row);     // before prepare(): the room is made from the row
    engine.prepare(rate, which); engine.knobs = knobs;
    if (seedNo) engine.reseed(seedNo);

    std::vector<Stroke> strokes; double last = 0;
    FILE *in = fopen(argv[1], "r"); if (!in) { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }
    char text[1024]; double from, to; int key, vel;
    while (fgets(text, sizeof text, in)) {
        if (sscanf(text, "%lf,%lf,%d,%d", &from, &to, &key, &vel) != 4) continue;
        from -= origin; to -= origin; if (to <= 0) continue;
        from = std::max(0.0, from);
        strokes.push_back({lround(from * rate), key, vel}); strokes.push_back({lround(to * rate), key, 0});
        last = std::max(last, to);
    }
    fclose(in);
    // (key-ups before key-downs at the same sample, so a repeated key is let go and then bowed again)
    std::stable_sort(strokes.begin(), strokes.end(), [](const Stroke &a, const Stroke &b) { return a.at < b.at || (a.at == b.at && a.vel < b.vel); });
    const long total = lround((last + tail) * rate);
    std::vector<std::vector<float>> out(2, std::vector<float>(total));
    size_t next = 0;
    for (long pos = 0; pos < total;) {
        for (; next < strokes.size() && strokes[next].at <= pos; next++) {
            if (strokes[next].vel) engine.noteOn(strokes[next].key, strokes[next].vel); else engine.noteOff(strokes[next].key);
        }
        long until = std::min(total, pos + 208);   // FL's buffer
        if (next < strokes.size()) until = std::min(until, std::max(pos + 1, strokes[next].at));
        engine.process(out[0].data() + pos, out[1].data() + pos, (int)(until - pos));
        pos = until;
    }
    double peak = 0, power = 0;
    for (auto &side : out) for (float v : side) { peak = std::max(peak, (double)std::fabs(v)); power += (double)v * v; }
    if (!frost::wav::writeChannels(argv[2], out, rate, frost::wav::Format::float32)) { fprintf(stderr, "cannot write %s\n", argv[2]); return 2; }
    printf("%s: %zu notes, %.1f s, peak %.1f dBFS, rms %.1f dBFS\n", argv[2], strokes.size() / 2, total / rate, 20 * log10(peak + 1e-12), 10 * log10(power / (2.0 * total) + 1e-20));
    return 0;
}
