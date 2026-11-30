# Frost Distortion

A distortion for anything (drums, 808s, vocals, synths, guitar, the master), as an Audio Unit for FL Studio 2026 on
this Mac. Part of the Frost plugin suite; its sound engine is written to drop into the main Frost synth later.

- Plugin: `FrostDistortion.component`, aufx **FDst** FrML, shown in FL as **Frost Distortion** (vendor Frost).
- Engine: `src/frost_distortion.hpp`: header-only C++17, namespace `frostdist`, no Audio Unit or Apple code.

## His answers (2026-11-20, asked before anything was built)

| Question | His answer |
|---|---|
| Which kinds of distortion | **Warm, Hard and Lo-fi** (no copies of real pedal circuits: the DS-1 and Tube Screamer already exist) |
| What it is used on | **Everything** |
| The window | *"it should be a cartoon of frost that transfers from soft rainbow when its warm to some kind of good representation of gain and distortion maybe just more chaotic turns into hell the knobs should each visually change something on screen wet and dry shoudl chow that your fading in and out the distortion and taking in and out the dry signal it should be easy to use for someone that does not underestand knobs and distortion visually"* |
| Name | **Frost Distortion** |
| Does the picture move | **Yes, with the sound** |
| Volume | **AUTO LEVEL + an OUTPUT knob** |
| First (vector) concept | *"way too ai like"*: the Frost drawing and the scene. *"no we should make something new"*, *"use meshy for concepts"* |
| Where the controls go | **A panel under the picture** |
| Style | **Claymation** (over a grimy punk flyer), pictures by Meshy's GPT Image 2 |
| Clean and wrecked | **Split**: the calm Frost on the left fades with CLEAN, the wrecked Frost on the right fades with DISTORTED |
| Build it | **Yes, build it** |
| Then, the same day: "we need a better way to show clip and clean and is there any way to see more options for distortion" | **Live waveform** + **Clip warning light**; **More modes**, **Shape knobs**, **Starting points** |

## The controls

| Control | What it does to the sound | What it does to the picture |
|---|---|---|
| **MODE** (12 pads in 3 groups) | WARM: SOFT (round soft clip), TUBE (lopsided, even harmonics), TAPE (the highs squash first), GLUE (gentle, for a bus). HARD: CLIP (flat tops), FUZZ (square and buzzy), DIODE (one side clips harder: a broken speaker), FLIP (the bottom of the wave folds up: octave up), FOLD (the wave folds back on itself: synthy). LO-FI: BITS (fewer bits), RATE (lower sample rate), CRUSH (both) | SOFT blurs it, TUBE glows, TAPE wobbles side to side, GLUE pulls it closer together, CLIP cuts the top and bottom off, FUZZ fills it with grain, DIODE burns the highlights out, FLIP folds it over, FOLD folds it into mirrored strips, BITS takes colours away, RATE turns it into big pixels, CRUSH does both |
| **STARTING POINT** (arrows above the pads) | 12 named settings that set every control: FROST DEFAULT, 808 GRIT, 808 GROWL, DRUM SMASH, VOCAL CRUNCH, BUS GLUE, GUITAR FUZZ, BROKEN SPEAKER, SYNTH FOLD, OCTAVE UP, LO-FI SAMPLER, 8-BIT. Also FL's preset menu | the name, or YOUR OWN once a knob is moved |
| **BIAS** | how lopsided the curve is (more even harmonics, warmer and rougher) | the wrecked picture leans over |
| **CLEAN LOWS** | below 5 to 400 Hz the sound goes round the distortion, so an 808 or a kick keeps its low end clean; off at 0 | the ground under the wrecked Frost stays calm, behind a dashed seam |
| **HIGH CUT** | a low-pass on the distorted sound, 20 kHz down to 1.5 kHz, to take the fizz off; off at 0 | the wrecked picture goes soft |
| **DRIVE** | how wrecked (+0 to +36 dB into the curve; BITS 16 → 3 bits; RATE down to ~1.2 kHz) | the right-hand clay set goes calm meadow → hot → hell; at high drive Frost shakes with the sound |
| **TONE** | dark ↔ bright, a ±6 dB tilt around 800 Hz, flat at 50 % | darker, shadowed picture ↔ punchier, brighter one |
| **DISTORTED** | the distorted sound's level | the wrecked Frost on the right fades in and out |
| **CLEAN** | the untouched sound mixed back in (delayed to line up exactly, so no combing) | the calm Frost on the left fades in and out |
| **OUTPUT** | ±12 dB at the very end | (its number) |
| **AUTO LEVEL** | turning DRIVE up does not make it louder (on by default) | the switch under OUTPUT; ON/OFF in words and by the lever's side |

