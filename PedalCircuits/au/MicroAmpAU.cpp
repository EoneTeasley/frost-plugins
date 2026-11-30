// Audio Unit (v2) effect for FL Studio: MICRO AMP (src/microamp.hpp), the MXR M-133 clean boost, through the Frost
// suite's one pedal adapter. Name, knobs and subtype all come from microamp::kInfo / kParams -- nothing is retyped here.
// Its own bundle FrostMicroAmp.component (FrML/MAmp). Build: au/build-microamp.sh. The same Engine is a pedal on Frost
// Cab's board.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/microamp.hpp"
// its drawn window is MicroAmpView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(microamp, "com.frostmilano.microamp", "FrostMicroAmpViewFactory_1")
