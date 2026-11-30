// Audio Unit (v2) effect for FL Studio: the Dumble Steel String Singer #002 head (src/dumble.hpp), through the Frost
// suite's one pedal adapter. Name, knobs and subtype all come from dumble::kInfo / dumble::kParams -- nothing is
// retyped here. Its own bundle FrostDumbleSSS.component (FrML/DmSS). Build: au/build-dumble.sh.
// HEAD ONLY: the output is the speaker-terminal voltage (0 dBFS = 40 V peak = 100 W into 8 ohms), no speaker or cab.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/dumble.hpp"
// its own window: DumbleView.mm (the real amp, Frost version), and the "On" footswitch after its own parameters
FROST_PEDAL_AU_WINDOW(dumble, "com.frostmilano.dumblesss", "FrostDumbleViewFactory_2")
