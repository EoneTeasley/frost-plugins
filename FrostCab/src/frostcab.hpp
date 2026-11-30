// FROST CAB: one FL plugin that is a whole guitar rig: a pedalboard, an amp head and a speaker cabinet with a mic.
// His asks, 2026-11-22: "a guitar cabinet fl plugin ... reuse other plugins as pedals to add to the chain keep their
// names and everything tied to what it actually is so if i change the plugin itself wherever it is used should be
// also changed", and his picks: "Pedals + amp + cab", "Artist cabs".
//
// THE ONE-SOURCE RULE, HERE (FrostSuite/SUITE.md rule 2): every pedal and amp below is that plugin's OWN Engine,
// #included from its own folder. Its name on screen is its own kInfo.name and its knobs are its own kParams, read at
// build time; this file types none of them. Rename a pedal or add a knob in its header and Frost Cab follows on the
// next build. Presets name a pedal by its 4-letter code and a knob by the pedal's own knob name, and
// tools/cabtest.cpp fails if any preset names a knob that no longer exists.
//
// PARAMETER IDS ARE FIXED PER SLOT, NOT PACKED: the rig's own knobs are 0-99, pedal slot s is 100*s .. 100*s+99
// (+0 is its On switch, +1+i its knob i), the amps 2000/2100/2200, the rotary speaker 3000. A pedal appending a knob
// (rule 4) cannot move another pedal's ids, so FL's saved projects keep every value. Only ever append slots.
//
// SIGNAL: guitar -> the board in kBoard's order (all mono) -> the chosen amp head (speaker volts) -> the cabinet and
// mic, or the rotary speaker (stereo) in place of the cabinet -> output. A pedal that is off costs nothing.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../PedalCircuits/src/bassmaker.hpp"
#include "../../PedalCircuits/src/basspresence.hpp"
#include "../../PedalCircuits/src/wah.hpp"
#include "../../PedalCircuits/src/bluebox90.hpp"
#include "../../PedalCircuits/src/octavia.hpp"
#include "../../PedalCircuits/src/fuzzface.hpp"
#include "../../PedalCircuits/src/microamp.hpp"
#include "../../PedalCircuits/src/tubescreamer.hpp"
#include "../../PedalCircuits/src/ds1.hpp"
#include "../../PedalCircuits/src/univibe.hpp"
#include "../../PedalCircuits/src/ph3.hpp"
#include "../../PedalCircuits/src/ce2.hpp"
#include "../../PedalCircuits/src/tapeecho.hpp"
#include "../../PedalCircuits/src/springreverb.hpp"
#include "../../PedalCircuits/src/rotary.hpp"
#include "../../FrostAmps/src/plexi.hpp"
#include "../../FrostAmps/src/blackface.hpp"
#include "../../FrostAmps/src/dumble.hpp"
#include "../../FrostAmps/src/bassbreaker15.hpp"
#include "cabinet.hpp"
#include "bbtrim-table.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace frostcab {

// ---------------------------------------------------------------- the pieces, each the plugin's own Engine
struct Piece {
    virtual ~Piece() {}
    virtual const frost::PedalInfo &info() const = 0;
    virtual void prepare(double sr, int maxBlock) = 0;
    virtual void reset() = 0;
    virtual void set(int i, float v) = 0;
    virtual void process(float *L, float *R, int n) = 0;
    virtual int latency() const = 0;
    virtual double tail() const = 0;
};
template <class E, const frost::PedalInfo &I>
struct PieceOf final : Piece {
    E e;
    const frost::PedalInfo &info() const override { return I; }
    void prepare(double sr, int mb) override { e.prepare(sr, mb); }
    void reset() override { e.reset(); }
    void set(int i, float v) override { e.set(i, v); }
    void process(float *L, float *R, int n) override { e.process(L, R, n); }
    int latency() const override { return e.latency(); }
    double tail() const override { return e.tail(); }
};

// The board, in signal order. `slot` fixes the parameter ids (100*slot ..): never renumber, only append new slots.
// Every guitar pedal and amp plugin of the suite is here: FrostSuite/tools/suite-check.mjs (rule CAB) fails on a
// suite.json "pedal" or "amp" row, or a PedalCircuits/FrostAmps plugin, that is in neither kBoard, kAmps nor kRotary.
struct BoardRow { int slot; const frost::PedalInfo &info; std::unique_ptr<Piece> (*make)(); };
template <class E, const frost::PedalInfo &I> std::unique_ptr<Piece> makePiece() { return std::make_unique<PieceOf<E, I>>(); }

