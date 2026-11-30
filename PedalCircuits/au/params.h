// The plugin's controls, for the drawn window (PedalView.mm). Since 2026-11-22 they are the light engine's own table
// (src/bluebox90.hpp kParams, the suite pedal shape): the audio side and the window read the same one, nothing retyped.
// Order, names, ranges and defaults are those of the 2026-11-18 plugin, so his saved FL projects open unchanged.
#pragma once
#include "../src/bluebox90.hpp"

using ParamSpec = frost::Param;
using bluebox90::kParams;
using bluebox90::kOctOn; using bluebox90::kDry; using bluebox90::kSub2; using bluebox90::kSub1; using bluebox90::kUp1;
using bluebox90::kUp2; using bluebox90::kFuzzOn; using bluebox90::kFuzzOut; using bluebox90::kPhaseOn;
using bluebox90::kSpeed; using bluebox90::kInput; using bluebox90::kMono; using bluebox90::kNumParams;

// Objective-C class names live in one process-wide namespace: keep these unique to this plugin and version
// (_1 was the two-section window, _2 the window before the MONO switch, _3 before the window kit au/pedal_view.h; a host that loaded one must not get it back).
#define kViewFactoryClass "FrostPedalCircuitsViewFactory_4"
