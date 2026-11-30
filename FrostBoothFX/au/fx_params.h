// The three booth plugins' controls, shared by the sound (BoothAU.cpp) and the drawn window (BoothView.mm).
// Copied from ClaudeVoice/booth/plugins.js PLUGS: the same knobs in the same rows, the same defaults, the same words
// under each knob and the same presets, so a setting means the same thing in the booth and in FL. Each knob keeps the
// booth's 0..1 inside; FL sees it as 0..100 %, and a switch as its choices. WET is the booth mixer's send knob for
// that effect; DRY (not in the booth, which always kept the track at full) is the track itself.
#pragma once
#include <cmath>
#include <cstdio>

enum FxKind { kReverb = 0, kChorus = 1, kEcho = 2, kNumKinds };

enum Word { wPC, wPre, wDecay, wHz1k20k, wLoCut, wSep, wChDelay, wChDepth, wLfo, wCross, wEchoCut, wSteps, wOffset, wOpts };

struct FxParam { const char *key, *name; double def; Word word; const char *opts[3]; int nOpts; bool mid; };
struct FxPreset { const char *name; struct { const char *key; double v; } set[8]; };

static const int kMaxParams = 11;
struct FxSpec {
    const char *title, *like, *sub, *component; int nParams; FxParam p[kMaxParams];
    int nRows; int rows[3][7];                  // indices into p, -1 ends a row
    int nPresets; FxPreset presets[8];
};

static const FxSpec kSpecs[kNumKinds] = {
  {"FROST REVERB", "LIKE FL STUDIO'S FRUITY REVERB 2 \xC2\xB7 FROM THE DJ BOOTH", "Booth Reverb", "FBRv", 11, {
      {"pre", "Pre-delay", 0.04, wPre}, {"size", "Room size", 0.5, wPC}, {"diff", "Diffusion", 1, wPC},
      {"decay", "Decay", 0.5396, wDecay}, {"damp", "High damp", 1, wHz1k20k}, {"locut", "Low cut", 0, wLoCut},
      {"hicut", "High cut", 1, wHz1k20k}, {"er", "Early", 0.3, wPC}, {"sep", "Sep", 1, wSep},
      {"wet", "Wet", 0.35, wPC}, {"dry", "Dry", 1, wPC}},
    2, {{0, 1, 2, 3, 4, -1}, {5, 6, 7, 8, 9, 10, -1}},
    7, {{"Default", {}}, {"Small room", {{"pre", 0.01}, {"size", 0.15}, {"decay", 0.2}, {"damp", 0.6}, {"er", 0.6}}},
        {"Hall", {{"pre", 0.08}, {"size", 0.75}, {"decay", 0.68}, {"damp", 0.75}, {"er", 0.35}}},
        {"Cathedral", {{"pre", 0.15}, {"size", 1}, {"decay", 0.88}, {"damp", 0.7}, {"er", 0.2}, {"locut", 0.25}}},
        {"Dark plate", {{"pre", 0.02}, {"size", 0.3}, {"diff", 1}, {"decay", 0.55}, {"damp", 0.25}, {"hicut", 0.6}, {"er", 0}}},
        {"Grainy", {{"size", 0.6}, {"diff", 0.15}, {"decay", 0.6}, {"er", 0.4}}},
        {"Wash", {{"pre", 0.2}, {"size", 1}, {"decay", 1}, {"damp", 0.55}, {"locut", 0.35}, {"er", 0}, {"sep", 1}}}}},
  {"FROST CHORUS", "LIKE FL STUDIO'S FRUITY CHORUS \xC2\xB7 FROM THE DJ BOOTH", "Booth Chorus", "FBCh", 11, {
      {"delay", "Delay", 0.448, wChDelay}, {"depth", "Depth", 0.35, wChDepth}, {"stereo", "Stereo", 0.7, wPC},
      {"lfo1", "LFO 1 freq", 0.6006, wLfo}, {"lfo2", "LFO 2 freq", 0.6751, wLfo}, {"lfo3", "LFO 3 freq", 0.5284, wLfo},
      {"wave", "LFO wave", 0, wOpts, {"Sine", "Triangle"}, 2}, {"xtype", "Cross type", 1, wOpts, {"Low", "High"}, 2},
      {"cross", "Cross cutoff", 0, wCross}, {"wet", "Wet", 0.35, wPC}, {"dry", "Dry", 1, wPC}},
    2, {{0, 1, 2, 3, 4, 5, -1}, {6, 7, 8, 9, 10, -1}},
    6, {{"Default", {}}, {"Subtle", {{"depth", 0.15}, {"stereo", 0.5}, {"lfo1", 0.5}, {"lfo2", 0.55}, {"lfo3", 0.45}}},
        {"Wide", {{"delay", 0.6}, {"depth", 0.4}, {"stereo", 1}}},
        {"Seasick", {{"delay", 0.5}, {"depth", 0.9}, {"lfo1", 0.42}, {"lfo2", 0.47}, {"lfo3", 0.4}, {"stereo", 0.8}}},
        {"Shimmer highs", {{"xtype", 1}, {"cross", 0.55}, {"depth", 0.5}, {"stereo", 1}}},
        {"Fast warble", {{"delay", 0.2}, {"depth", 0.25}, {"lfo1", 0.85}, {"lfo2", 0.88}, {"lfo3", 0.82}, {"wave", 1}}}}},
  {"FROST DELAY", "LIKE FL STUDIO'S FRUITY DELAY 2 \xC2\xB7 FROM THE DJ BOOTH \xC2\xB7 TIME FOLLOWS THE SONG'S TEMPO", "Booth Echo", "FBEc", 7, {
      {"mode", "Feedback mode", 0, wOpts, {"Normal", "Inv stereo", "Ping pong"}, 3},
      {"time", "Time", 2.0 / 15, wSteps}, {"fb", "Feedback", 0.45, wPC}, {"cutoff", "Cutoff", 0.6215, wEchoCut},
      {"offset", "Stereo offset", 0.5, wOffset, {}, 0, true}, {"wet", "Wet", 0.35, wPC}, {"dry", "Dry", 1, wPC}},
    2, {{0, -1}, {1, 2, 3, 4, 5, 6, -1}},
    7, {{"Default", {}}, {"Slapback", {{"time", 0}, {"fb", 0.1}, {"cutoff", 0.8}}}, {"Eighths", {{"time", 1.0 / 15}, {"fb", 0.4}}},
        {"Ping pong", {{"mode", 1}, {"time", 2.0 / 15}, {"fb", 0.5}}}, {"Dub", {{"time", 3.0 / 15}, {"fb", 0.72}, {"cutoff", 0.35}}},
        {"Wide quarter", {{"time", 3.0 / 15}, {"offset", 0.75}, {"fb", 0.4}}},
        {"Long fade", {{"time", 7.0 / 15}, {"fb", 0.82}, {"cutoff", 0.5}, {"mode", 0.5}}}}},
};

