// What the plugin and its window share besides the controls: the bundle, the window's class, and a meter property
// (how loud the last buffer was, and the 808's pitch) that drives the pumping speaker in the window.
#pragma once
#include <cstdint>

#define kLamBundleId "com.frostmilano.lookatme"
#define kLamViewFactoryClass "LookAtMeViewFactory_1"
enum { kLamProperty_Meter = 64101 };
struct LamMeter { float level; float hz; uint32_t count; };

// A window can outlive its plugin: FL may free the plugin while it keeps the window (switching songs), and a timer or a
// queued click calling the freed plugin crashed FL (Frost Trap found it, 2026-11-20: EBusError on the main thread).
// So the plugin and its window use the suite's one guard, frost::live (FrostSuite/kit/live_au.hpp): the plugin says
// born/gone, the window makes every call through frost::live::with (f runs only if au is still alive, under the lock
// the plugin's destructor waits on), and gone() tells the windows through the function the window gave onGone.
#include "../../FrostSuite/kit/live_au.hpp"
