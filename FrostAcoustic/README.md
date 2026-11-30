# Frost Acoustic

A FrostSuite instrument (Audio Unit `aumu FAco FrML`, "Frost: Frost Acoustic") that plays his own recordings of the
checkerboard Hagstrom acoustic, with a window that shows the checkerboard guitar in 3D: click a string at a fret to play it,
drag elsewhere to turn the guitar, double-click to face it again. The sounding string turns white, thicker, and shakes.

It is built to hold more than one guitar body. Banjo and resonator come next, each from HIS OWN recordings (his pick,
2026-11-23: "Record yours"), never a placeholder.

## Where things are

| Part | File |
|---|---|
| The bodies (one row each) | `src/bodies.hpp` |
| Sample loader + voice engine (no allocation on the audio thread) | `src/acoustic.hpp` |
| The Audio Unit | `au/AcousticAU.cpp`, `au/ac_params.h`, `au/Info.plist` |
| The window (a web view on a private `frostacoustic://` scheme, through FrostSuite `kit/web_view.h`) | `au/AcousticView.mm`, `web/index.html`, `web/page.js` |
| Engine test (his real files, measured, nothing played aloud) | `tools/actest.cpp` |
| Host test (loads the built plugin, opens its window, clicks strings) | `tools/hosttest.mm` |

NOT kept here, copied into the bundle at build time from FrostMilano `origin/main` (or `SITE_SRC=<a FrostMilano checkout>`):
three.js r185 + GLTFLoader + its two utils, `js/guitar-neck.js` (the one copy of where the strings and painted frets sit,
shared with Woodshed's STRUM view), and `elgin-astra/assets/keepsakes/checkerboard-guitar.glb` (the one checkerboard model).

The recordings are not in the bundle: the plugin reads `~/Music/FL Samples/<body folder>` (override with
`FROST_ACOUSTIC_SAMPLES`). The Hagstrom's folder is `My Acoustic Guitar`.

## Build, test, install

```bash
cd ~/RiderProjects/FrostAcoustic
clang++ -std=c++17 -O2 -arch arm64 tools/actest.cpp -o tools/actest && tools/actest
NOINSTALL=1 au/build.sh
clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit -framework AppKit -framework CoreAudio -framework WebKit -o tools/hosttest
tools/hosttest au/build/FrostAcoustic.component <a folder for its photographs>
au/build.sh            # installs to ~/Library/Audio/Plug-Ins/Components; refuses to REINSTALL while FL runs
auval -v aumu FAco FrML
node ~/RiderProjects/FrostSuite/tools/suite-check.mjs --only FrostAcoustic
```

On 2026-11-23: actest 30/30, hosttest 24/24, auval passed. Nobody has listened to it yet.

After the first install FL has to scan it (Options > Manage plugins > Find installed plugins), then copy
`Plugin database/Installed/Generators/AudioUnit/Frost Acoustic.fst` (and `.nfo`) into `Plugin database/Generators/Frost/`.
Never hand-write an FL database entry.

## Keys (the Hagstrom)

- 36..95: the guitar, standard tuning E2 A2 D3 G3 B3 E4, 20 frets. The nearest recorded note is shifted to the key.
  Three pick layers by velocity (<=48 soft, <=95 medium, harder = hard), falling back to the nearest recorded layer;
  round robin inside each.
- 24..34: one-shots: PALM E/A/D, CHK DOWN/UP, BODY 1-5 (his 18 body hits in the order he played them, five runs; not yet
  named as kick/snare/tap), NOISE.
- 96..102: harmonics E3 A3 B3 E4 E5 B5 E6.

Knobs: Volume (dB), Release (s), Velocity (how much softer a soft key plays), Let ring.

## Adding a body (banjo, resonator)

1. He records it the way he recorded the Hagstrom (one-shots per string/fret, three pick strengths), into its own folder
   under `~/Music/FL Samples` (the `sample-library` skill names it).
2. Add one row to `kBodies` in `src/bodies.hpp`: its id, name, folder, tuning (a banjo's 5th string goes in the tuning
   too), frets, key range, extras, harmonics, and its model file.
3. If it has its own 3D model, land the model in FrostMilano and add it to `au/build.sh`'s copy list; add its painted
   frets beside `CHECKERBOARD_PAINTED_FRETS` in `js/guitar-neck.js` (measure them, `frostAcousticTest.painted()`), and
   to `PAINTED` in `web/page.js`.
4. Append, never reorder, any new parameter (FrostSuite rule).

## The plugin shop's copy (frostmilano.com/shop)

`tools/ship.sh [out.zip]` builds the plugin and packs his recordings INSIDE it, as 256 kbps AAC `.m4a`, at
`Contents/Resources/samples/My Acoustic Guitar/` (folders 1-6 only; never `0 Full takes`): 189 files, about 16 MB zipped,
under the shop host's 25 MiB file limit (owner, 2026-11-23: "make it work in the shop"). The plugin reads those only when
`~/Music/FL Samples` does not have the body (`bundledRoot()` in `src/acoustic.hpp`; `.m4a` is read by `readAny` in
`au/AcousticAU.cpp`, a `.wav` still by the suite's reader). Checked 2026-11-23: the packed copy with an EMPTY library,
hosttest 24/24; the plain build with the same empty library, 13/24 and silent (the control).

## In tune (2026-11-23)

His question after hearing its chords in the plugin shop's tiny FL: "was my guitar out of tune?". Measured: as a whole the
Hagstrom sits 3 cents from A=440, but its recordings sit from 12 cents flat (E4) to 16 sharp (C#4) of the notes they are named
for, so the notes of one chord disagreed by up to 28 cents. His picks: "Tune it in the plugin", then "keep the untuned as a
version".

- `src/acoustic.hpp` `centsOff` measures every pitched recording once, when it is read (`Sample::cents`); the engine plays it
  nudged onto its note while `Engine::inTune` is on. The files are never touched.
- **IN TUNE** is knob 4 (`au/ac_params.h`, appended; on by default) and a switch in the window beside LET RING. Off, every
  recording plays exactly as he recorded it.
- `tools/actest.cpp` "tuning": on, the open strings and recorded notes read within 3 cents of their note (0.2 measured); off
  (the control), up to 16 off and 28 apart.
- The copies before this change: `attic/*.before-tuning-2026-11-23.*`.
- The plugin shop's page runs this same header (FrostMilano `scripts/studio-web/frost-acoustic.cpp`): after a change here,
  `node scripts/studio-web/build.mjs --only frost-acoustic --check` there.

## On the shelf: the resonator (2026-11-23)

Asked to "set up a resonator voice booth" and whether slide would be "super hard ... since it is so random", then, asked its
tuning: "nevermind keep this idea on the shelf i dont have the tuning peg it needs". Nothing was built. When the peg is on:

- Ask its tuning first (open G, open D or standard): the Voice Booth list names every note by string and fret. The list is a
  second set from FrostMilano `elgin-astra/scripts/voice-booth/build-guitar-samples-set.mjs` (the Hagstrom's is the pattern),
  recorded through the Frost Voice Booth plugin, cut into `~/Music/FL Samples/<its folder>`, then one row in `src/bodies.hpp`.
- Slide, as it was put to him (he gave no pick): not hard, because the random part is what recordings are for. Record notes held
  under the slide (plain and with a shake), short slides into a note from below and above, long slides, and the bar's scrapes
  and clunks, taken in turn like the other noises; the new engine code is a glide between notes while a key is held, and a shake.
- Tune it before recording, and let IN TUNE (above) take up what is left.
