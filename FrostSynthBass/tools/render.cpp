// FROST SYNTH BASS, offline: a list of notes through the engine into a WAV file. Nothing is played aloud.
//   render <notes.csv> <out.wav> [--sound id] [--tail s] [--set knob=value ...] [--row "name=value,name=value"]
// notes: "start_s,end_s,key,velocity" a line. --row changes numbers of the sound's row for this render only (the fit
// uses it; the names are the fields of src/sounds.hpp). 32-bit float stereo; prints the peak (over 0 dBFS clips in FL).
#include "../src/synth.hpp"
#include "../../FrostSuite/kit/wav.hpp"   // the suite's one WAV writer
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

struct Field { const char *name; float fsyn::Sound::*at; };
static const Field kFields[] = {
    {"saw", &fsyn::Sound::saw}, {"pulse", &fsyn::Sound::pulse}, {"width", &fsyn::Sound::width}, {"underDb", &fsyn::Sound::underDb},
    {"underSquare", &fsyn::Sound::underSquare}, {"apartCents", &fsyn::Sound::apartCents}, {"startHz", &fsyn::Sound::startHz}, {"restHz", &fsyn::Sound::restHz},
    {"openHz", &fsyn::Sound::openHz}, {"peak", &fsyn::Sound::peak}, {"riseMs", &fsyn::Sound::riseMs}, {"fallMs", &fsyn::Sound::fallMs},
    {"follow", &fsyn::Sound::follow}, {"bassLoss", &fsyn::Sound::bassLoss}, {"onMs", &fsyn::Sound::onMs}, {"offMs", &fsyn::Sound::offMs},
    {"sag", &fsyn::Sound::sag}, {"sagMs", &fsyn::Sound::sagMs}, {"glideMs", &fsyn::Sound::glideMs}, {"fresh", &fsyn::Sound::fresh},
    {"touch", &fsyn::Sound::touch}, {"drive", &fsyn::Sound::drive}, {"thinHz", &fsyn::Sound::thinHz}, {"trimDb", &fsyn::Sound::trimDb},
    {"glideHeld", &fsyn::Sound::glideHeld}, {"bandLow", &fsyn::Sound::bandLow},
    {"glideRate", &fsyn::Sound::glideRate}, {"bendKeys", &fsyn::Sound::bendKeys},
    {"glideTouch", &fsyn::Sound::glideTouch}, {"sinkOct", &fsyn::Sound::sinkOct}, {"sinkMs", &fsyn::Sound::sinkMs}, {"dipHz", &fsyn::Sound::dipHz}, {"dipDb", &fsyn::Sound::dipDb}, {"dipQ", &fsyn::Sound::dipQ}};
struct KnobName { const char *name; float fsyn::Knobs::*at; };
static const KnobName kKnobs[] = {
    {"volume", &fsyn::Knobs::volumeDb}, {"glide", &fsyn::Knobs::glide}, {"cutoff", &fsyn::Knobs::cutoff}, {"peak", &fsyn::Knobs::peak},
    {"sweep", &fsyn::Knobs::sweep}, {"fall", &fsyn::Knobs::fall}, {"under", &fsyn::Knobs::under}, {"apart", &fsyn::Knobs::apart},
    {"drive", &fsyn::Knobs::drive}, {"weight", &fsyn::Knobs::weight}, {"release", &fsyn::Knobs::release}, {"tune", &fsyn::Knobs::tune}};

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "render <notes.csv> <out.wav> [--sound id] [--tail s] [--set knob=value] [--row name=value,...]\n"); return 2; }
    const int sr = 48000; double tail = 0.6; fsyn::Engine engine; engine.prepare(sr, 0);
    fsyn::Sound row = fsyn::kSounds[0]; bool changed = false;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string opt = argv[i], val = argv[i + 1];
        if (opt == "--tail") tail = atof(val.c_str());
        else if (opt == "--sound") {
            int found = -1; for (int s = 0; s < fsyn::kNumSounds; s++) if (val == fsyn::kSounds[s].id) found = s;
            if (found < 0) { fprintf(stderr, "no sound called %s\n", val.c_str()); return 2; }
            engine.setSound(found); row = fsyn::kSounds[found];
        } else if (opt == "--set") {
            const size_t eq = val.find('='); bool ok = false;
            for (auto &k : kKnobs) if (eq != std::string::npos && val.substr(0, eq) == k.name) { engine.knobs.*k.at = (float)atof(val.c_str() + eq + 1); ok = true; }
            if (!ok) { fprintf(stderr, "no knob in %s\n", val.c_str()); return 2; }
        } else if (opt == "--row") {
            size_t from = 0;
            while (from < val.size()) {
                size_t to = val.find(',', from); if (to == std::string::npos) to = val.size();
                const std::string one = val.substr(from, to - from); const size_t eq = one.find('='); bool ok = false;
                for (auto &f : kFields) if (eq != std::string::npos && one.substr(0, eq) == f.name) { row.*f.at = (float)atof(one.c_str() + eq + 1); ok = true; }
                if (!ok) { fprintf(stderr, "no row number in %s\n", one.c_str()); return 2; }
                from = to + 1; changed = true;
            }
        } else { fprintf(stderr, "unknown option %s\n", opt.c_str()); return 2; }
    }
    if (changed) engine.tryRow(&row);
    struct Ev { long at; int key, vel; }; std::vector<Ev> ev; double last = 0;
    FILE *in = fopen(argv[1], "r"); if (!in) { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }
    char line[1024]; double a, b; int key, vel;
    while (fgets(line, sizeof line, in))
        if (sscanf(line, "%lf,%lf,%d,%d", &a, &b, &key, &vel) == 4) { ev.push_back({lround(a * sr), key, vel}); ev.push_back({lround(b * sr), key, 0}); last = std::max(last, b); }
    fclose(in);
    std::stable_sort(ev.begin(), ev.end(), [](const Ev &x, const Ev &y) { return x.at != y.at ? x.at < y.at : x.vel < y.vel; });
    const long total = lround((last + tail) * sr); std::vector<float> L(total), R(total);
    size_t next = 0; double peak = 0, power = 0;
    for (long pos = 0; pos < total;) {
        while (next < ev.size() && ev[next].at <= pos) { ev[next].vel ? engine.noteOn(ev[next].key, ev[next].vel) : engine.noteOff(ev[next].key); next++; }
        const long until = std::min({total, pos + 208, next < ev.size() ? std::max(pos + 1, ev[next].at) : total});
        engine.process(L.data() + pos, R.data() + pos, (int)(until - pos)); pos = until;
    }
    for (float v : L) { peak = std::max(peak, (double)std::fabs(v)); power += (double)v * v; }
    if (!frost::wav::writeChannels(argv[2], {L, R}, sr, frost::wav::Format::float32)) { fprintf(stderr, "cannot write %s\n", argv[2]); return 2; }
    printf("%s: %zu notes, %.1f s, peak %.1f dBFS, rms %.1f dBFS\n", argv[2], ev.size() / 2, (double)total / sr, 20 * log10(peak + 1e-12), 10 * log10(power / total + 1e-20));
    return 0;
}