## Seeing clip and clean (his ask, 2026-11-20: "a better way to show clip and clean")

A strip between the picture and the panel:

- **The waveform**: the sound going in (BEFORE, a thin DASHED line) and what comes out (AFTER, a thick SOLID line),
  drawn over each other live and held still on the note. It zooms itself so a quiet track still shows; the dotted lines
  marked CLIPS PAST HERE are full scale (0 dBFS).
- **The CLIP light**: dark when fine; when the output reaches 0 dBFS it bursts into a white star and the word CLIP goes
  bold, then fades over about half a second.
- **The OUT meter**: the output's peak from -48 to +6 dB, striped past 0 dB, with the number under it.

He is colour-blind: no state is told by hue alone. The waveform lines differ by DASHED vs SOLID and thin vs thick; the CLIP light by shape and brightness. The picked mode is a cream pad with a thick white frame and dark
lettering; calm → hell is also bright sky → black smoke and a grin → a scream.

Mouse: drag a knob up/down (Shift = fine), double-click it for its default, scroll over it to nudge; click a pad or the
switch; the arrows beside STARTING POINT step through the presets. Every control is a normal plugin parameter, so FL can automate it.

## How it works

- WARM and HARD run **8x oversampled** (three linear-phase Kaiser half-band stages each way) with first-order
  antiderivative anti-aliasing, so clipping does not fold harmonics back down as aliasing. LO-FI runs at the host
  rate on purpose (the folding is the sound of an old sampler).
- **39 samples of latency**, reported to FL so it lines tracks up; the clean signal is delayed by the same 39.
- **AUTO LEVEL** has two halves: a table measured with the engine itself at -18 dBFS (`src/frost_distortion_comp.h`)
  moves at once with the knobs, and a slow (~1 s) loudness match to the input corrects it for quieter or hotter
  tracks (held in silence). After a change of MODE or a big knob move (a STARTING POINT) it listens again: for the first
  ~20 ms it may only turn down, then a 50 ms match hands over to the slow one, and for half a second the distorted sound
  may not peak more than 3 dB over the input. (Before this, a switch carried the old mode's match into the new one: up
  to +22 dB for a second on a quiet track, found because the new CLIP light flashed.)
- **BITS** steps are a share of the signal's own peak (held 0.1 s, in 1.5 dB steps), so a quiet track crunches like a
  loud one instead of going silent.
- Mode changes crossfade over 10 ms; knob moves are smoothed over 20 ms.
- The window reads two private properties ~30 times a second (the output's loudness; the waveform, peak and CLIP
  count), and only redraws while there is sound, the CLIP light is fading, or a knob moves; while sound plays only the
  picture and the waveform are redrawn. The picture is worked out at 1 pixel a point. Measured side by side in
  separate processes: 3.3 ms a live frame (v1: 1.7 ms).
- **BIAS** shifts the curve and takes its offset back out (f(u+b) - f(b)); **CLEAN LOWS** is a 4th-order
  Linkwitz-Riley split, the lows taken from the delayed clean copy; **HIGH CUT** a 2nd-order Butterworth low-pass.
  Each is exactly out of the path at 0.

## Measured (2026-11-20). Nobody has listened to it yet