inline const BoardRow kBoard[] = {
    {12, bassmaker::kInfo, makePiece<bassmaker::Engine, bassmaker::kInfo>},          // 2026-11-24: first, it tracks the clean guitar
    {13, basspresence::kInfo, makePiece<basspresence::Engine, basspresence::kInfo>}, // 2026-11-24: makes the bass sit in a mix, right after the bass is made
    {1, wah::kInfo, makePiece<wah::Engine, wah::kInfo>},
    {2, octavia::kInfo, makePiece<octavia::Engine, octavia::kInfo>},
    {11, bluebox90::kInfo, makePiece<bluebox90::Engine, bluebox90::kInfo>},          // 2026-11-24: beside the other octave fuzz
    {3, fuzzface::kInfo, makePiece<fuzzface::Engine, fuzzface::kInfo>},
    {14, microamp::kInfo, makePiece<microamp::Engine, microamp::kInfo>},              // 2026-11-25: the clean boost, pushes the drives and the amp
    {4, tubescreamer::kInfo, makePiece<tubescreamer::Engine, tubescreamer::kInfo>},
    {5, ds1::kInfo, makePiece<ds1::Engine, ds1::kInfo>},
    {6, univibe::kInfo, makePiece<univibe::Engine, univibe::kInfo>},
    {7, ph3::kInfo, makePiece<ph3::Engine, ph3::kInfo>},
    {8, ce2::kInfo, makePiece<ce2::Engine, ce2::kInfo>},
    {9, tapeecho::kInfo, makePiece<tapeecho::Engine, tapeecho::kInfo>},
    {10, springreverb::kInfo, makePiece<springreverb::Engine, springreverb::kInfo>},
};
inline constexpr int kBoardCount = (int)std::size(kBoard);

// The amp heads; the rig's "Amp" knob picks one (0 = none). Ids 100*slot (2000, 2100, ...).
inline const BoardRow kAmps[] = {
    {20, plexi::kInfo, makePiece<plexi::Engine, plexi::kInfo>},
    {21, blackface::kInfo, makePiece<blackface::Engine, blackface::kInfo>},
    {22, dumble::kInfo, makePiece<dumble::Engine, dumble::kInfo>},
    {23, bassbreaker15::kInfo, makePiece<bassbreaker15::Engine, bassbreaker15::kInfo>},   // 2026-11-24, his own amp
};
inline constexpr int kAmpCount = (int)std::size(kAmps);
// Each head's output level, in the cab only, in dB (a level, never a tone: it is applied after the head). The Bassbreaker 15
// was fitted to HIS amp's own terminals, and in the cab at its defaults it played 17-28 dB under the other three heads
// (2026-11-26, a pluck through Clean / Khruangbin / SRV with only the head switched: -42.5 / -34.5 / -44.0 dBFS rms against
// Plexi -22.8 / -16.6 / -20.3, Blackface -25.9 / -17.5 / -16.2, Dumble -21.6 / -14.3 / -22.8). Owner, asked: "Match its
// level". +18 dB lands it inside the other heads' spread at its own defaults; the stand-alone Bassbreaker plugin is untouched.
// A FLAT +18 was wrong (c0264d55d0, found by review the same day): the Bassbreaker's Gain and Master add ~21 dB between
// their defaults and full, where the other heads' Volume adds 4-10, so turned up it peaked +10 dBFS against the loudest
// other head's +1.5. Falls per knob (0523e8f39b) were wrong too: they added up past where the amp saturates, so there
// turning a knob up made it QUIETER, and they missed the cab's own Input. So the trim follows how loud the head ITSELF is
// at its Gain, Master and input (the rig's Input + its own Input level + what the pedals in front add), read from src/bbtrim-table.hpp, which
// tools/bbtrim-gen.cpp measured from the Bassbreaker's own engine: at or under its default level the full +18; above
// it, the head's own rise is kept at kFollow of itself (0.5: Gain 10 / Master 10 lands between the Blackface and the Dumble at
// Volume 10). The head never gets quieter turning up, and the kept share is above 0, so neither does the cab.
// What the pedals add is MEASURED, the drive pedals' own gain (the board up to the Uni-Vibe, kLevelPedals: the bass makers,
// wah, Octavia, Blue Box, Fuzz Face, Micro Amp, Tube Screamer and DS-1; the modulation and time pedals after them add
// tails and echoes, not drive, and counted they turned the Khruangbin rig 3 dB down): the level after them over the level into them, each a slow
// mean square (kBoardTau), so it follows a boost's knob and not how hard he plays (both levels move together). Review
// 2026-11-26: the Micro Amp at full into the Bassbreaker peaked +5.0 dBFS, 4.5 dB over the loudest other head, because
// the table only read knobs. cabtest group 8b checks the whole Gain x Master x Input x rig Input grid and boosts in front.
// "Match all three" (owner, 2026-11-27): on the test chord the Octavia rig sat 6.0 dB under the other heads with the Bassbreaker,
// the Fuzz Face rig 2.2 and the SRV Tube Screamer rig 2.3. Three causes, three fixes: (1) a fuzz's measured gain CLIMBED as its
// notes died (3.5 to 9.4 dB inside a second: the fuzz holds its level while what goes in falls), so the two levels are peak-held
// (kBoardHold) and the gain is read off the loudest of each; (2) a drive pedal's few dB are not a boost: under kBoardDead the
// board is not counted at all; (3) with a drive pedal on, the Bassbreaker sits kDriveLift higher, a lift that fades out over
// kLiftFade dB of counted gain (a real boost, the Micro Amp, gets none of it). And past kKnee dB over its default the head keeps
// only kFollowTop of its rise, so the whole grid still peaks under +3 dBFS. Every rig then sits within 0.6 dB of the other
// heads' spread (cabtest group 8c).
struct AmpTrim { float db; bool follows; };
inline constexpr AmpTrim kAmpTrim[] = {{0, false}, {0, false}, {0, false}, {19, true}};
static_assert(std::size(kAmpTrim) == std::size(kAmps), "one level per amp head, in kAmps order");
inline constexpr float kFollow = 0.5f, kKnee = 12.f, kFollowTop = 0.2f;
inline constexpr float kBoardDead = 6.f, kDriveLift = 2.5f, kLiftFade = 6.f;   // dB
inline constexpr double kBoardTau = 0.3, kBoardHold = 3.0;   // seconds: how slowly the board's measured gain moves; how long a peak of it is held
inline const int kLevelPedals = [] { for (int b = 0; b < kBoardCount; b++) if (&kBoard[b].info == &univibe::kInfo) return b; return kBoardCount; }();
inline float bbLevel(float gain, float master, float inDb) {   // the table, trilinear, in dB
    using namespace bbtrim;
    auto at = [](float v, float step, int n, int &i, float &f) { float x = std::clamp(v / step, 0.f, (float)(n - 1)); i = std::min((int)x, n - 2); f = x - (float)i; };
    int g, m, t; float fg, fm, ft;
    at(gain, kStep, kG, g, fg); at(master, kStep, kM, m, fm); at(inDb - kT0, kTStep, kT, t, ft);
    float out = 0;
    for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) for (int c = 0; c < 2; c++)
        out += (a ? fg : 1 - fg) * (b ? fm : 1 - fm) * (c ? ft : 1 - ft) * kLevel[g + a][m + b][t + c];
    return out;
}
inline const BoardRow kRotary = {30, rotary::kInfo, makePiece<rotary::Engine, rotary::kInfo>};

