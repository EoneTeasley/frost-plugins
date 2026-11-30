// Frost: Wah circuit -- the wah pedal (src/wah.hpp: Vox V846 / Cry Baby GCB-95, part by part) as an FL Audio Unit,
// through the Frost suite's one pedal adapter. Its own bundle FrostWah.component (FrML / FWah).
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/wah.hpp"
// its drawn window is WahView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(wah, "com.frostmilano.wah", "FrostWahViewFactory_2")
