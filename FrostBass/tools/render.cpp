// FROST FUNK BASS, offline: a list of notes through the engine into a WAV. Nothing is played aloud.
//   render <notes.csv> <out.wav> [--sound id] [--tail s] [--set knob=value ...]   (notes: "start_s,end_s,key,velocity" a line)
// 32-bit float stereo (nothing clips in the file); the peak is printed (over 0 dBFS would clip in FL).
#include "../src/bass.hpp"
#include "../../FrostSuite/kit/wav.hpp"   // frost::wav::writeChannels, the suite's one WAV writer
#include <cstdio>
#include <cstdlib>
#include <string>
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "render <notes.csv> <out.wav> [--sound id] [--tail s] [--set knob=value]\n"); return 2; }
    const int sr = 48000; double tail = 1.0; fbass::Engine e; e.prepare(sr, 0);
    struct Named { const char *name; float *at; };
    fbass::Knobs &k = e.knobs;
    const Named knobs[] = {{"volume", &k.volumeDb}, {"quack", &k.quack}, {"sweep", &k.sweep}, {"speed", &k.speed}, {"bright", &k.bright}, {"sub", &k.sub},
                           {"octave", &k.octave}, {"drive", &k.drive}, {"squeeze", &k.squeeze}, {"release", &k.release}, {"filter", &k.filter}, {"middle", &k.middle}};
    for (int i = 3; i + 1 < argc; i += 2) {
        std::string opt = argv[i], val = argv[i + 1];
        if (opt == "--tail") tail = atof(val.c_str());
        else if (opt == "--thumb") e.thumbTry = (float)atof(val.c_str());   // try a thumb length (ms) on any sound
        else if (opt == "--middle") e.middleTry = (float)atof(val.c_str());   // 0: leave the sound's middle cut out
        else if (opt == "--sound") { int found = -1; for (int s = 0; s < fbass::kNumSounds; s++) if (val == fbass::kSounds[s].id) found = s;
                                     if (found < 0) { fprintf(stderr, "no sound called %s\n", val.c_str()); return 2; } e.setSound(found); }
        else if (opt == "--set") { size_t eq = val.find('='); bool ok = false;
                                   for (auto &n : knobs) if (eq != std::string::npos && val.substr(0, eq) == n.name) { *n.at = (float)atof(val.c_str() + eq + 1); ok = true; }
                                   if (!ok) { fprintf(stderr, "no knob in %s\n", val.c_str()); return 2; } }
        else { fprintf(stderr, "unknown option %s\n", opt.c_str()); return 2; }
    }
    struct Ev { long at; int key, vel; }; std::vector<Ev> ev; double last = 0;
    FILE *in = fopen(argv[1], "r"); if (!in) { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }
    char line[1024]; double a, b; int key, vel;
    while (fgets(line, sizeof line, in)) if (sscanf(line, "%lf,%lf,%d,%d", &a, &b, &key, &vel) == 4) { ev.push_back({lround(a * sr), key, vel}); ev.push_back({lround(b * sr), key, 0}); last = std::max(last, b); }
    fclose(in);
    std::stable_sort(ev.begin(), ev.end(), [](const Ev &x, const Ev &y) { return x.at != y.at ? x.at < y.at : x.vel < y.vel; });
    const long total = lround((last + tail) * sr); std::vector<float> L(total), R(total);
    size_t next = 0; double peak = 0, power = 0;
    for (long pos = 0; pos < total;) {
        for (; next < ev.size() && ev[next].at <= pos; next++) ev[next].vel ? e.noteOn(ev[next].key, ev[next].vel) : e.noteOff(ev[next].key);
        long until = std::min({total, pos + 208, next < ev.size() ? std::max(pos + 1, ev[next].at) : total});
        e.process(L.data() + pos, R.data() + pos, (int)(until - pos)); pos = until;
    }
    for (float v : L) { peak = std::max(peak, (double)std::fabs(v)); power += (double)v * v; }
    if (!frost::wav::writeChannels(argv[2], {L, R}, sr, frost::wav::Format::float32)) { fprintf(stderr, "cannot write %s\n", argv[2]); return 2; }
    printf("%s: %zu notes, %.1f s, peak %.1f dBFS, rms %.1f dBFS\n", argv[2], ev.size() / 2, (double)total / sr, 20 * log10(peak + 1e-12), 10 * log10(power / total + 1e-20));
    return 0;
}
