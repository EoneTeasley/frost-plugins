#pragma once
// FROST VOCALS -- the vocal rack: one plugin, a chain of blocks. Each block is another Frost plugin's own engine,
// #included from its own folder (SUITE.md rules 1-2), with that plugin's own knob names, ranges and defaults:
//   TUNE    src/tune.hpp                (Frost: Tune)
//   FILTER  FrostEQ/src/frost_eq.hpp    (the EQ engine, a low cut and a high cut)
//   DOUBLE  src/double.hpp              (Frost: Vocal Double)
//   ECHO    FrostBoothFX boothfx::Echo  (its knob table: FrostBoothFX/au/fx_params.h; time follows FL's tempo)
//   REVERB  FrostBoothFX boothfx::Reverb
//   DEEP       src/deep.hpp            (Frost: Deep Voice: Tune's shifter moving the whole voice, no snap)
//   TELEPHONE  FrostEQ/src/eq_params.h (Frost EQ's OLD TELEPHONE and RADIO bands, designed by Frost EQ's own code)
//   COMPRESSOR FrostCompressor/src/frostcomp.hpp (its HIT for a vocal, its modes, AUTO GAIN; no lookahead, so no delay)
// Order 0: voice -> TUNE -> DEEP -> COMPRESSOR -> FILTER -> TELEPHONE -> DOUBLE -> ECHO -> REVERB -> output. The
// echo's repeats go through the reverb, as they would with the two plugins one after the other on an FL mixer track.
// Parameter ids are fixed per slot (100 a slot; 0 = the block's On switch), so a block gaining a knob moves no other
// id and a NEW block takes a NEW slot number, never a reused one. Saved projects keep values by id.
#include "tune.hpp"
#include "double.hpp"
#include "deep.hpp"
#include "../../FrostEQ/src/eq_params.h"          // includes frost_eq.hpp (the FILTER block's engine)
#include "../../FrostCompressor/src/frostcomp.hpp"
#include "../../FrostBoothFX/src/boothfx.hpp"
#include "../../FrostBoothFX/au/fx_params.h"
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace frostvocals {

enum Slot { sTune = 0, sFilter = 1, sDouble = 2, sEcho = 3, sReverb = 4, sDeep = 5, sPhone = 6, sComp = 7, kNumSlots = 8, sGlobal = 9 };
inline constexpr int kPerSlot = 100;
// Order 0. The first five are the record's order and the three added 2026-11-25 sit where a vocal chain puts them.
inline constexpr int kChainOrder[kNumSlots] = {sTune, sDeep, sComp, sFilter, sPhone, sDouble, sEcho, sReverb};
// the rack as a plugin: FL shows "Frost: Vocals" (Info.plist name, subtype and factory come from here)
inline constexpr frost::PedalInfo kInfo = {"Vocals", "FVoc", "Vocals", nullptr, 0, frost::Io::Stereo};
inline int idOf(int slot, int index) { return slot * kPerSlot + index; }

// FILTER's own knobs (the block is the EQ engine with two bands: a low cut and a high cut)
// BOOM, BOX and HONK (2026-11-26, the Gauntlet narrator, append-only ids 104-109): three bells of the same EQ engine.
// BOOM lifts (or thins) the chest of the voice around BOOM HZ; BOX cuts (or lifts) the boxy, cardboard sound around BOX HZ;
// HONK cuts (or lifts) the nasal middle around HONK HZ. Measured on the narrator's 145 lines from the Gauntlet Dark Legacy
// disc against his own 58 announcer takes: the narrator stands 4-8 dB higher at 125-250 Hz, has none of the takes' 315 Hz
// lump, and is 6 dB lower at 1.25-1.6 kHz (tools/measure_voice.py).
enum { fOn, fLowCut, fHighCut, fSlope, fBoom, fBoomHz, fHonk, fHonkHz, fBox, fBoxHz, kNumFilter };
inline constexpr double kBoomQ = 0.9, kHonkQ = 1.2, kBoxQ = 1.6;
inline constexpr const char *kSlopes[] = {"12 dB", "24 dB", "48 dB"};
enum { gOutput = 0, gOrder = 1, gLimit = 2, gClip = 3, kNumGlobal };   // gLimit added 2026-11-25 (id 902), gClip 2026-11-26 (id 903), append-only
// TELEPHONE's own knobs; its sounds are Frost EQ's starting points of these names
enum { pOn, pKind, pCrunch, pMix, pLevel, kNumPhone };
inline constexpr const char *kPhoneKinds[] = {"Old telephone", "Radio"};
inline constexpr const char *kPhoneEq[] = {"OLD TELEPHONE", "RADIO"};
// COMPRESSOR's knobs: Frost Compressor's own names (au/comp_params.h), HIT set for a voice ("What is it on" = VOCAL)
enum { cOn, cHit, cMode, cAutoGain, cMix, cOutput, cRide, kNumComp };   // cRide added 2026-11-25 (id 706, append-only)

// THE ORDER THE BLOCKS RUN IN (his pick, "One rack plugin": a chain you switch on, off and reorder). One parameter,
// Order, numbers every order of the eight blocks (8! = 40320), so FL keeps it with the song, a starting point puts it
// back and it can be automated. The numbering keeps every number a saved song had when there were five blocks:
//   k = k5 + 120 x place.  k5 (0..119) orders the first five as before (kFirstFive, Lehmer code); place (0..335) then
//   puts DEEP into that row at (1 + a) % 6, COMPRESSOR into the six at (2 + b) % 7 and TELEPHONE into the seven at
//   (4 + c) % 8, with place = a + 6 b + 42 c. place 0 = the three at their Order-0 spots, so an old song's Order means
//   the same five-block order, with the new blocks (off unless switched on) where Order 0 has them.
// Its words are the order itself ("TUNE > DEEP > ..."): orderText / orderFromText are the one place an order and its
// number are turned into each other (the window sends words; the plugin shows words).
inline constexpr int kNumOrders = 40320;
inline constexpr int kFirstFive[5] = {sTune, sFilter, sDouble, sEcho, sReverb};
inline constexpr int kAdded[3] = {sDeep, sComp, sPhone}, kAddedAt[3] = {1, 2, 4};
// (no allocation: orderOf runs on the audio thread every slice)
inline std::array<int, kNumSlots> orderOf(int k) {
    k = std::clamp(k, 0, kNumOrders - 1);
    int k5 = k % 120, place = k / 120, pick[3] = {place % 6, (place / 6) % 7, place / 42};
    int left[5], n = 5; for (int i = 0; i < 5; i++) left[i] = kFirstFive[i];
    int row[kNumSlots], len = 0, f = 120;
    for (int i = 0; i < 5; i++) { f /= (5 - i); int at = k5 / f; k5 %= f; row[len++] = left[at]; for (int j = at; j < n - 1; j++) left[j] = left[j + 1]; n--; }
    for (int a = 0; a < 3; a++) {
        int at = (kAddedAt[a] + pick[a]) % (len + 1);
        for (int j = len; j > at; j--) row[j] = row[j - 1];
        row[at] = kAdded[a]; len++;
    }
    std::array<int, kNumSlots> o{}; for (int i = 0; i < kNumSlots; i++) o[i] = row[i];
    return o;
}
// -1 if it is not an order of all eight blocks
inline int orderIndex(const std::array<int, kNumSlots> &o) {
    int row[kNumSlots], len = kNumSlots; for (int i = 0; i < kNumSlots; i++) row[i] = o[i];
    for (int s = 0; s < kNumSlots; s++) { int c = 0; for (int i = 0; i < kNumSlots; i++) c += row[i] == s; if (c != 1) return -1; }
    int pick[3];
    for (int a = 2; a >= 0; a--) {   // take them out the other way round: TELEPHONE, then COMPRESSOR, then DEEP
        int at = 0; while (row[at] != kAdded[a]) at++;
        pick[a] = ((at - kAddedAt[a]) % len + len) % len;
        for (int j = at; j < len - 1; j++) row[j] = row[j + 1]; len--;
    }
    int left[5], n = 5, k5 = 0, f = 120; for (int i = 0; i < 5; i++) left[i] = kFirstFive[i];
    for (int i = 0; i < 5; i++) {
        f /= (5 - i); int at = -1; for (int j = 0; j < n; j++) if (left[j] == row[i]) at = j;
        if (at < 0) return -1;
        k5 += at * f; for (int j = at; j < n - 1; j++) left[j] = left[j + 1]; n--;
    }
    return k5 + 120 * (pick[0] + 6 * pick[1] + 42 * pick[2]);
}
const char *slotWord(int slot);
// "TUNE > DEEP > COMPRESSOR > ..." (no allocation into out: the window's timer and the plugin's host strings call it)
inline void orderText(int k, char *out, std::size_t size) {
    std::size_t at = 0; if (size) out[0] = 0;
    for (int b : orderOf(k)) { int w = std::snprintf(out + at, size - at, "%s%s", at ? " > " : "", slotWord(b)); if (w < 0 || at + w >= size) break; at += w; }
}
// the words back to a number: block words in any case, separated by anything that is not a letter; -1 if they do not
// name every block once
inline int orderFromText(const char *t) {
    std::array<int, kNumSlots> o{}; int n = 0; char word[16];
    while (*t) {
        while (*t && !std::isalpha((unsigned char)*t)) t++;
        int w = 0; while (std::isalpha((unsigned char)*t)) { if (w < 15) word[w++] = (char)std::toupper((unsigned char)*t); t++; }
        word[w] = 0; if (!w) break;
        int s = -1; for (int b = 0; b < kNumSlots; b++) if (!std::strcmp(word, slotWord(b))) s = b;
        if (s < 0 || n >= kNumSlots) return -1;
        o[n++] = s;
    }
    return n == kNumSlots ? orderIndex(o) : -1;
}

struct RackParam { int id; int slot; std::string name; float min, max, def; frost::Unit unit; const char *const *choices; };

inline const char *slotName(int slot) {
    switch (slot) {
        case sTune: return vocaltune::kInfo.name;
        case sFilter: return "Filter";
        case sDouble: return vocaldouble::kInfo.name;
        case sEcho: return kSpecs[kEcho].sub;
        case sReverb: return kSpecs[kReverb].sub;
        case sDeep: return vocaldeep::kInfo.name;
        case sPhone: return "Telephone";
        case sComp: return "Compressor";
        default: return "Output";
    }
}
// short word on the block itself (the window's label)
inline const char *slotWord(int slot) {   // (declared above, for orderText)
    switch (slot) {
        case sTune: return "TUNE"; case sFilter: return "FILTER"; case sDouble: return "DOUBLE"; case sEcho: return "ECHO"; case sReverb: return "REVERB";
        case sDeep: return "DEEP"; case sPhone: return "TELEPHONE"; case sComp: return "COMPRESSOR"; default: return "OUT";
    }
}

// every parameter of the rack, built from each block's OWN table (nothing retyped)
inline const std::vector<RackParam> &params() {
    static const std::vector<RackParam> all = [] {
        std::vector<RackParam> v;
        auto on = [&](int slot, float def) { v.push_back({idOf(slot, 0), slot, "On", 0, 1, def, frost::Unit::Switch, nullptr}); };
        auto pedal = [&](int slot, const frost::PedalInfo &info) {
            for (std::size_t i = 0; i < info.paramCount; i++) { const frost::Param &p = info.params[i]; v.push_back({idOf(slot, 1 + (int)i), slot, p.name, p.min, p.max, p.def, p.unit, p.choices}); }
        };
        auto booth = [&](int slot, const FxSpec &s) {
            for (int i = 0; i < s.nParams; i++) { const FxParam &q = s.p[i];
                if (q.nOpts) v.push_back({idOf(slot, 1 + i), slot, q.name, 0, (float)(q.nOpts - 1), (float)fxToHost(q, q.def), frost::Unit::Indexed, q.opts});
                else v.push_back({idOf(slot, 1 + i), slot, q.name, 0, 100, (float)fxToHost(q, q.def), frost::Unit::Percent, nullptr}); }
        };
        on(sTune, 1); pedal(sTune, vocaltune::kInfo);
        on(sFilter, 0);
        v.push_back({idOf(sFilter, fLowCut), sFilter, "Low cut", 20, 2000, 20, frost::Unit::Hertz, nullptr});        // 20 = off
        v.push_back({idOf(sFilter, fHighCut), sFilter, "High cut", 500, 20000, 20000, frost::Unit::Hertz, nullptr});  // 20000 = off
        v.push_back({idOf(sFilter, fSlope), sFilter, "Slope", 0, 2, 1, frost::Unit::Indexed, kSlopes});
        v.push_back({idOf(sFilter, fBoom), sFilter, "Boom", -12, 12, 0, frost::Unit::Decibels, nullptr});            // 0 = flat
        v.push_back({idOf(sFilter, fBoomHz), sFilter, "Boom Hz", 60, 500, 200, frost::Unit::Hertz, nullptr});
        v.push_back({idOf(sFilter, fHonk), sFilter, "Honk", -12, 12, 0, frost::Unit::Decibels, nullptr});            // 0 = flat
        v.push_back({idOf(sFilter, fHonkHz), sFilter, "Honk Hz", 500, 4000, 1400, frost::Unit::Hertz, nullptr});
        v.push_back({idOf(sFilter, fBox), sFilter, "Box", -12, 12, 0, frost::Unit::Decibels, nullptr});              // 0 = flat
        v.push_back({idOf(sFilter, fBoxHz), sFilter, "Box Hz", 200, 1000, 350, frost::Unit::Hertz, nullptr});
        on(sDouble, 0); pedal(sDouble, vocaldouble::kInfo);
        on(sEcho, 0); booth(sEcho, kSpecs[kEcho]);
        on(sReverb, 0); booth(sReverb, kSpecs[kReverb]);
        on(sDeep, 0); pedal(sDeep, vocaldeep::kInfo);
        on(sPhone, 0);
        v.push_back({idOf(sPhone, pKind), sPhone, "Kind", 0, 1, 0, frost::Unit::Indexed, kPhoneKinds});
        v.push_back({idOf(sPhone, pCrunch), sPhone, "Crunch", 0, 100, 30, frost::Unit::Percent, nullptr});    // the earpiece breaking up
        v.push_back({idOf(sPhone, pMix), sPhone, "Mix", 0, 100, 100, frost::Unit::Percent, nullptr});
        v.push_back({idOf(sPhone, pLevel), sPhone, "Level", -12, 12, 0, frost::Unit::Decibels, nullptr});
        on(sComp, 0);
        v.push_back({idOf(sComp, cHit), sComp, "Hit", 0, 100, 50, frost::Unit::Percent, nullptr});
        v.push_back({idOf(sComp, cMode), sComp, "Mode", 0, 3, frostcomp::kVocal, frost::Unit::Indexed, frostcomp::kModeNames});
        v.push_back({idOf(sComp, cAutoGain), sComp, "Auto gain", 0, 1, 1, frost::Unit::Switch, nullptr});
        v.push_back({idOf(sComp, cMix), sComp, "Mix", 0, 100, 100, frost::Unit::Percent, nullptr});
        v.push_back({idOf(sComp, cOutput), sComp, "Makeup", -24, 12, 0, frost::Unit::Decibels, nullptr});   // was "Output": the rack has its own OUTPUT
        v.push_back({idOf(sGlobal, gOutput), sGlobal, "Output", -24, 12, 0, frost::Unit::Decibels, nullptr});
        // no word list: 40320 orders. Its words come from orderText (the plugin's host strings, the window)
        v.push_back({idOf(sGlobal, gOrder), sGlobal, "Order", 0, kNumOrders - 1, 0, frost::Unit::Generic, nullptr});
        v.push_back({idOf(sGlobal, gLimit), sGlobal, "Limit", 0, 12, 0, frost::Unit::Decibels, nullptr});
        v.push_back({idOf(sGlobal, gClip), sGlobal, "Clip", 0, 18, 0, frost::Unit::Decibels, nullptr});   // 0 = off, see clip()
        // COMPRESSOR's RIDE (2026-11-25, review round 3): a slow hand on the fader ahead of the compressor, see ride()
        v.push_back({idOf(sComp, cRide), sComp, "Ride", 0, 100, 0, frost::Unit::Percent, nullptr});
        return v;
    }();
    return all;
}
// id -> place in params(): a table, because the rack asks for knobs thousands of times a second
inline int indexOfId(int id) {
    static const std::array<short, 1000> at = [] { std::array<short, 1000> a; a.fill(-1); const auto &p = params();
        for (std::size_t i = 0; i < p.size(); i++) a[p[i].id] = (short)i; return a; }();
    return id >= 0 && id < 1000 ? at[id] : -1;
}
// a block's knob by its own name ("Decay" in the reverb): how starting points and tests address knobs, so a
// starting point that names a knob which no longer exists fails loudly (tools/racktest)
inline int idNamed(int slot, const char *name) { for (const auto &p : params()) if (p.slot == slot && p.name == name) return p.id; return -1; }

// ------------------------------------------------------------------------------------------------ starting points
struct Setting { int slot; const char *knob; float value; };
struct StartingPoint { const char *name, *about; std::vector<Setting> set; };
// Booth knobs are 0..100 of the booth's own 0..1. Reverb "Decay" 63 = 3.6 s set, 3.0 s measured on a render;
// "High damp" 18 and "High cut" 30 are about 1.7 and 2.5 kHz; echo "Time" 6.67 = 2 steps = an eighth note; "Cutoff" 59 = 3 kHz.
// COMPRESSOR (2026-11-25, per section): how evenly the record's vocal stem (Demucs) holds its 400 ms level, as the
// spread of the sung windows (95th - 10th percentile), median of 10 s windows a 5 s step apart: intro (0-15 s) 14.3 dB,
// hook (10-60 s) 14.5, verse (60-100 s) 10.2 -- the verse is the most evened out. The sections swing a lot (the verse's
// 10 s windows read 5.5 to 23.5), so these are aims, not exact. Rendered from the dry take
// (renders/in/live-vocal-dry-40s.wav, -24.6 dBFS RMS, 22.6 dry) in PUNCH mode: hook HIT 92 -> 14.6, verse HIT 95 -> 10.2,
// intro HIT 95 -> 14.6. HIT works on the level that comes in: a hotter take is squeezed harder. The crest (peak over RMS
// inside 400 ms) is set by the rack's LIMIT: hook LIMIT 12 -> 10.9 (record 10.4; 12.4 without it), intro LIMIT 8 ->
// 11.1 (record 11.1), verse none -> 12.1 (record 12.4). With LIMIT the hook's spread reads 14.0.
// THE VERSE (review round 3): "60-100 s" holds a break (60-72 s, the stem drops out), which is why it read 10.2. The dense
// verse, 72-100 s, gated 30 dB under its own loudest: 6.0 dB whole, 6.3 median of 10 s windows. HIT alone (even 100)
// left ours at 12.9 / 10.2 and LIMIT changes peaks, not spread; COMPRESSOR's RIDE (a slow fader ahead of the squeeze)
// at 100 brings the Drugs verse to 8.0 / 6.3; its LIMIT 2 takes back the one onset RIDE pushed 2.4 dB over the take's
// own highest peak (peak over RMS 23.0 -> 19.8, the dry-ridden 20.0), at 8.2 / 6.7, crest 12.1. The test take is sung, the record's verse rapped: part of the rest is that.
inline const std::vector<StartingPoint> &startingPoints() {
    static const std::vector<StartingPoint> sp = {
        {"Clean tune", "Only the tuner, every note, hard.", {{sTune, "On", 1}}},
        {"Drugs hook", "Measured from the hook of the Travis Scott record: hard tune in C# minor, squeezed hard, the voice band-limited, stacked wide, an eighth-note echo crossing sides, a dark 3 second reverb.",
         {{sTune, "On", 1}, {sTune, "Key", 1}, {sTune, "Scale", 2}, {sTune, "Speed", 0}, {sTune, "Amount", 100},
          {sComp, "On", 1}, {sComp, "Hit", 92}, {sComp, "Mode", 2}, {sComp, "Auto gain", 1}, {sGlobal, "Limit", 12},
          {sFilter, "On", 1}, {sFilter, "Low cut", 330}, {sFilter, "High cut", 3000}, {sFilter, "Slope", 0},
          {sDouble, "On", 1}, {sDouble, "Voices", 1}, {sDouble, "Detune", 12}, {sDouble, "Delay", 90}, {sDouble, "Width", 100}, {sDouble, "Mix", 65},
          {sEcho, "On", 1}, {sEcho, "Feedback mode", 2}, {sEcho, "Time", 6.6667f}, {sEcho, "Feedback", 45}, {sEcho, "Cutoff", 59}, {sEcho, "Wet", 55},
          {sReverb, "On", 1}, {sReverb, "Pre-delay", 8}, {sReverb, "Room size", 75}, {sReverb, "Decay", 63}, {sReverb, "High damp", 18}, {sReverb, "High cut", 30}, {sReverb, "Early", 20}, {sReverb, "Wet", 45}}},
        {"Drugs verse", "The record's verse: the same tune, squeezed harder than the hook (the verse is the most even part of the record), the voice in the middle and full range, a quieter echo and reverb.",
         {{sTune, "On", 1}, {sTune, "Key", 1}, {sTune, "Scale", 2}, {sTune, "Speed", 0},
          {sComp, "On", 1}, {sComp, "Hit", 95}, {sComp, "Mode", 2}, {sComp, "Auto gain", 1}, {sComp, "Ride", 100}, {sGlobal, "Limit", 2},
          {sFilter, "On", 1}, {sFilter, "Low cut", 150}, {sFilter, "Slope", 0},
          {sEcho, "On", 1}, {sEcho, "Feedback mode", 2}, {sEcho, "Time", 6.6667f}, {sEcho, "Feedback", 40}, {sEcho, "Cutoff", 59}, {sEcho, "Wet", 55},
          {sReverb, "On", 1}, {sReverb, "Pre-delay", 8}, {sReverb, "Room size", 75}, {sReverb, "Decay", 63}, {sReverb, "High damp", 18}, {sReverb, "High cut", 30}, {sReverb, "Early", 20}, {sReverb, "Wet", 20}}},
        {"Drugs intro", "The record's opening seconds: the voice squeezed, in a narrow band, far away in the reverb.",
         {{sTune, "On", 1}, {sTune, "Key", 1}, {sTune, "Scale", 2}, {sTune, "Speed", 0},
          {sComp, "On", 1}, {sComp, "Hit", 95}, {sComp, "Mode", 2}, {sComp, "Auto gain", 1}, {sGlobal, "Limit", 8},
          {sFilter, "On", 1}, {sFilter, "Low cut", 366}, {sFilter, "High cut", 1240}, {sFilter, "Slope", 1},
          {sDouble, "On", 1}, {sDouble, "Voices", 0}, {sDouble, "Detune", 10}, {sDouble, "Delay", 40}, {sDouble, "Mix", 45},
          {sEcho, "On", 1}, {sEcho, "Feedback mode", 2}, {sEcho, "Time", 6.6667f}, {sEcho, "Feedback", 45}, {sEcho, "Cutoff", 50}, {sEcho, "Wet", 35},
          {sReverb, "On", 1}, {sReverb, "Pre-delay", 8}, {sReverb, "Room size", 85}, {sReverb, "Decay", 62}, {sReverb, "High damp", 25}, {sReverb, "High cut", 30}, {sReverb, "Early", 10}, {sReverb, "Wet", 60}}},
        // GAUNTLET NARRATOR (2026-11-26): fitted by rendering his 58 announcer takes (Voice booth takes/will/tdm.*) and
        // measuring them as the narrator's 145 disc lines were (tools/measure_voice.py, voice_detail.py, voice_squeeze.py,
        // fit_tone.py; the numbers are in README.md). No DEEP: the narrator speaks around 119 Hz and the takes around 87 Hz,
        // so the narrator's weight is chest, squeeze and room, not a lower voice. CLIP 12 (voice_plr.py, voice_squeeze.py): his
        // lines stand 5.6 dB from peak to loudness, the takes 15.8, 11.2 through the chain without CLIP, 7.8 at CLIP 12, 6.2 at
        // 15; but 15 overshoots his short crest (5.0 against 6.4; 12 gives 6.1) and is grittier (4.6% THD against 0.6%), so 12.
        // The bells were refitted with CLIP 12 on. OUTPUT +2.5: the chain comes out about as loud as the take went in. The disc's audio has nothing over 6 kHz (12 kHz files) but
        // more 5 kHz than a gentle cut leaves, so HIGH CUT is the steep one (48 dB) at 6.5 kHz: tone gap 0.72 dB.
        {"Gauntlet narrator", "The narrator of Gauntlet Dark Legacy, measured from his 145 lines on the game's disc: a big chest, the boxy and nasal sound taken out, squeezed hard with a little grit from CLIP, the top cut off like the game's sound, in a stone room of about a second.",
         {{sComp, "On", 1}, {sComp, "Hit", 100}, {sComp, "Mode", 1}, {sComp, "Auto gain", 1}, {sGlobal, "Limit", 12}, {sGlobal, "Clip", 12}, {sGlobal, "Output", 2.5},
          {sFilter, "On", 1}, {sFilter, "Low cut", 100}, {sFilter, "High cut", 6500}, {sFilter, "Slope", 2},
          {sFilter, "Boom", 7.5}, {sFilter, "Boom Hz", 180}, {sFilter, "Box", -1.5}, {sFilter, "Box Hz", 405}, {sFilter, "Honk", -6}, {sFilter, "Honk Hz", 1800},
          {sReverb, "On", 1}, {sReverb, "Pre-delay", 5}, {sReverb, "Room size", 50}, {sReverb, "Decay", 37}, {sReverb, "High damp", 40}, {sReverb, "High cut", 40}, {sReverb, "Early", 30}, {sReverb, "Wet", 100}}},
    };
    return sp;
}

// ------------------------------------------------------------------------------------------------ the rack
class Rack {
public:
    Rack() { const auto &p = params(); values = std::vector<std::atomic<float>>(p.size()); for (std::size_t i = 0; i < p.size(); i++) values[i].store(p[i].def); }
    ~Rack() { delete incoming.exchange(nullptr); reverb.dropAll(); }
    // knobs the audio thread reads by name, looked up once
    const int kEchoWet = idNamed(sEcho, "Wet"), kEchoDry = idNamed(sEcho, "Dry"), kRevWet = idNamed(sReverb, "Wet"), kRevDry = idNamed(sReverb, "Dry");

    void prepare(double sampleRate, int maxBlock) {
        sr = sampleRate; block = std::max(16, maxBlock);
        for (auto *b : {&dL, &dR, &tL, &tR, &wL, &wR, &mono}) b->assign(block, 0.f);
        tune.prepare(sr, block); dbl.prepare(sr, block); deep.prepare(sr, block);
        eq.prepare(sr, false); echo.setup(sr);
        comp.prepare(sr, 2);
        for (int k = 0; k < 2; k++) {   // TELEPHONE: Frost EQ's own bands for each kind, designed by Frost EQ's own code
            phN[k] = 0; int st = frosteq::startNamed(kPhoneEq[k]);
            if (st >= 0) for (int b = 0; b < frosteq::kStarts[st].n && phN[k] < frosteq::kMaxStartBands; b++) {
                const frosteq::BandSet &x = frosteq::kStarts[st].bands[b];
                if (x.used && x.on) phD[k][phN[k]++] = frosteq::designBand(x.type, x.slope, x.freq, x.q, x.gain, sr);
            }
        }
        reverb.dropAll(); delete incoming.exchange(nullptr);
        reverb.setup(sr, block);
        builtRoom = reverbKnobs(); reverb.take(boothfx::buildRoom(sr, builtRoom).release());
        aFade = 1 - std::exp(-1.0 / (0.005 * sr)); aKnob = 1 - std::exp(-1.0 / (0.02 * sr)); limRel = std::exp(-1.0 / (0.04 * sr)); limRms = 1 - std::exp(-1.0 / (0.15 * sr)); limRmsUp = 1 - std::exp(-1.0 / (0.04 * sr)); limA10 = 1 - std::exp(-1.0 / (0.01 * sr)); limA300 = 1 - std::exp(-1.0 / (0.3 * sr)); limA3s = 1 - std::exp(-1.0 / (3.0 * sr));
        rideA = 1 - std::exp(-16.0 / (0.1 * sr)); rideAL = 1 - std::exp(-16.0 / (4.0 * sr)); rideAU = 1 - std::exp(-16.0 / (2.0 * sr)); rideAg = 1 - std::exp(-1.0 / (0.08 * sr));
        reset();
    }
    // after it the rack renders exactly as a fresh one with the same knobs (SUITE.md rule 3)
    void reset() {
        apply(true);
        tune.reset(); dbl.reset(); deep.reset(); eq.reset(); eq.snap(); echo.clear(); reverb.clear(); comp.clear(); limEnv = 0; limGR = 0; limHold = 0; limMs = 0; clipMs = 0; limFast = 0; limLong = 0; limGrace = 0; rideMs = 0; rideLong = -100; rideG = 0; rideWant = 0; rideN = 0;
        std::memset(phS, 0, sizeof phS);
        phKind = get(idOf(sPhone, pKind)) >= 0.5f ? 1 : 0; phMix = get(idOf(sPhone, pMix)) * 0.01; phLevel = std::pow(10.0, get(idOf(sPhone, pLevel)) / 20.0);
        for (int s = 0; s < kNumSlots; s++) onNow[s] = on(s) ? 1 : 0;
        echoWet = get(kEchoWet) * 0.01; echoDry = get(kEchoDry) * 0.01;
        revWet = get(kRevWet) * 0.01; revDry = get(kRevDry) * 0.01; outGain = std::pow(10.0, get(idOf(sGlobal, gOutput)) / 20.0);
    }
    void set(int id, float v) { int i = indexOfId(id); if (i >= 0) { const RackParam &p = params()[i]; values[i].store(std::clamp(v, p.min, p.max)); } }
    float get(int id) const { int i = indexOfId(id); return i >= 0 ? values[i].load() : 0; }
    void loadStartingPoint(int n) {
        const auto &sp = startingPoints(); if (n < 0 || n >= (int)sp.size()) return;
        for (const auto &p : params()) set(p.id, p.def);
        for (int s = 0; s < kNumSlots; s++) set(idOf(s, 0), 0);                      // a starting point switches on only what it names
        for (const auto &x : sp[n].set) set(idNamed(x.slot, x.knob), x.value);
    }
    void setBeat(double seconds) { beat = seconds; }                                // one beat of FL's tempo
    int latency() const { return on(sTune) ? tune.latency() : 0; }
    double tail() const { return (on(sReverb) ? 0.2 * std::pow(100.0, get(idNamed(sReverb, "Decay")) * 0.01) * 1.25 : 0) + (on(sEcho) ? 4.0 : 0) + 0.5; }

    // NOT on the audio thread: builds the reverb's room when its knobs have changed, frees rooms no longer used.
    // The plugin calls it from a helper thread every 50 ms; an offline render calls it before it starts.
    void serviceRoom() {
        delete reverb.takeRetired();
        if (incoming.load(std::memory_order_acquire)) return;         // the last one built has not been taken yet
        boothfx::ReverbKnobs want = reverbKnobs();
        if (!boothfx::sameRoom(want, builtRoom)) { builtRoom = want; incoming.store(boothfx::buildRoom(sr, want).release(), std::memory_order_release); }
    }
    boothfx::ReverbKnobs wantedRoom() const { return reverbKnobs(); }   // for the plugin's helper: build only once the knobs hold still
    // offline: build the room and put it in place at once (no crossfade to wait for)
    void roomNow() { delete incoming.exchange(nullptr); serviceRoom(); if (auto *c = incoming.exchange(nullptr)) { reverb.dropAll(); reverb.take(c); } }

    void process(float *L, float *R, int n) {
        for (int done = 0; done < n;) { int c = std::min(block, n - done); chunk(L + done, R + done, c); done += c; }
    }
    // for the window: the tuner's ears and voice, and how hard the compressor is squeezing (dB, 0 when off)
    const vocaltune::Engine &tuner() const { return tune; }
    double compSqueeze() const { return live(sComp) ? comp.lastGR * onNow[sComp] : 0; }

private:
    bool on(int slot) const { return get(idOf(slot, 0)) >= 0.5f; }
    boothfx::ReverbKnobs reverbKnobs() const {
        boothfx::ReverbKnobs k; const FxSpec &s = kSpecs[kReverb];
        auto at = [&](const char *key) { for (int i = 0; i < s.nParams; i++) if (!std::strcmp(s.p[i].key, key)) return fxFromHost(s.p[i], get(idOf(sReverb, 1 + i))); return 0.0; };
        k.pre = at("pre"); k.size = at("size"); k.diff = at("diff"); k.decay = at("decay"); k.damp = at("damp"); k.locut = at("locut"); k.hicut = at("hicut"); k.er = at("er"); k.sep = at("sep");
        return k;
    }
    boothfx::EchoKnobs echoKnobs() const {
        boothfx::EchoKnobs k; const FxSpec &s = kSpecs[kEcho];
        auto at = [&](const char *key) { for (int i = 0; i < s.nParams; i++) if (!std::strcmp(s.p[i].key, key)) return fxFromHost(s.p[i], get(idOf(sEcho, 1 + i))); return 0.0; };
        k.mode = at("mode"); k.time = at("time"); k.fb = at("fb"); k.cutoff = at("cutoff"); k.offset = at("offset");
        return k;
    }
    // push every knob to its engine (cheap: called once a chunk)
    void apply(bool now) {
        for (std::size_t i = 0; i < vocaltune::kInfo.paramCount; i++) tune.set((int)i, get(idOf(sTune, 1 + (int)i)));
        for (std::size_t i = 0; i < vocaldouble::kInfo.paramCount; i++) dbl.set((int)i, get(idOf(sDouble, 1 + (int)i)));
        for (std::size_t i = 0; i < vocaldeep::kInfo.paramCount; i++) deep.set((int)i, get(idOf(sDeep, 1 + (int)i)));
        {   // COMPRESSOR: Frost Compressor's HIT for a voice, then its MODE, AUTO GAIN, MIX and OUTPUT; the rack has its
            // own output, so no ceiling, and no lookahead so the block adds no delay
            frostcomp::Settings s; s.autogain = get(idOf(sComp, cAutoGain)) >= 0.5f; s.ceiling = false; s.lookahead = false;
            s = frostcomp::hitSettings(frostcomp::kVocalT, get(idOf(sComp, cHit)) * 0.01, s);
            s.mode = std::clamp((int)std::lround(get(idOf(sComp, cMode))), 0, frostcomp::kNumModes - 1);
            s.mix = get(idOf(sComp, cMix)) * 0.01; s.output_db = get(idOf(sComp, cOutput));
            comp.s = s;
        }
        float lo = get(idOf(sFilter, fLowCut)), hi = get(idOf(sFilter, fHighCut)); int slope = (int)std::lround(get(idOf(sFilter, fSlope)));
        float boom = get(idOf(sFilter, fBoom)), boomHz = get(idOf(sFilter, fBoomHz)), honk = get(idOf(sFilter, fHonk)), honkHz = get(idOf(sFilter, fHonkHz));
        float box = get(idOf(sFilter, fBox)), boxHz = get(idOf(sFilter, fBoxHz));
        if (lo != fLo || hi != fHi || slope != fSl || boom != fBm || boomHz != fBmHz || honk != fHk || honkHz != fHkHz || box != fBx || boxHz != fBxHz) {
            fLo = lo; fHi = hi; fSl = slope; fBm = boom; fBmHz = boomHz; fHk = honk; fHkHz = honkHz; fBx = box; fBxHz = boxHz; frosteq::Settings s;
            s.band[0].used = true; s.band[0].on = lo > 20.5f; s.band[0].type = frosteq::LowCut; s.band[0].freq = lo; s.band[0].slope = slope;
            s.band[1].used = true; s.band[1].on = hi < 19950.f; s.band[1].type = frosteq::HighCut; s.band[1].freq = hi; s.band[1].slope = slope;
            s.band[2].used = true; s.band[2].on = std::fabs(boom) > 0.05f; s.band[2].type = frosteq::Bell; s.band[2].freq = boomHz; s.band[2].q = kBoomQ; s.band[2].gain = boom;
            s.band[3].used = true; s.band[3].on = std::fabs(honk) > 0.05f; s.band[3].type = frosteq::Bell; s.band[3].freq = honkHz; s.band[3].q = kHonkQ; s.band[3].gain = honk;
            s.band[4].used = true; s.band[4].on = std::fabs(box) > 0.05f; s.band[4].type = frosteq::Bell; s.band[4].freq = boxHz; s.band[4].q = kBoxQ; s.band[4].gain = box;
            eq.set(s);
        }
        echo.set(echoKnobs(), beat, now); reverb.set(reverbKnobs(), now);
    }
    // a block's on/off as a 5 ms fade between its input (d) and its output (in L/R)
    void blend(int slot, float *L, float *R, const float *inL, const float *inR, int n) {
        double to = on(slot) ? 1 : 0, g = onNow[slot];
        if (g == to && to == 1) return;
        for (int i = 0; i < n; i++) { g += (to - g) * aFade; L[i] = (float)(inL[i] + g * (L[i] - inL[i])); R[i] = (float)(inR[i] + g * (R[i] - inR[i])); }
        onNow[slot] = std::fabs(g - to) < 1e-4 ? to : g;
    }
    bool live(int slot) const { return on(slot) || onNow[slot] > 0; }
    // LIMIT (the rack's last step, beside OUTPUT): takes the peaks off the finished voice (a compressor evens the level, a
    // limiter the peaks: the record's hook crest; in the chain after the compressor, the filter, double, echo and reverb
    // put back what it took). A peak may stand at most (16 - LIMIT) dB over the voice's own level around it (an RMS that rises in 40 ms and falls over 150 ms), and
    // never past -1 dBFS; 0 is off. Both sides together, no look-ahead so no delay: the gain follows a held peak, so no
    // sample passes the line; 5 ms hold, 40 ms release. Level-relative on purpose: a fixed ceiling touched only the loudest
    // moments and moved the hook's crest 0.1 dB at 12 dB of drive (2026-11-25).
    // RIDE: a slow hand on the fader ahead of the compressor, the way an engineer rides a rapped verse so every line sits at
    // one level before the compressor squeezes it. It hears the voice over about 250 ms (a 100 ms mean square), keeps the
    // voice's own sung level over the last 4 s, and turns the voice toward it by up to 12 dB either way, times RIDE. Under
    // 30 dB below the sung level (a rest) it goes back to 0 dB, so it never pulls up the room between lines.
    // The compressor (HIT) evens the syllables; RIDE evens the lines: HIT 100 alone left the verse's 400 ms spread at 12.9
    // dB against the record's 6.0 (review round 3).
    void ride(float *L, float *R, int n) {
        const double amt = get(idOf(sComp, cRide)) * 0.01; if (amt <= 0 && std::fabs(rideG) < 1e-4) return;
        for (int i = 0; i < n; i++) {
            rideMs += (0.5 * (L[i] * L[i] + R[i] * R[i]) - rideMs) * rideA * (1.0 / 16);
            if (++rideN >= 16) {   // the level and the gain it wants, every 16 samples
                rideN = 0; const double lvl = 10 * std::log10(rideMs + 1e-12);
                // the sung level: never more than 12 dB under what is coming in (the first line sets it at once), up over
                // about 2 s, down over 4 s
                if (lvl > rideLong + 12) rideLong = lvl - 12;
                if (lvl > rideLong - 30 && lvl > -70) { rideLong += (lvl - rideLong) * (lvl > rideLong ? rideAU : rideAL); rideWant = std::clamp(rideLong - lvl, -12.0, 12.0) * amt; }
                else rideWant = 0;   // a rest: the fader goes back to where it started, so the room between lines is never pulled up
            }
            rideG += (rideWant - rideG) * rideAg;
            const float g = (float)std::pow(10.0, rideG / 20); L[i] *= g; R[i] *= g;
        }
    }
    double rideMs = 0, rideLong = -100, rideG = 0, rideWant = 0, rideA = 0.002, rideAL = 1e-4, rideAU = 3e-4, rideAg = 2.6e-4; int rideN = 0;
    void limit(float *L, float *R, int n) {
        double amt = get(idOf(sGlobal, gLimit));
        if (amt <= 0.01) { limEnv = 0; limGR = 0; return; }
        double room = std::pow(10.0, (16.0 - amt) / 20.0), mk = std::pow(10.0, 0.25 * amt / 20.0), ceil = kCeil / mk;   // makeup: LIMIT 9 lost 2.2 dB of level
        for (int i = 0; i < n; i++) {
            double l = L[i], r = R[i], a = std::max(std::fabs(l), std::fabs(r));
            double e = 0.5 * (l * l + r * r); limMs += (e - limMs) * (e > limMs ? limRmsUp : limRms);
            // a rest: the voice 30 dB under its level of the last seconds; the first 40 ms after one pass untouched, so the
            // first syllable of a phrase is not squashed while the running level catches up (it raised a plain sung tone's
            // crest 6.3 -> 7.7 dB without it)
            limFast += (e - limFast) * limA10; limLong += (e - limLong) * (e > limLong ? limA300 : limA3s);
            if (limFast < 1e-3 * limLong || limLong < 1e-9) limGrace = (int)(0.04 * sr); else if (limGrace > 0) limGrace--;
            double line = limGrace > 0 ? ceil : std::min(ceil, std::max(1e-5, std::sqrt(limMs)) * room);
            double over = a / line;
            if (over >= limEnv) { limEnv = over; limHold = (int)(0.005 * sr); }
            else if (limHold > 0) limHold--;
            else limEnv = std::max(over, limEnv * limRel);
            double g = limEnv > 1 ? 1 / limEnv : 1.0;
            limGR = std::max(limGR * limRel, 1 - g);
            L[i] = (float)(l * g * mk); R[i] = (float)(r * g * mk);
        }
    }
    // CLIP (2026-11-26, the Gauntlet narrator): a soft clipper on the finished voice, sample by sample, against the voice's
    // own level over the last seconds (a mean square that rises over 300 ms and falls over 3 s), so the first word after a
    // pause is bent too: LIMIT lets 40 ms after every rest through on purpose (a sung phrase's start), and one-word lines
    // are all starts. Its line stands (16 - CLIP) dB over that level; the wave is left alone up to half the line and bent by
    // tanh above it, never cut flat. That bending is GRIT, not only peak rounding: at CLIP 12 the knee is 2 dB under the
    // level, so a vowel's own peaks bend too (racktest: a steady tone at its level reads about 0.6% THD at CLIP 12, 4.6% at
    // 15; the review's run of the same maths read 12% at 18). It comes after REVERB, so the room's tail is bent with the voice. The narrator's lines on the disc
    // stand 5.6 dB from peak to loudness (BS.1770, per line), his dry takes 15.8. No look-ahead, no delay. Before the first
    // sound it does nothing (no level yet). The 300 ms rise was tried against 100, 30 and 10 ms on his 58 takes (review
    // round 2): faster lifts a word's start (first 60 ms under the rest -18.0 -> -15.3 dB; dry -14.9, the narrator -1.2) but
    // loses what CLIP is for (peak over loudness 7.8 -> 10.8, short crest 6.1 -> 8.1; the narrator 5.6 and 6.4).
    void clip(float *L, float *R, int n) {
        const double amt = get(idOf(sGlobal, gClip));
        if (amt <= 0.01) { clipMs = 0; return; }
        const double room = std::pow(10.0, (16.0 - amt) / 20.0);
        for (int i = 0; i < n; i++) {
            const double e = 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]);
            clipMs += (e - clipMs) * (e > clipMs ? limA300 : limA3s);
            const double line = std::sqrt(clipMs) * room;
            if (line < 1e-6) continue;
            float *io[2] = {L, R};
            for (int c = 0; c < 2; c++) {
                const double x = io[c][i], a = std::fabs(x) / line;
                // a soft knee: straight up to half the line, then tanh above it (continuous in value and slope)
                const double y = a <= 0.5 ? a : 0.5 + 0.5 * std::tanh((a - 0.5) / 0.5);
                io[c][i] = (float)std::copysign(y * line, x);
            }
        }
    }
    double clipMs = 0;   // no make-up gain: on his 58 takes CLIP 12 left the loudness as it was, 15 took 1.1 dB, 18 took 2.7
    static constexpr double kCeil = 0.891250938;   // -1 dBFS
    double limEnv = 0, limGR = 0, limRel = 0.99974, limMs = 0, limRms = 1e-4, limRmsUp = 2e-3, limFast = 0, limLong = 0, limA10 = 2e-3, limA300 = 7e-5, limA3s = 7e-6; int limHold = 0, limGrace = 0;
    void chunk(float *L, float *R, int n) {
        apply(false);
        if (reverb.canTake()) if (auto *c = incoming.exchange(nullptr, std::memory_order_acq_rel)) reverb.take(c);
        auto keep = [&] { std::copy_n(L, n, dL.data()); std::copy_n(R, n, dR.data()); };
        for (int b : orderOf((int)std::lround(get(idOf(sGlobal, gOrder))))) switch (b) {
        case sTune: if (live(sTune)) { keep(); tune.process(L, R, n); blend(sTune, L, R, dL.data(), dR.data(), n); } break;
        case sFilter: if (live(sFilter)) { keep(); eq.process(dL.data(), dR.data(), L, R, n); blend(sFilter, L, R, dL.data(), dR.data(), n); } break;
        case sDouble: if (live(sDouble)) { keep(); dbl.process(L, R, n); blend(sDouble, L, R, dL.data(), dR.data(), n); } break;
        case sEcho: if (live(sEcho)) {                                 // Booth Echo as its plugin does it: dry x DRY + echo(send x WET x 0.8)
            keep(); double wt = get(kEchoWet) * 0.01, dt = get(kEchoDry) * 0.01;
            for (int i = 0; i < n; i++) { echoWet += (wt - echoWet) * aKnob; tL[i] = (float)(L[i] * echoWet * 0.8); tR[i] = (float)(R[i] * echoWet * 0.8); }
            echo.process(tL.data(), tR.data(), wL.data(), wR.data(), (size_t)n);
            for (int i = 0; i < n; i++) { echoDry += (dt - echoDry) * aKnob; L[i] = (float)(echoDry * L[i] + wL[i]); R[i] = (float)(echoDry * R[i] + wR[i]); }
            blend(sEcho, L, R, dL.data(), dR.data(), n);
        } break;
        case sReverb: if (live(sReverb)) {                             // Booth Reverb: dry x DRY + room(mono send x WET x 1.1)
            keep(); double wt = get(kRevWet) * 0.01, dt = get(kRevDry) * 0.01;
            for (int i = 0; i < n; i++) { revWet += (wt - revWet) * aKnob; mono[i] = (float)(0.5 * (L[i] + R[i]) * revWet * 1.1); }
            reverb.process(mono.data(), wL.data(), wR.data(), (size_t)n);
            for (int i = 0; i < n; i++) { revDry += (dt - revDry) * aKnob; L[i] = (float)(revDry * L[i] + wL[i]); R[i] = (float)(revDry * R[i] + wR[i]); }
            blend(sReverb, L, R, dL.data(), dR.data(), n);
        } break;
        case sDeep: if (live(sDeep)) { keep(); deep.process(L, R, n); blend(sDeep, L, R, dL.data(), dR.data(), n); } break;
        case sComp: if (live(sComp)) { keep(); ride(L, R, n); float *io[2] = {L, R}; comp.process(io, io, 2, nullptr, 0, n); blend(sComp, L, R, dL.data(), dR.data(), n); } break;
        case sPhone: if (live(sPhone)) { keep(); phone(L, R, n); blend(sPhone, L, R, dL.data(), dR.data(), n); } break;
        }
        double og = std::pow(10.0, get(idOf(sGlobal, gOutput)) / 20.0);
        for (int i = 0; i < n; i++) { outGain += (og - outGain) * aKnob; L[i] = (float)(L[i] * outGain); R[i] = (float)(R[i] * outGain); }
        clip(L, R, n);    // CLIP before LIMIT, so LIMIT's -1 dBFS line holds whatever CLIP leaves
        limit(L, R, n);   // last, after OUTPUT, so its -1 dBFS line holds whatever OUTPUT does
    }

    // TELEPHONE: the voice crunched a little (the earpiece), then Frost EQ's phone-line or radio curve. Both curves
    // run, and KIND crossfades between them over 5 ms, so flipping it never clicks.
    void phone(float *L, float *R, int n) {
        const double kind = get(idOf(sPhone, pKind)) >= 0.5f ? 1 : 0, mx = get(idOf(sPhone, pMix)) * 0.01;
        const double lv = std::pow(10.0, get(idOf(sPhone, pLevel)) / 20.0), g = 1 + 0.09 * get(idOf(sPhone, pCrunch));
        for (int i = 0; i < n; i++) {
            phKind += (kind - phKind) * aFade; phMix += (mx - phMix) * aKnob; phLevel += (lv - phLevel) * aKnob;
            float *io[2] = {L, R};
            for (int c = 0; c < 2; c++) {
                const double x = io[c][i], d = g > 1.001 ? std::tanh(g * x) / g : x;   // the earpiece: quiet parts as they were, loud ones rounded off
                double y[2] = {d, d};
                for (int k = 0; k < 2; k++) for (int b = 0; b < phN[k]; b++) for (int s = 0; s < phD[k][b].n; s++) y[k] = frosteq::tick(phD[k][b].st[s], phS[k][c][b][s], y[k]);
                double wet = ((1 - phKind) * y[0] * kPhoneTrim[0] + phKind * y[1] * kPhoneTrim[1]) * phLevel;
                io[c][i] = (float)(phMix * wet + (1 - phMix) * x);
            }
        }
    }
    double sr = 48000, beat = 0.5, aFade = 1, aKnob = 1; int block = 512;
    std::vector<std::atomic<float>> values;
    vocaltune::Engine tune; vocaldouble::Engine dbl; vocaldeep::Engine deep; frosteq::Engine eq; boothfx::Echo echo; boothfx::Reverb reverb;
    frostcomp::Compressor comp;
    frosteq::BandDesign phD[2][frosteq::kMaxStartBands]; frosteq::SvfState phS[2][2][frosteq::kMaxStartBands][4]; int phN[2] = {0, 0};
    double phKind = 0, phMix = 1, phLevel = 1;
    // measured on the dry take (renders/in/live-vocal-dry-40s.wav) at the default CRUNCH 30: OLD TELEPHONE came out -1.35 dB
    // and RADIO -3.37 dB of RMS, so each is turned back up by that much (tools/racktest checks it on the same take)
    static constexpr double kPhoneTrim[2] = {1.168, 1.474};
    boothfx::ReverbKnobs builtRoom; std::atomic<boothfx::Convolver *> incoming{nullptr};
    std::vector<float> dL, dR, tL, tR, wL, wR, mono;
    double onNow[kNumSlots] = {0, 0, 0, 0, 0, 0, 0, 0}, echoWet = 0, echoDry = 1, revWet = 0, revDry = 1, outGain = 1;
    float fLo = -1, fHi = -1, fBm = -99, fBmHz = -1, fHk = -99, fHkHz = -1, fBx = -99, fBxHz = -1; int fSl = -1;
};

}  // namespace frostvocals
