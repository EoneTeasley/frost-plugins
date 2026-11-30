// THE FROST SUITE'S PLAIN WORDS (SUITE.md rule 1, one owner): what a player READS on a window for a knob, a choice or
// a pedal whose engine name is a spec sheet. The owner, 2026-11-27, of Frost Cab and the Frost pedals: "Plain words on
// them too" (the standalone pedal and amp windows and their shop pages, not only Frost Cab) and "Plain knobs, keep amp
// names" (knobs and choices get player words; amps, pedals and cabs keep their gear names: Blackface, Vibroverb). Real
// panel labels stay as printed on the pedal ("Dist", "Res").
//
// DISPLAY ONLY. The engines keep their names, parameter ids and presets, so FL's plugin list, its automation names and
// every saved project read exactly as before; only the drawn words change.
//
// Who reads it: FrostCab/au/CabView.mm (plainName), PedalCircuits/au/pedal_view.h text() (every pedal and amp window
// draws its words through it), and the website's FrostMilano js/frost-cab-window.js PLAIN, which must say the same:
// FrostMilano scripts/woodshed-strum-check.mjs parses the {"from", "to"} lines below and fails on any difference.
// Keep one entry a line, in that shape.
//
// A measurement a player reads is US customary (his ruling, 2026-09-13): kPlainUnits turns the metric knobs into inches
// and degrees Fahrenheit for the value under the knob; the engine still runs in its own units.
#pragma once
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace frost {

struct PlainWord { const char *from, *to; };
inline constexpr PlainWord kPlainWords[] = {
    {"Input volts at 0 dBFS", "Input level"},
    {"Mic distance (cm)", "Mic distance"},
    {"Mic spread (deg)", "Mic spread"},
    {"Temperature C", "Temperature"},
    {"Volume I (High Treble)", "Bright volume"},
    {"Volume II (Normal)", "Normal volume"},
    {"Jumpered", "Channels"},
    {"No: guitar in High Treble", "Bright only"},
    {"No: guitar in Normal", "Normal only"},
    {"Yes: both channels", "Both channels"},
    {"Vox V846 (1967)", "Vox V846"},
    {"Tycobrahe (transformer)", "Tycobrahe"},
    {"Roger Mayer (transistor)", "Roger Mayer"},
    {"Germanium (NKT275 / AC128)", "Germanium"},
    {"Silicon (BC108C / BC183L)", "Silicon"},
    {"RE-201 mode 1 (head 1)", "Space Echo head 1"},
    {"RE-201 mode 2 (head 2)", "Space Echo head 2"},
    {"RE-201 mode 3 (head 3)", "Space Echo head 3"},
    {"RE-201 mode 4 (heads 2+3)", "Space Echo heads 2+3"},
    {"RE-201 heads 1+2+3 (mode 11, no spring)", "Space Echo heads 1+2+3"},
    {"Amp tank (AB763)", "Amp's own tank"},
    {"6G15 unit", "Fender reverb unit"},
    {"Slow (chorale)", "Slow"},
    {"Fast (tremolo)", "Fast"},
    {"Vibratone (Leslie 16)", "Vibratone"},
    {"Leslie 122/147", "Leslie"},
};
// a pedal's engine name ends " circuit" ("Micro Amp circuit", for FL's list); its window just says "Micro Amp"
inline constexpr const char *kPlainDropSuffix = " circuit";

// a knob whose value is metric: shown as value * scale + offset, `decimals` places, then the unit
struct PlainUnit { const char *name, *unit; double scale, offset; int decimals; };
inline constexpr PlainUnit kPlainUnits[] = {
    {"Mic distance (cm)", " in", 1 / 2.54, 0, -1},   // -1: one place under 10 in, none from 10 up
    {"Mic spread (deg)", "°", 1, 0, 0},
    {"Temperature C", " °F", 1.8, 32, 0},
};

// the plain word for `name` (matched whole, ignoring case, so an UPPERCASED label maps too), written into out;
// returns false (out untouched) when the name is already plain. Same case as given: an all-caps name gets caps back.
inline bool plainWord(const char *name, char *out, size_t cap) {
    if (!name || !out || cap == 0) return false;
    const char *to = nullptr; size_t keep = 0;
    for (const PlainWord &w : kPlainWords) if (!strcasecmp(name, w.from)) { to = w.to; break; }
    if (!to) {
        size_t n = strlen(name), s = strlen(kPlainDropSuffix);
        if (n > s && !strcasecmp(name + n - s, kPlainDropSuffix)) { to = name; keep = n - s; }
    }
    if (!to) return false;
    bool caps = false, lower = false;
    for (const char *p = name; *p; p++) { if (isupper((unsigned char)*p)) caps = true; if (islower((unsigned char)*p)) lower = true; }
    size_t len = keep ? keep : strlen(to);
    if (len >= cap) len = cap - 1;
    for (size_t i = 0; i < len; i++) out[i] = (caps && !lower) ? (char)toupper((unsigned char)to[i]) : to[i];
    out[len] = 0;
    return true;
}
// the value text for a metric knob (by its ENGINE name), e.g. "1.6 in", "77 °F"; false for any other knob
inline bool plainValue(const char *name, double v, char *out, size_t cap) {
    if (!name) return false;
    for (const PlainUnit &u : kPlainUnits)
        if (!strcasecmp(name, u.name)) {
            double x = v * u.scale + u.offset;
            int d = u.decimals >= 0 ? u.decimals : (x < 9.95 ? 1 : 0);
            snprintf(out, cap, "%.*f%s", d, x, u.unit);
            return true;
        }
    return false;
}

}  // namespace frost