// ---------------------------------------------------------------- the rig's own knobs (ids 0..99, append only)
inline const char *const kAmpChoices[] = {"No amp", plexi::kInfo.name, blackface::kInfo.name, dumble::kInfo.name,
                                          bassbreaker15::kInfo.name};
static_assert(std::size(kAmpChoices) == 1 + std::size(kAmps), "one Amp choice per amp head, in kAmps order");
inline const char *const kCabChoices[] = {cabinet::kModels[0].name, cabinet::kModels[1].name, cabinet::kModels[2].name,
                                          cabinet::kModels[3].name, cabinet::kModels[4].name, rotary::kInfo.name, "No cabinet"};
static_assert(std::size(kCabChoices) == cabinet::kModelCount + 2, "the cabinets, then the rotary speaker, then none");
inline constexpr int kCabRotary = cabinet::kModelCount, kCabNone = cabinet::kModelCount + 1;

enum RigParam { kAmp, kCab, kMicPos, kMicDist, kRoom, kInputDb, kOutputDb, kRigCount };
inline const frost::Param kRigParams[] = {
    {"Amp", 0, (float)kAmpCount, 2, frost::Unit::Indexed, kAmpChoices},
    {"Cabinet", 0, (float)kCabNone, 1, frost::Unit::Indexed, kCabChoices},
    {"Mic position", 0, 100, 30, frost::Unit::Percent},          // 0 = on the dust cap, 100 = the cone's edge
    {"Mic distance (cm)", 1, 60, 3, frost::Unit::Generic},
    {"Room", 0, 100, 15, frost::Unit::Percent},
    {"Input", -24, 24, 0, frost::Unit::Decibels},                // the guitar's level into the board (1 V = 0 dBFS)
    {"Output", -24, 24, -6, frost::Unit::Decibels},              // -6: a cranked head peaks near its own 0 dBFS
};
static_assert(std::size(kRigParams) == kRigCount, "kRigParams follows RigParam");

inline constexpr const char *kName = "Frost Cab";
inline constexpr const char *kSubtype = "FCab";
inline constexpr unsigned kOnId = 0;   // +0 of a board slot

