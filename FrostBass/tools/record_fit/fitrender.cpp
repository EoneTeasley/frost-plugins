// render the three parts with the sound rows' fields overridden from the command line. out.wav = mono float.
#include "bass.hpp"   // a copy with the rows writable, made by build.sh in a temp folder (never kept here)
#include "../../../FrostSuite/kit/wav.hpp"
#include <cstdio>
#include <string>
#include <map>
struct Part { const char *csv; int sound; float vol; };
static std::vector<std::pair<double,int>> load(const char *p, std::vector<double> &offs) { std::vector<std::pair<double,int>> on; FILE *f = fopen(p, "r"); char line[256]; fgets(line, 256, f);
  double a, b; int k, v; while (fscanf(f, "%lf,%lf,%d,%d", &a, &b, &k, &v) == 4) { on.push_back({a, k * 1000 + v}); offs.push_back(b); } fclose(f); return on; }
int main(int argc, char **argv) {
  const char *dir = argv[1]; const char *out = argv[2]; double until = atof(argv[3]);
  std::map<std::string, float*> F0, F1; fbass::Sound &c = fbass::kSounds[0], &b = fbass::kSounds[1];
  auto add = [&](std::map<std::string,float*> &m, fbass::Sound &s) { m["bright"]=&s.bright; m["pluckAt"]=&s.pluckAt; m["ring"]=&s.ring; m["subDb"]=&s.subDb; m["octaveDb"]=&s.octaveDb; m["shutHz"]=&s.shutHz; m["openHz"]=&s.openHz; m["quack"]=&s.quack; m["openMs"]=&s.openMs; m["shutMs"]=&s.shutMs; m["under"]=&s.under; m["drive"]=&s.drive; m["squeeze"]=&s.squeeze; m["trimDb"]=&s.trimDb; };
  add(F0, c); add(F1, b);
  float volC = -4, volB = -7;
  for (int i = 4; i < argc; i++) { std::string a = argv[i]; size_t eq = a.find('='); std::string k = a.substr(0, eq); float v = atof(a.c_str() + eq + 1);
    if (k == "volC") volC = v; else if (k == "volB") volB = v;
    else if (k.rfind("b.", 0) == 0) *F1.at(k.substr(2)) = v;            // bare only
    else if (k.rfind("c.", 0) == 0) *F0.at(k.substr(2)) = v;            // changes only
    else { *F0.at(k) = v; if (F1.count(k) && k != "shutHz" && k != "openHz" && k != "quack" && k != "openMs" && k != "shutMs") *F1.at(k) = v; } }
  const int sr = 48000; const long n = (long)(until * sr); std::vector<float> mix(n, 0.0f);
  Part parts[3] = {{"whole-song-roots.csv", 0, volC}, {"whole-song-secondary.csv", 0, volC}, {"whole-song-main.csv", 1, volB}};
  for (auto &p : parts) { fbass::Engine e; e.prepare(sr, p.sound); e.knobs.volumeDb = p.vol;
    std::vector<double> offs; auto on = load((std::string(dir) + "/" + p.csv).c_str(), offs);
    struct Ev { long at; int key, vel; }; std::vector<Ev> ev; for (size_t i = 0; i < on.size(); i++) { ev.push_back({lround(on[i].first * sr), on[i].second / 1000, on[i].second % 1000}); ev.push_back({lround(offs[i] * sr), on[i].second / 1000, 0}); }
    std::stable_sort(ev.begin(), ev.end(), [](const Ev &x, const Ev &y) { return x.at != y.at ? x.at < y.at : x.vel < y.vel; });
    std::vector<float> L(n), R(n); size_t q = 0; long t = 0;
    while (t < n) { while (q < ev.size() && ev[q].at <= t) { if (ev[q].vel) e.noteOn(ev[q].key, ev[q].vel); else e.noteOff(ev[q].key); q++; }
      long next = std::min(n, t + 208L); if (q < ev.size()) next = std::min(next, std::max(t + 1, ev[q].at)); e.process(L.data() + t, R.data() + t, (int)(next - t)); t = next; }
    for (long i = 0; i < n; i++) mix[i] += 0.5f * (L[i] + R[i]); }
  if (!frost::wav::writeChannels(out, {mix}, sr, frost::wav::Format::float32)) { fprintf(stderr, "cannot write %s\n", out); return 2; }
}
