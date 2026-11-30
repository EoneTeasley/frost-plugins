// FROST PEDAL -- the pedal program. Piece 1: it runs on the Mac; piece 3 moves this same file onto the box.
//
//   frostpedal                      serve the phone page and (when an audio layer is built in) run the guitar through the rig
//   frostpedal --no-audio           the page and the rig's state only; nothing is opened, nothing can make sound
//   frostpedal --selftest           silent checks, numbers only
//   frostpedal --bench              share of one core and the worst block, per sound
//   frostpedal --offline in.wav out.wav [--sound N]    render a recording through a sound, to a file
//
// Sound rule (his): a check never opens an output device. Only the plain run does, and it starts turned down.
#include "http.hpp"
#include "rig.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <mutex>
#include <sys/stat.h>
#include <termios.h>

#if __has_include("../third_party/miniaudio.h")
#define FROSTPEDAL_AUDIO 1
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
// miniaudio leaves the device's own sample rate alone (it converts instead), so a DAW sharing the device keeps its rate.
#include "../third_party/miniaudio.h"
#else
#define FROSTPEDAL_AUDIO 0
#endif

using namespace frostpedal;

// ------------------------------------------------------------------------------------------------ small helpers
static std::string jstr(const std::string &s) {
    std::string o = "\"";
    for (unsigned char ch : s) {
        if (ch == '"' || ch == '\\') { o += '\\'; o += (char)ch; }
        else if (ch < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", ch); o += b; }
        else o += (char)ch;
    }
    return o + "\"";
}
static std::string jnum(double v) { char b[32]; std::snprintf(b, sizeof b, "%.6g", v); return b; }
static const char *unitName(frost::Unit u) {
    switch (u) {
        case frost::Unit::Percent: return "percent";
        case frost::Unit::Decibels: return "db";
        case frost::Unit::Hertz: return "hz";
        case frost::Unit::Milliseconds: return "ms";
        case frost::Unit::Seconds: return "s";
        case frost::Unit::Switch: return "switch";
        case frost::Unit::Indexed: return "choice";
        default: return "number";
    }
}
static std::string cleanName(const std::string &s) {   // a sound's name: letters, digits, spaces and a few marks, 40 at most
    std::string o;
    for (unsigned char ch : s) if (isalnum(ch) || ch == ' ' || ch == '-' || ch == '_' || ch == '\'' || ch == ',' || ch == ':') o += (char)ch;
    while (!o.empty() && o.front() == ' ') o.erase(o.begin());
    while (!o.empty() && o.back() == ' ') o.pop_back();
    if (o.size() > 40) o.resize(40);
    return o;
}
static std::string fileNameOf(const std::string &name) {
    std::string o;
    for (unsigned char ch : name) o += isalnum(ch) ? (char)tolower(ch) : '-';
    return o + ".sound";
}

// ------------------------------------------------------------------------------------------------ the pedal
struct Sound { std::string name; int preset = -1; std::string file; };   // preset >= 0: one of the rig's own; else a saved file

class Pedal {
public:
    Rig rig;
    std::mutex m;                 // one control caller at a time (the web server, the two footswitch keys)
    std::vector<Sound> sounds;
    int current = 0;
    bool edited = false;
    std::string soundsDir;
    bool audioOn = false;
    std::string audioNote = "No sound device is open: the page and the rig's state only.";

    void listSounds() {
        sounds.clear();
        const auto &ps = Rig::presets();
        for (size_t i = 0; i < ps.size(); i++) sounds.push_back({ps[i].name, (int)i, ""});
        std::vector<std::string> files;
        if (DIR *d = opendir(soundsDir.c_str())) {
            while (dirent *e = readdir(d)) { std::string f = e->d_name; if (f.size() > 6 && f.substr(f.size() - 6) == ".sound") files.push_back(f); }
            closedir(d);
        }
        std::sort(files.begin(), files.end());
        for (auto &f : files) {
            std::ifstream in(soundsDir + "/" + f); std::string line, name = f;
            while (std::getline(in, line)) if (line.rfind("name\t", 0) == 0) { name = line.substr(5); break; }
            sounds.push_back({name, -1, f});
        }
    }
    bool loadSound(int i) {
        if (i < 0 || i >= (int)sounds.size()) return false;
        const Sound &s = sounds[i];
        if (s.preset >= 0) rig.load(Rig::presets()[(size_t)s.preset]);
        else {
            std::ifstream in(soundsDir + "/" + s.file);
            if (!in) return false;
            rig.defaults();
            std::string line;
            while (std::getline(in, line)) {
                std::vector<std::string> f; std::istringstream ls(line); std::string cell;
                while (std::getline(ls, cell, '\t')) f.push_back(cell);
                if (f.size() == 2 && f[0] == "on") {
                    for (int b = 0; b < frostcab::kBoardCount; b++)
                        if (f[1] == frostcab::kBoard[b].info.subtype) rig.set(frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId, 1);
                } else if (f.size() == 4 && f[0] == "set") {
                    int k = rig.find(f[1].c_str(), f[2].c_str());
                    if (k >= 0) rig.set(rig.table()[(size_t)k].id, (float)std::atof(f[3].c_str()));
                }
            }
        }
        current = i; edited = false;
        return true;
    }
    // every knob that is off its default, and which pedals are on, by the pieces' own codes and knob names
    bool saveSound(const std::string &rawName) {
        std::string name = cleanName(rawName);
        if (name.empty()) return false;
        std::string file = fileNameOf(name);
        std::ofstream out(soundsDir + "/" + file);
        if (!out) return false;
        out << "name\t" << name << "\n";
        for (auto &d : rig.table()) {
            float v = rig.get(d.id);
            if (d.index < 0) { if (v >= 0.5f) out << "on\t" << Rig::ownerCode(d) << "\n"; }
            else if (v != d.p.def) out << "set\t" << Rig::ownerCode(d) << "\t" << d.p.name << "\t" << jnum(v) << "\n";
        }
        out.close();
        listSounds();
        for (size_t i = 0; i < sounds.size(); i++) if (sounds[i].file == file) current = (int)i;
        edited = false;
        return true;
    }
    void next() { if (!sounds.empty()) loadSound((current + 1) % (int)sounds.size()); }
    void prev() { if (!sounds.empty()) loadSound((current + (int)sounds.size() - 1) % (int)sounds.size()); }

    std::string stateJson() {
        std::string o = "{\"v\":{";
        bool first = true;
        for (auto &d : rig.table()) { o += (first ? "\"" : ",\"") + std::to_string(d.id) + "\":" + jnum(rig.get(d.id)); first = false; }
        o += "},\"sound\":" + std::to_string(current) + ",\"edited\":" + (edited ? "true" : "false");
        o += std::string(",\"bypass\":") + (rig.bypassed() ? "true" : "false");
        o += ",\"masterDb\":" + jnum(rig.masterDbValue());
        o += std::string(",\"audio\":") + (audioOn ? "true" : "false") + ",\"audioNote\":" + jstr(audioNote);
        o += ",\"in\":" + jnum(rig.inPeak()) + ",\"out\":" + jnum(rig.outPeak()) + ",\"blocks\":" + std::to_string(rig.blocksDone());
        o += ",\"sounds\":[";
        for (size_t i = 0; i < sounds.size(); i++) o += (i ? "," : "") + std::string("{\"name\":") + jstr(sounds[i].name) + ",\"yours\":" + (sounds[i].preset < 0 ? "true" : "false") + "}";
        return o + "]}";
    }
    std::string rigJson() {
        const auto &t = rig.table();
        std::string o = "{\"name\":" + jstr(frostcab::kName) + ",\"sampleRate\":" + jnum(rig.sampleRate()) + ",\"block\":" + std::to_string(rig.blockSize());
        o += ",\"params\":[";
        for (size_t i = 0; i < t.size(); i++) {
            const ParamDesc &d = t[i];
            o += (i ? "," : "") + std::string("{\"id\":") + std::to_string(d.id) + ",\"knob\":" + jstr(d.p.name) + ",\"owner\":" + jstr(Rig::ownerCode(d));
            o += ",\"min\":" + jnum(d.p.min) + ",\"max\":" + jnum(d.p.max) + ",\"def\":" + jnum(d.p.def) + ",\"unit\":" + jstr(unitName(d.p.unit));
            o += std::string(",\"isOn\":") + (d.index < 0 ? "true" : "false");
            if (d.p.unit == frost::Unit::Indexed && d.p.choices) {
                o += ",\"choices\":[";
                int n = (int)std::lround(d.p.max - d.p.min) + 1;
                for (int k = 0; k < n; k++) o += (k ? "," : "") + jstr(d.p.choices[k]);
                o += "]";
            }
            o += "}";
        }
        o += "],\"board\":[";
        for (int b = 0; b < frostcab::kBoardCount; b++) {
            const auto &r = frostcab::kBoard[b];
            o += (b ? "," : "") + std::string("{\"code\":") + jstr(r.info.subtype) + ",\"name\":" + jstr(r.info.name) + ",\"onId\":" + std::to_string(frostcab::slotBase(r.slot) + frostcab::kOnId) + "}";
        }
        o += "],\"amps\":[";
        for (int a = 0; a < frostcab::kAmpCount; a++)
            o += (a ? "," : "") + std::string("{\"code\":") + jstr(frostcab::kAmps[a].info.subtype) + ",\"name\":" + jstr(frostcab::kAmps[a].info.name) + "}";
        o += "],\"rotary\":{\"code\":" + jstr(frostcab::kRotary.info.subtype) + ",\"name\":" + jstr(frostcab::kRotary.info.name) + "}";
        o += ",\"cabRotary\":" + std::to_string(frostcab::kCabRotary) + ",\"cabNone\":" + std::to_string(frostcab::kCabNone);
        o += ",\"ampId\":" + std::to_string((int)frostcab::kAmp) + ",\"cabId\":" + std::to_string((int)frostcab::kCab);
        o += ",\"micIds\":[" + std::to_string((int)frostcab::kMicPos) + "," + std::to_string((int)frostcab::kMicDist) + "," + std::to_string((int)frostcab::kRoom) + "]";
        o += ",\"levelIds\":[" + std::to_string((int)frostcab::kInputDb) + "," + std::to_string((int)frostcab::kOutputDb) + "]";
        o += ",\"state\":" + stateJson() + "}";
        return o;
    }
};

// ------------------------------------------------------------------------------------------------ test signal
static std::vector<float> pluck(double sr, double secs) {   // a string-ish test note: decaying 110 Hz saw, picked twice a second
    std::vector<float> s((size_t)(sr * secs));
    for (size_t i = 0; i < s.size(); i++) {
        double t = i / sr, ph = std::fmod(t * 110.0, 1.0), env = std::exp(-3.0 * std::fmod(t, 0.5));
        s[i] = (float)(0.2 * env * (2 * ph - 1));
    }
    return s;
}
static void renderThrough(Rig &rig, const std::vector<float> &in, std::vector<float> &L, std::vector<float> &R) {
    const int b = rig.blockSize();
    L.assign(in.size(), 0.f); R.assign(in.size(), 0.f);
    for (size_t at = 0; at + (size_t)b <= in.size(); at += (size_t)b) rig.process(in.data() + at, L.data() + at, R.data() + at, b);
}

// ------------------------------------------------------------------------------------------------ --selftest
static int selftest() {
    int ok = 0, bad = 0;
    auto check = [&](bool pass, const std::string &what) { std::printf("%s  %s\n", pass ? "ok  " : "FAIL", what.c_str()); (pass ? ok : bad)++; };
    const double sr = 48000; const int blk = 64;
    const std::vector<float> src = pluck(sr, 4.0);
    const auto &ps = Rig::presets();

    // 1. the program's own path == Frost Cab's engine driven directly, sample for sample, every preset
    for (size_t p = 0; p < ps.size(); p++) {
        frostcab::Engine e; e.prepare(sr, blk); e.load(ps[p]); e.reset();
        std::vector<float> dl = src, dr(src.size(), 0.f);
        for (size_t at = 0; at + blk <= dl.size(); at += blk) e.process(dl.data() + at, dr.data() + at, blk);

        Rig rig; rig.prepare(sr, blk); rig.setQueued(true); rig.setMasterDb(0);
        rig.load(ps[p]); rig.clearState();
        std::vector<float> L, R; renderThrough(rig, src, L, R);
        bool same = std::memcmp(L.data(), dl.data(), sizeof(float) * L.size()) == 0 && std::memcmp(R.data(), dr.data(), sizeof(float) * R.size()) == 0;
        double peak = 0; for (float v : L) peak = std::max(peak, (double)std::fabs(v));
        bool finite = true; for (float v : L) if (!std::isfinite(v)) finite = false;
        check(same && finite && peak > 0.01, "same as the engine itself: " + std::string(ps[p].name) + "  (peak " + jnum(peak) + ")");

        // control: one knob moved by a hair must NOT be the same
        Rig rig2; rig2.prepare(sr, blk); rig2.setQueued(true); rig2.setMasterDb(0);
        rig2.load(ps[p]); rig2.set(frostcab::kOutputDb, rig2.get(frostcab::kOutputDb) + 0.5f); rig2.clearState();
        std::vector<float> L2, R2; renderThrough(rig2, src, L2, R2);
        check(std::memcmp(L2.data(), dl.data(), sizeof(float) * L2.size()) != 0, "  control, Output +0.5 dB differs: " + std::string(ps[p].name));
    }

    // 2. straight through is the guitar untouched
    {
        Rig rig; rig.prepare(sr, blk); rig.setQueued(true); rig.setMasterDb(-12);
        rig.load(ps[1]); rig.setBypass(true);
        std::vector<float> L, R; renderThrough(rig, src, L, R);
        size_t from = (size_t)(0.1 * sr);   // after the 5 ms cross-over
        bool same = true; for (size_t i = from; i + blk < src.size(); i++) if (L[i] != src[i] || R[i] != src[i]) { same = false; break; }
        check(same, "straight through gives back the guitar, sample for sample");
        Rig on; on.prepare(sr, blk); on.setQueued(true); on.setMasterDb(-12); on.load(ps[1]);
        std::vector<float> L2, R2; renderThrough(on, src, L2, R2);
        bool differs = false; for (size_t i = from; i + blk < src.size(); i++) if (L2[i] != src[i]) { differs = true; break; }
        check(differs, "  control, with the pedal ON the output is not the guitar");
    }

    // 3. stepping through every sound twice with no reset between: nothing blows up
    {
        Rig rig; rig.prepare(sr, blk); rig.setQueued(true); rig.setMasterDb(0);
        const std::vector<float> half(src.begin(), src.begin() + (long)(sr * 0.5));
        double worstPeak = 0; bool finite = true;
        for (int round = 0; round < 2; round++)
            for (size_t p = 0; p < ps.size(); p++) {
                rig.load(ps[p]);
                std::vector<float> L, R; renderThrough(rig, half, L, R);
                for (float v : L) { if (!std::isfinite(v)) finite = false; worstPeak = std::max(worstPeak, (double)std::fabs(v)); }
            }
        check(finite && worstPeak < 4.0, "stepping through the sounds while playing stays finite (loudest peak " + jnum(worstPeak) + ")");
    }

    // 4. a saved sound comes back exactly; a sound file with a number changed does not
    {
        std::string dir = "/tmp/frostpedal-selftest-" + std::to_string((long)getpid());
        mkdir(dir.c_str(), 0700);
        Pedal a; a.soundsDir = dir; a.rig.prepare(sr, blk); a.listSounds(); a.loadSound(3);
        a.rig.set(frostcab::kMicPos, 77); a.rig.set(frostcab::slotBase(frostcab::kBoard[7].slot) + frostcab::kOnId, 1);
        std::vector<float> want; for (auto &d : a.rig.table()) want.push_back(a.rig.get(d.id));
        bool saved = a.saveSound("Self test sound");
        Pedal b; b.soundsDir = dir; b.rig.prepare(sr, blk); b.listSounds();
        int idx = -1; for (size_t i = 0; i < b.sounds.size(); i++) if (b.sounds[i].name == "Self test sound") idx = (int)i;
        bool loaded = idx >= 0 && b.loadSound(idx);
        bool same = loaded; size_t k = 0; for (auto &d : b.rig.table()) { if (b.rig.get(d.id) != want[k]) same = false; k++; }
        check(saved && same, "a saved sound loads back with every knob where it was");
        b.loadSound(0);
        bool differs = false; k = 0; for (auto &d : b.rig.table()) { if (b.rig.get(d.id) != want[k]) differs = true; k++; }
        check(differs, "  control, a different sound does not match it");
        std::remove((dir + "/" + fileNameOf("Self test sound")).c_str()); rmdir(dir.c_str());
    }
    std::printf("%d ok, %d failed\n", ok, bad);
    return bad ? 1 : 0;
}

// ------------------------------------------------------------------------------------------------ --bench
static int bench() {
    const double sr = 48000; const int blk = 64; const double secs = 20;
    const std::vector<float> src = pluck(sr, secs);
    const double budget = 1e3 * blk / sr;
    std::printf("48 kHz, %d-sample blocks (%.2f ms each), %g s of playing, three runs each\n", blk, budget, secs);
    const auto &ps = Rig::presets();
    for (size_t p = 0; p <= ps.size(); p++) {
        std::string name = p < ps.size() ? ps[p].name : "CONTROL: straight through";
        std::printf("%s\n", name.c_str());
        for (int run = 0; run < 3; run++) {
            Rig rig; rig.prepare(sr, blk); rig.setQueued(true); rig.setMasterDb(0);
            if (p < ps.size()) rig.load(ps[p]); else rig.setBypass(true);
            rig.clearState();
            std::vector<float> L(src.size()), R(src.size());
            double worst = 0, total = 0; size_t worstAt = 0; int over = 0;
            for (size_t at = 0; at + blk <= src.size(); at += blk) {
                auto t0 = std::chrono::steady_clock::now();
                rig.process(src.data() + at, L.data() + at, R.data() + at, blk);
                double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                total += dt; if (dt > worst) { worst = dt; worstAt = at / blk; }
                if (dt * 1e3 > budget) over++;
            }
            std::printf("   run %d  %5.2f%% of a core   worst block %5.2f ms (block %zu)   blocks over budget %d\n", run + 1, 100.0 * total / secs, worst * 1e3, worstAt, over);
        }
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------ --offline
// stereo float 32 through the suite's one WAV writer (FrostSuite/kit/wav.hpp, 2026-11-24; it was written here by hand)
static bool writeWavStereo(const std::string &path, const std::vector<float> &L, const std::vector<float> &R, int rate) {
    return frost::wav::writeChannels(path, {L, R}, rate, frost::wav::Format::float32);
}
static int offline(const std::string &in, const std::string &out, int sound) {
    std::vector<float> src; double rate = 0;
    if (!frost::wav::readMono(in.c_str(), src, rate) || src.empty()) { std::fprintf(stderr, "could not read %s\n", in.c_str()); return 1; }
    Pedal p; p.rig.prepare(rate, 64); p.rig.setQueued(true); p.rig.setMasterDb(0); p.listSounds();
    if (!p.loadSound(sound)) { std::fprintf(stderr, "no sound %d\n", sound); return 1; }
    p.rig.clearState();
    src.resize(((src.size() + 63) / 64) * 64, 0.f);
    std::vector<float> L, R; renderThrough(p.rig, src, L, R);
    if (!writeWavStereo(out, L, R, (int)rate)) { std::fprintf(stderr, "could not write %s\n", out.c_str()); return 1; }
    double peak = 0; for (float v : L) peak = std::max(peak, (double)std::fabs(v));
    std::printf("wrote %s: %s, %.1f s at %g Hz, peak %.3f\n", out.c_str(), p.sounds[(size_t)sound].name.c_str(), src.size() / rate, rate, peak);
    return 0;
}

// ------------------------------------------------------------------------------------------------ live audio
#if FROSTPEDAL_AUDIO
struct Live { Rig *rig = nullptr; int inChannels = 1, pick = 0; std::vector<float> mono, L, R; };
static void audioCallback(ma_device *dev, void *out, const void *in, ma_uint32 frames) {
    Live &lv = *(Live *)dev->pUserData;
    const float *fi = (const float *)in; float *fo = (float *)out;
    const int blk = lv.rig->blockSize();
    for (ma_uint32 at = 0; at < frames; at += (ma_uint32)blk) {
        int n = (int)std::min<ma_uint32>((ma_uint32)blk, frames - at);
        for (int i = 0; i < n; i++) {
            float s = 0.f;
            if (fi) {
                const float *fr = fi + (at + (ma_uint32)i) * (ma_uint32)lv.inChannels;
                if (lv.pick >= 0) s = fr[lv.pick]; else for (int c = 0; c < lv.inChannels; c++) s += fr[c];   // pick < 0: every input jack
            }
            lv.mono[(size_t)i] = s;
        }
        lv.rig->process(lv.mono.data(), lv.L.data(), lv.R.data(), n);
        for (int i = 0; i < n; i++) { fo[(at + (ma_uint32)i) * 2] = lv.L[(size_t)i]; fo[(at + (ma_uint32)i) * 2 + 1] = lv.R[(size_t)i]; }
    }
}
#endif

// ------------------------------------------------------------------------------------------------ main
static termios gOldTerm; static bool gRaw = false;
static void restoreTerm() { if (gRaw) tcsetattr(0, TCSANOW, &gOldTerm); }

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);   // a log file gets each line as it is printed
    std::string web = "web", sounds = "sounds", inName, outName, bind = "127.0.0.1";
    int port = 8090, inChannel = 0; bool noAudio = false, listDevices = false;   // inChannel 0 = whichever jack the guitar is in
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto val = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--selftest") return selftest();
        else if (a == "--bench") return bench();
        else if (a == "--offline") { std::string in = val(), out = val(); int s = 0; if (i + 2 < argc && std::string(argv[i + 1]) == "--sound") { s = std::atoi(argv[i + 2]); } return offline(in, out, s); }
        else if (a == "--no-audio") noAudio = true;
        else if (a == "--phone") bind = "0.0.0.0";
        else if (a == "--port") port = std::atoi(val().c_str());
        else if (a == "--web") web = val();
        else if (a == "--sounds") sounds = val();
        else if (a == "--in") inName = val();
        else if (a == "--out") outName = val();
        else if (a == "--in-channel") inChannel = std::max(0, std::atoi(val().c_str()));
        else if (a == "--list") listDevices = true;
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }

    Pedal pedal;
    pedal.soundsDir = sounds;
    mkdir(sounds.c_str(), 0755);
    pedal.rig.prepare(48000, 64);
    pedal.rig.setMasterDb(-12);   // the first time it is heard it is turned down
    pedal.listSounds();
    pedal.loadSound(0);

#if FROSTPEDAL_AUDIO
    ma_context ctx; ma_device dev; Live live; bool devOpen = false;
    if (!noAudio || listDevices) {
        if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) { std::fprintf(stderr, "no audio system\n"); return 1; }
        ma_device_info *plays, *caps; ma_uint32 nPlay, nCap;
        ma_context_get_devices(&ctx, &plays, &nPlay, &caps, &nCap);
        if (listDevices) {
            for (ma_uint32 k = 0; k < nCap; k++) std::printf("in   %s\n", caps[k].name);
            for (ma_uint32 k = 0; k < nPlay; k++) std::printf("out  %s\n", plays[k].name);
            return 0;
        }
        ma_device_config cfg = ma_device_config_init(ma_device_type_duplex);
        for (ma_uint32 k = 0; k < nCap; k++) if (!inName.empty() && std::string(caps[k].name).find(inName) != std::string::npos) cfg.capture.pDeviceID = &caps[k].id;
        for (ma_uint32 k = 0; k < nPlay; k++) if (!outName.empty() && std::string(plays[k].name).find(outName) != std::string::npos) cfg.playback.pDeviceID = &plays[k].id;
        // The guitar's input must be named. Left to itself the Mac picks its own microphone, and a microphone into an
        // amp model into the speakers howls.
        if (cfg.capture.pDeviceID == nullptr || (!outName.empty() && cfg.playback.pDeviceID == nullptr)) {
            std::printf("%s\nInputs:\n", inName.empty() ? "No guitar input was named, so no sound device was opened." : "That input or output is not here, so no sound device was opened.");
            for (ma_uint32 k = 0; k < nCap; k++) std::printf("   %s\n", caps[k].name);
            std::printf("Outputs:\n");
            for (ma_uint32 k = 0; k < nPlay; k++) std::printf("   %s\n", plays[k].name);
            std::printf("Start it with:  --in \"<part of the input's name>\"  [--in-channel 2]  [--out \"<part of an output's name>\"]\n");
            pedal.audioNote = "No guitar input was named when the pedal started, so no sound device is open.";
            noAudio = true;
        }
    }
    if (!noAudio) {
        ma_device_info *plays, *caps; ma_uint32 nPlay, nCap;
        ma_context_get_devices(&ctx, &plays, &nPlay, &caps, &nCap);
        ma_device_config cfg = ma_device_config_init(ma_device_type_duplex);
        for (ma_uint32 k = 0; k < nCap; k++) if (std::string(caps[k].name).find(inName) != std::string::npos) cfg.capture.pDeviceID = &caps[k].id;
        for (ma_uint32 k = 0; k < nPlay; k++) if (!outName.empty() && std::string(plays[k].name).find(outName) != std::string::npos) cfg.playback.pDeviceID = &plays[k].id;
        cfg.capture.format = ma_format_f32; cfg.capture.channels = (ma_uint32)std::max(2, inChannel);
        cfg.playback.format = ma_format_f32; cfg.playback.channels = 2;
        cfg.sampleRate = 48000; cfg.periodSizeInFrames = 64; cfg.performanceProfile = ma_performance_profile_low_latency;
        cfg.dataCallback = audioCallback; cfg.pUserData = &live;
        live.rig = &pedal.rig; live.inChannels = (int)cfg.capture.channels; live.pick = inChannel - 1;
        live.mono.assign(64, 0.f); live.L.assign(64, 0.f); live.R.assign(64, 0.f);
        pedal.rig.setQueued(true);
        if (ma_device_init(&ctx, &cfg, &dev) != MA_SUCCESS || ma_device_start(&dev) != MA_SUCCESS) { std::fprintf(stderr, "could not open the audio devices\n"); return 1; }
        devOpen = true; pedal.audioOn = true;
        pedal.audioNote = std::string("In: ") + dev.capture.name + (inChannel > 0 ? ", input " + std::to_string(inChannel) : ", either input jack") + ". Out: " + dev.playback.name + ".";
        std::printf("%s\nStarts turned down to -12 dB.\n", pedal.audioNote.c_str());
    }
