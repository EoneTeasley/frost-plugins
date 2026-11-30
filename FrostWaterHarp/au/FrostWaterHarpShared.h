// What the plugin and its window share besides the controls: the bundle, the window's class, a meter the window reads
// (how loud each rod is, where the bow is, which way the water leans) and the window's bow (the rod under the mouse and
// how fast it is being drawn).
#pragma once
#include <cstdint>
#include <functional>

#define kFwhBundleId "com.frostmilano.frostwaterharp"
#define kFwhViewFactoryClass "FrostWaterHarpViewFactory_8"
enum { kFwhProperty_Meter = 64301, kFwhProperty_Bow = 64302 };
enum { kFwhRods = 37 };
struct FwhMeter { float rod[kFwhRods]; float level; int32_t bowRod; float bowSpeed, sloshX, sloshY; uint32_t count; float angle; float hand; int32_t handOn; };   // hand: a held key's bow, -1..1 along its stroke (PACE)
struct FwhBow { int32_t rod; float speed; };

// A window can outlive its plugin (FL frees the plugin and keeps the window when switching songs), and a timer calling
// the freed plugin crashed FL once (Frost Trap, 2026-11-20). So every window call goes through frost::live::with (the
// suite's one guard, FrostSuite/kit/live_au.hpp: f runs only while au is alive, under the lock the plugin's destructor
// waits on), and the plugin tells its windows when it goes (frost::live::gone -> the function the view gave onGone).