- `./fdtest test`: **70 ok, 0 failed** (v2), each with a control that fails. New in v2: CRUSH holds and crunches;
  BIAS makes a 2nd harmonic at -12.7 dB (control without: -157.5 dB); CLEAN LOWS keeps a 50 Hz note at full drive clean
  (3rd harmonic -96.9 dB, control -9.6 dB); HIGH CUT takes 8 kHz down 30.8 dB; the CLIP count and the waveform feed are
  exact; the first 10 ms after a fresh start are within 2 dB of the settled sound (control +5.5 dB); switching between
  any two STARTING POINTS at -36 or -8 dBFS never passes the input's peak + 3 dB by more than 2 dB (worst +1.2 dB;
  control +7.3 dB). From v1 (44 checks), each with a control that fails. Latency 39; CLEAN alone is bit exact; SOFT/TAPE
  at DRIVE 0 null against CLEAN to -52.9 dB (control off by one sample: -5.7 dB); TONE flat at 50 %, tilts -11.5 /
  +11.1 dB; mode switching gives no click.
- **Aliasing** (`./fdtest alias`, a 3371 Hz tone at -6 dBFS, dB below its harmonics): every WARM/HARD row -57 dB or
  better; without oversampling the same rows read -13 to -32 dB.

  | mode | 50 % | 100 % | no oversampling at 100 % |
  |---|---|---|---|
  | SOFT | -87.4 | -85.5 | -14.6 |
  | TUBE | -73.0 | -78.5 | -14.6 |
  | TAPE | -87.4 | -75.9 | -15.2 |
  | CLIP | -86.6 | -80.0 | -14.0 |
  | FUZZ | -74.0 | -63.6 | -13.0 |
  | FLIP | -71.8 | -57.4 | -15.4 |
  | GLUE | -87.4 | -87.4 | -30.2 |
  | DIODE | -76.8 | -76.5 | -15.0 |
  | FOLD | -87.4 | -87.5 | -12.2 |

- **AUTO LEVEL**: noise at -36, -18 and -6 dBFS stays within 0.2 dB at every mode and drive (control, the table alone:
  off by 17.5 dB). His guitar take (-35.8 dBFS RMS) through all 36 renders (12 modes x 3 drives): -35.5 to -36.0 dBFS.
- **Cost** (`./fdtest-fast cost`, stereo): 1.3 % to 2.6 % of one core.
- **The built plugin** (`tools/hosttest`, loads the bundle in-process the way a host does): **47 ok, 0 failed**:
  10 parameters and 12 mode names, 12 factory presets (picking one sets every control), latency, CLEAN-only = input 39
  samples late, the waveform property exact, every mode at full drive finite and not silent, the CLIP count (a loud
  +12 dB CLIP counts 47 blocks, a quiet default 0), mono-in/stereo-out, save and restore of all 10, the window opens at
  780x830, every pad / knob / switch / preset arrow works by mouse, and clicks on the pictures, the waveform and empty
  panel change nothing (control). Photographs: `renders/window2/`.
