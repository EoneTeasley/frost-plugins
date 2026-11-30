# LOOK AT ME (Frost 808, the first piece of the main Frost synth)

An Audio Unit instrument for FL Studio on this Mac: trap 808s plus the common trap / hip hop sounds around them.
Built on Frost Chip (`~/RiderProjects/FrostChip`) as its baseline. Started 2026-11-20.

## The long road (his words)

"i want that to eventually be a full vital like synth thing that has different genres that change what the plugin
looks like and does in order to help you make that genre. it should have common trap/hip hop noises." And: "our main
synth should combine the whole frost suite (chip reverb guitar pedals echo distortion we should make a compressor and
eq as well)."

1. The 808 and the trap sounds (this plugin, now).
2. A full wavetable synth (oscillators, filters, envelopes, LFOs, mod routing).
3. A GENRE switch that changes the window's look and which controls and sounds are in front (TRAP first).
4. The whole Frost suite inside it as its effects (chip, reverb, chorus, delay, pedals, distortion, compressor, EQ).

Every engine is a header-only file with no Audio Unit dependency, so the trap drum plugin and the main synth can
include it.

## His design answers, 2026-11-20 (asked in the chat before any code)

- **How the 808 is made:** "all 3 should be diff variations" -- three ways, a switch on the plugin:
  REAL (sine with a pitch drop, click, long tail, drive), LAYERED (the real 808 plus a mixable top layer: a chip wave,
  a growl or a distorted copy), CHIP (built from Frost Chip's old-console waves: stepped triangle, crunchy drops).
- **Slide:** "different variations" -- a switch: SLIDE WHEN NOTES OVERLAP (one note at a time, a new note started
  before the last ends bends to it, a gap plays a fresh hit), ALWAYS SLIDE (every note bends from the last),
  CHORDS (no slide, several notes at once). A SLIDE TIME knob.
- **808 library:** all four kinds -- long boomy, short punchy, distorted, growl / reese / sub-only.
- **Other sounds:** melody sounds, hits and stabs, air horn / siren / gun cock, risers / falls / tape stop,
  dark pads and choir. All made in code, no samples.
- **Name:** LOOK AT ME ("Look At Me" in FL's Frost group).
- **Window:** first my two drawn mock-ups (night-block speaker, sub land): "nether of those are good both too ai use concepts
  to make somthing new". Then three painted concepts (concept/ai/: car trunk, iced out, bedroom tape; Meshy, his pick of
  tool since ChatGPT was signed out and Codex had no image tool): his pick **TRUNK + ICED OUT**: the window is an open
  candy-painted car trunk at night, the subs in the lid pump with the 808 (frosted, misting), the title an iced-out
  diamond-chain LOOK AT ME, the controls on an iced chrome car-amp face, the sound list a stack of frosted CDs.
  Controls as listed: "Yes, build these".
- **Library size:** about 40 to start, each checked by an offline render.

## Standing rules

- He is colour-blind: no state told apart by hue alone; lightness and shape too.
- Never play sound out loud on his Mac; prove sound with offline renders and numbers; "nobody has listened".
- No preset, look or name copied from a real commercial plugin.
- New controls go at the END of the control list (saved FL projects keep their values).
- Never install while FL Studio is running; a running FL never takes new plugin code.

## What is built (2026-11-20, first stretch: plan steps A-D)

- `src/frost808.hpp` -- the 808 engine (namespace `f808`): 21 controls, 24 sounds (LONG / SHORT / DISTORTED / GROWL-SUB).
- `src/frostsynth.hpp` -- the trap sounds engine (namespace `fsyn`), the seed of the main Frost synth: two waves
  (sine, triangle, saw, square, pulse, supersaw) + noise, B bends A (FM), pitch envelope (FROM / TO, for risers, falls,
  tape stops), filter LOW / BAND / HIGH / VOWEL (the choir), two envelopes, an LFO, drive, echo, stereo width,
  8 voices, 4x oversampled. 44 controls, 22 sounds (MELODY, HITS + STABS, DJ NOISES, RISERS + FALLS, PADS + CHOIR).
- `src/lookatme.hpp` -- both engines behind one control list (id 0 PLAYS, 1-21 the 808, 22-65 the trap sounds; new
  ones only appended) and one sound list (46). The plugin, its window and the checks all use it.
- `au/` -- the Audio Unit: aumu **LkMe** FrML, "Frost: LOOK AT ME", bundle com.frostmilano.lookatme, window classes `_1`.
  `au/build.sh` builds, signs and installs (refuses while FL runs; `NOINSTALL=1` builds only).
- The window (`au/LookAtMeView.mm`): the trunk, v2 below. Chosen = light shape with dark letters plus a bar or marker;
  off = dark shape with an outline; a knob's amount is its pointer and the length of its arc (never colour alone).

## Checks (nothing is played aloud)

    clang++ -std=c++17 -O2 -arch arm64 -Wall tools/lamtool.cpp -o lamtool && ./lamtool test     # 114 checks, each with a control
    ./lamtool reel renders/808-reel.wav ; ./lamtool sreel renders/trap-sounds-reel.wav            # listening reels
    NOINSTALL=1 au/build.sh
    clang++ -std=c++17 -O2 -arch arm64 -fobjc-arc tools/au_check.mm -framework Cocoa -framework AudioToolbox \
      -framework AudioUnit -framework CoreAudio -o tools/au_check
    ./tools/au_check au/build/LookAtMe.component renders/window/lam                                # the built plugin, in-process
    auval -v aumu LkMe FrML                                                                        # once installed

## The LOOK AT ME 808 (measured off the song, 2026-11-20)

His ask: "figure out how to make the look at me bass from the xxx song ... it should be able to do that kind of bass the best."
The song's audio (official upload, for measuring only, in `reference/`, never shipped) was split with Demucs
(`tools/split_stems.py`) and the bass stem measured:

- one note, **F1 (43.7 Hz)**, held about 2 s at a time on a 140 BPM grid; almost all of it under 60 Hz
- it **barely falls while held**: 0.4 dB a second (median of 25 notes), so LENGTH now reaches 100 s
- **harmonics**: 2nd -26 dB, 3rd -30 dB, 4th -41 dB (`tools/harmonics.py`). The 2nd means lopsided drive, which no
  existing DRIVE SHAPE makes, so DRIVE SHAPE gained **WARM** (tanh pushed off centre, offset fitted to these numbers)
- **front**: starts ~9 st high, settles over ~20 ms, swells in over ~70 ms; cut ~15 ms after the key lets go
  (`tools/onset_shape.py`); a kick lands on the hits in the drum stem
- not a fuzzed 808: above the 3rd harmonic nothing of it stands out of the mix

The sound **LOOK AT ME** (top of LONG, the one the plugin opens on) is those numbers; ours measures 2nd -26, 3rd -31,
4th -41 dB and falls 0.9 dB over 2 s (the song's first note: 0.9). `renders/match/song-then-ours.wav` is the song's
bass stem on one note, then ours, KICK BOOM, and LOOK AT ME + KICK. Nobody has listened to it.

## KICK: Frost Trap's kick as an 808

His ask: "the kick from the trap plugin is a good 808 so add that to this one". HOW IT IS MADE gained **KICK**: Frost
Trap's kick (`~/RiderProjects/FrostTrap/src/trap_kit.hpp`) on the key you press: its drop falls in Hz, its click is
noise through a 2.5 kHz high-pass, its drive always fully on. The KICKS shelf holds its four (BOOM, PUNCH, HARD, SUB,
3 dB under the kit's level) and LOOK AT ME + KICK. `tools/kick_match` renders Frost Trap's own kick code beside each:
waveform match 0.991-0.995, level within 0.22 dB (control, REAL: 0.18-0.69).

    clang++ -std=c++17 -O2 -arch arm64 tools/kick_match.cpp -o tools/kick_match && ./tools/kick_match

New 808 sounds go at the END of `kPresets`: Frost Trap saves its 808 sound as a position in that list.

## The window can outlive the plugin (fixed 2026-11-20)

FL can free the plugin while it keeps the window (switching songs). The window's 30-a-second speaker timer kept calling
the freed plugin, the mechanism behind an FL crash Frost Trap found. Now (Frost Trap's fix, the same shape): the plugin
keeps a list of live instances and tells its windows when it goes (`lamWithLiveAU`, `lamViewsAUGone`), pins its own
binary, every window call into it goes through the list, and the timer runs only while the view is in a window.

    clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/close_check.mm -framework AudioToolbox -framework AudioUnit \
      -framework AppKit -framework CoreAudio -o tools/close_check && ./tools/close_check au/build/LookAtMe.component

4 ok on the fixed build; the build before the fix FAILS "keeps the window but disposes the plugin: the timer stops".

## The window: TRUNK + ICED OUT, v2 (2026-11-23)

His pick is concept/ai/trunk-iced.png. v1 (2026-11-20, kept in attic/trunk-v1/ with its photo) was a flat front-on red
box under a night sky with coloured lights, the controls as rows of bars on a big dark panel; his word on it: "it looks
nothing like its concepts". v2 is built to the concept part for part, in Blender 5.3 from primitives (no downloaded
models, no copied looks):

    /Applications/Blender.app/Contents/MacOS/Blender -b -P art/trunk/build_trunk.py -- art/trunk/preview --preview   # ~12 s, half size: for laying out
    /Applications/Blender.app/Contents/MacOS/Blender -b -P art/trunk/build_trunk.py -- art/trunk/out 128             # ~4 min, Metal
    tools/trunk/make_art.sh        # trunk.jpg, cone-*.jpg, knob.png into au/art (build.sh copies them) + au/TrunkLayout.h

| the concept | v2 |
|---|---|
| the whole rear of a candy-red car, seen from behind and above, on dark grey, smoke rising behind | the same: perspective camera, quarter panels, caged tail lights, iced bumper, no ground, two smoke wisps |
| lid up, iced lip with icicles, small lamps on its corners | the same, plus stamped bays and a rib |
| two subs, thick glittering iced rims, dark cones, glitter caps | the same; the cones pump (six pictures, 0 .. 8 cm out), the rims glow with the sound |
| a chain from each sub down to one pendant: a V | the same |
| LOOK AT ME in glittering ice letters with icicles, in the trunk opening | the same |
| a stack of frosted CDs left in the trunk | five thick frosted discs on an iced CD changer (lifted so the trunk's lip hides none of them); each wears a sticker, one per shelf; click = open it |
| an iced chrome car amp, dark grooved face, glitter knobs, cyan lettering | the same; page buttons across its top, a little screen with the open CD's sounds (click = load + hear; HEAR in its corner), two rows of knobs (knob.png drawn per control, cyan arc + pointer), a choice is a readout with arrows |
| (nothing) | PLAYS on the licence plate: 808s / TRAP SOUNDS; how to work it in small words on the grey floor |

- Knobs: drag up / down (160 points = the whole turn, shift = slow), wheel turns, double-click = back to its start.
- The amp's pages (every control on exactly one, au_check proves it): 808 = 808, SLIDE + DIRT, LAYER + GROWL;
  TRAP SOUNDS = WAVES, MIX + PITCH, VOLUME, FILTER, WOBBLE + REED, DRIVE + ECHO.
- The window is 1344 x 800 points, the picture 2x. In silence nothing redraws (au_check proves it, and that a hit does).
- Pictures of the window: renders/window/lam-808s.png and lam-trap-sounds.png (au_check takes them).

## DEAD CENTER BASS: the bass pad from Left 4 Dead 2's Dead Center menu theme (2026-11-20)

His ask: "make me a bass in the LOOK AT ME plugin that is like a bass pad that the dead center theme has". Measured off the
theme's bass stem in his sample library (`~/Music/FL Samples/L4D2 Dead Center Theme/2 Stems/05 Bass (bass stem).wav`, his
own copy; nothing of it ships here):

| | the theme (bass stem) | DEAD CENTER BASS |
|---|---|---|
| note | an A1 (55 Hz) drone held ~40 s (B1 before and after it) | any key; A1 measured |
| harmonics re the root | 2nd -27, 3rd -40, 4th -45, 6th -42 dB | 2nd -32, 3rd -52, 4th -38, 6th -41 (mean error ~7 dB, all faint) |
| swell, dB under full at 1 / 5 / 8 s | -7.1 / -3.9 / -1.7 | -6.6 / -2.9 / -0.8 |
| width: right side behind the left | 64 deg (L/R corr 0.47) | 63 deg (0.45) |
| breathing | 6% at 0.40 Hz | 6% at 0.40 Hz |
| after letting go, at 1 s | -15 dB | -16 dB |

A sine with a quiet saw under a key-tracked low-pass (TRAP SOUNDS > PADS + CHOIR, last on the shelf). Three controls were
APPENDED to the trap sounds for it (ids 66-68, saved projects unaffected; at their defaults every older sound is unchanged):

- **Stereo delay** (0-20 ms, DRIVE + ECHO): the right side a few ms late. On a low note that is a phase offset, wide yet one
  note in mono (3.2 ms costs 1.4 dB in mono at A1, as the theme does).
- **Swell** (0-20 s) and **Swell from** (dB), their own SWELL group under WAVE B: from the key down the note starts SWELL FROM
  under full and rises in a straight line to full. The theme's drone comes in fast to about -7 dB and creeps for ~11 s, which
  one attack cannot do.

Checks: `./lamtool test` 119 (4 new, each with a control); `au_check` clicks it in the PADS case
(renders/window/lam-dead-center.png). `renders/match/dead-center-then-ours.wav`: the theme's bass stem 0-20 s, then ours on A1
held, level-matched. Nobody has listened to it.

## DEAD CENTER BASS V2: the same pad with a bagpipe-like reed (2026-11-20)

His ask: "make a v2 keep og ... it should have a layer like a bagpipe". The original is unchanged (its checks read the same
numbers); V2 sits under it in PADS + CHOIR. Three more controls were APPENDED (ids 69-71, group REED (BAGPIPE) on the amp face,
all off by default, so every other sound is unchanged):

- **Reed** (level), **Reed octave** (from the note, default +1), **Reed tone** (where the nasal hump sits, 300 Hz - 4 kHz).
- The reed is two narrow pulses 4 cents apart (they beat slowly, like a pipe's drones going in and out of tune with each
  other), through a resonance at REED TONE plus some raw buzz. It skips the main filter, so a dark sub can wear a bright reed.
- V2 = V1 + Reed 0.35, +1 oct (A2 over an A1), tone 1.5 kHz, volume -6 dB (from -2) for the added reed. The reed's A2 sits
  13 dB under the sub; on its own the reed peaks at 800 Hz - 1.6 kHz and buzzes out to ~6 kHz.

Checks: 124 (4 for the reed, each with a control). `renders/match/dead-center-v1-then-v2.wav`: V1 then V2 on A1, held 14 s,
same gain. `renders/window/lam-dead-center-v2.png`. The sound list now shrinks a long name to fit its row (V2's ran onto the
amp's rim). Nobody has listened to it.

## YEERN 101: the 808 of ScHoolboy Q's Yeern 101 (2026-11-25)

His ask: "can you model the yearn 101 bass in the look at me plugin". The song (the official upload from the artist's
channel, for measuring only, `reference/yeern-101-song.*`, never shipped) was split with Demucs (`reference/yeern-stems/`)
and the bass stem measured. The hit's knock and loudness were read off the WHOLE MIX's first four bars (3.51 s on), where
the bass plays alone: the drum stem has no low kick under these hits, so the knock is the 808's own.

What the bass is (138.000 BPM, a bar = 1.73913 s; the bar repeats sample for sample from 3.51 s to 47 s and 55.7 s to 93.9 s):

- two notes, **D#1 (38.9 Hz) and E1 (41.2 Hz)**; of the settled cycles in the whole song 50% are D#1, 41% E1
  (a G#1 and a D#2 pass by at 49-52 s)
- **every hit has a hard knock and falls onto the note in ~70 ms**: +7 st at 14-35 ms, +2.3 at 35-50, +1 by 70 ms
  (measured cycle by cycle; nothing can read pitch inside the first cycle of a 39 Hz note, so the sound's DROP of 28 st is
  the setting that gives those measured values when ours is read at the same instants)
- held, it is **a sine hard-clipped a little off centre**: 3rd harmonic -17 dB, the 5th nearly gone (-41), the 7th back
  up at -35 (a hard clip's pattern; a soft clip's 5th sits only ~13 dB under its 3rd), and a faint 2nd at -32 dB (the
  clip is not centred). No existing DRIVE SHAPE made both, so DRIVE SHAPE gained a fifth choice, **HARD WARM**
  (`kClipBias` 0.075 in `src/frost808.hpp`; `tools/yeern_fit.cpp` searched every shape x drive x tone: SOFT / HARD / FOLD
  miss the 2nd-8th harmonics by 26-27 dB rms because they make no even harmonics, WARM by 9.1 dB, HARD WARM by 2.0 dB at
  its best, DRIVE 0.19 with the tone open. The sound ships DRIVE 0.22 and TONE 1.2 kHz, which the knock and the line's
  balance needed; there it misses by about 5 dB rms, mostly the 4th / 5th / 8th, below)
- it **holds its level for ~0.4 s, then fades** (on the record's two long notes, 50.15 s and 52.33 s: -1.4 dB at 0.72 s,
  -7.7 dB at 1.13 s) and is **cut dead** when the note ends (~33 ms)
- **the line**: a six-hit roll of D#1 at the top of the bar (hits at 0 / 38 / 78 / 118 / 159 / 201 ms, each one a fresh
  drop) into a held D#1, E1 on beat 2, D#1 on beat 3, cut on beat 4, a beat of silence

The sound **YEERN 101** (808s > DISTORTED, last in the case; appended at the END of `kPresets`, so Frost Trap's saved 808
positions are unchanged, and the 30 older sounds render byte for byte as before): REAL, DROP 28 st, DROP TIME 18 ms,
ATTACK 0, LENGTH 6.5 s, RELEASE 70 ms, CLICK 1.0, DRIVE 0.22, DRIVE SHAPE HARD WARM, TONE 1.2 kHz, VOLUME -2 dB.
The record beside ours, by the same code (`tools/yeern_compare.py`, `tools/yeern_bands.py`; the full table, with the
4th/5th/6th/8th harmonics and every fade point, is `renders/yeern/compare.txt`):

| | the record | YEERN 101 |
|---|---|---|
| harmonics re the 1st: 2nd / 3rd / 7th | -32.5 / -17.2 / -35.5 dB | -28.8 / -16.0 / -33.0 dB |
| pitch above the note at 14-25 / 25-35 / 35-50 / 50-70 ms after a hit | +7.2 / +7.3 / +2.3 / +1.0 st | +7.7 / +7.1 / +2.7 / +0.8 st |
| pitch above the note at 70-100 / 100-130 / 130-200 ms | +0.7 / +0.4 / +0.2 st | +0.2 / +0.1 / 0.0 st |
| the hit's burst against the held peak, 150-600 / 600-1600 / 1600-3000 Hz | -4.4 / -12.7 / -25.8 dB | -4.0 / -13.7 / -25.8 dB |
| the hit's first peak against the held peak | +3.0 dB | -0.1 dB |
| a long note, dB under its 0.1-0.2 s level, at 0.4 / 0.72 / 0.92 / 1.13 s | -0.4 / -1.4 / -3.4 / -7.7 | -0.5 / -2.0 / -3.6 / -5.5 |
| the cut, -3 dB to -30 dB | 33 ms | 38 ms |
| the roll, ms between its six hits | 38 39 40 41 42 | 40 38 42 39 43 |
| two bars' balance, dB under the total: 20-60 / 60-100 / 100-150 / 150-250 / 250-400 / 400-800 / 800-1600 Hz (bass stem) | -1 / -8 / -13 / -19 / -23 / -32 / -40 | -1 / -10 / -10 / -17 / -23 / -28 / -36 |

What is NOT in the sound, and why:

- **The E1 note's own dip and grit.** On the record the E1 drops 2-4 dB about 125 ms after its hit and reads more clipped
  (5th / 7th / 9th / 11th at -27 / -27 / -32 / -37 dB against ours -48 / -34 / -44 / -48). It reads as the bass itself (the
  stem's left and right are identical there, as the bass is everywhere in this song). One sound cannot do both notes; a note-dependent drive would be
  a new control at the end of the list.
- **The last half-semitone settles sooner than the record** (the pitch rows from 70 ms). The record's 808 has a second,
  slower fall; the 808 has one fall.
- **The first-peak spike** (+3 dB on the record, about 0 on ours).
- **Some harmonics are off**: the 4th / 5th / 8th are 6-9 dB quieter than the record's (-41.8 / -50.9 / -43.7 against
  -35.3 / -41.5 / -37.8) and the 2nd is ~4 dB louder (-28.8 against -32.5). The 3rd and 7th, the loud ones, are within 1-3 dB.
- **The song's last section** (from about 1:37) uses a different, swelling bass. Not measured, not modelled.
- **Frost Trap** plays its 808s through this same header (`FrostTrap/src/trap_kit.hpp`), so it got YEERN 101 and HARD
  WARM too: rebuilt and installed with LOOK AT ME on 2026-11-25 (`traptool test` 61 ok, its au_check ok, auval passes).
- **Saved FL automation of DRIVE SHAPE** (not the plugin's own saved state, which restores right): FL stores a choice
  as a 0-1 position, so a clip drawn before HARD WARM existed lands one choice later (FOLD on WARM, WARM on HARD WARM). The same goes for
  automation of Frost Trap's "808 sound", whose range grew from 30 sounds to 31.

Files (nothing is played aloud; nobody has listened):

    clang++ -std=c++17 -O2 -arch arm64 tools/yeern_fit.cpp -o tools/yeern_fit && ./tools/yeern_fit         # the DRIVE SHAPE search
    clang++ -std=c++17 -O2 -arch arm64 tools/yeern_line.cpp -o tools/yeern_line
    ./tools/yeern_line line renders/yeern/ours-line.wav 2     # the song's line played by the sound (also: one, mid; id=value overrides)
    python tools/yeern_compare.py ; python tools/yeern_bands.py renders/yeern/ours-line.wav                # needs numpy + scipy
    python tools/yeern_side_by_side.py renders/yeern/ours-line.wav renders/yeern/song-vs-ours.png renders/match/yeern-song-then-ours.wav   # + matplotlib
    python tools/yeern_tune.py pitch|click|fade /tmp/t.wav    # DROP / CLICK + TONE / LENGTH against the record, by rendering

- `renders/yeern/song-vs-ours.png`: wave, pitch and spectrogram of the record's two bars over ours.
- `renders/match/yeern-song-then-ours.wav`: the record's bass stem (exactly two bars, faded 5 ms at each end), a gap, then
  ours, same loudness.
- `renders/yeern/yeern-101-bass-line.mid`: the line (4 bars, 138.00 BPM, 960 PPQ; every event on a 10-tick step, FL's
  96-PPQ grid of 4.5 ms, so the roll's hits sit within 2.2 ms of the record's, at 0 / 36 / 77 / 118 / 159 / 199 ms; each
  note ends 10 ticks before the next, so the gaps survive the import; not yet opened in FL).
- `renders/yeern/ab/yeern-ab.wav` (= library file 6): the side by side by ear, the record's two bars then ours, three times,
  half a second apart, same loudness. On these clips ours reaches each point of the slide ~5 ms before the record (+7 st at
  25 ms against 31 ms), and its first cycle starts lower (+15 st against the record's +26).
- `renders/window/lam-yeern-101.png`: the window with YEERN 101 loaded (au_check clicks it and steps DRIVE SHAPE's arrows).
- His sample library, Packs > Samples > 7 Songs > `ScHoolboy Q - Yeern 101 (808)`: two bars from the record and ours on
  the same notes (equal length, equal loudness, both loop, every hit within about 2 ms of the other's, the first within 0.2 ms), the listening reel, a D#1 one-shot of the sound, the MIDI line, the back-and-forth (record, ours, three rounds),
  the full song and its four stems.

Installed 2026-11-25 with FL closed (installed binary = build, `auval -v aumu LkMe FrML` passes).

Checks: `./lamtool test` 139 passed, 0 failed (HARD WARM, and thirteen on YEERN 101 -- harmonics, the drop, the knock and
its top, the hold, the fade, the cut, the roll -- each with a control that fails, plus its row in the every-sound level check); `au_check` all pass (the YEERN 101 block:
listed, loads with HARD WARM and DROP 28, plays, the arrows wrap); `node ~/RiderProjects/FrostSuite/tools/suite-check.mjs` GREEN.
