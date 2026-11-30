// THE FROST SUITE'S "IS THIS PLUGIN STILL ALIVE" GUARD (SUITE.md rule 1), for any Frost plugin with its own window.
// A host may keep a plugin's window after it frees the plugin (FL did when switching songs, 2026-11-20: a bus error on
// its main thread, found by Frost Trap). So the window calls the plugin ONLY through frost::live::with(..., f), which
// runs f only while that instance is alive and holds it alive while f runs; the plugin says born/gone, and gone()
// tells the window. Before 2026-11-22 Frost Trap, Chip, Room, Compressor, Distortion and Tuner each wrote this
// themselves under their own prefix; new plugins include this file, the old ones move onto it in the backfix.
// Every plugin is its own bundle built with -fvisibility=hidden, so these statics are per plugin, never shared.
//
// ADDRESS REUSE (2026-11-22, from Frost EQ's notes). A plugin freed at address X can be followed by a NEW plugin born
// at the same X. with(X, f) asks only "is something alive at X", so it takes the new plugin for the old one until the
// window's onGone hook has run; a hook that hops to the main thread with dispatch_async (every hook but Frost EQ's)
// leaves that gap open whenever the host frees a plugin off the main thread. So every birth gets a generation number:
// a window takes a Ticket when it is made (ticket(au), while its plugin is surely alive) and calls with(ticket, f),
// which runs f only for THAT birth. kit/live_view.h does this for a window. with(au, f) still works as before and is
// safe only while the window's own hook forgets X synchronously inside gone() (Frost EQ's eqPluginGone does).
// kit tests: FrostSuite/tests/live_test.mm.
#pragma once
#include <dlfcn.h>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <set>

#define FROST_LIVE_TICKETS 1   // this guard has Ticket / ticket() / current() / with(ticket, f)

namespace frost::live {

inline std::recursive_mutex &lock() { static std::recursive_mutex m; return m; }
inline std::set<void *> &alive() { static std::set<void *> s; return s; }
inline void (*&goneHook())(void *) { static void (*h)(void *) = nullptr; return h; }
// each live address -> the number of its birth (counts up from 1, never reused); guarded by lock()
inline std::map<void *, uint64_t> &births() { static std::map<void *, uint64_t> m; return m; }
inline uint64_t &lastBirth() { static uint64_t n = 0; return n; }

// keep this binary loaded once it has been used: a window event already queued when the host lets the plugin go must
// never run in unloaded code (a jump into unmapped memory is a bus error). What pins it is the EXTRA REFERENCE this
// dlopen takes and never gives back: the host's own dlclose then leaves the code mapped (tests/live_test.mm "pin",
// with a never-born control that one dlclose does unmap). RTLD_NODELETE is passed too, as Frost EQ's own pin did,
// but measured 2026-11-22 on macOS 27.0.1 dyld ignores it (on this re-open, and even on an image's first dlopen): a
// host that closed the bundle once MORE than it opened it would still unmap it. Nothing here guards that case.
inline void pinBinary() {
    static std::once_flag once;
    std::call_once(once, [] { Dl_info i; if (dladdr((const void *)&pinBinary, &i) && i.dli_fname) dlopen(i.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE); });
}
// the plugin's constructor
inline void born(void *au) {
    pinBinary(); std::lock_guard<std::recursive_mutex> g(lock());
    alive().insert(au); births()[au] = ++lastBirth();
}
// the plugin's destructor: waits for a window call in flight, then tells the windows
inline void gone(void *au) {
    { std::lock_guard<std::recursive_mutex> g(lock()); alive().erase(au); births().erase(au); }
    if (goneHook()) goneHook()(au);
}
// the window: run f only while au is alive (address only: see ADDRESS REUSE above)
inline bool with(void *au, const std::function<void()> &f) {
    std::lock_guard<std::recursive_mutex> g(lock());
    if (!au || !alive().count(au)) return false;
    f(); return true;
}
// the window registers one function that drops every view of a plugin that has gone (it hops to the main thread)
inline void onGone(void (*h)(void *)) { goneHook() = h; }

// ---- one birth, not one address
struct Ticket {
    void *au = nullptr;   // the plugin's address (what born/gone were given)
    uint64_t birth = 0;   // 0: no plugin was alive there when the ticket was taken
};
// take it when the window is made, while its plugin is alive
inline Ticket ticket(void *au) {
    std::lock_guard<std::recursive_mutex> g(lock());
    auto it = au ? births().find(au) : births().end();
    return it == births().end() ? Ticket{} : Ticket{au, it->second};
}
// is the plugin this ticket was taken for still alive (not merely something at its address)?
inline bool current(const Ticket &t) {
    std::lock_guard<std::recursive_mutex> g(lock());
    auto it = t.au ? births().find(t.au) : births().end();
    return it != births().end() && t.birth && it->second == t.birth;
}
// the window: run f only while the plugin this ticket was taken for is alive; holds it alive while f runs
inline bool with(const Ticket &t, const std::function<void()> &f) {
    std::lock_guard<std::recursive_mutex> g(lock());
    if (!current(t)) return false;
    f(); return true;
}

}  // namespace frost::live
