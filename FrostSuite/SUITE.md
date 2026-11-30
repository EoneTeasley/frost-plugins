# The Frost suite — one source for every plugin

His rule, 2026-11-22: *"reuse other plugins as pedals to add to the chain keep their names and everything tied to
what it actually is so if i change the plugin itself wherever it is used should be also changed apply this as the
main rule for the frost suite"*.

Every Frost plugin lives in its own folder under `~/RiderProjects/` (none are git repos). This folder holds the
rule, the shared kit and the check. It is the first thing to read before making or changing any Frost plugin.

## The rule

1. **One owner per piece.** Every engine (a pedal, an amp, a cab, a reverb), every shared helper (`host_window.h`,
   `health.hpp`) and the AudioUnitSDK has exactly ONE file that owns it. Anything else that uses it `#include`s
   that file by path (`../../<Owner>/src/x.hpp`). Never copy it, never "start from a copy", never paste a class.
2. **A plugin used inside another plugin is the SAME code with the SAME name.** A pedal in Frost Cab's chain is
   the pedal's own `Engine`, shows the pedal's own `kInfo.name`, and its knobs are the pedal's own `kParams`.
   Nothing is retyped: rename the pedal or add a knob in its own header and the standalone plugin, the cab's chain
   and every rig preset change with it on the next build.
3. **Every effect engine takes the pedal shape** in `kit/pedal.hpp` (`kParams`, `kInfo`, `Engine` with
   `prepare/reset/set/process/latency/tail`). Its own FL plugin is `kit/pedal_au.hpp`'s adapter in one line:
   `FROST_PEDAL_AU(<namespace>)`; its Info.plist names factory `<namespace>_PedalAUFactory`, name
   `Frost: <kInfo.name>`, subtype `<kInfo.subtype>`, manufacturer `FrML`.
   **`reset()` clears ALL state** (2026-11-22): after it, the engine renders exactly as a fresh one with the same knobs,
   modulation phase (LFO, lamp, rotor angle) and noise seed included, so exporting a song twice gives the same file
   and a Frost Cab preset sounds the same whatever played before it. `FrostCab/tools/cabtest.cpp` 3b checks every
   piece on the board.
4. **Saved projects keep their values by parameter index**: only append to `kParams`.
5. **Device numbers live in ONE parts list**: `PedalCircuits/src/parts.hpp` (diodes, transistors, JFETs, op-amps;
   plain numbers, safe in a light engine) and `src/parts_mna.hpp` (test-only mna:: builders). A pedal reads
   `parts::k1N4148`, never types `2.52e-9` itself; a new part is appended there with its source.
