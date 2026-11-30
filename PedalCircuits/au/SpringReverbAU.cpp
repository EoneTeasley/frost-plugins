// Audio Unit (v2) effect for FL Studio: the Fender long spring tank with the amp's / the 6G15's driver and recovery
// (src/springreverb.hpp), through the Frost suite's one pedal adapter. Name, knobs and subtype all come from
// springreverb::kInfo / springreverb::kParams -- nothing is retyped here. Its own bundle FrostSpringReverb.component
// (FrML/SpRv). Build: au/build-springreverb.sh.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/springreverb.hpp"
// its drawn window is SpringReverbView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(springreverb, "com.frostmilano.springreverb", "FrostSpringReverbViewFactory_2")
