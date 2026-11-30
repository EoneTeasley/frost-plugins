# Frost EQ

An Audio Unit effect (aufx FrEQ FrML, "Frost: Frost EQ", in FL Studio's Frost category) for shaping sound: up to 24
bands, a live picture of the sound behind the curve, and a solo that lets you hear exactly what one band touches.
Its sound engine is one header file (`src/frost_eq.hpp`, no Audio Unit code in it) so the main Frost synth can
include it whole.

## His design answers (2026-11-20, asked before any code)

Two rounds of questions, with two concept pictures of the window (`concept/concept-a-dark.png`,
`concept/concept-b-pedal.png`, made by `concept/make-concepts.mjs`).

| Question | His answer |
|---|---|
| What is it mostly for? | All four: **808 + kick space, vocals, master / whole mix, guitar + bass**, and in his words: *"make sure the solo band feature is the best part"* |
| How many bands? | **Up to 24, add by clicking** (each band any kind: low cut, low shelf, bell, notch, high shelf, high cut; cuts 12 / 24 / 48 dB per octave) |
| Extras in the first version | All four: **live spectrum, low end helper (808 / kick), mid / side, dynamic bands** |
| The window | **Concept A: the dark screen** (Frost Chip's dark-and-cream colours, big curve, the chosen band's settings in a strip at the bottom) |
| What solo does | All four: **hold + sweep to hunt** (hold a band's marker and hear only the slice it touches; drag and the slice moves with you; hold on empty graph for a searchlight; level matched so it never jumps loud), **solo buttons that stay on** (several at once), **hear what a cut removes**, **solo shows on the curve** (the rest dims, the slice is lit and outlined, its range in Hz) |
| How the low end helper hears the 808 and the kick | **Frost EQs see each other**: one on the 808 track, one on the kick track; each can show the other's sound behind its curve, marks where they fight, and one click carves room. No FL routing |
| Sound options | All four: **auto level match, analog colour knob, clean master mode (linear phase), starting points** |
| Name | **Frost EQ** |

What that means in the build:

- Colour-blind rule: a band's KIND is told by the marker's SHAPE (circle = bell, square = shelf, wedge = cut,
  diamond = notch) and its number, never by hue; the chosen band is a filled cream marker, the rest are outlines.
  Soloed / dynamic / off are told by lightness and a mark (a ring, a dotted outline), never by colour.
- Clean master mode (linear phase): every band that is not dynamic is folded into one long filter with no phase
  shift; it costs a delay the plugin reports to FL so FL lines the track up. Dynamic bands stay in normal mode in
  series after it. Normal mode has zero delay.
- Auto level match is worked out from the curve (the loudness change it makes on pink noise), not by listening, so
  it never pumps and a saved project sounds the same every time.

## Files

- `src/frost_eq.hpp`  the engine: bands, solo / searchlight / what-a-cut-removes, dynamics, mid / side, clean master
  mode, auto level, colour, the shared spectrum board the instances use to see each other. No AU SDK.
- `src/eq_params.h`   the controls (one table) and the starting points
- `tools/eqtool.cpp`  `./eqtool test` offline checks with controls; `./eqtool render ...` offline renders
- `au/`               the Audio Unit, its drawn window and `build.sh`

Rules: new controls go at the END of the table (saved FL projects keep their values). Never reinstall while FL has
the plugin loaded. After the first install FL needs Options > Manage plugins > Find installed plugins before it
lists it, then its Installed .fst is copied into the Frost category. Nobody has listened to it: every sound check
is an offline render measured by numbers.

## How to use the window (`au/EqView.mm`)

- **Double-click** the graph to add a band where you click (below 35 Hz a low cut, above 15 kHz a high cut, else a bell).
- **Press and hold a number**: you hear only the slice that band touches, the rest of the graph goes dark and the
  banner says the range in Hz. Drag while holding and the slice follows. Hold **Cmd** to drag without hearing.
- **Press empty graph**: the searchlight (hear a slice anywhere; scroll for its width).
- **Scroll** over a band = its width; **Option-click** = delete; **double-click a number** = off / on; **right-click** = menu.
- The strip: the six kinds (a drawn shape and the word), slope 12 / 24 / 48, STEREO / MID / SIDE, ON, SOLO (stays on),
  DYNAMIC; knobs FREQ, GAIN, WIDTH, THRESHOLD, RANGE. Double-click a knob = its default.
- WHOLE PLUGIN: OUTPUT, COLOUR, AUTO LEVEL, CLEAN MASTER, HOLD TO HEAR, and SOLO PLAYS: THE SLICE / WHAT IT CHANGES.
- 808 / KICK HELPER: set THIS TRACK IS (808, KICK, ...), then COMPARE WITH ▶ picks another Frost EQ that is playing;
  its sound shows dashed behind the curve, the place they fight is hatched and bracketed, CARVE ROOM adds a cut there.
- STARTING POINTS ◀ ▶ then LOAD (FLAT, 808 CLEAR-OUT, KICK KNOCK, VOCAL CLEAN, VOCAL AIR, MASTER POLISH, GUITAR, BASS).
  They set the bands only; OUTPUT and COLOUR stay where you left them.

## Checks (2026-11-20)

- `./eqtool test` (engine, offline, each with a control that must fail): **138 passed, 0 failed** (`renders/test.log`).
  Measured frequency response matches every band's settings; moving any knob makes no zipper noise (all ≤ −106 dB);
  colour's 2x oversampling keeps aliasing down (its 18 kHz tone comes out −0.00 dB); clean master mode matches the
  normal curve except 20–40 Hz under a 30 Hz cut (0.43 dB off: the filter's length). CPU with 24 bands, half dynamic,
  mid/side, colour and a held solo: ~186 µs per 512 samples (1.7% of one core).
- `./au_check au/build/FrostEQ.component renders/window/eq` (the BUILT plugin opened in-process like a host, nothing
  installed, nothing played aloud): **45 passed, 0 failed** (`renders/au_check.log`). Lifecycle at 44.1 / 48 / 96 kHz,
  mono and stereo; every starting point through the plugin = the offline engine sample for sample (difference 0);
  the delay it reports is the delay measured (none; 8704 samples = 181 ms in CLEAN MASTER at 48 kHz; 31 with COLOUR);
  real mouse events on the window: add, drag, kinds, switches, knobs, hold-to-hear, searchlight, delete, LOAD, and
  two Frost EQs (a kick and an 808) seeing each other, finding the fight at 45–63 Hz and carving a −4.5 dB cut at 52 Hz.
  Window photographs: `renders/window/eq-*.png` (2x).
- Build: `cd au && NOINSTALL=1 ./build.sh` builds; `./build.sh` installs and refuses while FL runs.
- Nobody has listened to it.
- `au_check` is built with `clang++ -std=c++17 -O2 -arch arm64 -fobjc-arc tools/au_check.mm -framework Cocoa
  -framework AudioToolbox -framework AudioUnit -framework Accelerate -o au_check`.
- **Installed 2026-11-20 12:54** with FL closed (`~/Library/Audio/Plug-Ins/Components/FrostEQ.component`);
  `auval -v aufx FrEQ FrML` passes (`renders/auval.log`); FL's Plugin Manager scan listed it 13:03 and its own
  `Installed/Effects/AudioUnit/Frost EQ.fst` is copied into `Plugin database/Effects/Frost/`.

## The new look (2026-11-20 afternoon, from his three screenshots of a vocal EQ)

His answers: ready bands + add more; each band has a colour AND a number AND a shape (circle bell, rounded square
shelf, diamond notch, ring with a cut mark; A for the air shelf) so colour is never the only clue; a header row plus
the FROST drawer for the extras; and four new parts: in/out meters with trims, the voice range on an octave ruler,
TRACK (a band follows the singer's note), and an external side chain.

- Header: FROST MILANO, FROST EQ, undo / redo, the FROST drawer, power (true bypass; OFF is written beside it).
- Second row: Input Type (Bass … Soprano, or LEARN: sing 4 s and it shades your own range), starting points ‹ ›
  (an asterisk when changed), Spectrum Off / Pre / Post / Both.
- Graph 16 Hz–25 kHz, an octave ruler over it (middle C starts octave 3), lines every 6 dB, the voice range shaded,
  switched-off low/high cuts drawn as thin grey lines. Band buttons in a fixed order: notch, low cut, 1…, high cut, Air, +.
- Strip for the chosen band: Frequency (shows the live note while TRACK is on), TRACK + OCT DOWN / THE NOTE / OCT UP,
  Q, 6 shapes + 12/24/48 dB, Gain, Threshold with IN/CUT meters, Range (0 = still), Attack 10 ms / Release 100 ms,
  Side Chain Internal / External ("NOTHING PLUGGED IN YET" until FL routes a track into it), On, Solo.
- Meters: IN and OUT with a clip box each and a trim fader (±24 dB); Dry / Wet knob (the dry is delayed to match).
- New parameters were APPENDED (old projects load unchanged). A second input bus "Sidechain" (1–2 channels).

What still differs from his picture, on purpose: 6 shapes instead of 3 (this EQ has 6 kinds), bigger band markers
with heavier rings (read at a glance), a band tag on the strip, the FROST drawer instead of a gear menu, our name.

Checks after the look: `./eqtool test` **160 passed, 0 failed** (trim, dry/wet, power, meters, track ×1/×2 with a
control, a sliding note, noise stays put, external side chain + internal control + nothing plugged in, attack/release);
`./au_check` **75 passed, 0 failed** (side chain through the plugin −9.00 dB vs control 0.00; learn on noise says NO
NOTE, on a sliding 196–330 Hz voice shades 185–350 Hz; every new control clicked with real mouse events).
Pictures: renders/window/eq-1 … eq-12 (eq-12 is set up like his screenshot, renders/compare/his-picture-2.png).
**Installed 2026-11-20 14:15** while FL was closed (auval passes). FL's plugin scan was not re-run (same AU id).
Nobody has listened to it, and the side chain has not been routed inside FL yet.

## Crash fix: FL frees the plugin but keeps its window (2026-11-20 14:20)

Found by the Frost Trap session (FL crashed with EBusError switching songs with a Frost Trap window open). Frost EQ
had the same bug: the window's 30-per-second timer kept reading the plugin after FL freed it. Now every plugin is on a
list of the living (`au/eq_link.h`, behind a recursive lock the window holds through each tick, draw and click); the
plugin's destructor leaves the list FIRST; the window then stops its timer and listener, forgets the plugin and draws
"THIS FROST EQ WAS CLOSED". The bundle pins its own code (dlopen RTLD_NOLOAD | RTLD_NODELETE) so an open window's
code is never unloaded.
Proof: `MallocScribble=1 ./close_check au/build/FrostEQ.component renders/window/eq-13-plugin-closed.png`
(`tools/close_check.mm`): the new build survives and passes 3 of 3; the control (the build installed at 14:15,
without the fix) segfaults every run in `-[FrostEQView_1 tick]` reading freed memory (0x5555...). au_check still 75/75.
**Installed 2026-11-20 14:26** by the watcher the moment FL closed (installed copy = this build; auval passes).

## Full-screen fix: the window and FL's ✕ bar stay on FL's desktop (2026-11-20 14:51)

From the Frost Trap session: with FL in macOS full screen, FL's frame (the bar with the ✕) could land on another
desktop, leaving the picture floating with no ✕. `au/host_window.h` is copied from FrostTrap/au; 0.25 s after the
window is added (`viewDidMoveToWindow`) it marks both windows FullScreenAuxiliary | MoveToActiveSpace and brings them
to FL's desktop, logging to ~/Library/Logs/Frost Plugins/windows.log. Off switch:
`defaults write com.frostmilano.plugins keepWindowsWithFL -bool NO`. Checked here: it is called and logs, and leaves
windows alone when FL is not full screen (au_check 75/75, close_check survives). Not checked by me in FL full screen.
**Installed 2026-11-20 15:10** (full-screen fix) by the watcher when FL closed; auval passes.

## OLD TELEPHONE and RADIO starting points (2026-11-23)

His ask: "give frost room and frost eq the radio and ... old telephone" effects, named after FL Studio's own
Fruity Parametric EQ 2 presets "Old Telephone" and "Radio". Starting points 9 and 10 (appended, so saved preset
numbers keep their meaning), copied band for band from FL's `.fst` files by `tools/fl-peq2-decode.mjs`:

- OLD TELEPHONE: low shelf 540 Hz -18 dB; bells 107 Hz -18, 221 Hz -18, 16.3 kHz -18, 2245 Hz +8.8; high shelf 6858 Hz -18.
- RADIO: low shelf 319 Hz -17.7 dB; bells 144 Hz -0.1, 452 Hz -3.5, 1225 Hz 0, 1988 Hz +7, 2497 Hz -5.3; high shelf 4277 Hz -18.

The gains, shapes and frequencies are FL's. The control for the reading: FL's Default.fst decodes to 0 dB bands at
63, 136, 294, 632, 1363, 2936, 6324 Hz (low shelf, 5 peaking, high shelf). NOT measured against FL: the frequency
scale (taken as log 20 Hz - 20 kHz, the range FL's graph draws) and the bandwidth (FL publishes no scale; its default
width is taken as Q 1, the shelves as Q 0.71). `startNamed()` finds a starting point by name; Frost Room uses it.
Checks: `./eqtool test` 160 passed; `./au_check` 0 failed (78 ok lines: both load from the window's arrows, the host
is offered 10 starting points, each through the plugin = the offline engine), photos `renders/window/eq-8b-old-telephone.png`
and `eq-8c-radio.png`. Installed 2026-11-23 17:47 when FL closed (auval succeeded); nobody has listened.