// A piece's knob that starts somewhere else INSIDE the cab than in its own plugin, by the piece's own code, knob index
// and value names (nothing retyped). The Bassbreaker 15 is a combo: alone it plays through its own speaker, but in the
// cab its speaker is the cabinet, so it starts on its own "Head only" output. cabtest checks each row.
struct CabDefault { const char *code; int index; float value; };
inline constexpr CabDefault kCabDefaults[] = {
    {bassbreaker15::kInfo.subtype, bassbreaker15::pOutput, (float)bassbreaker15::kHeadOut},
};

// ---------------------------------------------------------------- the parameter table, built from the pieces' own info
struct ParamDesc {
    unsigned id;
    std::string name;          // "<the piece's own name>: <its own knob name>", or a rig knob's name
    frost::Param p;            // min/max/default/unit/choices: the piece's own
    int owner;                 // -1 rig, 0..kBoardCount-1 board, 100+j amp j, 200 rotary
    int index;                 // the knob's index in its owner (-1 = a board slot's On switch)
};
inline unsigned slotBase(int slot) { return 100u * (unsigned)slot; }

inline std::vector<ParamDesc> buildParams() {
    std::vector<ParamDesc> out;
    for (int i = 0; i < kRigCount; i++) out.push_back({(unsigned)i, kRigParams[i].name, kRigParams[i], -1, i});
    auto add = [&](const BoardRow &r, int owner, bool hasOn) {
        unsigned b = slotBase(r.slot);
        std::string nm = r.info.name;
        if (hasOn) out.push_back({b + kOnId, nm + ": On", {"On", 0, 1, 0, frost::Unit::Switch}, owner, -1});
        for (size_t k = 0; k < r.info.paramCount; k++) {
            frost::Param p = r.info.params[k];
            for (auto &cd : kCabDefaults)
                if (std::strcmp(cd.code, r.info.subtype) == 0 && cd.index == (int)k) p.def = cd.value;
            out.push_back({b + 1 + (unsigned)k, nm + ": " + r.info.params[k].name, p, owner, (int)k});
        }
    };
    for (int i = 0; i < kBoardCount; i++) add(kBoard[i], i, true);
    for (int j = 0; j < kAmpCount; j++) add(kAmps[j], 100 + j, false);
    add(kRotary, 200, false);
    return out;
}

// ---------------------------------------------------------------- presets: by code and the pieces' own knob names
struct Setting { const char *code; const char *knob; float value; };   // code: a kInfo.subtype, or "rig"
struct Preset { const char *name; std::vector<Setting> settings; };    // a board pedal named here is switched ON

