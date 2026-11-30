# Frost Chip

An Audio Unit instrument (aumu FrCh FrML, "Frost Chip" from "Frost" in FL Studio) that makes old game console
sounds: pulse (4 widths), the 32-step triangle, saw and shift-register noise, with the tricks old game sounds are
built from (16-step volume, slides, sweeps, vibrato, fast arpeggios). 133 factory sounds on three pages of the window: ADVENTURE (18 instruments, 30 effects), CASTLE MUSIC (50 instruments:
leads, keys and chords, bass and drums), CASTLE SOUNDS (29 effects), plus six song layers on every page.

- `src/chip_params.h`  the controls, the arpeggio patterns and the factory sounds (one table for everything)
- `src/chip.hpp`       the sound engine (no aliasing: each wave's exact average per slice at 8x, then filtered down)
- `au/ChipAU.cpp`      the Audio Unit; `au/ChipView.mm` its drawn window; `au/build.sh` builds and installs
- `tools/chiptool.cpp` `./chiptool test` (engine checks with controls), `reel <out.wav> [from to]`, `one <name> <out.wav>`, `reels <out.wav> <group>...` (stereo; slow pads as held chords; prints each sound's peak)
- `au/ChipScene.hpp`   the picture across the top of the window: the live sound drawn as land (each moment of sound is a row of
  ground, newest at your feet, rolling away to the horizon), as a 360 x 64 pixel picture shown 3x, in three scenes:
  MEADOW, FIRESIDE, OLD MAP (the Scene control, kept when a sound is loaded). The plugin hands the window its newest
  output through a private property (kChipProperty_Scope); the window adds a row 12 times a second.
- `tools/scene_preview.cpp` the scenes alone from engine sound; `tools/scene_movie.mm` films the built plugin's window at
  real speed with its own sound: `./scene_movie au/build/FrostChip.component out.mp4 stills-prefix`
- `tools/au_check.mm`  `./au_check au/build/FrostChip.component renders/window` opens the BUILT plugin in-process:
  lifecycle, plugin output = offline engine, window photographs and real clicks on its controls

Build the tools:

    clang++ -std=c++17 -O2 -arch arm64 tools/chiptool.cpp -o chiptool
    clang++ -std=c++17 -O1 -g -fobjc-arc -arch arm64 -x objective-c++ tools/au_check.mm -framework Cocoa -framework AudioToolbox -framework AudioUnit -framework CoreAudio -o au_check

- `tools/au_state.mm`  a factory sound's saved state as a host stores it (binary plist), and `--verify` loads one back
- `fl/add_layers.py`  adds the six layer channels to a project he is already working on (muted starter clips on free rows, free
  mixer tracks) and proves it: `--verify <his save> <out>` takes them back out and what is left must be his save
- `fl/make_layers_project.py`  builds the FL project "Frost Chip Layers": six Frost Chip channels (Drum Kit, Bass, Melody,
  Harmony, Echo, Chords) from FL's own save of one, each opening on its layer sound, with an original starter loop;
  `./chiptool song <score.txt> <prefix>` renders the same notes offline, one WAV a layer and the mix

Song layers (in the window's SONG LAYERS row): MELODY, HARMONY, ECHO, CHORDS, BASS, DRUM KIT. DRUM KIT (the Drum kit
control) makes each key its own drum, any octave, like a standard drum map (kChipKit). CHORDS uses the arp pattern
HELD KEYS: one voice runs round whichever keys are down, the way a chip played a chord.
 The kit also has a TUNED HAT strip: keys 60 to 84 are all the closed hat
a semitone apart (84 = the normal hat), so a roll stepped along them slides in pitch; `fl/slide_rolls.py` does that to every
roll of a pattern in his project and `fl/add_pattern.py` adds a pattern with clips to one of his arrangements.
 The arp can take its speed from the host tempo ("Arp match BPM": a note
length instead of notes a second; steps land on the exact sample).

Rules: new controls go at the END of the enum (saved FL projects keep their values). Bump the `_1` suffix of the
window classes when the window changes. Never reinstall while FL has the plugin loaded. After the first install FL
needs a restart and Options > Manage plugins > Find installed plugins before it lists the synth.
No factory sound copies a melody from a real game; keep it that way.

## JUNGLE page and MAGIC (2026-11-20)
His asks: "it doesnt feel magical enough can you add a pads and other stuff that would be in games", then "add a crash
bandicoot like section". In that spirit only; no game's tune, sound or name is copied.
- Two controls appended (53 params): SHIMMER (kcShimmer: an 8-path hall, RT60 about 4 s, whose tail climbs an octave
  through a 50 ms two-head shifter in its feedback; only 190 Hz..2.7 kHz climbs, so nothing low feeds itself) and
  SPREAD (kcSpread: a slow 4-tap stereo chorus). Both are part of the sound (saved in factory sounds), both skip
  themselves at 0: the 189 older sounds render byte-identical to the build before (575 s compared).
- 40 sounds, groups 13-15 (cgJungleLead, cgJungleKeys, cgJungleLow), page JUNGLE (sixth button; page buttons 68 wide).
- Engine::clear() now starts the song clock over (beatPos = 0), so a reset plugin plays a WAVE LAND travel the same as
  a fresh engine.
- au_check compares the mono render with BOTH ears mixed (it was left only, fine while every sound was centred), and
  names each sound that differs.
- Window classes are _10. The listen file: renders/jungle-page.wav (+ .txt cue list).

## Window safety fixes (2026-11-20, from Frost Trap)
- Crash: FL can free the plugin while keeping its window. `ChipAU` now keeps a list of its live copies (`chipWithLiveAU`), its
  destructor stops the windows (`chipViewsAUGone`, in ChipView.mm), and it pins its own binary. Frost Trap's close test, run
  against Frost Chip: 4 ok on the new build, and the kept-window case fails on the old one.
- Full screen: `au/host_window.h` (copied from FrostTrap) keeps the window and FL's bar with the ✕ on FL's full-screen desktop.
- `./au_check` in this folder was stale and segfaulted on old and new builds alike. Rebuild it with the command above.
- Installed 15:10 with FL closed; auval passes.

## DRUM OUTS: each kit drum on its own output (2026-11-20)
His ask: "make it so the drum kit sends to diff channels so i can manage the sounds all individually".
- The plugin has 13 stereo outputs: MAIN, then KICK RIM SNARE CLAP TIGHT SNARE LOW TOM CLOSED HAT MID TOM PEDAL HAT HIGH TOM
  OPEN HAT CRASH (kChipKit's order). The DRUM OUTS switch (param `kcKitOuts`, last in the table, kept when a sound is
  picked, in the PICTURE column under 3D VIEW) sends each kit drum to its own output instead of MAIN. Off (the default),
  everything is on MAIN exactly as before.
- A split drum comes out dry and centred at the same LEVEL: down to rate and offset filter like the main mix, but none of
  the main mix's GRAB, ECHO, ROOM, SPACE or MAGIC (put those on its FL track).
- Checks: chiptool test 16 (the 12 outputs added up = the old MAIN within 1.5e-8; control: leave the SNARE out and they
  don't add up; each drum on its own output only); au_check (13 named outputs, a snare pulled SNARE-first lands only on
  SNARE, equal to the offline engine; control: switch off, it's on MAIN); render_all of all 229 sounds byte-identical to
  the build before (control: one planted byte is caught); auval lists the 13 buses.
- In FL: plugin wrapper > gear tab > Processing > Connections lists the outputs by name. The box beside each is an OFFSET
  from the channel's own mixer track, not a track number (FL's hint says "Mixer track offset"); "Auto map outputs" puts
  them on the next tracks along, which in his project are other channels' tracks. His Frost Chip.flp: Chip Drum Kit is on
  track 13, its drums on 49-60 (offsets 36-47), each a copy of track 13 (Soundgoodizer, fader, reverb/delay sends, yellow).

## SHAPES and the cloud main screen (2026-11-21)
His ask: "a few simple shapes ... moving all the complicated and extra stuff to sub menus and have the whole plugin main
screen be a 3d cloud that is the shape of the wave above the village".
- Wave 8 is SHAPES: SINE, TRIANGLE, SQUARE and SAW, smooth (not stepped). Three controls go at the end of the table
  (57 params). SHAPE (`kcShape`, 0..300) slides from one shape into the next. BEND (`kcShapeBend`, -100..100) squeezes the
  wave towards its start or its end. SYNC (`kcShapeSync`, 0..100) runs the shape 1 to 8 times in a cycle, windowed so the
  note keeps its pitch. `chipShapeAt` in chip_params.h is the one formula: the engine builds its 1024-point table from it
  (`chipShapeTable` in chip.hpp, rebuilt in worldTick only when a shape control moves), and the cloud draws the same wave.
- The window opens on the cloud (`au/ChipCloud.hpp`): one cycle of whatever wave is playing, built of puffs three deep
  above the village strip. It sways slowly, swells and rains while a note plays, and comes in meadow, fireside and old-map
  looks. On the cloud: drag sideways = SHAPE, drag up/down = BEND, scroll = SYNC, double-click = straight again. Under it
  are four shape buttons (the chosen one is a pale block with a ▶), SHAPE / BEND / SYNC bars, CHIP STEPS and A CLICK
  PLAYS A NOTE. Every other control is behind the two buttons top right: SOUND (the old knobs screen) and 3D HANDS. Each
  has a BACK button. Window classes are now _12 (kChipViewFactoryClass).
- Checks: chiptool test 17. The sine has no 2nd/3rd harmonic (-147 dB); the control triangle has its 3rd at -19 dB. The
  square has odd harmonics only and the saw has its 2nd. The morph lies between its neighbours. Bend and sync add overtones.
  Full sync keeps the pitch. A4 = 440. Aliasing on high notes stays under -60 dB, except a full-sync saw or square on note
  96, which is held to -50 dB (measured -54.7). au_check covers the cloud screen: clicks, drag, scroll, double-click, bars,
  menus and BACK, each with a control. render_all of all 229 factory sounds is byte-identical to the build before (control:
  one planted byte is caught). Pictures: renders/window-v12/, renders/cloud/.
- Backup of the tree before this change: ~/RiderProjects/FrostChip-backup-2026-11-21-before-cloud.
- Installed 15:33 (FL restarted on his say-so); auval passes.

## DRUMS: swap each kit drum's sound (2026-11-23)
His ask: "how do i change the drum kit and its channels" then "Yes, add it" (a picker to swap each drum's sound).
- 12 controls appended (69 params): `kcKitSound`..`kcKitSoundLast`, FL names "Kit kick sound" .. "Kit crash sound", one a drum in
  kChipKit's order. 0 = BUILT-IN (the drum as before), 1.. = `kChipKitSounds` in chip_params.h: 29 factory drum sounds in six
  families (KICKS, SNARES, HATS + CYMBALS, TOMS, HAND DRUMS, CLICKS), each NAMED, so the factory sound owns it (change the
  sound, the drum follows), with the level it sits at in the kit. Only append to that list: a project saves a choice's number.
- `chipKitDrum()` builds a drum's settings, level and pitch; the engine re-reads a drum's choice on each kit note
  (`kitRefresh`), so a swap takes from the next hit. A swapped drum keeps its key, its DRUM OUT, the hat choke, and the TUNED
  HAT strip (C7 = the new hat's own pitch). Per-voice settings come from the factory sound; the whole-sound ones (echo, room,
  shimmer, level) are the channel's, as for every kit drum. The choices are kept when a sound is loaded (chipKeptOnLoad).
- Window: a third door on the cloud screen, DRUMS, and a DRUMS / SOUNDS + KNOBS button beside BACK on both screens (view
  classes _13). Left: the 12 pads (a drawing of each drum, its key, its name, what it plays now); click = pick it and hear it.
  Right: BUILT-IN <drum> and the 29 sounds in family columns; EVERY DRUM BUILT-IN bottom right; KIT and DRUM OUTS switches.
  All words on it are 13 pt; picked = the pale block (ink on the map) with a ▶.
- Checks: chiptool test section 18 (9 checks: names resolve, a swapped kick IS its factory sound sample for sample, the other
  11 drums unchanged, all 348 drum x sound pairs heard and silent after, tuned hat follows, swap mid-song, DRUM OUTS);
  mutation control: with `kitRefresh` cut out, 4 of them go red. au_check (136 ok) clicks the screen, swaps, proves the
  plugin's swapped snare = the offline engine, loading COIN keeps the choice, photos renders/window-v13/ (w-drums-*.png).
  Default kit and render_all of all 229 sounds byte-identical to the build before (control: a swapped kick differs).
- Backup of the tree before: ~/RiderProjects/FrostChip-backup-2026-11-23-before-drum-picker.

## YOUR SOUND: drag any sound in to 8-bitify it (2026-11-23)

Owner: "you should be able to drag a sound into frost chip to 8 bitify it", then "Yes, build it here".

- Drop a WAV, AIFF, MP3, M4A or FLAC (from Finder or FL Studio's browser) anywhere on the window, or press
  YOUR SOUND > LOAD A SOUND.... The first 20 seconds are kept, mixed to mono. The window shows a frame and
  "LET GO: FROST CHIP WILL 8-BITIFY IT" while a sound is held over it; a non-sound file is refused.
- The keys then play it, 8-bitified by `src/bitify.hpp` (the same code `chiptool bitify` uses): C4 as recorded,
  higher keys faster and higher, one shot per key, up to 8 at once, at the chip's own loudness (kYourLevel 0.3).
- Controls appended at the end (73 params): 69 `Your sound` (the keys play it), 70 `Your sound noise` (0-100 %),
  71 `Your sound step rate` (2000-16000 Hz, lower = grittier), 72 `Your sound metal`. None is kept on load, so
  picking a factory sound switches the keys back to the chip.
- Properties: 64004 sets the recording (ChipYourSoundHead + float frames), 64005 reads ChipYourSoundInfo
  (name, length, before/after wave columns for the screen). A worker thread rebuilds the 8-bit sound when a
  control or the rate changes; the audio thread only swaps a pointer.
- Saved with the project: state key `frostchip-your-sound` (head + 16-bit samples).
- Screen: the cloud main screen's first door YOUR SOUND; window classes `_14`.
- Checks: chiptool YOUR SOUND section (length kept across rates, C4 step for step, C5 twice as fast, off = the chip,
  mutations caught), au_check YOUR SOUND section (drag carries files, hover, .txt refused, drop built, C4/C5 =
  offline exactly, saved state returns it, word sweeps at 13 pt+ and off the pillar), render_all 229 factory sounds
  byte-identical.
- Backup before it: ~/RiderProjects/FrostChip-backup-2026-11-23-before-your-sound.
- Installed 2026-11-23 16:27 with FL closed; auval passes (73 params).
- Not tested: a real drag out of FL Studio's browser (only a Finder-style drag was simulated). Nobody has listened.
