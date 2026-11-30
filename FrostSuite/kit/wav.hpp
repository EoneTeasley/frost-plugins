// Reading a WAV file into mono floats: one copy for the suite (moved here 2026-11-23 from Frost Trap's
// src/record_kits.hpp, where it was trap::readWav, so Frost Acoustic can read samples without Trap's library).
// PCM 16/24/32 or float 32, WAVE_FORMAT_EXTENSIBLE, any channel count: readMono averages them, readChannels keeps
// them apart (2026-11-23, Frost Piano). One parser (decode) under both. Writer / writeChannels / writeMono24 /
// writeChannels24 are the one writer (2026-11-24, Frost Sampler and Frost Voice Booth). Header-only, no SDK (POSIX).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

namespace frost::wav {

// the one parser: the WAV at `path` decoded sample by sample, calling put(frame, channel, value) in file order (value in
// -1..1 before any clamp). false, having called nothing, when it is not a WAV this reads (PCM 16/24/32 or float 32,
// WAVE_FORMAT_EXTENSIBLE) or has fewer than 2 frames. Sets frames, channels and rate on success.
template <class Put>
inline bool decode(const std::string &path, size_t &frames, int &channels, double &rate, Put put) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return false;
    std::vector<unsigned char> b; unsigned char buf[65536]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
    fclose(f);
    auto u16 = [&](size_t i) { return (uint32_t)b[i] | (uint32_t)b[i + 1] << 8; };
    auto u32 = [&](size_t i) { return u16(i) | u16(i + 2) << 16; };
    if (b.size() < 12 || memcmp(b.data(), "RIFF", 4) || memcmp(b.data() + 8, "WAVE", 4)) return false;
    int fmt = 0, ch = 0, bits = 0; double r = 0; size_t at = 0, len = 0;
    for (size_t i = 12; i + 8 <= b.size();) {
        uint32_t sz = u32(i + 4);
        if (!memcmp(b.data() + i, "fmt ", 4) && sz >= 16) { fmt = (int)u16(i + 8); ch = (int)u16(i + 10); r = u32(i + 12); bits = (int)u16(i + 22);
            if (fmt == 0xFFFE && sz >= 40) fmt = (int)u16(i + 32); }                    // WAVE_FORMAT_EXTENSIBLE: the real format is in the sub-type
        else if (!memcmp(b.data() + i, "data", 4)) { at = i + 8; len = std::min<size_t>(sz, b.size() - at); break; }
        i += 8 + sz + (sz & 1);
    }
    if (!at || ch < 1 || r <= 0 || !(fmt == 1 || fmt == 3)) return false;
    int bytes = bits / 8; if (bytes < 2 || bytes > 4 || (fmt == 3 && bits != 32)) return false;
    size_t fr = len / (size_t)(bytes * ch);
    if (fr < 2) return false;
    for (size_t k = 0; k < fr; k++)
        for (int c = 0; c < ch; c++) {
            size_t i = at + (k * ch + c) * bytes; double v;
            if (fmt == 3) { float x; memcpy(&x, &b[i], 4); v = x; }
            else if (bytes == 2) v = (int16_t)u16(i) / 32768.0;
            else if (bytes == 3) v = (int32_t)((uint32_t)b[i] << 8 | (uint32_t)b[i + 1] << 16 | (uint32_t)b[i + 2] << 24) / 2147483648.0;
            else v = (int32_t)u32(i) / 2147483648.0;
            put(k, c, v);
        }
    frames = fr; channels = ch; rate = r;
    return true;
}

// one sample as stored: clamped to +-4, a non-finite one read as 0
inline float keep(double v) { return std::isfinite(v) ? (float)std::max(-4.0, std::min(4.0, v)) : 0.0f; }

// the file at `path` as mono floats (the channels averaged, then kept as above) and its sample rate.
// false, with `data` and `rate` untouched, when it is not a WAV this reads or has fewer than 2 frames.
inline bool readMono(const std::string &path, std::vector<float> &data, double &rate) {
    std::vector<double> sum; size_t frames = 0; int ch = 0; double r = 0;
    // 0.0 + v, as the old loop summed from 0: a -0 sample reads +0, bit for bit as before
    if (!decode(path, frames, ch, r, [&](size_t k, int c, double v) { if (c == 0) sum.push_back(0.0 + v); else sum[k] += v; })) return false;
    std::vector<float> out(frames);
    for (size_t k = 0; k < frames; k++) out[k] = keep(sum[k] / ch);
    data = std::move(out); rate = r;
    return true;
}

