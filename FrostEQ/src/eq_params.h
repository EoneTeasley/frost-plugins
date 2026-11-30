// Frost EQ's controls, as a host sees them (one table), and the starting points. No Audio Unit code here either.
// Ids: the whole plugin's controls 0..99, band b's control p at 1000 + b * 100 + p. NEW CONTROLS GO AT THE END of
// their list with a new number; never renumber (saved FL projects keep values by number).
#pragma once
#include "frost_eq.hpp"
#include <cstdio>
#include <vector>

namespace frosteq {

enum GlobalParam { gOutput, gAutoLevel, gColour, gClean, gListen, gSoloHold, gThisIs, gCompare,
                   gInTrim, gMix, gPower, gSpectrum, gVoice, gVoiceLo, gVoiceHi, kNumGlobals };
enum BandParam { pUsed, pOn, pType, pFreq, pGain, pQ, pSlope, pChan, pSolo, pDyn, pThr, pRange,
                 pTrack, pTrackMul, pAttack, pRelease, pSideExt, kNumBandParams };
enum Unit { uDb, uToggle, uPercent, uHz, uQ, uList, uMs };

struct ParamSpec { const char *name; float min, max, def; Unit unit; const char *const *list; };

static const char *const kTypeNames[] = {"Low cut", "Low shelf", "Bell", "Notch", "High shelf", "High cut"};
static const char *const kSlopeNames[] = {"12 dB/oct", "24 dB/oct", "48 dB/oct"};
static const char *const kChanNames[] = {"Stereo", "Mid", "Side"};
static const char *const kListenNames[] = {"The slice", "What it changes"};
static const char *const kSpectrumNames[] = {"Off", "Pre", "Post", "Both"};
// the voice ranges the window shades (Hz, low to high): his answer "voice range + octaves"
static const char *const kVoiceNames[] = {"No voice", "Bass", "Baritone", "Tenor", "Alto", "Mezzo", "Soprano", "Learned"};
static const float kVoiceLo[] = {0, 82, 98, 130, 175, 220, 262, 0}, kVoiceHi[] = {0, 330, 392, 523, 698, 880, 1047, 0};
static const char *const kTrackMulNames[] = {"x0.5 (an octave under)", "x1 (the note)", "x2 (an octave up)", "x3", "x4 (two octaves up)"};
static const double kTrackMul[] = {0.5, 1, 2, 3, 4};
static const char *const kSideNames[] = {"Internal", "External"};

static const ParamSpec kGlobals[kNumGlobals] = {
    {"Output", -24, 24, 0, uDb, nullptr},
    {"Auto level", 0, 1, 0, uToggle, nullptr},
    {"Colour", 0, 100, 0, uPercent, nullptr},
    {"Clean master mode", 0, 1, 0, uToggle, nullptr},
    {"Solo listens to", 0, 1, 0, uList, kListenNames},
    {"Solo while holding", 0, 1, 1, uToggle, nullptr},
    {"This track is", 0, kNumLabels - 1, 0, uList, kLabels},
    {"Compare with", 0, kNumLabels - 1, 0, uList, kLabels},
    {"Input", -24, 24, 0, uDb, nullptr},
    {"Dry / wet", 0, 100, 100, uPercent, nullptr},
    {"Power", 0, 1, 1, uToggle, nullptr},
    {"Spectrum", 0, 3, 2, uList, kSpectrumNames},
    {"Voice type", 0, 7, 0, uList, kVoiceNames},
    {"Voice low", 40, 2000, 82, uHz, nullptr},
    {"Voice high", 40, 4000, 330, uHz, nullptr},
};
static const ParamSpec kBandParams[kNumBandParams] = {
    {"In use", 0, 1, 0, uToggle, nullptr},
    {"On", 0, 1, 1, uToggle, nullptr},
    {"Kind", 0, kNumTypes - 1, Bell, uList, kTypeNames},
    {"Freq", 10, 22000, 1000, uHz, nullptr},
    {"Gain", -30, 30, 0, uDb, nullptr},
    {"Width (Q)", 0.1f, 18, 0.70710678f, uQ, nullptr},
    {"Slope", 0, 2, 1, uList, kSlopeNames},
    {"Stereo / mid / side", 0, 2, 0, uList, kChanNames},
    {"Solo", 0, 1, 0, uToggle, nullptr},
    {"Dynamic", 0, 1, 0, uToggle, nullptr},
    {"Dyn threshold", -60, 0, -30, uDb, nullptr},
    {"Dyn range", -24, 24, 0, uDb, nullptr},
    {"Track the note", 0, 1, 0, uToggle, nullptr},
    {"Track at", 0, 4, 1, uList, kTrackMulNames},
    {"Attack", 0.1f, 200, 10, uMs, nullptr},
    {"Release", 5, 2000, 100, uMs, nullptr},
    {"Side chain", 0, 1, 0, uList, kSideNames},
};

inline unsigned bandId(int b, int p) { return 1000u + (unsigned)b * 100u + (unsigned)p; }
inline bool splitId(unsigned id, int &b, int &p) {
    if (id < 1000) { b = -1; p = (int)id; return p < kNumGlobals; }
    b = (int)(id - 1000) / 100; p = (int)(id - 1000) % 100; return b < kMaxBands && p < kNumBandParams;
}
inline const ParamSpec &spec(unsigned id) { int b, p; splitId(id, b, p); return b < 0 ? kGlobals[p] : kBandParams[p]; }
inline std::vector<unsigned> allIds() {
    std::vector<unsigned> v; for (int p = 0; p < kNumGlobals; p++) v.push_back((unsigned)p);
    for (int b = 0; b < kMaxBands; b++) for (int p = 0; p < kNumBandParams; p++) v.push_back(bandId(b, p));
    return v;
}
// a Settings from the host's values (get(id) returns a control's value)
template <class Get> inline Settings settingsFrom(Get get) {
    Settings s;
    s.outDb = get(gOutput); s.autoLevel = get(gAutoLevel) >= 0.5f; s.colour = get(gColour) / 100.0; s.clean = get(gClean) >= 0.5f;
    s.listen = get(gListen) >= 0.5f ? ListenChange : ListenSlice;
    s.inDb = get(gInTrim); s.mix = get(gMix) / 100.0; s.power = get(gPower) >= 0.5f;
    for (int b = 0; b < kMaxBands; b++) {
        BandSet &x = s.band[b]; auto g = [&](int p) { return get(bandId(b, p)); };
        x.used = g(pUsed) >= 0.5f; x.on = g(pOn) >= 0.5f; x.type = std::clamp((int)std::lround(g(pType)), 0, kNumTypes - 1);
        x.freq = g(pFreq); x.gain = g(pGain); x.q = g(pQ); x.slope = std::clamp((int)std::lround(g(pSlope)), 0, 2);
        x.chan = std::clamp((int)std::lround(g(pChan)), 0, 2); x.solo = g(pSolo) >= 0.5f;
        x.dyn = g(pDyn) >= 0.5f; x.thr = g(pThr); x.range = g(pRange);
        x.track = g(pTrack) >= 0.5f; x.trackMul = kTrackMul[std::clamp((int)std::lround(g(pTrackMul)), 0, 4)];
        x.att = g(pAttack); x.rel = g(pRelease); x.sideExt = g(pSideExt) >= 0.5f;
    }
    return s;
}
// and back (set(id, value)), for loading a starting point
template <class Set> inline void settingsTo(const BandSet *bands, int n, Set set) {
    for (int b = 0; b < kMaxBands; b++) {
        BandSet x = b < n ? bands[b] : BandSet();
        set(bandId(b, pUsed), x.used); set(bandId(b, pOn), x.on); set(bandId(b, pType), (float)x.type); set(bandId(b, pFreq), (float)x.freq);
        set(bandId(b, pGain), (float)x.gain); set(bandId(b, pQ), (float)x.q); set(bandId(b, pSlope), (float)x.slope); set(bandId(b, pChan), (float)x.chan);
        set(bandId(b, pSolo), 0.0f); set(bandId(b, pDyn), x.dyn); set(bandId(b, pThr), (float)x.thr); set(bandId(b, pRange), (float)x.range);
        int tm = 1; for (int i = 0; i < 5; i++) if (std::fabs(kTrackMul[i] - x.trackMul) < 1e-6) tm = i;
        set(bandId(b, pTrack), x.track); set(bandId(b, pTrackMul), (float)tm); set(bandId(b, pAttack), (float)x.att); set(bandId(b, pRelease), (float)x.rel); set(bandId(b, pSideExt), x.sideExt);
    }
}
inline void formatValue(unsigned id, float v, char *out, size_t n) {
    const ParamSpec &p = spec(id);
    switch (p.unit) {
        case uDb: snprintf(out, n, "%+.1f dB", v); break;
        case uToggle: snprintf(out, n, "%s", v >= 0.5f ? "on" : "off"); break;
        case uPercent: snprintf(out, n, "%.0f%%", v); break;
        case uHz: if (v >= 1000) snprintf(out, n, "%.2f kHz", v / 1000); else snprintf(out, n, "%.0f Hz", v); break;
        case uQ: snprintf(out, n, "Q %.2f", v); break;
        case uMs: if (v < 10) snprintf(out, n, "%.1f ms", v); else snprintf(out, n, "%.0f ms", v); break;
        case uList: snprintf(out, n, "%s", p.list[std::clamp((int)std::lround(v), 0, (int)p.max)]); break;
    }
}

// ---------------------------------------------------------------- starting points (his answer: "starting points")
// Ordinary mixing moves, written as places to begin, not as anybody's settings. Each band: kind, Hz, dB, Q, slope,
// channel, dynamic (threshold, range).
inline BandSet B(int type, double f, double g, double q = 0.70710678, int slope = 1, int chan = Stereo, bool dyn = false, double thr = -30, double range = 0) {
    BandSet b; b.used = true; b.on = true; b.type = type; b.freq = f; b.gain = g; b.q = q; b.slope = slope; b.chan = chan; b.dyn = dyn; b.thr = thr; b.range = range; return b;
}
// an off band: there to switch on (the ready row: his answer "ready bands + add more")
inline BandSet Off(BandSet b) { b.on = false; return b; }
constexpr int kMaxStartBands = 12;
struct StartingPoint { const char *name; const char *what; int n; BandSet bands[kMaxStartBands]; };
static const StartingPoint kStarts[] = {
    {"FLAT", "nothing changed: six bells at 0 dB ready to pull, the cuts, the notch and the air waiting off",
     10, {B(Bell, 50, 0, 1.0), B(Bell, 200, 0, 1.0), B(Bell, 550, 0, 1.0), B(Bell, 1200, 0, 1.0), B(Bell, 3000, 0, 1.0), B(Bell, 6000, 0, 1.0),
          Off(B(LowCut, 18, 0, 0.70710678, 1)), Off(B(HighCut, 21000, 0, 0.70710678, 1)), Off(B(Notch, 850, 0, 8.0)), Off(B(HighShelf, 16000, 0, 0.70710678))}},
    {"808 CLEAR-OUT", "rumble under the 808 gone, the boxy middle taken down so the 808 reads on small speakers",
     4, {B(LowCut, 28, 0, 0.70710678, 2), B(Bell, 55, 1.5, 1.0), B(Bell, 260, -3.5, 1.1), B(HighCut, 9000, 0, 0.70710678, 1)}},
    {"KICK KNOCK", "the thump and the click up, the cardboard middle down",
     4, {B(LowCut, 30, 0, 0.70710678, 1), B(Bell, 62, 2.5, 1.4), B(Bell, 350, -4, 1.5), B(Bell, 4200, 3, 1.0)}},
    {"VOCAL CLEAN", "the low rumble and boxiness out, harsh 's' sounds only cut when they jump out (dynamic)",
     5, {B(LowCut, 90, 0, 0.70710678, 1), B(Bell, 300, -3, 1.2), B(Bell, 3000, -1.5, 1.5), B(Bell, 6500, 0, 3.0, 1, Stereo, true, -32, -6), B(HighShelf, 10000, 2, 0.70710678)}},
    {"VOCAL AIR", "a lift on the top of a voice so it sits in front",
     3, {B(LowCut, 80, 0, 0.70710678, 0), B(Bell, 200, -2, 1.0), B(HighShelf, 12000, 4, 0.70710678)}},
    {"MASTER POLISH", "the whole song: low end kept in the middle, a little weight and air (gentle)",
     5, {B(LowCut, 20, 0, 0.70710678, 0), B(LowCut, 120, 0, 0.70710678, 1, Side), B(LowShelf, 80, 1, 0.70710678), B(Bell, 400, -1, 0.8), B(HighShelf, 12000, 1.5, 0.70710678)}},
    {"GUITAR", "mud out from under a guitar, a little bite, the fizz above it rolled off",
     4, {B(LowCut, 90, 0, 0.70710678, 1), B(Bell, 250, -2.5, 1.0), B(Bell, 2500, 2, 1.0), B(HighCut, 11000, 0, 0.70710678, 0)}},
    {"BASS", "a bass (or the Bass Maker pedal): weight and growl up, the middle mud down",
     5, {B(LowCut, 35, 0, 0.70710678, 1), B(Bell, 80, 2, 1.0), B(Bell, 400, -3, 1.2), B(Bell, 1000, 1.5, 1.2), B(HighCut, 6000, 0, 0.70710678, 0)}},
    // FL Studio's own Fruity Parametric EQ 2 presets "Old Telephone" and "Radio", band for band (his ask 2026-11-23).
    // Read by tools/fl-peq2-decode.mjs: the gains, shapes and frequencies are FL's; FL's bandwidth knob has no
    // published scale, so its default width is taken as Q 1 and the shelves as Q 0.71 (not measured against FL).
    // Frost Room plays these same two through its OLD TELEPHONE and RADIO (by name, from this table).
    {"OLD TELEPHONE", "FL's Old Telephone: the lows and highs cut 18 dB and the middle pushed up, a voice down an old phone line",
     6, {B(LowShelf, 540, -18, 0.70710678), B(Bell, 107, -18, 1.0), B(Bell, 221, -18, 1.0), B(Bell, 16336, -18, 1.0), B(Bell, 2245, 8.8, 1.0), B(HighShelf, 6858, -18, 0.70710678)}},
    {"RADIO", "FL's Radio: the lows under 300 Hz and the highs over 4 kHz cut, a bump at 2 kHz, a small radio speaker",
     7, {B(LowShelf, 319, -17.7, 0.70710678), B(Bell, 144, -0.1, 1.0), B(Bell, 452, -3.5, 1.0), B(Bell, 1225, 0, 1.0), B(Bell, 1988, 7, 1.0), B(Bell, 2497, -5.3, 1.0), B(HighShelf, 4277, -18, 0.70710678)}},
};
// a starting point by its name (-1 if none): Frost Room finds OLD TELEPHONE and RADIO this way
inline int startNamed(const char *name) {
    for (int i = 0; i < (int)(sizeof(kStarts) / sizeof(kStarts[0])); i++) { const char *a = kStarts[i].name, *b = name; while (*a && *a == *b) { a++; b++; } if (!*a && !*b) return i; }
    return -1;
}
constexpr int kNumStarts = sizeof(kStarts) / sizeof(kStarts[0]);

} // namespace frosteq
