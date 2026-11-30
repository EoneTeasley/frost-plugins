// FROST ACOUSTIC BASS, offline: a note list through the engine into a WAV file. Nothing is played aloud.
//   render <notes.csv> <out.wav> [sound=<id>] [tail=<s>] [rate=<Hz>] [<knob>=<value> ...]
//   notes.csv: "start_s,end_s,key,velocity" a line (a header line is skipped). Knobs by the names in kKnobNames below.
// Writes 32-bit float stereo (nothing clips in the file) and prints the peak (over 0 dBFS would clip in FL).
#include "../src/abass.hpp"
#include "../../FrostSuite/kit/wav.hpp"   // frost::wav::writeChannels, the suite's one WAV writer
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "render <notes.csv> <out.wav> [sound=id] [tail=s] [rate=Hz] [knob=value ...]\n"); return 2; }
    std::map<std::string, std::string> opt;
    for (int i = 3; i < argc; i++) { std::string a = argv[i]; const size_t eq = a.find('='); if (eq == std::string::npos) { fprintf(stderr, "not name=value: %s\n", argv[i]); return 2; } opt[a.substr(0, eq)] = a.substr(eq + 1); }
    const double rate = opt.count("rate") ? atof(opt["rate"].c_str()) : 48000, tail = opt.count("tail") ? atof(opt["tail"].c_str()) : 1.5;
    abass::Engine eng; eng.prepare(rate, 0);
    if (opt.count("sound")) {
        int found = -1; for (int s = 0; s < abass::kNumSounds; s++) if (opt["sound"] == abass::kSounds[s].id) found = s;
        if (found < 0) { fprintf(stderr, "no sound called %s\n", opt["sound"].c_str()); return 2; }
        eng.setSound(found);
    }
    // row.<field>=<value> plays the chosen row with that field changed (tools/fit.py); late=<x> scales its lateness
    static abass::Sound row = eng.row(); bool own = false;
    std::map<std::string, float *> field = {{"soft", &row.soft}, {"pluckAt", &row.pluckAt}, {"ring", &row.ring}, {"topRing", &row.topRing},
        {"lowCutHz", &row.lowCutHz}, {"highCutHz", &row.highCutHz}, {"buzz", &row.buzz}, {"finger", &row.finger}, {"thump", &row.thump},
        {"squeeze", &row.squeeze}, {"trimDb", &row.trimDb}, {"life", &row.life}, {"lateMs", &row.lateMs}};
    for (int m = 0; m < abass::kModes; m++) for (int j = 0; j < 3; j++) {
        static std::string names[abass::kModes * 3]; names[m * 3 + j] = "m" + std::to_string(m) + (j == 0 ? "hz" : j == 1 ? "q" : "db");
        field[names[m * 3 + j]] = j == 0 ? &row.modes[m].hz : j == 1 ? &row.modes[m].q : &row.modes[m].db;
    }
    for (auto it = opt.begin(); it != opt.end();) {
        if (it->first.rfind("row.", 0) == 0) {
            auto f = field.find(it->first.substr(4)); if (f == field.end()) { fprintf(stderr, "no row field %s\n", it->first.c_str()); return 2; }
            *f->second = (float)atof(it->second.c_str()); own = true; it = opt.erase(it);
        } else if (it->first == "late") { eng.lateScale = (float)atof(it->second.c_str()); it = opt.erase(it); }
        else ++it;
    }
    if (own) eng.useRow(&row);
    abass::Knobs &k = eng.knobs;
    std::map<std::string, float *> knob = {{"volume", &k.volumeDb}, {"body", &k.body}, {"boom", &k.boomDb}, {"bright", &k.bright}, {"ring", &k.ring},
                                          {"buzz", &k.buzz}, {"finger", &k.finger}, {"squeeze", &k.squeeze}, {"release", &k.release}, {"pluck", &k.pluck},
                                          {"latems", &k.lateMs}, {"life", &k.life}, {"bendrange", &k.bendRange}};
    for (auto &[name, value] : opt) {
        if (name == "sound" || name == "tail" || name == "rate") continue;
        auto it = knob.find(name); if (it == knob.end()) { fprintf(stderr, "no knob called %s\n", name.c_str()); return 2; }
        *it->second = (float)atof(value.c_str());
    }
    struct Event { long frame; int key, vel; };
    std::vector<Event> events; double end = 0;
    FILE *f = fopen(argv[1], "r"); if (!f) { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }
    for (char buf[512]; fgets(buf, sizeof buf, f);) {
        double t0, t1; int key, vel;
        if (sscanf(buf, "%lf,%lf,%d,%d", &t0, &t1, &key, &vel) != 4) continue;
        events.push_back({lround(t0 * rate), key, vel}); events.push_back({lround(t1 * rate), key, 0}); end = std::max(end, t1);
    }
    fclose(f);
    std::stable_sort(events.begin(), events.end(), [](const Event &a, const Event &b) { return a.frame < b.frame || (a.frame == b.frame && a.vel < b.vel); });
    const long frames = lround((end + tail) * rate);
    std::vector<float> left(frames), right(frames);
    size_t e = 0;
    for (long at = 0; at < frames;) {   // FL's 208-sample buffers, cut at each event
        while (e < events.size() && events[e].frame <= at) { const Event &x = events[e++]; if (x.vel) eng.noteOn(x.key, x.vel); else eng.noteOff(x.key); }
        long stop = std::min(frames, at + 208); if (e < events.size()) stop = std::min(stop, std::max(at + 1, events[e].frame));
        eng.process(&left[at], &right[at], (int)(stop - at)); at = stop;
    }
    double peak = 0, sum = 0; for (float v : left) { peak = std::max(peak, (double)std::fabs(v)); sum += (double)v * v; }
    if (!frost::wav::writeChannels(argv[2], {left, right}, rate, frost::wav::Format::float32)) { fprintf(stderr, "cannot write %s\n", argv[2]); return 2; }
    printf("%s: %zu notes, %.1f s, peak %.1f dBFS, rms %.1f dBFS\n", argv[2], events.size() / 2, frames / rate, 20 * std::log10(peak + 1e-12), 10 * std::log10(sum / std::max(1L, frames) + 1e-20));
    return 0;
}
