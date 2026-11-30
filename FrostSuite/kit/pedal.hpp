#pragma once
// FROST SUITE PEDAL CONTRACT -- the one shape every Frost effect engine takes, so the same engine runs as its own
// FL plugin AND as a pedal inside another plugin's chain (Frost Cab's pedalboard, a rig preset), with ONE name and
// ONE set of knobs. Change the pedal's own header and every place it is used changes with it. Rules: ../SUITE.md.
//
// A pedal is a header in its OWNER's folder (e.g. PedalCircuits/src/fuzzface.hpp) that defines, in its namespace:
//
//   inline constexpr frost::Param kParams[] = { {"Fuzz", 0, 100, 100, frost::Unit::Percent}, ... };
//   inline constexpr frost::PedalInfo kInfo = {
//       "Fuzz Face circuit",   // name: FL shows "Frost: <name>"; Info.plist <name> MUST be "Frost: " + this
//       "FzFc",                // AU subtype (4 chars, unique in the suite; manufacturer is always FrML)
//       "FuzzFace",            // short: health log file name, bundle name Frost<short>.component
//       kParams, std::size(kParams),
//       frost::Io::MonoIn };   // MonoIn: works on L, the adapter copies L to R; Stereo: works on L and R
//   class Engine {
//     public:
//       void prepare(double sampleRate, int maxBlock);   // allocate here, never in process()
//       void reset();                                     // clear ALL state (transport stop): afterwards the engine
//                                                         // renders exactly as a fresh one with the same knobs, LFO
//                                                         // phase, lamp, rotor angle and noise seed included (one
//                                                         // export = the next; FrostCab/tools/cabtest.cpp 3b holds it)
//       void set(int id, float value);                    // value in the table's own units; cheap, any time
//       void process(float *L, float *R, int n);          // IN PLACE; R may equal L for MonoIn pedals
//       int  latency() const;                             // samples
//       double tail() const;                              // seconds
//   };
//
// Saved projects keep their values by parameter INDEX: only ever append to kParams, never reorder or delete.
#include <cstddef>
#include <cstdint>

namespace frost {

enum class Unit : uint8_t { Percent, Generic, Decibels, Hertz, Milliseconds, Seconds, Switch, Indexed };
enum class Io : uint8_t { MonoIn, Stereo };

struct Param {
    const char *name;
    float min, max, def;
    Unit unit;
    const char *const *choices = nullptr;   // Unit::Indexed: the names, (max - min + 1) of them
};

struct PedalInfo {
    const char *name;      // the plugin's real name, the one FL shows after "Frost: "
    const char *subtype;   // AU subtype, 4 chars
    const char *shortName; // file-safe
    const Param *params;
    std::size_t paramCount;
    Io io;
};

inline constexpr const char *kManufacturer = "FrML";
inline constexpr const char *kVendor = "Frost";

}  // namespace frost
