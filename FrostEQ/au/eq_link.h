// What the Frost EQ window may read of its plugin (same process, same bundle): kEQProperty_Link hands it a pointer.
#pragma once
#include "../src/frost_eq.hpp"
#include "../../FrostSuite/kit/live_au.hpp"   // frost::live: the suite's one is-the-plugin-alive guard

enum : unsigned { kEQProperty_Link = 65101 };
constexpr uint32_t kEQLinkMagic = 0xF0E9AA01u;
#define kEQViewFactoryClass "FrostEQViewFactory_1"

struct EqLink {
    uint32_t magic = 0;
    frosteq::Engine *engine = nullptr;     // its Shared: the sound before and after, the dynamic bands' moves, the solo
    frosteq::Board *board = nullptr;       // the other Frost EQs
    char name[48] = {0};                   // what this one is called on the board
};

// FL can free a plugin while it keeps that plugin's window open (switching songs). The window must then stop
// touching it: every plugin is alive in frost::live from birth until the FIRST line of its destructor, and the window
// holds frost::live::lock() (it is recursive) for the whole of each tick, draw and mouse event, so a plugin cannot be
// freed half way. frost::live::gone() marks that plugin's windows dead before its memory is freed (au/EqView.mm
// eqPluginGone), so a new plugin born at the same address is never taken for the old one.