// The presets FL lists: ONLY the rigs he actually played through Frost Cab in his reels and songs (owner, 2026-11-30:
// "the presets for the cab should only be presets i used in these reels or in songs i worked on"). Each is read
// knob for knob from the Frost Cab saved in that FL project (Neck - Live Multitrack, L4D2 Intro - guitar and banjo
// backing, Left 4 Dead Work = Banjo Slide Lesson, Ghost town), keeping the rig's own knobs, the head in use and the
// pedals that were switched on; a knob left at its default is left out (load() resets every knob first).
inline const std::vector<Preset> &presets() {
    static const std::vector<Preset> p = {
        {"Neck live: rhythm guitar",
         {{"rig", "Amp", 3}, {"rig", "Cabinet", 1}, {"rig", "Mic position", 30}, {"rig", "Mic distance (cm)", 3}, {"rig", "Room", 15}, {"rig", "Input", 0}, {"rig", "Output", -6}, {"DmSS", "Deep", 1}}},
        {"Neck live: rhythm guitar double",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 2}, {"rig", "Mic position", 30}, {"rig", "Mic distance (cm)", 3}, {"rig", "Room", 15}, {"rig", "Input", 0}, {"rig", "Output", -6}, {"BfAB", "Treble", 5.67f}, {"BfAB", "Middle", 5.2f}, {"BfAB", "Bass", 4.64f}}},
        {"Neck live: lead guitar",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 3}, {"rig", "Mic position", 5.87f}, {"rig", "Mic distance (cm)", 5.15f}, {"rig", "Room", 44.2f}, {"rig", "Input", 0}, {"rig", "Output", -4.55f}, {"DS1c", "Dist", 36.75f}, {"DS1c", "Tone", 30.68f}, {"SpRv", "Dwell", 1.03f}, {"SpRv", "Mix", 1.24f}, {"SpRv", "Tone", 4.33f}, {"SpRv", "Voice", 1}, {"BfAB", "Model", 2}, {"BfAB", "Treble", 4.73f}, {"BfAB", "Middle", 5.13f}, {"BfAB", "Reverb", 2.44f}, {"BfAB", "Intensity", 1.11f}, {"BfAB", "Vibrato pedal", 0}}},
        {"Neck live: clean guitar, louder amp",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 1}, {"rig", "Mic position", 30}, {"rig", "Mic distance (cm)", 3}, {"rig", "Room", 15}, {"rig", "Input", 0}, {"rig", "Output", -6}, {"BfAB", "Volume", 7.06f}, {"BfAB", "Treble", 4.76f}, {"BfAB", "Reverb", 1}}},
        {"Neck live: clean guitar, soft reverb",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 1}, {"rig", "Mic position", 30}, {"rig", "Mic distance (cm)", 3}, {"rig", "Room", 15}, {"rig", "Input", 0}, {"rig", "Output", -6}, {"BfAB", "Bass", 3.93f}, {"BfAB", "Reverb", 1.71f}}},
        {"Left 4 Dead 2 reel: red Strat (Tube Screamer)",
         {{"rig", "Amp", 3}, {"rig", "Cabinet", 0}, {"rig", "Mic position", 13.44f}, {"rig", "Mic distance (cm)", 3}, {"rig", "Room", 15}, {"rig", "Input", 0}, {"rig", "Output", -6}, {"TS80", "Drive", 36.18f}, {"TS80", "Tone", 75.42f}, {"TS80", "Model", 2}}},
        {"Frost 4 Dead reel: banjo",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 3}, {"rig", "Mic position", 13.99f}, {"rig", "Mic distance (cm)", 44.84f}, {"rig", "Room", 0}, {"rig", "Input", 0}, {"rig", "Output", 2.8f}, {"TS80", "Drive", 44.72f}, {"TS80", "Tone", 64.75f}, {"TS80", "Level", 91.93f}, {"TpEc", "Time", 45}, {"TpEc", "Repeats", 30}, {"TpEc", "Mix", 0}, {"BfAB", "Model", 2}, {"BfAB", "Volume", 7.31f}, {"BfAB", "Treble", 7.12f}, {"BfAB", "Bright", 1}, {"BfAB", "Reverb", 1.9f}, {"BfAB", "Speed", 3.63f}}},
        {"Ghost Town theme",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 1}, {"rig", "Mic position", 30}, {"rig", "Mic distance (cm)", 3}, {"rig", "Room", 15}, {"rig", "Input", 0}, {"rig", "Output", -6}, {"BfAB", "Volume", 6.52f}, {"BfAB", "Treble", 4.82f}, {"BfAB", "Reverb", 1}}},
    };
    return p;
}

