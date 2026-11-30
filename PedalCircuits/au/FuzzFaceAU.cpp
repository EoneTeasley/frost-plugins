// Audio Unit (v2) effect for FL Studio: the Dallas Arbiter Fuzz Face with the guitar in front of it (src/fuzzface.hpp),
// through the Frost suite's one pedal adapter. Name, knobs and subtype all come from fuzzface::kInfo / kParams --
// nothing is retyped here. Its own bundle FrostFuzzFace.component (FrML/FzFc). Build: au/build-fuzzface.sh.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/fuzzface.hpp"
// its drawn window is FuzzFaceView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(fuzzface, "com.frostmilano.fuzzface", "FrostFuzzFaceViewFactory_2")
