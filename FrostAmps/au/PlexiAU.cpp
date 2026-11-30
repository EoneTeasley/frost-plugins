// Frost: Plexi Super Lead 100 -- the suite's one-line AU adapter around src/plexi.hpp (FrostSuite/SUITE.md).
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/plexi.hpp"
// its own window: PlexiView.mm (the real amp, Frost version), and the "On" footswitch after its own parameters
FROST_PEDAL_AU_WINDOW(plexi, "com.frostmilano.plexi", "FrostPlexiViewFactory_2")