// The CHECKS' test rigs (tools/cabtest.cpp, tools/cab_check.mm), not shipped in FL's preset menu since 2026-11-30:
// starting points in each player's direction, built from the pieces we have, not anybody's documented settings.
inline const std::vector<Preset> &testRigs() {
    static const std::vector<Preset> p = {
        {"Clean: Super Reverb", {{"rig", "Amp", 2}, {"rig", "Cabinet", 2}, {"BfAB", "Model", 1}, {"BfAB", "Channel", 1},
                                 {"BfAB", "Volume", 3}, {"BfAB", "Reverb", 3}}},
        {"SRV: Tube Screamer into a Vibroverb",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 1}, {"rig", "Mic position", 35}, {"rig", "Mic distance (cm)", 4},
          {"TS80", "Model", 1}, {"TS80", "Drive", 25}, {"TS80", "Tone", 60}, {"TS80", "Level", 90},
          {"BfAB", "Model", 0}, {"BfAB", "Channel", 1}, {"BfAB", "Volume", 6}, {"BfAB", "Treble", 6}, {"BfAB", "Middle", 5},
          {"BfAB", "Bass", 4}, {"BfAB", "Reverb", 3}}},
        {"SRV: Dumble into the Vibratone",
         {{"rig", "Amp", 3}, {"rig", "Cabinet", (float)kCabRotary}, {"DmSS", "Volume", 5}, {"DmSS", "Treble", 6},
          {"Rtry", "Cabinet", 0}, {"Rtry", "Speed", 0}, {"Rtry", "Drive", 10}}},
        {"Hendrix: wah and Fuzz Face into a Plexi",
         {{"rig", "Amp", 1}, {"rig", "Cabinet", 0}, {"rig", "Mic position", 25}, {"FWah", "Pedal", 55}, {"FWah", "Model", 0},
          {"FzFc", "Fuzz", 100}, {"FzFc", "Volume", 80}, {"Plx9", "Volume I (High Treble)", 8}, {"Plx9", "Presence", 6}}},
        {"Hendrix: Octavia and Uni-Vibe into a Plexi",
         {{"rig", "Amp", 1}, {"rig", "Cabinet", 0}, {"Octv", "Boost", 90}, {"Octv", "Volume", 60}, {"UVib", "Speed", 35},
          {"UVib", "Intensity", 75}, {"UVib", "Chorus/Vibrato", 0}, {"Plx9", "Volume I (High Treble)", 7}}},
        {"Khruangbin: chorus and tape echo, clean Deluxe",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 3}, {"rig", "Room", 30}, {"CE2c", "Rate", 35}, {"CE2c", "Depth", 60},
          {"TpEc", "Time", 45}, {"TpEc", "Repeats", 30}, {"TpEc", "Mix", 30}, {"BfAB", "Model", 2}, {"BfAB", "Channel", 1},
          {"BfAB", "Volume", 3}, {"BfAB", "Reverb", 4}}},
        {"Khruangbin: phaser and spring, Super Reverb",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 2}, {"PH3s", "Rate", 20}, {"PH3s", "Depth", 80}, {"SpRv", "Mix", 4},
          {"BfAB", "Model", 1}, {"BfAB", "Channel", 0}, {"BfAB", "Volume", 3}}},
        // 2026-11-24, his ask: "add all this into a stack in frost cab ... i should be able to just click a preset ...
        // and it does all this" (making a bass louder and easier to hear in a mix). Bass Presence does the whole
        // recipe at its own defaults; no amp and no cabinet, so a bass track, an 808 or a synth bass goes straight
        // through it. Our starting points, not anybody's documented settings; nobody has listened to them yet.
        {"Bass: louder in the mix",
         {{"rig", "Amp", 0}, {"rig", "Cabinet", (float)kCabNone}, {"rig", "Output", 0}, {"BsPr", "Growl", 50}}},
        {"Bass: 808 and sub bass you can hear on a phone",
         {{"rig", "Amp", 0}, {"rig", "Cabinet", (float)kCabNone}, {"rig", "Output", 0}, {"BsPr", "Crossover", 100},
          {"BsPr", "Growl", 70}, {"BsPr", "Drive", 75}, {"BsPr", "Octave up", 25}, {"BsPr", "Definition", 5},
          {"BsPr", "Squash", 50}}},
        {"Bass: guitar made into a bass, louder in the mix",
         {{"rig", "Amp", 0}, {"rig", "Cabinet", (float)kCabNone}, {"rig", "Output", 0}, {"BsMk", "Bass", 100},
          {"BsMk", "Chords play root", 1}, {"BsPr", "Growl", 45}, {"BsPr", "Attack", 3}}},
        // 2026-11-25, his ask "i need a clean boost pedal": the Micro Amp pushing a small clean Deluxe into the edge of
        // breakup (+18 dB at 70%; at Volume 2 the Deluxe is clean without it). Our starting point, not anybody's documented settings; nobody has listened to it yet.
        {"Boost: Micro Amp into a clean Deluxe",
         {{"rig", "Amp", 2}, {"rig", "Cabinet", 3}, {"MAmp", "Gain", 70}, {"BfAB", "Model", 2}, {"BfAB", "Channel", 1},
          {"BfAB", "Volume", 2}, {"BfAB", "Reverb", 2}}},
        // 2026-11-26: the Bassbreaker 15 (his own amp) on its own defaults, into the 1x12 it has in its combo; the owner asked for its level to match
        {"Bassbreaker 15 into a 1x12", {{"rig", "Amp", 4}, {"rig", "Cabinet", 3}}},
    };
    return p;
}

// ---------------------------------------------------------------- the rig
class Engine {
public:
    Engine() : params(buildParams()) {
        for (auto &r : kBoard) board.push_back(r.make());
        for (auto &r : kAmps) amps.push_back(r.make());
        rot = kRotary.make();
        values.resize(params.size());
        for (size_t i = 0; i < params.size(); i++) { values[i] = params[i].p.def; byId(params[i].id) = (int)i; }
        on.assign(kBoardCount, false);
        ampRows.assign(kAmpCount, {});
        for (size_t i = 0; i < params.size(); i++)
            if (params[i].owner >= 100 && params[i].owner < 200 && params[i].index >= 0) {
                auto &r = ampRows[params[i].owner - 100];
                if ((int)r.size() <= params[i].index) r.resize(params[i].index + 1, -1);
                r[params[i].index] = (int)i;
            }
    }
    const std::vector<ParamDesc> &table() const { return params; }

