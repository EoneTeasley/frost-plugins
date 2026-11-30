// Audio Unit (v2) effect for FL Studio: the BOSS CE-2 Chorus circuit (src/ce2.hpp), through the Frost suite's one
// pedal adapter. Name, knobs and subtype all come from ce2::kInfo / ce2::kParams -- nothing is retyped here.
// Its own bundle FrostCE2.component (FrML/CE2c). Build: au/build-ce2.sh.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/ce2.hpp"
// its drawn window is CE2View.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(ce2, "com.frostmilano.ce2", "FrostCE2ViewFactory_2")
