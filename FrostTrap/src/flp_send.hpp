// FROST TRAP -> FL's PLAYLIST, by the project file (owner, 2026-11-20: "it should send each track to its own instrument
// and also ask if you want to put in midi or waveform ... and it should automatically send it all to the playlist").
// A plugin cannot add channels, patterns or clips through any FL or AU call, so the window saves the song (FL's own
// File > Save), this rewrites the saved .flp, and FL reopens it. Two kinds of send:
//   MIDI      each instrument gets its own channel -- a byte-for-byte copy of the Frost Trap channel that sent it (same
//             sounds, same 808, same everything) -- and its own pattern holding only its notes, on its own playlist track.
//   WAVEFORM  each instrument's sound, bounced to a WAV by the plugin, becomes its own audio clip channel and clip, on
//             its own playlist track (a copy of an audio clip channel already in the song, as the FL MCP's
//             fl_add_audio_clips_file does).
// Either way the clips repeat to the end of the current arrangement's last clip, start at bar 1, and the new tracks are
// named after the instrument. The file format was read off FL 2026 projects (his Frost Chip.flp, 2026-11-20) and the FL
// MCP's music/flp_effects.py: FLhd header (channel count at [10:12], PPQ at [12:14]) then one FLdt chunk of events:
// id < 64 one byte, < 128 two, < 192 four, else a 7-bit length; 172 is three bytes.
//   65 pattern id, 224 its notes (24 bytes each), 193 its name;  64 .. 51 a channel (21 type: 2 generator, 4 audio clip;
//   203 name, 196 sample path, 104 mixer insert, 213 plugin state);  99 arrangement id, 233 its clips (88 bytes each),
//   238 a track (u32 [0:4] = track number from 1) and an optional 239 name after it;  100 the arrangement being shown.
// Header-only, no SDK: tools/traptool.cpp tests it on copies of real projects.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

