// Audio Unit (v2) effect for FL Studio: the Fender AB763 blackface head (src/blackface.hpp) -- Vibroverb, Super Reverb,
// Deluxe Reverb on its Model switch -- through the Frost suite's one pedal adapter. Name, knobs and subtype all come
// from blackface::kInfo / blackface::kParams; nothing is retyped here. Its own bundle FrostBlackface.component
// (FrML/BfAB). Build: au/build-blackface.sh.
// HEAD ONLY: the output is the speaker-terminal voltage (0 dBFS = 40 V), no speaker or cab.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/blackface.hpp"
// its own window: BlackfaceView.mm (the real amp, Frost version), and the "On" footswitch after its own parameters
FROST_PEDAL_AU_WINDOW(blackface, "com.frostmilano.blackface", "FrostBlackfaceViewFactory_2")
