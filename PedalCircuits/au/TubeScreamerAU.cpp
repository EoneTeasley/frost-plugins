// Audio Unit (v2) effect for FL Studio: the simulated Ibanez Tube Screamer, TS808 / TS9 / TS10 (src/tubescreamer.hpp).
// Its own bundle (FrostTubeScreamer.component, FrML/TS80). Name, knobs and codes all come from the pedal's own
// kInfo / kParams, so this plugin and any chain that holds the pedal (Frost Cab) cannot disagree. Rules: FrostSuite/SUITE.md.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/tubescreamer.hpp"
// its drawn window is TubeScreamerView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(tubescreamer, "com.frostmilano.tubescreamer", "FrostTubeScreamerViewFactory_2")