// a switch's pick from the booth's 0..1, and back
inline int fxPick(const FxParam &q, double v) { return (int)std::lround(v * (q.nOpts - 1)); }
inline double fxFromPick(const FxParam &q, int i) { return q.nOpts > 1 ? (double)i / (q.nOpts - 1) : 0; }
// the host's value (0..100 %, or a switch's index) and the booth's 0..1
inline double fxToHost(const FxParam &q, double v) { return q.nOpts ? fxPick(q, v) : v * 100.0; }
inline double fxFromHost(const FxParam &q, double h) { return q.nOpts ? fxFromPick(q, (int)std::lround(h)) : std::fmin(1.0, std::fmax(0.0, h / 100.0)); }

// the word under a knob, as the booth writes it (plugins.js)
inline void fxWord(const FxParam &q, double v, char *out, size_t n) {
    auto expo = [](double a, double b, double x) { return a * std::pow(b / a, x); };
    auto hz = [&](double f) { if (f >= 1000) snprintf(out, n, f >= 10000 ? "%.1f kHz" : "%.2f kHz", f / 1000); else snprintf(out, n, "%d Hz", (int)std::lround(f)); };
    auto ms = [&](double x) { if (x >= 1000) snprintf(out, n, "%.2f s", x / 1000); else if (x < 10) snprintf(out, n, "%.1f ms", x); else snprintf(out, n, "%d ms", (int)std::lround(x)); };
    switch (q.word) {
    case wPC: snprintf(out, n, "%d%%", (int)std::lround(v * 100)); break;
    case wPre: ms(v * 300); break;
    case wDecay: snprintf(out, n, "%.1f s", 0.2 * std::pow(100.0, v)); break;
    case wHz1k20k: if (v >= 0.995) snprintf(out, n, "OFF"); else hz(expo(1000, 20000, v)); break;
    case wLoCut: if (v <= 0.005) snprintf(out, n, "OFF"); else hz(expo(20, 1000, v)); break;
    case wSep: if (v < 0.02) snprintf(out, n, "MONO"); else snprintf(out, n, "%d%%", (int)std::lround(v * 100)); break;
    case wChDelay: ms(1 + 29 * v); break;
    case wChDepth: ms(10 * v); break;
    case wLfo: snprintf(out, n, "%.2f Hz", expo(0.02, 5, v)); break;
    case wCross: hz(expo(20, 20000, v)); break;
    case wEchoCut: if (v >= 0.995) snprintf(out, n, "OFF"); else hz(expo(200, 20000, v)); break;
    case wSteps: {
        int s = 1 + (int)std::lround(v * 15); const char *nm = nullptr;
        switch (s) { case 1: nm = "1/16"; break; case 2: nm = "1/8"; break; case 3: nm = "3/16"; break; case 4: nm = "1/4"; break;
                     case 6: nm = "3/8"; break; case 8: nm = "1/2"; break; case 12: nm = "3/4"; break; case 16: nm = "1 BAR"; break; }
        if (nm) snprintf(out, n, "%d %s \xC2\xB7 %s", s, s == 1 ? "STEP" : "STEPS", nm); else snprintf(out, n, "%d STEPS", s);
        break; }
    case wOffset:
        if (std::fabs(v - 0.5) < 0.01) snprintf(out, n, "CENTRE");
        else snprintf(out, n, "%s %d%%", v < 0.5 ? "L" : "R", (int)std::lround(std::fabs(v - 0.5) * 200));
        break;
    case wOpts: snprintf(out, n, "%s", q.opts[fxPick(q, v)]); break;
    }
}

#define kBoothBundleID "com.frostmilano.boothfx"
// Objective-C class names live in one process-wide namespace: bump the suffix when the window changes
#define kBoothViewFactoryClass "FrostBoothFXViewFactory_2"
// a custom property the window reads: which of the three plugins it is drawing
#define kBoothProperty_Kind 64000
// the loudest input sample since the window last asked (Float32, read-and-clear): the reverb window's room sends out
// rings of sound when music comes in (2026-11-24)
#define kBoothProperty_InPeak 64001
