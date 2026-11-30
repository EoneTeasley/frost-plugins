// Audio Unit (v2) effect for FL Studio: BASS PRESENCE (src/basspresence.hpp), a bass made louder and easier to hear
// in a mix without just turning it up, through the Frost suite's one pedal adapter. Name, knobs and subtype all come
// from basspresence::kInfo / kParams -- nothing is retyped here. Its own bundle FrostBassPresence.component
// (FrML/BsPr). Build: au/build-basspresence.sh. The same Engine is a pedal on Frost Cab's board.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/basspresence.hpp"
// its drawn window is BassPresenceView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(basspresence, "com.frostmilano.basspresence", "FrostBassPresenceViewFactory_1")
