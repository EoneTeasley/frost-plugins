# Frost Compressor

An Audio Unit effect (aufx FrCp FrML, "Frost Compressor" from "Frost" in FL Studio's Effects/Frost folder) for squeezing
808s and kicks, vocals, guitar and bass, and the drum bus. Started 2026-11-20 from a session the main-synth plan opened;
the sound engine is ONE header with no Audio Unit code in it (`src/frostcomp.hpp`) so the main Frost synth can include it
the same way it includes Frost Chip, the pedals and the booth effects.

## His design answers (2026-11-20, asked before any code)

| Question | His answer |
|---|---|
| What kind of squeeze | **All four as modes**: CLEAN (exact, digital), VOCAL (smooth, slow, opto-style), PUNCH (fast grab with bite, FET-style), GLUE (gentle, holds a beat together) |
| What it is mostly on | **guitar and bass** (his own addition), **808 and kick**, **vocals**, **drum bus / whole beat** (not the master) |
| Extras | **Sidechain input** (the kick pushes the 808 down, routed in FL's mixer), **MIX knob** (parallel), **one-knob HIT mode**, **multiband (3 bands)** |
| More extras | **Auto gain**, **ceiling**, **sidechain low cut**, **lookahead** (all four) |
| Multiband | **A BANDS switch, off by default**: off = one compressor; on = lows / mids / highs each squeezed on their own, each with an amount knob and its own bites in the picture, two split-point knobs |
| HIT mode | **In look B, beside the live picture**: a "what is it on" row (808, kick, vocal, guitar/bass, drums) and a big HIT knob; turning HIT moves the other knobs so he can see what it set |
| Window | **Look B, "live picture"**: the sound scrolls by, gain reduction hangs from the top as striped bites on every hit, the in-to-out curve beside it (concept: `concepts/concept-b.png`; A and C were the other choices) |
| Name | **Frost Compressor** |

Standing rules that shape it: he is colour-blind, so nothing is told apart by hue alone (on = light filled with a mark,
off = dark; gain reduction is striped with a white edge, never just a colour); nothing is ever played out loud on his Mac
(sound is proved by offline renders and numbers).

## Files

| File | What it is |
|---|---|
| `src/frostcomp.hpp` | The whole sound engine, header-only, namespace `frostcomp`, no AU SDK. `frostcomp::Compressor` (`prepare`, `clear`, `process(in, out, ch, sc, scch, n)`, `latencySamples`, `autoGainDb`, the picture's `columns`), `Settings`, `hitSettings(target, hit, s)`. The main Frost synth includes this. |
| `au/CompAU.cpp`, `au/comp_params.h` | The Audio Unit: two inputs ("Input" and "Sidechain", the sidechain 1-2 channels), 1->1 and 2->2, 21 parameters (new ones go at the END), private property 64100 for the live picture, latency 0 or 5 ms (lookahead) with a change notice. |
| `au/CompView.mm` | The window, look B, 1180x820: scrolling picture with striped gain-reduction bites, in-to-out curve, HIT panel, knobs, switches. |
| `au/health.hpp` | Writes `~/Library/Logs/FrostPedals/Compressor.log`, including whether anything arrived on the sidechain input. |
| `au/build.sh` | Builds; installs to `~/Library/Audio/Plug-Ins/Components/` unless `NOINSTALL=1`. Refuses to install while FL Studio (`OsxFL`) runs. |
| `tools/comptest.cpp` | Engine checks and offline renders. |
| `tools/au_check.mm` | Loads the built component in-process and checks it like a host would, clicks the window, shoots it. |

## Build and check

    clang++ -std=c++17 -O2 -arch arm64 tools/comptest.cpp -o comptest && ./comptest test
    ./comptest renders renders/sound
    cd au && NOINSTALL=1 ./build.sh && cd .. && ./au_check au/build/FrostCompressor.component renders/window/window
    cd au && ./build.sh        # install, only with FL closed
    auval -v aufx FrCp FrML

## Results (2026-11-20)

- **Engine, 40 of 40 checks, each with a control:** the curve within 0.006 dB; every mode reads the set threshold/ratio
  within 0.03 dB; attack 2/20/80 ms within 3.1% and release 50/200/800 ms within 1.6% (exact time constants, 63%);
  sidechain ducking -31.4 dB vs -17.0 without; sidechain low cut takes the 808's push from 12.1 dB to 0.0; lookahead
  +240 samples and the hit's overshoot from +20.7 dB to +1.7; mix exact; auto gain in -11.3 / out -11.2; ceiling never
  past -0.100 dBFS; BANDS sum flat within 0.0000 dB (control 3.56 dB) and squeeze independently; PUNCH third harmonic
  -68.8 dBc vs CLEAN -88.7; VOCAL release 447 ms vs 223; HIT moves every target one way; buffer-size independent;
  0.38% of one core.
- **Plugin in-process:** output equals the engine exactly (control differs), the sidechain bus reaches the engine
  (control differs), latency and its notice, HIT moves the knobs, a saved project keeps its own knobs, 100 picture
  columns a second, window clicks (modes, BANDS, AUTO GAIN, 808, HIT drag, double-click reset, SIDECHAIN).
  Shots: `renders/window/`.
- **auval: AU VALIDATION SUCCEEDED** (installed copy, 12:38).
- **Renders:** `renders/sound/` (the beat untouched and in each mode, kick + 808 before and ducked, 808 alone and at HIT 70).
  **Nobody has listened to any of them.**

## Installed

- 12:37, with FL closed (his Frost Chip project saved first; copy in `Frost Chip/Backup/his FL save 12-35-15, before
  compressor install.flp`), FL reopened on Frost Chip.flp.
- FL's plugin scan registered it as **Frost Compressor** (AU, effect, vendor Frost):
  `Plugin database/Installed/Effects/AudioUnit/Frost Compressor.fst`, copied (cp -p, identical) into
  `Plugin database/Effects/Frost/`.
- **Not yet proven in FL:** that FL's mixer sends a "sidechain to this track" route to the AU's second input. The
  in-process check proves the plugin uses bus 1; whether FL feeds it is read from `Compressor.log` ("buffers with
  something on the sidechain input: N of M") once a track is routed to it and played or exported.
- 12:47-12:53 attempt to prove it (his yes): a throwaway copy of his project (`Projects/Frost Compressor sidechain
  test/`) was opened in FL. It stopped short. The FL bridge was not answering. FL's browser did not list the new
  Frost Compressor entry yet. A background click on an empty mixer slot loaded Fruity WaveShaper instead. Full-screen
  control could not reach FL, because he was in a full-screen Messages Space and FL is on another one. Then another
  session took FL's window. Nothing was saved into the throwaway project, and his Frost Chip.flp is untouched since
  12:35 (FL went back to Frost Chip.flp at 12:55 via the Frost Chip session). **Still open.** By hand it is three steps: put Frost Compressor on the 808's mixer track, right-click the
  kick track's route arrow under that track and choose "Sidechain to this track", then turn SIDECHAIN on in the
  plugin. The log line then says whether the kick arrives.

## Window after the plugin is freed (2026-11-20, 14:16)

FL crashed today (EBusError, main thread) switching songs with Frost Trap's window open: a host that keeps the window
but frees the plugin left the window's 30-a-second timer calling a dead plugin. The compressor's window had the same
timer. Fix (same shape as Frost Trap's): the plugin keeps a set of live instances behind a lock (`compWithLiveAU`), its
destructor tells the windows to stop (`compViewsAUGone`), and it keeps its own binary loaded (dlopen RTLD_NOLOAD).
Check: `clang++ -std=c++17 -fobjc-arc -arch arm64 -I third_party -I au tools/close_check.mm -framework AudioToolbox
-framework AudioUnit -framework AppKit -framework CoreAudio -o close_check && ./close_check au/build/FrostCompressor.component`
-> 4 ok. Control: the 12:37 installed build crashes the test host (Trace/BPT trap) on "keeps the window".
**Built, not installed yet**: FL was reopened before the install ran. His yes stands for the next FL close (`cd au && ./build.sh`).

## Window and FL's full screen (2026-11-20, from Frost Trap)

With FL in macOS full screen, FL can put the plugin's window and its frame (the bar with the ✕) on another desktop,
so the picture floats with no ✕. `au/host_window.h` (copied from FrostTrap/au) marks both windows FullScreenAuxiliary |
MoveToActiveSpace and brings them to FL's desktop, 0.25 s after the window opens. Log: ~/Library/Logs/Frost Plugins/windows.log.
Off switch: `defaults write com.frostmilano.plugins keepWindowsWithFL -bool NO`. Built with the crash fix above; not
installed yet (next FL close), and not yet seen working in FL's full screen with the compressor.