// the file at `path` with its channels kept apart: channels[c][frame], each sample kept as above, and its sample rate.
// false, with `channels` and `rate` untouched, on anything readMono refuses. (Added 2026-11-23 for Frost Piano's
// true-stereo recorded pianos.)
inline bool readChannels(const std::string &path, std::vector<std::vector<float>> &channels, double &rate) {
    std::vector<std::vector<float>> out; size_t frames = 0; int ch = 0; double r = 0;
    if (!decode(path, frames, ch, r, [&](size_t k, int c, double v) {
            if (k == 0) out.emplace_back();
            out[c].push_back(keep(v)); })) return false;
    channels = std::move(out); rate = r;
    return true;
}

// ---- Writing (added 2026-11-24 for Frost Sampler's cuts and Frost Voice Booth's takes): the one WAV writer.
// Writer streams a file of any length (Voice Booth's 15-minute takes); writeChannels / writeMono24 / writeChannels24
// write one held in memory, built on it. Formats: 24-bit PCM (the default), 16-bit PCM, float 32.
//  - PCM samples are clamped to -1..1 and rounded (v * 8388607 or v * 32767); float samples are written as they are.
//    Any non-finite sample (NaN, inf) is written as 0.
//  - The file is written in `path`'s folder as ".wav-XXXXXX.part" (a name of its own, so two writes never share it,
//    and short, so any file name that fits the folder works) and renamed over `path` only when every byte is down, so a
//    failed write leaves what was there before. A process killed mid-write leaves that dotfile behind (hidden in
//    Finder and FL's browser): `ls -a` the folder to find it.
//    An odd-sized data chunk gets its RIFF pad byte.
//  - Refused (false, nothing left behind): fewer than 2 frames (readMono / readChannels refuse those too), no
//    channels or uneven ones, a rate under 1 Hz or not a number, a channel count or rate the header cannot hold
//    (block align is 16-bit, byte rate 32-bit), data past a WAV's 4 GB, a folder that does not exist or a disk that
//    stops taking bytes.
//  - Never from the audio thread: it does disk I/O (a 3 s mono cut takes about 2.5 ms).
//  - A symlink at `path` is replaced by a plain file (the link's target is left as it was), and a read-only file at
//    `path` is replaced too; the new file is rw-r--r--. No fsync before the rename.
enum class Format { pcm16 = 2, pcm24 = 3, float32 = 4 };   // the value is the bytes per sample

