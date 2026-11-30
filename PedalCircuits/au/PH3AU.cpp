// Audio Unit (v2) effect for FL Studio: the BOSS PH-3 Phase Shifter (src/ph3.hpp), through the Frost suite's one
// pedal adapter. Name, knobs and subtype all come from ph3::kInfo / ph3::kParams -- nothing is retyped here.
// Its own bundle FrostPH3.component (FrML/PH3s). Build: au/build-ph3.sh.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/ph3.hpp"
// its drawn window is PH3View.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(ph3, "com.frostmilano.ph3", "FrostPH3ViewFactory_2")