#else
    (void)inName; (void)outName; (void)inChannel;
    if (listDevices) { std::printf("this build has no audio layer (third_party/miniaudio.h is not there)\n"); return 0; }
    if (!noAudio) std::printf("This build has no audio layer, so no guitar goes through it. The page and the rig's state work.\n");
#endif

    Server server;
    auto handler = [&](const Request &q) -> Response {
        if (q.path.rfind("/api/", 0) != 0) return serveFile(web, q.path);
        std::lock_guard<std::mutex> g(pedal.m);
        auto arg = [&](const char *k) { auto it = q.query.find(k); return it == q.query.end() ? std::string() : it->second; };
        if (q.path == "/api/rig") return {200, "application/json", pedal.rigJson()};
        if (q.path == "/api/state") return {200, "application/json", pedal.stateJson()};
        if (q.method != "POST") return {400, "application/json", "{\"error\":\"POST\"}"};
        if (q.path == "/api/set") { pedal.rig.set((unsigned)std::atoi(arg("id").c_str()), (float)std::atof(arg("v").c_str())); pedal.edited = true; }
        else if (q.path == "/api/sound") { if (!pedal.loadSound(std::atoi(arg("i").c_str()))) return {400, "application/json", "{\"error\":\"no such sound\"}"}; }
        else if (q.path == "/api/next") pedal.next();
        else if (q.path == "/api/prev") pedal.prev();
        else if (q.path == "/api/bypass") pedal.rig.setBypass(arg("on").empty() ? !pedal.rig.bypassed() : arg("on") == "1");
        else if (q.path == "/api/master") pedal.rig.setMasterDb((float)std::atof(arg("db").c_str()));
        else if (q.path == "/api/save") { if (!pedal.saveSound(arg("name"))) return {400, "application/json", "{\"error\":\"that name cannot be saved\"}"}; }
        else return {404, "application/json", "{\"error\":\"unknown\"}"};
        return {200, "application/json", pedal.stateJson()};
    };
    if (!server.start(bind.c_str(), port, handler)) { std::fprintf(stderr, "could not listen on port %d\n", port); return 1; }
    std::printf("The pedal's page: http://localhost:%d/\n", port);
    if (bind == "0.0.0.0") std::printf("From a phone on the same wifi: http://<this computer's name>.local:%d/\n", port);

    // the two footswitches, as keys, when started from a terminal
    if (isatty(0)) {
        tcgetattr(0, &gOldTerm); termios t = gOldTerm; t.c_lflag &= ~(tcflag_t)(ICANON | ECHO); tcsetattr(0, TCSANOW, &t); gRaw = true; atexit(restoreTerm);
        std::printf("Keys: SPACE = on / straight through, N = next sound, Q = quit\n");
        for (;;) {
            int ch = getchar();
            if (ch == EOF || ch == 'q' || ch == 'Q') break;
            std::lock_guard<std::mutex> g(pedal.m);
            if (ch == ' ') { pedal.rig.setBypass(!pedal.rig.bypassed()); std::printf("%s\n", pedal.rig.bypassed() ? "STRAIGHT THROUGH" : "ON"); }
            if (ch == 'n' || ch == 'N') { pedal.next(); std::printf("sound %d: %s\n", pedal.current + 1, pedal.sounds[(size_t)pedal.current].name.c_str()); }
        }
    } else {
        for (;;) pause();   // no terminal (a check, or the box): run until stopped
    }
    server.stop();
#if FROSTPEDAL_AUDIO
    if (devOpen) { ma_device_uninit(&dev); ma_context_uninit(&ctx); }
#endif
    return 0;
}