    void prepare(double sampleRate, int maxBlockIn) {
        sr = sampleRate; maxBlock = std::max(1, maxBlockIn);
        for (auto &p : board) p->prepare(sr, maxBlock);
        for (auto &p : amps) p->prepare(sr, maxBlock);
        rot->prepare(sr, maxBlock);
        cab.prepare(sr);
        R.assign((size_t)maxBlock, 0.f);
        prepared = false;
        for (size_t i = 0; i < params.size(); i++) apply((int)i, true);
        prepared = true;
    }
    void reset() {
        for (auto &p : board) p->reset();
        for (auto &p : amps) p->reset();
        rot->reset(); cab.reset();
        trimNow = -1; preP = postP = preH = postH = 0; boardDb = 0; driveOn = false;
    }
    // set by parameter ID (the AU's); unknown ids are ignored
    void set(unsigned id, float v) {
        int i = id < idMap.size() ? idMap[id] : -1;
        if (i < 0) return;
        v = std::clamp(v, params[i].p.min, params[i].p.max);
        if (values[i] == v) return;
        values[i] = v;
        if (prepared) apply(i, false);   // before prepare() the value is kept; prepare() hands every piece its knobs
    }
    float get(unsigned id) const { int i = id < idMap.size() ? idMap[id] : -1; return i < 0 ? 0.f : values[i]; }

    // a preset: every knob back to its default, every pedal off, then the preset's settings. Returns how many settings
    // did NOT resolve to a real knob (0 when every name is still the piece's own; cabtest checks it for every preset).
    int load(const Preset &pr) {
        for (size_t i = 0; i < params.size(); i++) set(params[i].id, params[i].p.def);
        int missed = 0;
        for (auto &s : pr.settings) {
            int i = find(s.code, s.knob);
            if (i < 0) { missed++; continue; }
            set(params[i].id, s.value);
            if (params[i].owner >= 0 && params[i].owner < kBoardCount)
                set(slotBase(kBoard[params[i].owner].slot) + kOnId, 1);
        }
        return missed;
    }
    int find(const char *code, const char *knob) const {
        for (size_t i = 0; i < params.size(); i++) {
            const ParamDesc &d = params[i];
            if (d.index < 0) continue;
            const char *own = d.owner < 0 ? "rig" : d.owner < kBoardCount ? kBoard[d.owner].info.subtype
                            : d.owner < 200 ? kAmps[d.owner - 100].info.subtype : kRotary.info.subtype;
            if (std::strcmp(own, code) == 0 && std::strcmp(d.p.name, knob) == 0) return (int)i;
        }
        return -1;
    }

    // IN PLACE, any n (split into the prepared block size). L in = guitar; L/R out = the mic'd rig.
    void process(float *L, float *Rout, int n) {
        for (int at = 0; at < n; at += maxBlock) {
            int m = std::min(maxBlock, n - at);
            block(L + at, Rout + at, m);
        }
    }
    int latency() const {
        int s = 0;
        for (int i = 0; i < kBoardCount; i++) if (on[i]) s += board[i]->latency();
        if (amp > 0) s += amps[amp - 1]->latency();
        if (cabSel == kCabRotary) s += rot->latency();
        return s;
    }
    double tail() const {
        double t = 0.1;
        for (int i = 0; i < kBoardCount; i++) if (on[i]) t = std::max(t, board[i]->tail());
        if (amp > 0) t = std::max(t, amps[amp - 1]->tail());
        if (cabSel == kCabRotary) t = std::max(t, rot->tail());
        return t + 0.05;
    }
    // the cab's level trim for amp head j (0-based) at its knobs now, in dB (kAmpTrim)
    float trimDb(int j) const {
        const AmpTrim &t = kAmpTrim[j];
        if (!t.follows) return t.db;
        using bassbreaker15::pGain; using bassbreaker15::pMaster; using bassbreaker15::pInput;
        static const float def = bbLevel(bassbreaker15::kParams[pGain].def, bassbreaker15::kParams[pMaster].def, bassbreaker15::kParams[pInput].def);
        const float counted = std::max(0.f, boardDb - kBoardDead);
        const float now = bbLevel(values[ampRows[j][pGain]], values[ampRows[j][pMaster]], values[kInputDb] + values[ampRows[j][pInput]] + counted);
        const float lift = driveOn ? kDriveLift * std::clamp(1.f - counted / kLiftFade, 0.f, 1.f) : 0.f, r = std::max(0.f, now - def);
        return t.db + lift - (1 - kFollow) * std::min(r, kKnee) - (1 - kFollowTop) * std::max(0.f, r - kKnee);
    }
    bool pedalOn(int b) const { return on[b]; }
    float boardGain() const { return boardDb; }   // the drive pedals' measured gain now, in dB (0 with none on)
    int ampIndex() const { return amp; }
    int cabIndex() const { return cabSel; }
    const cabinet::Cabinet &cabinetModel() const { return cab; }

private:
    int &byId(unsigned id) { if (id >= idMap.size()) idMap.resize(id + 1, -1); return idMap[id]; }