class Writer {
public:
    Writer() = default;
    Writer(const Writer &) = delete;
    Writer &operator=(const Writer &) = delete;
    ~Writer() { cancel(); }
    // starts the temp file and a header; false when channels or rate cannot be written or the folder will not take it
    bool open(const std::string &path, int channels, double rate, Format format = Format::pcm24) {
        cancel();
        bps = (int)format; fmt = format; ch = channels;
        if (channels < 1 || (uint64_t)channels * bps > 65535 || !std::isfinite(rate) || rate < 1) return false;
        sr = (uint64_t)std::llround(rate);
        if (sr < 1 || sr * channels * bps > 0xFFFFFFFFull) return false;
        size_t slash = path.find_last_of('/');                    // the temp goes in the same folder (a rename never crosses disks)
        std::string t = (slash == std::string::npos ? std::string(".") : path.substr(0, slash)) + "/.wav-XXXXXX.part";
        std::vector<char> name(t.begin(), t.end()); name.push_back(0);
        int fd = mkstemps(name.data(), 5); if (fd < 0) return false;
        fchmod(fd, 0644);
        temp = name.data(); target = path; frames_ = 0; bad = false;
        f = fdopen(fd, "wb");
        if (!f) { ::close(fd); std::remove(temp.c_str()); temp.clear(); return false; }
        std::vector<unsigned char> h = header(0);
        if (fwrite(h.data(), 1, h.size(), f) != h.size()) bad = true;
        return true;
    }
    // `frames` frames from `data`, `stride` floats from one frame to the next (0 = the channel count); the first
    // `channels` floats of each frame are used. false once anything has failed (finish will then refuse).
    bool write(const float *data, size_t frames, size_t stride = 0) {
        if (!f || bad) return false;
        if (!stride) stride = (size_t)ch;
        if (stride < (size_t)ch) { bad = true; return false; }
        uint64_t frameBytes = (uint64_t)ch * bps;
        if (headerBytes() - 8 + (frames_ + frames) * frameBytes + 1 > 0xFFFFFFFFull) { bad = true; return false; }
        size_t chunk = std::max<size_t>(1, 65536 / (size_t)frameBytes);
        out.resize(chunk * frameBytes);
        for (size_t k0 = 0; k0 < frames; k0 += chunk) {
            size_t n = std::min(chunk, frames - k0), o = 0;
            for (size_t k = k0; k < k0 + n; k++)
                for (int c = 0; c < ch; c++) o = put(o, data[k * stride + c]);
            if (fwrite(out.data(), 1, o, f) != o) { bad = true; return false; }
        }
        frames_ += frames;
        return true;
    }
    // pad, the real sizes into the header, close, rename over the path. false (temp removed, path untouched) on any
    // failure or fewer than 2 frames.
    bool finish() {
        if (!f) return false;
        bool ok = !bad && frames_ >= 2;
        uint64_t data = frames_ * ch * bps;
        if (ok && (data & 1)) ok = fputc(0, f) != EOF;
        if (ok) { std::vector<unsigned char> h = header(frames_); ok = fseek(f, 0, SEEK_SET) == 0 && fwrite(h.data(), 1, h.size(), f) == h.size(); }
        ok = (fclose(f) == 0) && ok; f = nullptr;
        if (ok) ok = std::rename(temp.c_str(), target.c_str()) == 0;
        if (!ok) std::remove(temp.c_str());
        temp.clear();
        return ok;
    }
    // stop without writing anything at the path
    void cancel() {
        if (f) { fclose(f); f = nullptr; }
        if (!temp.empty()) { std::remove(temp.c_str()); temp.clear(); }
    }
    uint64_t frames() const { return frames_; }

private:
    uint64_t headerBytes() const { return fmt == Format::float32 ? 58 : 44; }
    // float 32 carries the fmt chunk's cbSize and a fact chunk, as the WAV spec asks of a non-PCM file
    std::vector<unsigned char> header(uint64_t n) const {
        std::vector<unsigned char> b;
        auto u16 = [&](uint32_t v) { b.push_back(v & 255); b.push_back(v >> 8 & 255); };
        auto u32 = [&](uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); };
        auto tag = [&](const char *t) { b.insert(b.end(), t, t + 4); };
        uint64_t data = n * ch * bps, pad = data & 1;
        bool fl = fmt == Format::float32;
        tag("RIFF"); u32((uint32_t)(headerBytes() - 8 + data + pad)); tag("WAVE");
        tag("fmt "); u32(fl ? 18 : 16); u16(fl ? 3 : 1); u16((uint32_t)ch); u32((uint32_t)sr); u32((uint32_t)(sr * ch * bps));
        u16((uint32_t)(ch * bps)); u16((uint32_t)(bps * 8));
        if (fl) { u16(0); tag("fact"); u32(4); u32((uint32_t)n); }
        tag("data"); u32((uint32_t)data);
        return b;
    }
    size_t put(size_t o, float s) {
        double v = std::isfinite(s) ? (double)s : 0.0;
        if (fmt == Format::float32) { float x = (float)v; memcpy(&out[o], &x, 4); return o + 4; }
        v = std::max(-1.0, std::min(1.0, v));
        int32_t x = (int32_t)std::lround(v * (fmt == Format::pcm24 ? 8388607.0 : 32767.0));
        out[o++] = (unsigned char)(x & 255); out[o++] = (unsigned char)(x >> 8 & 255);
        if (fmt == Format::pcm24) out[o++] = (unsigned char)(x >> 16 & 255);
        return o;
    }
    FILE *f = nullptr; std::string temp, target; std::vector<unsigned char> out;
    Format fmt = Format::pcm24; int ch = 0, bps = 3; uint64_t sr = 0, frames_ = 0; bool bad = false;
};

// a file held in memory, its channels apart (each the same length), written through Writer
inline bool writeChannels(const std::string &path, const std::vector<std::vector<float>> &channels, double rate,
                          Format format = Format::pcm24) {
    if (channels.empty()) return false;
    size_t frames = channels[0].size(), ch = channels.size();
    for (auto &c : channels) if (c.size() != frames) return false;
    try {
        Writer w; if (!w.open(path, (int)ch, rate, format)) return false;
        size_t chunk = std::max<size_t>(1, 65536 / ch);
        std::vector<float> inter(std::min(chunk, frames) * ch);
        for (size_t k0 = 0; k0 < frames; k0 += chunk) {
            size_t n = std::min(chunk, frames - k0);
            for (size_t k = 0; k < n; k++) for (size_t c = 0; c < ch; c++) inter[k * ch + c] = channels[c][k0 + k];
            if (!w.write(inter.data(), n)) return false;
        }
        return w.finish();
    } catch (...) { return false; }                                // out of memory: refused, like any other failure
}
inline bool writeChannels24(const std::string &path, const std::vector<std::vector<float>> &channels, double rate) {
    return writeChannels(path, channels, rate, Format::pcm24);
}
inline bool writeMono24(const std::string &path, const std::vector<float> &data, double rate) {
    return writeChannels(path, std::vector<std::vector<float>>{data}, rate, Format::pcm24);
}

}  // namespace frost::wav
