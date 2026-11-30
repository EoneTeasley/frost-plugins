// kit/wav.hpp writing: Writer, writeChannels, writeMono24 / writeChannels24 (added 2026-11-24 for Frost Sampler's cuts
// and Frost Voice Booth's takes).
//   clang++ -std=c++17 -O2 -arch arm64 -o /tmp/wav_write_test wav_write_test.cpp && /tmp/wav_write_test <empty out dir>
// Leaves its files in <out dir> so afinfo can read them too (README). -DKIT_HEADER='"<copy>"' builds it against a mutated
// copy (the control).
#ifndef KIT_HEADER
#define KIT_HEADER "../kit/wav.hpp"
#endif
#include KIT_HEADER
#include <cstdio>
#include <dirent.h>
#include <csignal>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
static int oks = 0, fails = 0;
static void check(bool ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); ok ? oks++ : fails++; }
static std::vector<unsigned char> bytes(const std::string &p) {
    std::vector<unsigned char> b; FILE *f = fopen(p.c_str(), "rb"); if (!f) return b;
    int c; while ((c = fgetc(f)) != EOF) b.push_back((unsigned char)c); fclose(f); return b;
}
static bool exists(const std::string &p) { struct stat s; return stat(p.c_str(), &s) == 0; }
// temp files left in a folder (anything ending ".part")
static int parts(const std::string &dir) {
    int n = 0; DIR *d = opendir(dir.c_str()); if (!d) return -1;
    while (dirent *e = readdir(d)) { std::string s = e->d_name; n += s.size() > 5 && s.compare(s.size() - 5, 5, ".part") == 0; }
    closedir(d); return n;
}
// Frost Voice Booth's header and sample code (FrostVoiceBooth/src/take_recorder.hpp writeHeader and its loop, 2026-11-24),
// copied here as the reference the kit must match byte for byte
static std::vector<unsigned char> boothFile(uint32_t sr, const std::vector<std::vector<float>> &ch) {
    std::vector<unsigned char> b; size_t fr = ch[0].size(); uint32_t bytes = (uint32_t)(fr * ch.size() * 3);
    auto put = [&](const void *p, size_t n) { b.insert(b.end(), (const unsigned char *)p, (const unsigned char *)p + n); };
    auto u32 = [&](uint32_t v) { put(&v, 4); };
    auto u16 = [&](uint16_t v) { put(&v, 2); };
    put("RIFF", 4); u32(36 + bytes); put("WAVEfmt ", 8); u32(16); u16(1); u16((uint16_t)ch.size());
    u32(sr); u32(sr * (uint32_t)ch.size() * 3); u16((uint16_t)(ch.size() * 3)); u16(24); put("data", 4); u32(bytes);
    for (size_t i = 0; i < fr; i++)
        for (auto &c : ch) {
            float v = std::max(-1.f, std::min(1.f, c[i]));
            int32_t x = (int32_t)std::lround(v * 8388607.0);
            b.push_back((uint8_t)(x & 255)); b.push_back((uint8_t)((x >> 8) & 255)); b.push_back((uint8_t)((x >> 16) & 255));
        }
    return b;
}
int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: wav_write_test <empty out dir>\n"); return 2; }
    std::string d = argv[1];
    // 1. mono: every value comes back as round(clamp(v) * 8388607) / 8388608, non-finite as 0
    std::vector<float> in = {0, 0.5f, -0.5f, 1, -1, 1.5f, -2, NAN, INFINITY, -INFINITY, 1e-9f, 0.123456f, -0.75f, 0.999999f};
    std::vector<float> back; double r = 0;
    bool w = frost::wav::writeMono24(d + "/mono.wav", in, 48000);
    bool rd = w && frost::wav::readMono(d + "/mono.wav", back, r);
    bool same = rd && r == 48000 && back.size() == in.size();
    for (size_t k = 0; same && k < in.size(); k++) {
        double v = std::isfinite(in[k]) ? std::max(-1.0, std::min(1.0, (double)in[k])) : 0.0;
        same = back[k] == (float)(std::lround(v * 8388607.0) / 8388608.0);
    }
    check(same, "mono 24-bit round trip: 14 values (clamp at +-1, NaN/inf -> 0) read back exactly as rounded, 48 kHz");
    // 2. byte for byte what Voice Booth writes, for finite samples in an even-sized take
    std::vector<std::vector<float>> st = {{0.1f, -0.2f, 0.3f, 1.2f}, {-0.4f, 0.5f, -1.0f, 0.0f}};
    bool w2 = frost::wav::writeChannels24(d + "/stereo.wav", st, 44100);
    check(w2 && bytes(d + "/stereo.wav") == boothFile(44100, st), "stereo file identical to Frost Voice Booth's writer, every byte");
    // 3. stereo round trip with the channels apart
    std::vector<std::vector<float>> c; double rc = 0;
    bool ok3 = w2 && frost::wav::readChannels(d + "/stereo.wav", c, rc) && rc == 44100 && c.size() == 2 && c[0].size() == 4;
    for (int i = 0; ok3 && i < 2; i++) for (int k = 0; ok3 && k < 4; k++)
        ok3 = std::fabs(c[i][k] - std::max(-1.f, std::min(1.f, st[i][k]))) < 2e-7;
    check(ok3, "stereo round trip through readChannels: left and right apart, 44.1 kHz");
    // 4. an odd-sized data chunk gets its pad byte, and the RIFF size counts it
    bool w4 = frost::wav::writeMono24(d + "/odd.wav", {0.25f, -0.25f, 0.5f}, 96000);
    auto ob = bytes(d + "/odd.wav");
    auto le32 = [&](size_t i) { return (uint32_t)ob[i] | (uint32_t)ob[i + 1] << 8 | (uint32_t)ob[i + 2] << 16 | (uint32_t)ob[i + 3] << 24; };
    std::vector<float> om; double orr = 0;
    check(w4 && ob.size() == 54 && le32(4) == 46 && le32(40) == 9 && ob[53] == 0 && frost::wav::readMono(d + "/odd.wav", om, orr) &&
          om.size() == 3 && orr == 96000, "3 mono frames: data 9 bytes + 1 pad byte, RIFF size 46, reads back 3 frames");
    // 5. refusals write nothing and leave what was there
    std::string keep = d + "/keep.wav";
    frost::wav::writeMono24(keep, {0.5f, 0.5f}, 48000); auto before = bytes(keep);
    bool r1 = !frost::wav::writeChannels24(keep, {}, 48000);
    bool r2 = !frost::wav::writeChannels24(keep, {{0.1f, 0.2f}, {0.1f}}, 48000);
    bool r3 = !frost::wav::writeMono24(keep, {0.1f, 0.2f}, 0);
    bool r4 = !frost::wav::writeMono24(keep, {0.1f, 0.2f}, NAN);
    check(r1 && r2 && r3 && r4 && bytes(keep) == before && !exists(keep + ".part"),
          "no channels, uneven channels, rate 0, rate NaN: refused, the file already there untouched, no .part left");
    // 6. a folder that does not exist: refused, nothing made
    check(!frost::wav::writeMono24(d + "/no-such-folder/x.wav", {0.1f, 0.2f}, 48000) && !exists(d + "/no-such-folder"),
          "unwritable path: refused");
    // 7. writing over an existing file replaces it whole
    bool w7 = frost::wav::writeMono24(keep, {0.25f, 0.25f, 0.25f, 0.25f}, 48000);
    std::vector<float> kb; double kr = 0;
    check(w7 && frost::wav::readMono(keep, kb, kr) && kb.size() == 4 && !exists(keep + ".part"), "writing over a file replaces it, no .part left");
    // 8. a second of a 440 Hz sine in stereo (the size of a real cut): back within half a 24-bit step
    std::vector<std::vector<float>> sine(2, std::vector<float>(48000));
    for (int k = 0; k < 48000; k++) { sine[0][k] = 0.8f * (float)std::sin(2 * M_PI * 440 * k / 48000.0); sine[1][k] = -sine[0][k]; }
    std::vector<std::vector<float>> sb; double sr = 0; double worst = 1;
    if (frost::wav::writeChannels24(d + "/sine.wav", sine, 48000) && frost::wav::readChannels(d + "/sine.wav", sb, sr) && sb.size() == 2 && sb[0].size() == 48000) {
        worst = 0; for (int i = 0; i < 2; i++) for (int k = 0; k < 48000; k++) worst = std::max(worst, std::fabs((double)sb[i][k] - sine[i][k]));
    }
    char what[120]; snprintf(what, sizeof what, "1 s stereo sine: worst error %.2e (allowed 2e-7: half a 24-bit step + the 8388607-vs-8388608 scale at 0.8)", worst);
    check(worst < 2e-7, what);
    // 9. fewer than 2 frames is refused, as the readers refuse it
    check(!frost::wav::writeMono24(d + "/none.wav", {}, 48000) && !frost::wav::writeMono24(d + "/one.wav", {0.5f}, 48000) &&
          !exists(d + "/none.wav") && !exists(d + "/one.wav"), "0 or 1 frame: refused, no file (readMono would refuse it)");
    // 10. what the header cannot hold is refused: block align is 16-bit, byte rate 32-bit
    check(!frost::wav::writeChannels24(d + "/wide.wav", std::vector<std::vector<float>>(21846, std::vector<float>(2)), 48000) &&
          frost::wav::writeChannels24(d + "/wide-ok.wav", std::vector<std::vector<float>>(21845, std::vector<float>(2)), 48000) &&
          !frost::wav::writeMono24(d + "/fast.wav", {0.1f, 0.2f}, 2e9) && !frost::wav::writeMono24(d + "/slow.wav", {0.1f, 0.2f}, 0.6) &&
          !exists(d + "/wide.wav") && !exists(d + "/fast.wav"),
          "21846 channels or 2 GHz refused (header would overflow), 21845 channels written, 0.6 Hz refused");
    std::remove((d + "/wide-ok.wav").c_str());
    // 11. the target is a folder: refused, no temp left
    std::string folder = d + "/a-folder.wav"; mkdir(folder.c_str(), 0755);
    check(!frost::wav::writeMono24(folder, {0.1f, 0.2f}, 48000) && parts(d) == 0, "a folder at the path: refused, no temp left");
    // 12. the disk stops taking bytes mid-write (a file-size limit): refused, the old file whole, no temp left
    {
        auto before12 = bytes(keep);
        struct rlimit old, lim; getrlimit(RLIMIT_FSIZE, &old); lim = old; lim.rlim_cur = 1000;
        signal(SIGXFSZ, SIG_IGN); setrlimit(RLIMIT_FSIZE, &lim);
        bool r = frost::wav::writeMono24(keep, std::vector<float>(10000, 0.25f), 48000);
        setrlimit(RLIMIT_FSIZE, &old);
        check(!r && bytes(keep) == before12 && parts(d) == 0, "disk full mid-write: refused, the file already there whole, no temp left");
    }
    // 13. two writes at once to one path never share a temp: every call succeeds and the file is one of the two, whole
    {
        int bothOk = 0, whole = 0; std::string same = d + "/same.wav";
        std::vector<float> a(20000, 0.25f), b(30000, -0.5f);
        for (int t = 0; t < 100; t++) {
            bool ra = false, rb = false;
            std::thread x([&] { ra = frost::wav::writeMono24(same, a, 48000); }), y([&] { rb = frost::wav::writeMono24(same, b, 48000); });
            x.join(); y.join();
            bothOk += ra && rb;
            std::vector<float> got; double gr;
            if (frost::wav::readMono(same, got, gr) && (got.size() == a.size() || got.size() == b.size())) {
                float want = got.size() == a.size() ? (float)(std::lround(0.25 * 8388607.0) / 8388608.0) : (float)(std::lround(-0.5 * 8388607.0) / 8388608.0);
                bool all = true; for (float v : got) all &= v == want;
                whole += all;
            }
        }
        char w13[120]; snprintf(w13, sizeof w13, "two threads writing one path, 100 times: both calls ok %d, file whole %d, temps left %d", bothOk, whole, parts(d));
        check(bothOk == 100 && whole == 100 && parts(d) == 0, w13);
    }
    // 14. the streaming Writer gives the same bytes as writeChannels, whatever the chunks and stride
    {
        frost::wav::Writer w; std::vector<float> st4;            // the stereo case above, written frame by frame from a stride-4 buffer
        for (int k = 0; k < 4; k++) { st4.push_back(st[0][k]); st4.push_back(st[1][k]); st4.push_back(9); st4.push_back(9); }
        bool ok = w.open(d + "/streamed.wav", 2, 44100);
        ok = ok && w.write(&st4[0], 1, 4) && w.write(&st4[4], 3, 4);   // one frame, then three in one call: the stride is used
        ok = ok && w.finish();
        check(ok && bytes(d + "/streamed.wav") == bytes(d + "/stereo.wav") && w.frames() == 4, "Writer, 1 frame then 3 from a stride-4 buffer: the same bytes");
        frost::wav::Writer sw; bool narrow = sw.open(d + "/narrow.wav", 2, 48000) && !sw.write(&st4[0], 2, 1) && !sw.finish();
        check(narrow && !exists(d + "/narrow.wav") && parts(d) == 0, "Writer: a stride smaller than the channel count is refused, and finish then refuses");
        frost::wav::Writer c; bool o2 = c.open(d + "/cancelled.wav", 1, 48000); float z[4] = {0.1f, 0.2f, 0.3f, 0.4f};
        o2 = o2 && c.write(z, 4); c.cancel();
        check(o2 && !exists(d + "/cancelled.wav") && parts(d) == 0 && !c.finish(), "Writer cancelled: nothing at the path, no temp, finish refuses");
        { frost::wav::Writer g; g.open(d + "/dropped.wav", 1, 48000); g.write(z, 4); }   // dropped without finish
        check(!exists(d + "/dropped.wav") && parts(d) == 0, "Writer dropped without finish: nothing at the path, no temp");
    }
    // 15. 16-bit and float 32 read back
    {
        std::vector<float> v = {0.5f, -0.25f, 1.5f, NAN, -3.0f, 0.1f}, got; double gr = 0;
        bool a = frost::wav::writeChannels(d + "/p16.wav", {v}, 22050, frost::wav::Format::pcm16) && frost::wav::readMono(d + "/p16.wav", got, gr);
        bool ok16 = a && gr == 22050 && got.size() == 6;
        for (int k = 0; ok16 && k < 6; k++) { double x = std::isfinite(v[k]) ? std::max(-1.0, std::min(1.0, (double)v[k])) : 0; ok16 = got[k] == (float)(std::lround(x * 32767.0) / 32768.0); }
        bool b = frost::wav::writeChannels(d + "/f32.wav", {v}, 96000, frost::wav::Format::float32) && frost::wav::readMono(d + "/f32.wav", got, gr);
        bool okf = b && gr == 96000 && got.size() == 6 && got[0] == 0.5f && got[1] == -0.25f && got[2] == 1.5f && got[3] == 0 && got[4] == -3.0f && got[5] == 0.1f;
        auto fb = bytes(d + "/f32.wav");                                  // float: fmt 18 with cbSize 0, then fact = the frame count
        auto at32 = [&](size_t i) { return (uint32_t)fb[i] | (uint32_t)fb[i + 1] << 8 | (uint32_t)fb[i + 2] << 16 | (uint32_t)fb[i + 3] << 24; };
        bool fact = fb.size() == 58 + 24 && at32(16) == 18 && !memcmp(&fb[38], "fact", 4) && at32(42) == 4 && at32(46) == 6 && at32(54) == 24;
        check(ok16 && okf && fact, "16-bit (clamped, rounded) and float 32 (as is, NaN -> 0, past 1 kept) read back exactly; float's fact chunk holds 6 frames");
    }
    // 16. the file is rw-r--r--, and a 250-character name (the most a folder allows is 255) is written
    {
        struct stat st; bool mode = stat((d + "/mono.wav").c_str(), &st) == 0 && (st.st_mode & 0777) == 0644;
        std::string longName = d + "/" + std::string(246, 'n') + ".wav";
        bool lon = frost::wav::writeMono24(longName, {0.1f, 0.2f}, 48000) && exists(longName);
        std::remove(longName.c_str());
        check(mode && lon && parts(d) == 0, "the file is rw-r--r--; a 250-character file name is written");
    }
    printf("%d ok, %d failed\n", oks, fails);
    return fails != 0;
}
