// rectest: the take recorder with no Audio Unit. A known signal goes in, block by block from a thread standing in for FL's
// audio thread, and the WAV that comes out must hold exactly those samples (to 24-bit), at the right rate and length, mono
// when both channels match and stereo when they do not. Controls: a take whose channels differ comes out stereo, a take
// with no sound sent says why it failed, and a mismatched reference reads as a mismatch.
// Build: clang++ -std=c++17 -O2 -arch arm64 tools/rectest.cpp -o tools/rectest && tools/rectest
#include "../src/take_recorder.hpp"
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace voicebooth;
static int oks = 0, fails = 0;
static void check(bool ok, const std::string &what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); ok ? oks++ : fails++; }

struct Wav { int ch = 0, rate = 0, bits = 0; std::vector<float> x; };
static Wav readWav(const std::string &p) {
    Wav w; FILE *f = fopen(p.c_str(), "rb"); if (!f) return w;
    std::vector<uint8_t> b; uint8_t buf[65536]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
    fclose(f);
    if (b.size() < 44 || memcmp(&b[0], "RIFF", 4) || memcmp(&b[8], "WAVE", 4)) return w;
    w.ch = b[22] | b[23] << 8; w.rate = b[24] | b[25] << 8 | b[26] << 16 | b[27] << 24; w.bits = b[34] | b[35] << 8;
    uint32_t bytes = b[40] | b[41] << 8 | b[42] << 16 | (uint32_t)b[43] << 24;
    for (size_t i = 44; i + 2 < 44 + (size_t)bytes && i + 2 < b.size(); i += 3) {
        int32_t v = b[i] | b[i + 1] << 8 | b[i + 2] << 16; if (v & 0x800000) v -= 0x1000000;
        w.x.push_back(v / 8388607.f);
    }
    return w;
}
// play l/r into the recorder in 512-frame blocks from another thread, ~real time x8
static void play(TakeRecorder &r, const std::vector<float> &l, const std::vector<float> *rr) {
    std::thread t([&] {
        for (size_t i = 0; i < l.size(); i += 512) {
            int n = (int)std::min<size_t>(512, l.size() - i);
            r.process(l.data() + i, rr ? rr->data() + i : nullptr, n);
            std::this_thread::sleep_for(std::chrono::microseconds(1300));
        }
    });
    t.join();
}
static TakeRecorder::Status waitDone(TakeRecorder &r) {
    for (int k = 0; k < 400; k++) {
        // the host keeps sending blocks after STOP (silence here); the recorder waits for two of them
        float z[512] = {}; r.process(z, z, 512);
        auto s = r.status(); if (s.state == State::Done || s.state == State::Failed) return s;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return r.status();
}

int main() {
    const double sr = 48000;
    std::string dir = "/tmp";
    if (const char *t = getenv("TMPDIR")) dir = t;
    TakeRecorder r(dir); r.prepare(sr);
    // 1) a 1.5 s pluck-ish tone, same on both channels -> a mono WAV holding exactly it
    std::vector<float> a((size_t)(1.5 * sr));
    for (size_t i = 0; i < a.size(); i++) a[i] = 0.5f * std::sin(2 * M_PI * 110 * i / sr) * std::exp(-2.0 * i / sr);
    std::string why;
    check(r.start(why), "a take starts");
    check(!r.start(why) && why.size(), "a second start while recording is refused (" + why + ")");
    play(r, a, &a);
    r.stop();
    auto s = waitDone(r);
    check(s.state == State::Done && s.path.size(), "STOP writes the take (" + s.path + ")");
    Wav w = readWav(s.path);
    double worst = 0; for (size_t i = 0; i < std::min(w.x.size(), a.size()); i++) worst = std::max(worst, (double)std::fabs(w.x[i] - a[i]));
    check(w.ch == 1 && w.rate == 48000 && w.bits == 24, "mono, 48 kHz, 24-bit (" + std::to_string(w.ch) + " ch, " + std::to_string(w.rate) + ")");
    check(w.x.size() >= a.size() && w.x.size() <= a.size() + 512 * 3, "its length is what was played, give or take a block (" + std::to_string(w.x.size()) + " of " + std::to_string(a.size()) + ")");
    check(worst < 2.0 / 8388607, "every sample is what went in, to 24 bits (worst " + std::to_string(worst) + ")");
    check(std::fabs(s.peak - 0.5f) < 0.01f && std::fabs(s.seconds - a.size() / sr) < 0.05, "its peak and length are reported (" + std::to_string(s.peak) + ", " + std::to_string(s.seconds) + " s)");
    {   // control: the same check against a different reference fails
        double off = 0; for (size_t i = 0; i < std::min(w.x.size(), a.size()); i++) off = std::max(off, (double)std::fabs(w.x[i] - 0.9f * a[i]));
        check(off > 0.01, "CONTROL: compared with a different signal it does not match (" + std::to_string(off) + ")");
    }
    std::string first = s.path;
    r.clear();
    check(access(first.c_str(), F_OK) != 0, "clear() deletes the take's file once it has been sent");
    // 2) channels that differ -> stereo, interleaved right
    std::vector<float> b(a.size()); for (size_t i = 0; i < b.size(); i++) b[i] = -0.25f * a[i];
    check(r.start(why), "a second take starts");
    play(r, a, &b); r.stop(); s = waitDone(r); w = readWav(s.path);
    bool lr = w.ch == 2 && w.x.size() >= 2 * a.size() && std::fabs(w.x[2000] - a[1000]) < 1e-6 && std::fabs(w.x[2001] - b[1000]) < 1e-6;
    check(lr, "CONTROL: channels that differ come out stereo, left and right in place");
    r.clear();
    // 3) a mono input (no right channel) -> mono
    check(r.start(why), "a third take starts");
    play(r, a, nullptr); r.stop(); s = waitDone(r); w = readWav(s.path);
    check(w.ch == 1 && w.x.size() >= a.size(), "a mono input comes out mono");
    r.clear();
    // 4) nothing sent at all while armed -> Failed, with words
    {
        TakeRecorder q(dir); q.prepare(sr);
        q.start(why); std::this_thread::sleep_for(std::chrono::milliseconds(50)); q.stop();
        TakeRecorder::Status t{};
        for (int k = 0; k < 100; k++) { t = q.status(); if (t.state == State::Done || t.state == State::Failed) break; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
        check(t.state == State::Failed && t.why.find("nothing came in") != std::string::npos, "a take with no sound sent fails and says so (" + t.why + ")");
    }
    // 5) the level meter and the "is FL sending sound" clock
    r.takeLevel(); { float z[64]; for (float &v : z) v = 0.3f; r.process(z, z, 64); }
    check(std::fabs(r.takeLevel() - 0.3f) < 1e-6 && r.takeLevel() == 0, "the meter reads the input's peak, once");
    check(r.sinceAudio() < 0.5, "it knows FL sent a block just now");
    printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
