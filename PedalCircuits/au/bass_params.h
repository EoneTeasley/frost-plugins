// BASS MAKER's controls for the drawn window (BassView.mm). Since 2026-11-22 they are the engine's own table
// (src/bassmaker.hpp kParams, the suite pedal shape): the audio side and the window read the same one, nothing retyped.
// Order, names, ranges and defaults are those of the 2026-11-19 plugin, so his saved FL projects open unchanged.
#pragma once
#include "../src/bassmaker.hpp"

using BassParamSpec = frost::Param;
inline constexpr const frost::Param (&kBassParams)[bassmaker::kbNumParams] = bassmaker::kParams;
using bassmaker::kbOn; using bassmaker::kbBass; using bassmaker::kbGuitar; using bassmaker::kbAttack; using bassmaker::kbTone;
using bassmaker::kbSustain; using bassmaker::kbGrowl; using bassmaker::kbLevel; using bassmaker::kbRoot; using bassmaker::kbNumParams;

// Objective-C class names live in one process-wide namespace: unique to this plugin and version (bump the suffix
// when the window changes; a host that loaded one must not get it back).
#define kBassViewFactoryClass "FrostBassMakerViewFactory_2"   // _1 was before the window kit (au/pedal_view.h)
