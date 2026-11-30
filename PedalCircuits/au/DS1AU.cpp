// Audio Unit (v2) effect for FL Studio: the Boss DS-1 Distortion, LIGHT engine (src/ds1.hpp; its circuit is the offline
// reference src/ds1_circuit.hpp). Its own bundle (FrostDS1.component, FrML/DS1c). Name, knobs and codes all come from
// the pedal's own kInfo / kParams, so this plugin and any chain that holds the pedal cannot disagree. Rules:
// FrostSuite/SUITE.md. Same name, subtype and parameter order as the circuit plugin it replaces: saved projects open it.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/ds1.hpp"
// its drawn window is DS1View.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(ds1, "com.frostmilano.ds1", "FrostDS1ViewFactory_2")
