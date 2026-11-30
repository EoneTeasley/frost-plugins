# Frost Booth FX

The DJ booth's three effects (ClaudeVoice/booth: deck.js THE PLUGINS, plugins.js PLUGS) as Audio Units for FL Studio,
built 2026-11-20 on his ask "would the plugins we put into the dj booth (reverb, chorus, echo) be able to be brought
in as plugins". One bundle, `FrostBoothFX.component`, three plugins (FrML / FBRv, FBCh, FBEc). FL names them
Booth Reverb, Booth Chorus, Booth Echo (vendor Frost), and they're under Effects › Frost in FL's plugin database.

- `src/webaudio.hpp`: the Web Audio pieces rebuilt sample for sample (Chromium biquad, DelayNode, panner, shaper),
  plus the browser's loop timing (`Quantum`).
- `src/conv.hpp`: zero-latency partitioned convolver (first 256 taps direct, the rest by FFT).
- `src/boothfx.hpp`: Reverb / Chorus / Echo engines, knobs in the booth's own 0..1. Rooms are seeded noise; the booth
  used Math.random.
- `au/`: `BoothAU.cpp` (the plugin), `BoothView.mm` (the window, drawn like the booth's), `fx_params.h` (the knob
  table, words and presets copied from plugins.js), `build.sh`. `NOINSTALL=1` builds without installing; it refuses to
  install while FL (`OsxFL`) runs.

## Checks
- `build/fxtest convcheck`: the convolver against a plain sum, in uneven slices. Control: an off-by-one in the history
  ring makes it FAIL.
- `build/fxtest > build/ours.json`, then `tools/webaudio-twin.js` in a browser page (OfflineAudioContext, silent)
  → `browser.json`, then `node tools/compare.mjs build/ours.json build/browser.json`. All 11 settings agree within 1.4%
  per sample (2026-11-20).
- `build/au_check <bundle> <dir>`: the BUILT bundle as a host opens it. It writes `au.json` (grade it against
  `browser.json`), takes window PNGs, and clicks the knobs, switches and preset arrows.
- `build/room_swap <bundle>`: turning DECAY rebuilds the room live, and reports the biggest room's cost
  (5.7% of a core at 208-sample buffers).
- `build/room_shots <bundle> <dir>`: Frost Reverb's igloo room photographed from the built bundle: the window at its
  default, each knob at LOW and HIGH (`SHEET-knobs.png` lays them side by side), the presets, and the room while sound
  plays (live rings). Build: `clang++ -std=c++17 -fobjc-arc tools/room_shots.mm -framework Cocoa -framework AudioToolbox -framework AudioUnit -o build/room_shots`.
- Sanitizer build: `OUT=../build/asan/FrostBoothFX.component EXTRA="-fsanitize=address -g" NOINSTALL=1 au/build.sh`
  (control: `-DBOOTH_PLANT` plants an overflow that ASan reports).

## Why the echo has a strange delay in it
Chrome works audio out in 128-sample blocks. When it meets a node again inside a loop, it hands back that node's LAST
block. So in the booth, the left limiter's output reaches every delay one block late, and so does the right limiter's
output on its way into the right delay. Only the right side crossing back to the left delay (inverted stereo, ping pong)
arrives on time. Without this, the hot echo came out 19 dB off the booth.

## Onto the Frost suite's kit (2026-11-22)

Builds against `../../FrostSuite/third_party/AudioUnitSDK`; `au/health.hpp` only forwards to `FrostSuite/kit/health.hpp`;
`tools/au_check` and `tools/room_swap` use `frost::hostcheck` (shot, registerBundle). The built plugin binary came out
byte-identical. `src/webaudio.hpp`'s Biquad stays: `tools/biquad_kit_diff.cpp` shows the kit's RBJ Biquad is a different
sound here (the 0.49 x rate clamp at 44.1 kHz, and direct form I vs transposed II while the cutoff glides).

## Frost Reverb's igloo room (2026-11-24)

The reverb window has a live room on its left (`BoothView.mm` `drawRoom:`), like Fruity Reeverb 2's but an igloo cut
open: the far wall's ice blocks, a speaker and a listener in headphones, an entrance tunnel with a dark door. Every
knob changes it: ROOM SIZE grows the igloo (BOOTH, ROOM, HALL, CATHEDRAL), DECAY adds rings, WET makes them bright
and thick, PRE-DELAY opens a gap at the speaker, DIFFUSION turns sparkly dashes into smooth rings, HIGH DAMP makes the
far rings fade fast and blur, EARLY draws bounce lines off the dome, SEP stretches it wide, LOW CUT clears the fog on
the floor, HIGH CUT takes the glints off, DRY is the speaker's straight arrow to the listener. When sound comes in,
rings travel and bounce between the walls (the AU's `kBoothProperty_InPeak`, 64001: the loudest input sample since the
window last asked, read-and-clear). The window's view classes are `_2` (window changed); it links QuartzCore for the
kit's `live_view.h` clock. The pre-room files are in `attic/before-room-look-2026-11-24/`.
