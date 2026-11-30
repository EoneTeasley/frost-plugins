// Audio Unit (v2) effect for FL Studio: the Octavia octave-up fuzz (src/octavia.hpp: the Tycobrahe and Roger Mayer
// circuits), through the Frost suite's one pedal adapter. Name, knobs and subtype all come from octavia::kInfo /
// octavia::kParams -- nothing is retyped here. Its own bundle FrostOctavia.component (FrML/Octv). Build:
// au/build-octavia.sh.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/octavia.hpp"
// its drawn window is OctaviaView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(octavia, "com.frostmilano.octavia", "FrostOctaviaViewFactory_2")