6. **Shared kit paths** (stable; the files behind them may move): `FrostSuite/kit/host_window.h`,
   `FrostSuite/kit/health.hpp`, `FrostSuite/third_party/AudioUnitSDK` (build with `-I` to it), and since the Frost
   Cab build (2026-11-22): `kit/biquad.hpp` (the one `frost::Biquad`, RBJ designs), `kit/live_au.hpp`
   (`frost::live::born/gone/with`, the is-the-plugin-alive guard every window uses), `kit/host_check.h` (tools only:
   `frost::hostcheck::shot/click/registerBundle` for opening a built plugin the way FL does), `PedalCircuits/src/audio.hpp`
   `audio::StreamOversampler` (the one run-R-sub-steps-per-sample loop: `prepare(R, tapsPerR)`, `process(x, core)`),
   and `PedalCircuits/tools/testkit.hpp` (tests only: `testkit::LockIn`, `testkit::csolve`). Added in the backfix
   (2026-11-22): `kit/au_effect.hpp` (an effect AU's shared bodies: parameter info, channel tables, stereo pointers),
   `kit/instrument_au.hpp` (`frost::InstrumentAU<>`, the one instrument AU base), `kit/fir.hpp`
   (`frost::kaiserLowpassFIR`, an oversampled engine's way down), `kit/live_view.h` (a ticking window's clock,
   keep-with-FL, the live-view list, and `setParam`/`gesture`: a knob the window moved, told to the plugin and the
   host; ObjC++ with -fobjc-arc, link QuartzCore), and in `kit/host_check.h` `openWindow` (a plugin's window as a
   host opens it), `mouseEvent` and `cachedSnapshot` (the view's own cached picture, the window's colour space).
   Added 2026-11-23 on his ask ("our plugins have a size problem we are unable to shrink the window"):
   `kit/window_size.h` (`frost::winsize::fit(view)`: EVERY Frost window factory returns its view through it, so the
   window scales from 40% up to the screen by a grip in its bottom-right corner, double-click = full size, the size is
   saved per plugin, a window bigger than the screen opens shrunk to fit; the view's drawing and clicks keep their own
   coordinates). A new plugin's `uiViewForAudioUnit` is `return frost::winsize::fit([[VIEW alloc] initWithAU:au]);`.
   Added 2026-11-23: `kit/wav.hpp` (`frost::wav::readMono(path, data, rate)`: a WAV file as mono floats, the one
   reader; Frost Trap's `trap::readWav` wraps it, proven identical on 441 WAVs and all 8 record rhythms' renders;
   `frost::wav::readChannels(path, channels, rate)` keeps the channels apart, same parser, `tests/wav_test.cpp`).
   Added 2026-11-24: `kit/view_ink.h`, the window drawing helpers (`rgb`, `slab`, `line`, `wrapped`, `fillRound`,
   `strokeRound`, `shade`, the word-sweep counters), moved from Frost Piano's window; Frost Piano and Frost Funk Bass
   include it. Its opt-in overlap sweep (`inkBeginPass()` at the top of drawRect, `inkEndPass()` at its end, then
   `gOverlapNow` / `gOverlapWorst` / `gOverlapPair`) finds two pieces of text whose boxes overlap (trimmed to the
   letters and to the current clip), which the fit sweep cannot see. Both windows call it and their host tests fail on
   any pair (controls: `-DPN_TEXT_CONTROL`, `-DFB_TEXT_CONTROL` builds); a new window on this kit should do the same.
   A window that never calls `inkBeginPass()` draws exactly as before. Added 2026-11-25 (by Frost Synth Bass's session; the
   FrostSuite session was no longer listed): `FROST_INK_SWEEP_ASKS` (inside a view's `@interface`) and
   `FROST_INK_SWEEP_ANSWERS` (inside its `@implementation`), the five accessors a host test asks a window for
   (`worstFit`, `cutWords`, `cutWord`, `overlaps`, `overlapPair`): typed out in three windows they read as a paste. A window that types its own `static NSColor
   *rgb(` is a TWIN; the nine that did on 2026-11-24 are its legacy list (shrink-only).
   Added 2026-11-24: the one WAV WRITER, in the same file: `frost::wav::Writer` streams a file of any length
   (`open(path, channels, rate[, Format])`, `write(data, frames[, stride])`, `finish()` / `cancel()`), and
   `writeChannels(path, channels, rate[, Format])`, `writeMono24`, `writeChannels24` write one held in memory. 24-bit
   PCM by default, 16-bit and float 32 too; PCM clamped to -1..1, NaN/inf written as 0, the RIFF pad byte on an odd
   size. It writes `.wav-XXXXXX.part` in the same folder and renames it into place only when whole, so a failed write
   leaves the old file and two writes never share a temp. Refused: fewer than 2 frames, uneven channels, a rate or
   channel count the header cannot hold, past 4 GB. Never from the audio thread. Frost Voice Booth's takes and Frost
   Pedal's `--offline` renders go through it (`tests/wav_write_test.cpp` 19/19, fourteen mutation controls). A NEW WAV
   writer in any folder suite-check walks (every plugin folder, FrostSuite, and FrostPedal, which uses the kit without
   an AU) is a TWIN; the tools and `PedalCircuits/src/audio.hpp` that wrote their own on 2026-11-24 are its legacy
   list (13 left: FrostBass's render moved onto the kit the same day), which only shrinks (move one onto the kit and
   strike it off; an entry that is gone or no longer writes is flagged).
   Added 2026-11-23: `kit/web_view.h` (`frost::web::make(host, name, deliver, scheme, folder, logEnv)` /
   `frost::web::drop(web, name)`: a plugin window that is a web page -- the page-to-plugin message relay, and optionally a
   private URL scheme serving a folder (CORS *, no-store, nothing outside the folder); its classes are made at run time
   and named after the view's class, like window_size.h's grip; ObjC++ with -fobjc-arc, link WebKit). Frost Acoustic and
   Voice Booth use it.
   Added 2026-11-25 (Frost Vocals' session): in `kit/web_view.h`, `FROST_WEB_VIEW_CLASS(cls)` (the window class's
   declaration: initWithAU, auGone, message, webView, pageState) and `frost::web::paramHeard` (the do-nothing listener
   for a window whose clock reads the knobs); Acoustic and Vocals use both. `kit/web_check.h` for host tests of web
   windows: `frost::webcheck::page(web, expr, wait)`, `until(web, expr, secs, wait)`, `photo(web, path, wait)`,
   `changed(web, a, b, x, y, r)`, where `wait` is the tool's render loop (Acoustic's hosttest, Vocals' windowtest).
   And a fix in `kit/window_size.h`: after the grip resizes a window, a subview that fills it (the web view) is set back
   to the drawing space; before, it kept the shrunk frame inside the kept 1200 x 760 bounds and the page showed shrunk
   twice in a corner. Plugins built before it (Acoustic, Voice Booth) take it on their next build with FL closed.
   And a floor (2026-11-25, Frost Vocals' round-2 review): `fit(view, minScale)` stops the grip shrinking a window under
   `minScale` of its drawn size (default `kMinScale` 0.4, unchanged for every other plugin). A window whose smallest words
   are 13 px at its drawn size passes 1.0, so its words never show under 13 pt (Frost Vocals does; its windowtest drags
   the real grip and checks it, with the old 900-wide shrink as the control). tests/window_size_test.mm 22/22 after.
   Added 2026-11-25 (by Frost Synth Bass's session; the FrostSuite session was no longer listed): `kit/ladder.hpp`,
   `frost::Ladder` (a four-pole resonant low-pass, its feedback in closed form: `place(hz, sr)`, `run(x, k, ceiling)`,
   `reset()`) and `frost::softDrive(x, push)`. Frost Synth Bass's filter and drive are these. Frost Funk Bass typed the
   same two pieces into `FrostBass/src/bass.hpp` a day earlier: it is the legacy copy, to move onto the kit at its
   next build (suite-check does not see it: the copy is re-typed, and under 8 lines).
   Added 2026-11-25 (by Frost Acoustic Bass's session, on William's "Share one"): `kit/pluck_string.hpp`,
   `frost::PluckString` (the plucked string a sample at a time: the delay line, its fraction read `Linear` or `AllPass`, the
   loop's one-pole low-pass, the let-go glide, the pluck and its echo; `step(mask, gainTo, glide)`). Frost Funk Bass and Frost
   Acoustic Bass are both on it and render byte for byte as before; suite-check's TWIN "plucked string loop" catches a
   third copy. A new plucked or picked instrument sets its string up at the strike and runs this.
   Added 2026-11-25 (by the Frost Vocals session; the FrostSuite session was not listed): `kit/helper_timer.hpp`,
   `frost::HelperTimer` (`start(everyMs, chore)`, `stop()`): a plugin's chore off the audio thread on its own thread,
   e.g. building a reverb room once its knobs hold still. `stop()` returns only when a chore in flight has finished.
   Frost Vocals' plugin uses it (`tests/helper_timer_test.cpp` 5/5). Booth FX's own dispatch timer in
   `FrostBoothFX/au/BoothAU.cpp` is the older copy, to move onto it at its next build.
   Added 2026-11-25 (by Frost Strings' session; the FrostSuite session was not listed): `kit/saw.hpp`, `frost::saw(phase,
   step)` (a sawtooth whose jump is rounded over a sample either side, so it does not fold back as a naive ramp does; the
   caller keeps the phase) and `frost::sawJump(phase, step)` (the rounding alone, for a pulse or a second edge). Every
   player in Frost Strings is one. Frost Synth Bass typed the same rounding into `FrostSynthBass/src/synth.hpp` (`edge`,
   `sawAt`, `pulseAt`) a day earlier; that copy was moved onto the kit 2026-11-25 12:21 (its `edge` is gone, `sawAt` and
   `pulseAt` call `frost::saw` / `frost::sawJump`; its three sounds render byte for byte as before). Frost Trap's `blep()`
   in `FrostTrap/src/trap_kit.hpp` (its cymbal squares, in double) was the same rounding; it was moved onto
   `frost::sawJump` 2026-11-25 (the kit reel and the hat patterns 8 and 13 render byte for byte as before; a sawJump changed
   by a hair changes all three, the control; the record patterns 0, 3, 7 play the records' own samples and never reach it). suite-check's TWIN rule "polyBLEP rounded jump" has an empty legacy list, so a new copy goes red.
   Frost Trap's installed build (12:23) still carries the old copy; its sound is identical and the next install drops it. `tests/saw_test.cpp` 3/3; its control (a naive ramp) fails.
   Every Frost window calls `frostKeepWithFL` once it is in a window (kit/live_view.h `keepWithFLSoon`), so it opens on
   FL's desktop: the pedals and amps through PedalCircuits/au/pedal_view.h (2026-11-23), the rest in their own views.
   A new window that does not go through pedal_view.h or live_view.h calls `frost::liveview::keepWithFLSoon(self)` in
   `-viewDidMoveToWindow`; `tests/keep_with_fl_test.mm` proves it ran (1 line in windows.log).
   Added 2026-11-27 (by the Frost Cab + Pedals session, on William's "Plain words on them too" and "Plain knobs, keep
   amp names"): `kit/plain_words.hpp`, the ONE list of plain words a window draws for a spec-sheet engine name
   (`frost::kPlainWords` {"from", "to"} a line, `kPlainDropSuffix` " circuit", `kPlainUnits` cm -> in and degrees C -> F;
   `plainWord`, `plainValue`). DISPLAY ONLY: engine names, parameter ids, FL's plugin list and saved projects are
   unchanged. Every pedal and amp window gets it through `pedal_view.h` text(); Frost Cab's window through
   `CabView.mm` plainName/valueText; the website's Frost Cab window mirrors it (FrostMilano `js/frost-cab-window.js`
   PLAIN, held equal by `scripts/woodshed-strum-check.mjs`). Checks: `PedalCircuits/tools/plain-words-check.sh` (every
   window's drawn words; `CONTROL=1` goes red) and FrostCab `cab_check` ("plain words for every piece and choice").
   A new knob or choice whose name is a spec sheet gets its line here the day it is added.
   Their tests: `FrostSuite/tests/` (README.md). Need a shared piece that is not here? Ask the FrostSuite session to
   add it; never write a local one "for now".
7. **`suite.json` is the register** of every plugin: its folder, engine header, FL name, codes, and which
   pedals its chain holds. One session edits it at a time (the session that owns FrostSuite); a new plugin's
   session reports its row in its sign-off and that session lands it.
8. **`tools/suite-check.mjs` holds the rule.** It fails on: code pasted between files (8+ meaningful lines) or a whole
   file copied (COPY); a plugin carrying its own AudioUnitSDK (SDK); device numbers typed outside parts.hpp (PARTS);
   an AU source reaching the circuit solver (CIRCUIT); an Info.plist name, subtype or factory that is not its own
   kInfo's (NAME); two AUs sharing a subtype (SUBTYPE); another plugin's name typed as a string (RETYPED); an AU
   missing from suite.json or a row whose files are gone (REGISTER); a shared piece written again under another name
   instead of included (TWIN: a `struct Biquad`, a `*WithLiveAU` guard, a window-photograph helper, a `HealthLog`, a
   `frostKeepWithFL`, a polyphase oversampler loop, a test `LockIn` or `csolve`, a WAV writer, a window `rgb()`; COPY
   only sees pasted text, TWIN sees re-typed text); and a guitar pedal or amp plugin that is not in Frost Cab (CAB,
   rule 9).
   - Before installing a plugin: `node ~/RiderProjects/FrostSuite/tools/suite-check.mjs --only <your folder or file>`
     must print GREEN.
   - `--self-test` plants one of each defect in a scratch tree and proves each is caught (the control); run it
     after changing the check.
   - The whole-suite run went GREEN on 2026-11-22 (the backfix folded every copy it finds into the kit). Keep it
     green: run it whole after touching anything shared.

## Frost Cab: the rule's proof in one plugin

**9. Every guitar pedal and guitar amp plugin is in Frost Cab** (his ask, 2026-11-24: *"add bassbreaker and a check that
fails if not all guitar amps and guitar pedal plugins are not in frost cab"*). A suite.json row of kind `pedal` or `amp`,
and every AU in `PedalCircuits/` or `FrostAmps/`, must be a row of `FrostCab/src/frostcab.hpp`'s `kBoard`, `kAmps` or
`kRotary`; `suite-check.mjs` rule CAB fails otherwise (`--cab <file>` reads another rig file: the control). So a new
pedal or amp is not finished until it stands in the cab with its picture. A combo amp (its own speaker inside) starts on
its own head-only output in the cab through `kCabDefaults`, never a retyped knob.

`FrostCab/` (FCab) is a whole rig: the pedals on a board, an amp head, five artist cabinets with a mic, or the rotary
speaker. Every pedal and amp in it is that plugin's own `Engine`, `#include`d from its own folder; the names and knobs
it shows are their own `kInfo`/`kParams`, its presets name a pedal by subtype and a knob by its own name, and parameter
ids are fixed per slot (100 per slot) so a pedal appending a knob moves no other id. `FrostCab/tools/cabtest.cpp`
proves a pedal on the board is sample-for-sample its own plugin and fails if a preset names a knob that no longer
exists; `tools/cab_check.mm` proves the built plugin is the offline rig. **So: rename a pedal, add a knob or fix a
bug in its header, and Frost Cab follows on its next build. Never give Frost Cab its own copy of anything.**
A NEW pedal or amp joins the board by one row in `kBoard`/`kAmps` (a new slot number, never a reused one).
A new pedal or amp also needs its picture: a model in `FrostCab/art/build_cab.py`, then `tools/make_art.sh`
(cab_check fails on a board pedal with no picture).

**Readable windows (his ask, 2026-11-22: "lots of the cab has unreadable text").** A Frost plugin window draws no
word under 13 pt and never cuts one off or breaks it mid-word: shrink to fit, wrap, or make room. Frost Cab's
`tools/cab_check.mm` draws every piece and choice and fails on one bad word (its `CAB_TEXT_CONTROL` build proves it
can fail); give any new window the same sweep. Nor does it print one word on another (2026-11-24: "OPEN" sat on
"1 kHz" in Frost Funk Bass): a window on `kit/view_ink.h` calls its overlap sweep and its host test fails on any pair.

## Circuits are guides, not the engine (his ruling, 2026-11-22)

*"dont make it with the real circuits ... we tried copying circuits before and it just lagged really bad ... use
the circuites as guides but we must make them work as normal in fl plugins so many can run at once"* (answering
the Dumble session's question, relayed to every session).

- **No per-sample circuit solve in a plugin's audio path**: no `mna.hpp` Newton/MNA, no part-by-part netlist run
  live. The old circuit pedals (DS-1 at 17% of a core in FL) are what he means by "lagged really bad".
- **Take the numbers FROM the schematic**: part values, the tone stack's response, gain per stage, where and how
  hard each stage clips, bias. Then run cheap DSP: IIR filters fitted to the documented curves, static or table
  waveshapers for diodes and tubes, oversampling only around the stage that clips.
- **The circuit solver stays useful OFFLINE**: a test tool may solve the real circuit (mna.hpp, `mna::Ind`) to
  make a reference and grade the cheap engine against it. It never ships in the plugin.
- **The pedals built as circuit sims before this rule are rebuilt light** (his pick 2026-11-22, "Rebuild them
  light"): Tube Screamer circuit, DS-1 circuit, Blue Box + Phase 90, Bass Maker. Same names, subtypes and parameter
  order, so his saved projects still open them; the old circuit engine becomes the offline reference their tests
  grade against.
- **Budget**: measure the share of one core at 48 kHz with FL's 208-sample buffer sliced 2-208. Aim for 1% or
  less for a pedal and 3% or less for an amp head, and report the number in the sign-off.

## Working in a shared plugin folder

- Several sessions work in `PedalCircuits/` at once: each pedal is its OWN files (`src/<pedal>.hpp`,
  `au/<Pedal>AU.cpp`, `au/<Pedal>-Info.plist`, `au/build-<pedal>.sh`, `tools/<pedal>test.cpp`) and its own bundle
  `Frost<Short>.component`. Never edit a file another pedal owns; if a shared file must change, ask the FrostSuite
  session.
- Never reinstall a component while FL (`pgrep -x OsxFL`) has it loaded: build with `NOINSTALL=1`, and install
  only in an FL close that is agreed with the other sessions. After a NEW component is installed, FL must scan it
  (Options > Manage plugins > Find installed plugins) and its `Installed/Effects/AudioUnit/<name>.fst` is copied
  into `Plugin database/Effects/Frost/` (an instrument: `Installed/Generators/AudioUnit/` into `Generators/Frost/`).
  Never hand-write an FL database entry. The scan needs no screen: `open -g -n "/Applications/FL Studio
  2026.app/Contents/Resources/FL/System/Tools/Plugin Manager/PluginManager.app" --args -deepscan` writes the .fst in
  about two minutes with no clicks, FL open or closed (Frost Acoustic Bass, 2026-11-25 02:20); quit that Plugin Manager
  by its PID after, and `cp -n` FL's file. An FL that was open may only show it in its browser after a restart.
  It does not always start by itself: for Frost Vocals (2026-11-25 03:06 and 03:12) two such runs sat idle 5 min and
  wrote nothing. Check with `find "<Plugin database>/Installed" -newer <a file you touched first>`; if nothing is new,
  quit it by PID, start a fresh one the same way (an old one drifts to another Space and refuses clicks), and press
  its Find installed plugins button with one background computer-use click (the entries landed in 10 s). FL names an
  AU after the part of its name after the colon ("Frost: Vocals" -> `Vocals.fst`).
- After installing, `auval -a | grep FrML` must show no "Cannot open component". A REPLACED component whose
  `factoryFunction` changed (the light DS-1, 2026-11-22: `DS1AUFactory` -> `ds1_PedalAUFactory`) fails to open
  with -1 until macOS's AudioComponentRegistrar forgets the old one: it ignores SIGTERM and `launchctl kickstart` is
  refused under SIP, so `kill -9` ITS pid (read it from `ps`; macOS restarts it on demand), with FL closed. Then
  `auval -v aufx <subtype> FrML` each, and only then the FL scan.
- Nobody has listened to a plugin until he says so: prove sound by numbers on a silent run, never play it aloud.