namespace flsend {

struct Ev { size_t s, e, p; int id; };                    // start, end, payload start; payload = [p, e)
struct Note { uint32_t tick, len; int key, vel, ch; };    // tick and len in the SOURCE's ticks (srcPPQ a beat); ch 0..15
struct Part { std::string name; std::vector<Note> notes; std::string wav; };   // MIDI: notes; WAVEFORM: wav path
struct Result { bool ok = false; std::string error; std::vector<uint8_t> data; int firstTrack = 0, tracks = 0, clips = 0; };

inline uint16_t rd16(const std::vector<uint8_t> &d, size_t i) { return (uint16_t)(d[i] | d[i + 1] << 8); }
inline uint32_t rd32(const std::vector<uint8_t> &d, size_t i) { return (uint32_t)d[i] | (uint32_t)d[i + 1] << 8 | (uint32_t)d[i + 2] << 16 | (uint32_t)d[i + 3] << 24; }
inline void wr16(std::vector<uint8_t> &d, size_t i, uint32_t v) { d[i] = v & 255; d[i + 1] = v >> 8 & 255; }
inline void wr32(std::vector<uint8_t> &d, size_t i, uint32_t v) { for (int k = 0; k < 4; k++) d[i + k] = v >> (8 * k) & 255; }

// -> the events of the FLdt chunk, or an empty list when the file is not one FL wrote
inline std::vector<Ev> parse(const std::vector<uint8_t> &d) {
    std::vector<Ev> out;
    if (d.size() < 22 || memcmp(d.data(), "FLhd", 4)) return out;
    size_t i = 8 + rd32(d, 4);
    if (i + 8 > d.size() || memcmp(d.data() + i, "FLdt", 4)) return out;
    i += 8;
    while (i < d.size()) {
        size_t s = i; int id = d[i++]; size_t n;
        if (id == 172) n = 3; else if (id < 64) n = 1; else if (id < 128) n = 2; else if (id < 192) n = 4;
        else { n = 0; int sh = 0; for (;;) { if (i >= d.size()) return {}; int c = d[i++]; n |= (size_t)(c & 127) << sh; sh += 7; if (!(c & 128)) break; } }
        if (i + n > d.size()) return {};
        out.push_back({s, i + n, i, id}); i += n;
    }
    return out;
}
inline std::vector<uint8_t> event(int id, const std::vector<uint8_t> &payload) {
    std::vector<uint8_t> o{(uint8_t)id};
    if (id >= 192) { size_t n = payload.size(); do { uint8_t b = n & 127; n >>= 7; o.push_back(b | (n ? 128 : 0)); } while (n); }
    o.insert(o.end(), payload.begin(), payload.end()); return o;
}
inline std::vector<uint8_t> utf16(const std::string &s) {                 // ASCII/UTF-8 -> UTF-16LE with its 0
    std::vector<uint8_t> o; size_t i = 0;
    while (i < s.size()) { uint32_t c = (uint8_t)s[i++];
        if (c >= 0xC0) { int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1; c &= (0x3F >> more); while (more-- && i < s.size()) c = c << 6 | ((uint8_t)s[i++] & 0x3F); }
        if (c > 0xFFFF) { c -= 0x10000; uint32_t a = 0xD800 + (c >> 10), b = 0xDC00 + (c & 0x3FF); o.push_back(a & 255); o.push_back(a >> 8); o.push_back(b & 255); o.push_back(b >> 8); }
        else { o.push_back(c & 255); o.push_back(c >> 8); } }
    o.push_back(0); o.push_back(0); return o;
}
inline std::vector<uint8_t> payload(const std::vector<uint8_t> &d, const Ev &e) { return std::vector<uint8_t>(d.begin() + e.p, d.begin() + e.e); }
inline bool contains(const std::vector<uint8_t> &d, const Ev &e, const std::string &needle) {
    if (needle.empty() || e.e - e.p < needle.size()) return false;
    return std::search(d.begin() + e.p, d.begin() + e.e, needle.begin(), needle.end()) != d.begin() + e.e;
}

// channel blocks: [first event, one past the last) -- from a 64 to its 51 (or to the next 64)
inline std::vector<std::pair<size_t, size_t>> blocks(const std::vector<Ev> &ev) {
    std::vector<std::pair<size_t, size_t>> out;
    for (size_t k = 0; k < ev.size(); k++) if (ev[k].id == 64) {
        size_t j = k + 1; while (j < ev.size() && ev[j].id != 51 && ev[j].id != 64 && ev[j].id != 99) j++;
        out.push_back({k, j < ev.size() && ev[j].id == 51 ? j + 1 : j});
    }
    return out;
}

// One send. `token`: a string that only the sending Frost Trap's saved state holds (it finds that channel).
// mode 0 = MIDI (parts' notes), 1 = WAVEFORM (parts' wav). barTicks / bars: the rhythm's length in the source's ticks.
inline Result send(const std::vector<uint8_t> &d, const std::string &token, int mode, const std::vector<Part> &parts, int srcPPQ, int bars) {
    Result R;
    auto ev = parse(d);
    if (ev.empty()) { R.error = "the song file could not be read"; return R; }
    if (parts.empty()) { R.error = "this rhythm has no instruments to send"; return R; }
    const int ppq = rd16(d, 12) ? rd16(d, 12) : 96;
    auto bl = blocks(ev);
    if (bl.empty()) { R.error = "the song has no channels"; return R; }
    // the sending Frost Trap, by the token in its state
    int src = -1;
    for (int b = 0; b < (int)bl.size() && src < 0; b++) for (size_t k = bl[b].first; k < bl[b].second; k++) if (ev[k].id == 213 && contains(d, ev[k], token)) { src = b; break; }
    if (src < 0) { R.error = "Frost Trap was not found in the saved song (save it once with File > Save, then send again)"; return R; }
    auto chOf = [&](int b) { return (int)rd16(d, ev[bl[b].first].p); };
    int topCh = 0; for (int b = 0; b < (int)bl.size(); b++) topCh = std::max(topCh, chOf(b));
    int insert = 0; for (size_t k = bl[src].first; k < bl[src].second; k++) if (ev[k].id == 104) insert = rd16(d, ev[k].p);
    // the arrangement on screen, its clips, its tracks
    int curArr = 0; for (auto &e : ev) if (e.id == 100) curArr = rd16(d, e.p);
    int arrAt = -1, arrNext = (int)ev.size();
    for (int k = 0; k < (int)ev.size(); k++) if (ev[k].id == 99) { if (arrAt >= 0) { arrNext = k; break; } if (rd16(d, ev[k].p) == curArr) arrAt = k; }
    if (arrAt < 0) { R.error = "the song's playlist was not found"; return R; }
    int clipsAt = -1; for (int k = arrAt; k < arrNext; k++) if (ev[k].id == 233) { clipsAt = k; break; }
    if (clipsAt < 0) { R.error = "the playlist being shown has no clips yet (drop any clip on it once)"; return R; }
    std::vector<uint8_t> items = clipsAt >= 0 ? payload(d, ev[clipsAt]) : std::vector<uint8_t>();
    if (items.size() % 88) { R.error = "this FL version writes playlist clips in a shape Frost Trap does not know"; return R; }
    int nItems = (int)items.size() / 88, usedTop = -1; uint32_t songEnd = 0, maxId = 0x0b;
    for (int k = 0; k < nItems; k++) { size_t r = k * 88; usedTop = std::max(usedTop, 499 - (int)rd16(items, r + 12));
        songEnd = std::max(songEnd, rd32(items, r) + rd32(items, r + 8)); maxId = std::max(maxId, rd32(items, r + 32)); }
    // a clip record to copy: any clip of this song (pattern or audio), else one built from FL 2026's own shape
    std::vector<uint8_t> tmpl(88, 0);
    { int anyArr = -1; for (int k = 0; k < (int)ev.size(); k++) if (ev[k].id == 233 && ev[k].e - ev[k].p >= 88) { anyArr = k; break; }
      if (anyArr >= 0) tmpl.assign(d.begin() + ev[anyArr].p, d.begin() + ev[anyArr].p + 88);
      else { static const uint8_t f[] = {0x78, 0, 0x40, 0, 0x40, 0x64, 0x80, 0x80}; memcpy(tmpl.data() + 16, f, 8); } }
    const uint32_t barT = (uint32_t)ppq * 4, loopT = (uint32_t)bars * barT;
    const int reps = std::max(1, (int)((songEnd + loopT - 1) / loopT));
    const int firstTrack = usedTop + 1;                    // 0-based playlist track
    if (firstTrack + (int)parts.size() > 499) { R.error = "the playlist has no free tracks left"; return R; }
    // ---- the new channels
    std::vector<uint8_t> newBlocks; int nNew = 0; std::vector<int> partCh(parts.size());
    int audioTmpl = -1;
    if (mode == 1) {
        for (int b = (int)bl.size() - 1; b >= 0 && audioTmpl < 0; b--) for (size_t k = bl[b].first; k < bl[b].second; k++)
            if (ev[k].id == 21 && d[ev[k].p] == 4) { audioTmpl = b; break; }
        if (audioTmpl < 0) { R.error = "WAVEFORM needs one audio clip in the song to copy (drag any sound onto the playlist once); MIDI works now"; return R; }
    }
    int from = mode == 0 ? src : audioTmpl;
    for (size_t i = 0; i < parts.size(); i++) {
        int ch = topCh + 1 + (int)i; partCh[i] = ch; nNew++;
        bool named = false;
        for (size_t k = bl[from].first; k < bl[from].second; k++) {
            const Ev &e = ev[k]; std::vector<uint8_t> x;
            if (e.id == 64) { x = event(64, {(uint8_t)(ch & 255), (uint8_t)(ch >> 8)}); }
            else if (e.id == 203) { x = event(203, utf16(parts[i].name)); named = true; }
            else if (e.id == 196 && mode == 1) x = event(196, utf16(parts[i].wav));
            else if (e.id == 104) x = event(104, {(uint8_t)(insert & 255), (uint8_t)(insert >> 8)});
            else x.assign(d.begin() + e.s, d.begin() + e.e);
            newBlocks.insert(newBlocks.end(), x.begin(), x.end());
        }
        if (!named) { auto x = event(203, utf16(parts[i].name)); newBlocks.insert(newBlocks.end(), x.begin(), x.end()); }
    }
    // ---- the new patterns (MIDI): notes after the last notes, names after the last names
    std::vector<uint8_t> patNotes, patNames; std::vector<int> partPat(parts.size(), 0);
    if (mode == 0) {
        int topPat = 0; for (auto &e : ev) if (e.id == 65) topPat = std::max(topPat, (int)rd16(d, e.p));
        for (size_t i = 0; i < parts.size(); i++) {
            int pid = topPat + 1 + (int)i; partPat[i] = pid;
            std::vector<uint8_t> notes;
            for (auto &n : parts[i].notes) {
                uint8_t r[24] = {0}; uint32_t pos = (uint32_t)((uint64_t)n.tick * ppq / srcPPQ), len = std::max<uint32_t>(1, (uint32_t)((uint64_t)n.len * ppq / srcPPQ));
                r[0] = pos & 255; r[1] = pos >> 8 & 255; r[2] = pos >> 16 & 255; r[3] = pos >> 24;
                r[4] = 0x00; r[5] = 0x40;                                   // flags, as FL writes them
                r[6] = partCh[i] & 255; r[7] = partCh[i] >> 8;
                r[8] = len & 255; r[9] = len >> 8 & 255; r[10] = len >> 16 & 255; r[11] = len >> 24;
                r[12] = (uint8_t)n.key; r[13] = 0; r[14] = 0; r[15] = 0;
                r[16] = 0x78; r[17] = 0; r[18] = 0x40; r[19] = (uint8_t)(n.ch & 15); r[20] = 0x40;
                r[21] = (uint8_t)std::max(1, std::min(127, n.vel)); r[22] = 0x80; r[23] = 0x80;
                notes.insert(notes.end(), r, r + 24);
            }
            auto a = event(65, {(uint8_t)(pid & 255), (uint8_t)(pid >> 8)}), b = event(224, notes), c = event(193, utf16(parts[i].name));
            patNotes.insert(patNotes.end(), a.begin(), a.end()); patNotes.insert(patNotes.end(), b.begin(), b.end());
            patNames.insert(patNames.end(), a.begin(), a.end()); patNames.insert(patNames.end(), c.begin(), c.end());
        }
    }
    // ---- the new clips, each instrument on its own track, repeated to the song's end
    std::vector<uint8_t> newItems = items;
    for (size_t i = 0; i < parts.size(); i++)
        for (int k = 0; k < reps; k++) {
            std::vector<uint8_t> r = tmpl;
            wr32(r, 0, (uint32_t)k * loopT); wr16(r, 4, 20480);
            wr16(r, 6, mode == 0 ? 20480 + partPat[i] : partCh[i]);
            wr32(r, 8, loopT); wr16(r, 12, 499 - (firstTrack + (int)i)); wr16(r, 14, 0);
            if (mode == 0) { wr32(r, 24, 0xFFFFFFFFu); wr32(r, 28, 0xFFFFFFFFu); }      // the whole pattern
            else { wr32(r, 24, 0xBF800000u); wr32(r, 28, 0xBF800000u); }               // -1.0f, -1.0f: the whole sound
            wr32(r, 32, ++maxId);
            newItems.insert(newItems.end(), r.begin(), r.end()); R.clips++;
        }
    // ---- the new tracks' names: after each track's 238 in this arrangement
    std::vector<std::pair<int, std::vector<uint8_t>>> trackName;      // (event index to put it after, or to replace if 239)
    for (size_t i = 0; i < parts.size(); i++) {
        uint32_t want = (uint32_t)(firstTrack + (int)i + 1);
        for (int k = arrAt; k < arrNext; k++) if (ev[k].id == 238 && ev[k].e - ev[k].p >= 4 && rd32(d, ev[k].p) == want) { trackName.push_back({k, event(239, utf16(parts[i].name))}); break; }
    }
    // ---- stitch the file back together, in event order
    int lastNotes = -1, lastNames = -1; for (int k = 0; k < (int)ev.size(); k++) { if (ev[k].id == 224) lastNotes = k; if (ev[k].id == 193) lastNames = k; }
    if (mode == 0 && lastNotes < 0) lastNotes = (int)bl[0].first - 1;               // a song with no notes yet: before the first channel
    if (mode == 0 && lastNames < 0) lastNames = lastNotes;
    const int chanEnd = (int)bl.back().second;                                     // the new channels go after the last one
    std::vector<uint8_t> out(d.begin(), d.begin() + ev[0].s);
    auto after = [&](int k) {
        if (mode == 0 && k == lastNotes) out.insert(out.end(), patNotes.begin(), patNotes.end());
        if (mode == 0 && k == lastNames) out.insert(out.end(), patNames.begin(), patNames.end());
        if (k == chanEnd - 1) out.insert(out.end(), newBlocks.begin(), newBlocks.end());
        for (auto &t : trackName) if (t.first == k) { bool replaceNext = k + 1 < (int)ev.size() && ev[k + 1].id == 239; if (!replaceNext) out.insert(out.end(), t.second.begin(), t.second.end()); }
    };
    if (mode == 0 && lastNotes < 0) out.insert(out.end(), patNotes.begin(), patNotes.end());
    for (int k = 0; k < (int)ev.size(); k++) {
        if (ev[k].id == 239 && k > 0) { bool rep = false; for (auto &t : trackName) if (t.first == k - 1) { out.insert(out.end(), t.second.begin(), t.second.end()); rep = true; } if (rep) { after(k); continue; } }
        if (k == clipsAt) { auto x = event(233, newItems); out.insert(out.end(), x.begin(), x.end()); }
        else out.insert(out.end(), d.begin() + ev[k].s, d.begin() + ev[k].e);
        after(k);
    }
    // header: the channel count; chunk: its size
    wr16(out, 10, rd16(d, 10) + nNew);
    size_t dt = 8 + rd32(d, 4); wr32(out, dt + 4, (uint32_t)(out.size() - dt - 8));
    if (parse(out).empty()) { R.error = "the rewritten song did not read back"; return R; }
    R.ok = true; R.data = std::move(out); R.firstTrack = firstTrack; R.tracks = (int)parts.size();
    return R;
}

} // namespace flsend
