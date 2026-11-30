// FROST STRINGS, tools only: a sound's row by field name, so a tool can change one number for one render
// ("name=value,name=value"; band0..band9 are the body's tone bands). The fit and the checks' controls use it.
#pragma once
#include "../src/sounds.hpp"
#include <cstdlib>
#include <string>

namespace fstr {

struct RowNumber { const char *name; float Sound::*at; };
struct RowCount { const char *name; int Sound::*at; };
inline constexpr RowNumber kRowNumbers[] = {
    {"downDb", &Sound::downDb}, {"spreadCents", &Sound::spreadCents}, {"driftCents", &Sound::driftCents}, {"driftHz", &Sound::driftHz},
    {"vibHz", &Sound::vibHz}, {"vibCents", &Sound::vibCents}, {"vibDelayMs", &Sound::vibDelayMs}, {"vibRiseMs", &Sound::vibRiseMs}, {"vibTogether", &Sound::vibTogether},
    {"onSoftMs", &Sound::onSoftMs}, {"onHardMs", &Sound::onHardMs}, {"staggerMs", &Sound::staggerMs}, {"offMs", &Sound::offMs}, {"offShortMs", &Sound::offShortMs},
    {"scoopCents", &Sound::scoopCents}, {"scoopMs", &Sound::scoopMs}, {"scratch", &Sound::scratch}, {"scratchMs", &Sound::scratchMs}, {"hiss", &Sound::hiss},
    {"darkHz", &Sound::darkHz}, {"brightHz", &Sound::brightHz}, {"follow", &Sound::follow}, {"touch", &Sound::touch}, {"lowCutHz", &Sound::lowCutHz},
    {"width", &Sound::width}, {"room", &Sound::room}, {"roomSize", &Sound::roomSize}, {"roomDecay", &Sound::roomDecay}, {"roomDamp", &Sound::roomDamp},
    {"trimDb", &Sound::trimDb}, {"tuneCents", &Sound::tuneCents},
    {"swellDb", &Sound::swellDb}, {"swellHz", &Sound::swellHz}, {"shadeOct", &Sound::shadeOct}, {"shadeHz", &Sound::shadeHz}};
inline constexpr RowCount kRowCounts[] = {{"players", &Sound::players}, {"upPlayers", &Sound::upPlayers}, {"downPlayers", &Sound::downPlayers}};

// applies every "name=value" in `edits` to `row`; returns the first one it did not know ("" when all were known)
inline std::string editRow(Sound &row, const std::string &edits) {
    for (size_t from = 0; from < edits.size();) {
        size_t to = edits.find(',', from); if (to == std::string::npos) to = edits.size();
        const std::string one = edits.substr(from, to - from); from = to + 1;
        const size_t eq = one.find('='); if (eq == std::string::npos) return one;
        const std::string name = one.substr(0, eq); const double value = atof(one.c_str() + eq + 1); bool known = false;
        for (const RowNumber &f : kRowNumbers) if (name == f.name) { row.*f.at = (float)value; known = true; }
        for (const RowCount &f : kRowCounts) if (name == f.name) { row.*f.at = (int)value; known = true; }
        if (name.size() == 5 && name.compare(0, 4, "band") == 0 && name[4] >= '0' && name[4] <= '9') { row.band[name[4] - '0'] = (float)value; known = true; }
        if (!known) return one;
    }
    return "";
}

}  // namespace fstr
