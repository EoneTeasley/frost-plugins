// Audio Unit (v2) effect for FL Studio: the Frost Rotary Speaker -- Fender Vibratone (Leslie 16) and Leslie 122/147
// (src/rotary.hpp). Its own bundle (FrostRotary.component, FrML/Rtry), stereo out from two mics. Name, knobs and codes
// all come from the engine's own kInfo / kParams, so this plugin and any chain that holds it (Frost Cab) cannot
// disagree. Rules: FrostSuite/SUITE.md.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/rotary.hpp"
// its drawn window is RotaryView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(rotary, "com.frostmilano.rotary", "FrostRotaryViewFactory_2")
