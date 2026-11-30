// FROST PIANO, offline: play a list of notes through the engine into a WAV file. Nothing is played aloud.
//   render <notes.csv> <out.wav> [--piano id] [--sr 48000] [--tail 3] [--pedal] [--row name=value ...] [--knob name=value ...]
// notes.csv: one note a line, "start_s,end_s,key,velocity" (extra columns ignored; a first line of words is skipped):
// the shape basic-pitch writes, so a transcribed recording plays straight through.
// --row changes one number of the piano's row for this run only (tools/fit.py tries a row's numbers this way before
// they are typed into src/pianos.hpp): unison drift stretch hardness strike knock ringLow ringMid ringHigh highLoss
// lowCut highCut band0..band7 (dB) drive width roomSize roomDecay roomDamp roomMix trim.
// --bars 888000000 (an organ row only) pulls its nine drawbars to these, 16' first; --perc 0|2|3 sets its percussion.
// --clav name=value (a Clavinet row only) changes one of its own numbers for this run (tools/clav_fit.py): placeA placeB
// levelA levelB brilliant treble medium soft tip thunk ringLow ringHigh topRing mute letGoMs cluck secondCents secondMs
// secondDb splitHz splitUs splitDepth.
// --knob sets a knob: volume tone outOfTune ring release room wobble velocity width hammer, and on a Clavinet its tabs
// clavBrilliant clavTreble clavMedium clavSoft clavAB clavCD (1 = flipped) and clavMute (0..1, added to the row's).
// The file is 32-bit float stereo, so nothing clips in the file; the peak is printed (over 0 dBFS would clip in FL).
#include "../src/piano.hpp"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

static void writeFloatWav(const char *path, const std::vector<float> &L, const std::vector<float> &R, int sr) {
    FILE *f = fopen(path, "wb"); if (!f) { fprintf(stderr, "cannot write %s\n", path); exit(2); }
    uint32_t frames = (uint32_t)L.size(), bytes = frames * 8;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); u32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(3); u16(2); u32((uint32_t)sr); u32((uint32_t)sr * 8); u16(8); u16(32);
    fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < frames; i++) { fwrite(&L[i], 4, 1, f); fwrite(&R[i], 4, 1, f); }
    fclose(f);
}

