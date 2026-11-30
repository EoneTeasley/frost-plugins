// Frost: Bassbreaker 15 -- the suite's one-line AU adapter around src/bassbreaker15.hpp (FrostSuite/SUITE.md). Name,
// knobs and subtype all come from bassbreaker15::kInfo / kParams; nothing is retyped here. Build: au/build-bassbreaker15.sh.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/bassbreaker15.hpp"
// its own window: Bassbreaker15View.mm (his real amp's panel, Frost version), and the "On" footswitch after its own parameters
FROST_PEDAL_AU_WINDOW(bassbreaker15, "com.frostmilano.bassbreaker15", "FrostBassbreaker15ViewFactory_1")