    void apply(int i, bool all) {
        const ParamDesc &d = params[i];
        float v = values[i];
        if (d.owner < 0) {
            switch (d.index) {
                case kAmp: { int a = (int)std::lround(v); if (a != amp) { amp = a; trimNow = -1; if (amp > 0 && prepared) amps[amp - 1]->reset(); } break; }
                case kCab: { int c = (int)std::lround(v); if (c != cabSel) { cabSel = c; if (prepared) { cab.reset(); rot->reset(); } } break; }
                case kInputDb: inGain = (float)std::pow(10.0, v / 20.0); break;
                case kOutputDb: outGain = (float)std::pow(10.0, v / 20.0); break;
                default: break;
            }
            if (d.index == kCab || d.index == kMicPos || d.index == kMicDist || d.index == kRoom || all)
                cab.set(std::min(cabSel, cabinet::kModelCount - 1), values[kMicPos] / 100.0, values[kMicDist], values[kRoom] / 100.0);
            return;
        }
        Piece *p = d.owner < kBoardCount ? board[d.owner].get() : d.owner < 200 ? amps[d.owner - 100].get() : rot.get();
        if (d.index < 0) {   // a pedal's On switch: a pedal switched on starts from silence, not from where it stopped
            bool o = v >= 0.5f;
            if (o && !on[d.owner] && prepared) p->reset();
            on[d.owner] = o;
            return;
        }
        p->set(d.index, v);
    }

    void block(float *L, float *Ro, int n) {
        for (int i = 0; i < n; i++) L[i] *= inGain;
        const bool follows = amp > 0 && kAmpTrim[amp - 1].follows;
        bool anyOn = false; for (int b = 0; b < kLevelPedals; b++) anyOn = anyOn || on[b];
        double pre = 0; if (follows && anyOn) for (int i = 0; i < n; i++) pre += (double)L[i] * L[i];
        double post = 0;
        for (int b = 0; b < kBoardCount; b++) {   // the board is mono (MonoIn pedals)
            if (on[b]) board[b]->process(L, L, n);
            if (b == kLevelPedals - 1 && follows && anyOn) for (int i = 0; i < n; i++) post += (double)L[i] * L[i];
        }
        driveOn = follows && anyOn;
        if (!driveOn) boardDb = 0, preP = postP = preH = postH = 0;
        else {   // the drive pedals' own gain (kBoardTau), each level peak-held kBoardHold (a fuzz's dying note never reads as more gain)
            const double a = preP == 0 ? 0 : std::exp(-(double)n / (kBoardTau * sr)), h = std::exp(-(double)n / (kBoardHold * sr));
            preP = a * preP + (1 - a) * pre / n; postP = a * postP + (1 - a) * post / n;
            preH = std::max(preP, preH * h); postH = std::max(postP, postH * h);
            if (preH > 1e-9) boardDb = (float)std::clamp(10 * std::log10((postH + 1e-30) / preH), -24.0, 48.0);
        }
        if (amp > 0) {
            amps[amp - 1]->process(L, L, n);
            const float want = std::pow(10.f, trimDb(amp - 1) / 20.f), from = trimNow < 0 ? want : trimNow;
            if (from != 1.f || want != 1.f)   // a knob turned mid-note ramps over the block, no step
                for (int i = 0; i < n; i++) L[i] *= from + (want - from) * (float)(i + 1) / (float)n;
            trimNow = want;
        }
        if (cabSel == kCabRotary) {
            std::memcpy(R.data(), L, sizeof(float) * (size_t)n);
            rot->process(L, R.data(), n);
        } else {
            if (cabSel != kCabNone) cab.process(L, n);
            std::memcpy(R.data(), L, sizeof(float) * (size_t)n);
        }
        for (int i = 0; i < n; i++) { L[i] *= outGain; Ro[i] = R[i] * outGain; }
    }

    std::vector<ParamDesc> params;
    std::vector<float> values;
    std::vector<int> idMap;
    std::vector<std::unique_ptr<Piece>> board, amps;
    std::unique_ptr<Piece> rot;
    std::vector<bool> on;
    cabinet::Cabinet cab;
    std::vector<float> R;
    double sr = 48000;
    int maxBlock = 512, amp = 2, cabSel = 1;
    float inGain = 1, outGain = 1, trimNow = -1, boardDb = 0;   // boardDb: the pedals' measured gain, in dB
    bool driveOn = false;                                        // a drive pedal is on in front of a head whose trim follows
    double preP = 0, postP = 0, preH = 0, postH = 0;             // the slow mean squares into and out of the board, and their held peaks   // trimNow: the amp trim's gain at the end of the last block (-1 = jump)
    std::vector<std::vector<int>> ampRows;          // ampRows[j][k] = the values[] row of amp j's own knob k
    bool prepared = false;
};

}  // namespace frostcab