struct Note { double on, off; int key, vel; };

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "render <notes.csv> <out.wav> [--piano id] [--sr n] [--tail s] [--pedal] [--row k=v] [--knob k=v]\n"); return 2; }
    int sr = 48000, index = 0; double tail = 3; bool pedal = false; std::string bars; int perc = -1;
    std::map<std::string, float> rowSet, knobSet, clavSet;
    for (int i = 3; i < argc; i++) {
        std::string a = argv[i];
        auto pair = [&](std::map<std::string, float> &to) {
            std::string kv = i + 1 < argc ? argv[++i] : ""; size_t eq = kv.find('=');
            if (eq == std::string::npos) { fprintf(stderr, "%s wants name=value\n", a.c_str()); exit(2); }
            to[kv.substr(0, eq)] = (float)atof(kv.c_str() + eq + 1);
        };
        if (a == "--sr" && i + 1 < argc) sr = atoi(argv[++i]);
        else if (a == "--tail" && i + 1 < argc) tail = atof(argv[++i]);
        else if (a == "--pedal") pedal = true;
        else if (a == "--piano" && i + 1 < argc) {
            std::string id = argv[++i]; index = -1;
            for (int p = 0; p < piano::kNumPianos; p++) if (id == piano::kPianos[p].id) index = p;
            if (index < 0) { fprintf(stderr, "no piano called %s\n", id.c_str()); return 2; }
        }
        else if (a == "--row") pair(rowSet);
        else if (a == "--knob") pair(knobSet);
        else if (a == "--clav") pair(clavSet);
        else if (a == "--bars" && i + 1 < argc) { bars = argv[++i]; if (bars.size() != 9 || bars.find_first_not_of("012345678") != std::string::npos) { fprintf(stderr, "--bars wants nine digits 0-8\n"); return 2; } }
        else if (a == "--perc" && i + 1 < argc) perc = atoi(argv[++i]);
        else { fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    std::vector<Note> notes;
    if (FILE *f = fopen(argv[1], "r")) {
        char line[4096];
        while (fgets(line, sizeof line, f)) { Note n; if (sscanf(line, "%lf,%lf,%d,%d", &n.on, &n.off, &n.key, &n.vel) == 4) notes.push_back(n); }
        fclose(f);
    } else { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }
    if (notes.empty()) { fprintf(stderr, "no notes in %s\n", argv[1]); return 2; }

    piano::Engine e;
    e.prepare(sr, index);
    static piano::Registration reg; static piano::Clavinet cl;
    if (!rowSet.empty() || !bars.empty() || perc >= 0 || !clavSet.empty()) {
        piano::Piano p = piano::kPianos[index];
        if (!clavSet.empty()) {
            if (!p.clav) { fprintf(stderr, "--clav is for a Clavinet row\n"); return 2; }
            cl = *p.clav;
            std::map<std::string, float *> at = {{"placeA", &cl.placeA}, {"placeB", &cl.placeB}, {"levelA", &cl.levelA}, {"levelB", &cl.levelB}, {"brilliant", &cl.brilliant},
                {"treble", &cl.treble}, {"medium", &cl.medium}, {"soft", &cl.soft}, {"tip", &cl.tip}, {"thunk", &cl.thunk}, {"ringLow", &cl.ringLow}, {"ringHigh", &cl.ringHigh},
                {"topRing", &cl.topRing}, {"mute", &cl.mute}, {"letGoMs", &cl.letGoMs}, {"cluck", &cl.cluck}, {"secondCents", &cl.secondCents}, {"secondMs", &cl.secondMs},
                {"secondDb", &cl.secondDb}, {"splitHz", &cl.splitHz}, {"splitUs", &cl.splitUs}, {"splitDepth", &cl.splitDepth}};
            for (auto &kv : clavSet) { auto it = at.find(kv.first); if (it == at.end()) { fprintf(stderr, "no Clavinet number called %s\n", kv.first.c_str()); return 2; } *it->second = kv.second; }
            p.clav = &cl;
        }
        if (!bars.empty() || perc >= 0) {
            if (!p.organ) { fprintf(stderr, "--bars and --perc are for an organ row\n"); return 2; }
            reg = *p.organ;
            if (!bars.empty()) for (int b = 0; b < 9; b++) reg.bars[b] = (unsigned char)(bars[b] - '0');
            if (perc >= 0) reg.perc = perc;
            p.organ = &reg;
        }
        std::map<std::string, float *> at = {{"unison", &p.unisonCents}, {"drift", &p.driftCents}, {"stretch", &p.stretch}, {"hardness", &p.hardness},
            {"strike", &p.strike}, {"knock", &p.knock}, {"ringLow", &p.ringLow}, {"ringMid", &p.ringMid}, {"ringHigh", &p.ringHigh}, {"highLoss", &p.highLoss},
            {"lowCut", &p.lowCut}, {"highCut", &p.highCut}, {"drive", &p.drive}, {"width", &p.width}, {"roomSize", &p.roomSize}, {"roomDecay", &p.roomDecay},
            {"roomDamp", &p.roomDamp}, {"roomMix", &p.roomMix}, {"trim", &p.trimDb}, {"release", &p.release}, {"strings", &p.strings}, {"air", &p.air}, {"squeeze", &p.squeeze}, {"sides", &p.sides}};
        for (int b = 0; b < piano::kBands; b++) at["band" + std::to_string(b)] = &p.band[b].db;
        for (auto &kv : rowSet) { auto it = at.find(kv.first); if (it == at.end()) { fprintf(stderr, "no row number called %s\n", kv.first.c_str()); return 2; } *it->second = kv.second; }
        e.tryPiano(p);
        e.giveRoom(piano::Engine::buildRoom(sr, p).release(), index);
    }
    {
        piano::Knobs &k = e.knobs;
        std::map<std::string, float *> at = {{"volume", &k.volumeDb}, {"tone", &k.tone}, {"outOfTune", &k.outOfTune}, {"ring", &k.ring}, {"release", &k.release},
            {"room", &k.room}, {"wobble", &k.wobble}, {"velocity", &k.velocity}, {"width", &k.width}, {"hammer", &k.hammer},
            // a Clavinet's tabs (1 = flipped from where the row has it) and its mute slider (added to the row's)
            {"clavBrilliant", &k.clavFlip[piano::kTabBrilliant]}, {"clavTreble", &k.clavFlip[piano::kTabTreble]}, {"clavMedium", &k.clavFlip[piano::kTabMedium]},
            {"clavSoft", &k.clavFlip[piano::kTabSoft]}, {"clavAB", &k.clavFlip[piano::kTabAB]}, {"clavCD", &k.clavFlip[piano::kTabCD]}, {"clavMute", &k.clavMute}};
        for (auto &kv : knobSet) { auto it = at.find(kv.first); if (it == at.end()) { fprintf(stderr, "no knob called %s\n", kv.first.c_str()); return 2; } *it->second = kv.second; }
    }
    // every key down and key up, in order of its sample (a key up before a key down at the same sample)
    struct Ev { long at; int key, vel; };
    std::vector<Ev> ev; double end = 0;
    for (auto &n : notes) { ev.push_back({std::lround(n.on * sr), n.key, n.vel}); ev.push_back({std::lround(std::max(n.off, n.on + 0.01) * sr), n.key, 0}); end = std::max(end, n.off); }
    std::stable_sort(ev.begin(), ev.end(), [](const Ev &a, const Ev &b) { return a.at != b.at ? a.at < b.at : a.vel < b.vel; });
    long total = std::lround((end + tail) * sr);
    std::vector<float> L(total), R(total);
    if (pedal) e.pedal(true);
    size_t k = 0; long pos = 0; int most = 0;
    while (pos < total) {
        while (k < ev.size() && ev[k].at <= pos) { if (ev[k].vel) e.noteOn(ev[k].key, ev[k].vel); else e.noteOff(ev[k].key); k++; }
        long next = std::min(total, k < ev.size() ? std::max(pos + 1, ev[k].at) : total);
        next = std::min(next, pos + 208);   // FL's buffer
        e.process(L.data() + pos, R.data() + pos, (int)(next - pos));
        most = std::max(most, e.voicesPlaying());
        pos = next;
    }
    double peak = 0, sum = 0;
    for (long i = 0; i < total; i++) { peak = std::max({peak, (double)std::fabs(L[i]), (double)std::fabs(R[i])}); sum += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]); }
    writeFloatWav(argv[2], L, R, sr);
    printf("%s: %zu notes, %.1f s, peak %.1f dBFS, rms %.1f dBFS, most keys ringing at once %d\n", argv[2], notes.size(), (double)total / sr,
           20 * std::log10(peak + 1e-12), 10 * std::log10(sum / total + 1e-20), most);
    delete e.oldRoom();
    return 0;
}
