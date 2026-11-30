// Frost: Uni-Vibe circuit -- the AU is the suite's one-line pedal adapter around src/univibe.hpp.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/univibe.hpp"
// its drawn window is UniVibeView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(univibe, "com.frostmilano.univibe", "FrostUniVibeViewFactory_2")