- **Installed** 2026-11-20 14:15 in an FL close (auval passes; FL's Effects/Frost entry unchanged). Old projects keep
  their 7 knobs; BIAS, CLEAN LOWS and HIGH CUT should load at 0 (off), so they sound the same (not tested with a
  saved v1 project). Not yet opened on a track in
  FL, and nobody has listened.
- **Closing a song with the window open** (`tools/close_check`, copied from Frost Trap's 2026-11-20): a host that keeps
  the window but frees the plugin used to leave the window's timer calling the freed plugin (Frost Trap's window crashed
  FL that way switching songs). Now the plugin keeps a list of live instances, the window asks it before every read or
  write and stops its timer when its plugin goes, and the binary stays loaded. New build **4 ok, 0 failed**; the
  installed v2 fails exactly that case (control). **Installed** 2026-11-20 14:26 (auval passes, close_check 4/4 on the installed copy).
- **FL in macOS full screen** (`au/host_window.h`, copied from Frost Trap 2026-11-20): FL could put the plugin window and its
  frame (the bar with the ✕) on another desktop, leaving the picture floating with no ✕. 0.25 s after the window opens it
  marks both windows as belonging with FL and brings them to FL's desktop, and logs to ~/Library/Logs/Frost Plugins/windows.log
  (off switch: `defaults write com.frostmilano.plugins keepWindowsWithFL -bool NO`). Built, hosttest 47/47, close_check 4/4;
  the full-screen branch was proven in Frost Trap, not here. **Not installed yet**: needs one FL close.

## Build and check

```bash
cd ~/RiderProjects/FrostDistortion
clang++ -std=c++17 -O2 -arch arm64 -ffp-contract=off tools/fdtest.cpp -o fdtest && ./fdtest test
NOINSTALL=1 au/build.sh
clang++ -std=c++17 -O2 -fobjc-arc -arch arm64 -x objective-c++ tools/hosttest.mm -framework Cocoa -framework AudioToolbox -framework AudioUnit -framework QuartzCore -o tools/hosttest && ./tools/hosttest au/build/FrostDistortion.component renders/window2
./fdtest render <in.wav> renders/audio      # every mode at drive 25/60/100, float WAVs
au/build.sh                                 # installs; refuses while FL Studio runs
auval -v aufx FDst FrML
clang++ -std=c++17 -fobjc-arc -arch arm64 tools/close_check.mm -framework AudioToolbox -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/close_check && tools/close_check au/build/FrostDistortion.component
```

`./fdtest calibrate > src/frost_distortion_comp.h` rewrites the AUTO LEVEL table after a change to a curve.

## Files

- `src/frost_distortion.hpp`, `src/frost_distortion_comp.h`: the engine.
- `au/DistortionAU.cpp` (the plugin), `au/DistortionView.mm` (its window), `au/DistScene.h` (the window's drawing),
  `au/fd_params.h` (the controls, in saved order: new ones only ever go at the end), `au/Info.plist`, `au/build.sh`,
  `au/health.hpp` (a health log: `~/Library/Logs/FrostPedals/FrostDistortion.log`), `au/Resources/` (the 3 clay
  stages as JPEG).
- `art/`: the 3 clay stages full size. `renders/concept/`: the Meshy originals and the concept states.
  `renders/window/`: the v1 window. `renders/window2/`: the v2 window (waveform, CLIP light, presets). `attic/`: v1
  engine, host test and README. `renders/audio/`: the guitar take through every mode.
- On the Frost suite's kit since 2026-11-22 (`~/RiderProjects/FrostSuite/SUITE.md`): `au/build.sh` builds against
  `FrostSuite/third_party/AudioUnitSDK` (the old own copy is in `attic/AudioUnitSDK-own-copy`); `au/health.hpp` and
  `au/host_window.h` are one-line forwarders to `FrostSuite/kit/`; the is-the-plugin-alive guard is `frost::live`
  (`kit/live_au.hpp`); the tools register the bundle, click and photograph through `kit/host_check.h`.
  Round 2 (2026-11-22, every move bit-identical through `tools/au_render_dump`, 8,064,000 samples): CLEAN LOWS and
  HIGH CUT run on the kit's float twin `frost::BiquadF` held under 0.45 fs (`kit/biquad.hpp`); `au/DistortionAU.cpp`
  takes its parameter info, channel table, stereo pointers and factory presets from `kit/au_effect.hpp`;
  `au/DistortionView.mm` its window clock, keep-with-FL and live-view list from `kit/live_view.h`; `tools/close_check`
  is the kit's `closeCheckMain` (`--at-once` adds a 5th line); `tools/hosttest` and `tools/au_render_dump` use the kit's
  `check`, `Src`/`feed` and `floatFormat`. The replaced copies are in `attic/` (`*-2026-11-22.*`, and the round-1
  `biquad_kit_compare`, which only builds against the old engine).
  `tools/au_render_dump` renders 84 settings through a built bundle to raw float32 and compares two builds sample for sample.
