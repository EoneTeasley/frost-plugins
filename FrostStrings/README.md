# Frost Strings

A string-section synth for FL Studio (Audio Unit instrument, `aumu FStr FrML`, FL's name for it: **Frost Strings**).
His ask, 2026-11-25, through the piano-and-strings session: *"start a diff session working on making the strings a synth
too"*, about the Jamiroquai record (*"you know this boogie is for real song"*). That record is **Canned Heat** (1999),
my reading of his words, which he then confirmed ("Yes, Canned Heat"). Read `~/RiderProjects/FrostSuite/SUITE.md`
before changing anything here.

What it is: every key is played by a section, several players at once. Each player is the suite's band-limited sawtooth
(`FrostSuite/kit/saw.hpp`, a bowed string's wave), with its own tuning, wander and vibrato. Each player also has its own
start, scoop up to pitch and bow noise. The section goes through a low-pass that opens with how hard the key is played,
the body's ten tone bands, a low cut, the width across the room, and the booth reverb (`FrostBoothFX/src/boothfx.hpp`, by
path). Three desks per key: the note, the octave up (off until the Octave knob brings it in), and the octave under (no
cellos in this sound). A stab lets go short and a held note lets go slowly. Up to 16 keys at once.

## Open (2026-11-25 16:55)

1. **Nobody has listened to it.** Every claim below is read from files. The listening file plays without FL:
   `~/Music/FL Samples/7 Songs/Jamiroquai - Canned Heat (strings)/8 Record vs plugin - listening reel, hook, run and outro (spoken labels).m4a`
   (fifteen clips, each with a spoken label, remade 13:50). **The reel is MONO**: `FrostSynthBass/tools/reel.py` (one
   owner, not this plugin's to change) writes the same signal in both channels, so the strings' width is not in it.
   The stereo side by side is takes `1`-`6` in the same folder.
2. **It sounds steadier than the record**, and no fix was found. On `tools/fit.py`'s floor (one held piece of a note
   against the next) the record moves 5.77 dB on the run and 4.28 dB on the outro; the synth 1.45-1.71. A per-player
   level and brightness wander was built (`swellDb`, `swellHz`, `shadeOct`, `shadeHz` in `src/sounds.hpp`) and tried:
   strong enough to reach the record's movement, it made the outro's and hook's match worse; the mildest that cost
   nothing broke the let-go. The row ships with all four at 0 (see "Steadier than the record"). The record's movement
   may be partly the horns and keys left in its stem: not proved.
3. **He has not seen the stone window in FL.** He asked for "a creed music video theme", then said which: *"the aint so
   far down 6 ft from the edge song and mainly the engine it used for animation"*, the video for "One Last Breath" (2002,
   Dave Meyers; green screen and computer-made surreal stone worlds, Dali its inspiration; Digital Domain in the effects
   credits; the software is named nowhere I read: Wikipedia and IMDb's credits read, the Fandom and Broward Palm Beach
   pages not, a local hook blocked them). Frames of the video, studied muted: grey eroded stone pillars, cracked dry
   ground, a giant stone staircase and statues, a dark streaked sky, silver with a faint sepia.
   `concepts/4 One Last Breath look - stone world.png` (9 credits, from words) is that look, and he said "Yes, rebuild
   it" to it. The window is now that look (rebuilt 2026-11-25 afternoon, see "The window"): carved grey slabs, the
   concept's own stone world between them (its middle, cut free of the concept's slabs and greyed: `au/res/vista.png`).
   What differs from the concept: the world shows only between the slabs and fades into a drawn sky at its edges (the
   concept has no clean full-window backdrop; asked 2026-11-25 16:56 whether to make one, he answered "Keep it as it is"); the section is the
   window's own seat picture (one seat a player, filled and bowed while it sounds), in a shallow well of the same light
   stone, not the concept's five fixed rings; Volume sits under Room, as in the concept; each reading sits in a light inset beside its knob, as in the
   concept. `concepts/1-3` (27 credits) were a general Creed mood before he said which video, and are not what he meant.
   Every word is 13 pt or more and none is printed on another (the host check's sweeps, 49 settings); no two states are
   told apart by hue alone: a chosen sound or starting point is a pale plate raised off the stone with a thick ink
   frame, a filled ink square and dark words (as in the concept), an unchosen one bare stone with an empty square cut in
   ink; a bowing player is filled with its bow
   across it, a silent one an empty ring.
4. **FL has never opened the project, and the plugin has never been seen in FL's window.** Asked 2026-11-25 16:56 whether I may open FL to photograph it, he answered "No, I'll look myself". FL's own scan found it at
   03:23 (`Installed/Generators/AudioUnit/Frost Strings.fst`), copied (`cp -n`, identical) into the browser's
   `Generators/Frost`. The record's audio channel in the project was copied from another project's audio channel
   (`Baseball Mix/Build/cal.flp`, 120 BPM): nothing offline proves FL plays the record unstretched. FL was not running
   at 14:08.
5. **Fixed 2026-11-25 16:00: the outro now sits where the record plays it.** The record is played, not clicked: by the
   outro its beat is about 18 ms later than in the hook and the run (see "The record's beat drifts"). The FL project's
   outro clip now starts 4 ticks (19.5 ms at PPQ 96, FL's nearest to 18) after its bar, and the .mid's 30 outro notes 37 ticks (18.1 ms)
   after their sixteenths; the hook and the run stay on the grid. `fl_project.py --check`: every start within 3 ms of
   the record's own time (furthest 2.0 ms); its control, the outro left on the grid, is 20.0 ms off. Nobody has heard it
   over the record in FL. A tempo map that follows the record's whole drift is not made.
6. **Guesses, not readings:** players a desk (5); drift; vibrato depth, delay and rise (no tool here reads the delay:
   the attempt failed its control); the scoop, scratch and hiss; the low-pass; the low cut. Each one is marked G in
   `src/sounds.hpp`.
7. **The record's width changes from passage to passage** (on the "other" stem: the run -11.2 dB of side, the hook
   -9.8, the long chord -7.1). The row's one width (the render reads -9.7) is a compromise for all three.
8. **The intro (0-6 s) is not in.** Its chords (F-A-C-E, D, Bb-D-F, Eb-G-Bb, C4 to A#4) read 16-26 cents wide on
   `tools/section.py`, like a section, but one window was too short to read, and they may be keys.
   Searched: `tools/section.py` and `tools/chord.py` on the "other" stem at 0-6 s; the piano stem there (-36 dB).
   Not searched: the guitar and vocals stems there; any listening.
   Therefore: whether the intro's chords are strings is unsettled, so they are not in the lists.
9. The building session's own choices, none of them his: a new plugin, not a sound in another plugin; its own row in
   the suite register and its own kit file (`kit/saw.hpp`); the stone window's layout (his pick was the look, not where each
   thing sits: sounds left, world middle, section and knobs right, keys along the bottom, as the concept has them); the short let-go
   for stabs (an engine change, made from the readings under "Let-go"); snapping the hook and the run's G# to the
   sixteenths; leaving the F6 out of the run (both under "The record"); all three passages in, the outro among them
   (his words, "you know this boogie is for real", are sung there, 198-199 s, and it is where the strings are most
   exposed).

## Where everything is

| What | Where |
| --- | --- |
| The plugin, installed | `~/Library/Audio/Plug-Ins/Components/FrostStrings.component` (16:54, from `au/build/`, sha256 66cb1dc2482a; the stone window after three rounds of review: light plates and well, Volume under Room, straight cracks in the open stone) |
| In FL | plugin browser > Generators > Frost > **Frost Strings** |
| The FL project | `~/Documents/Image-Line/FL Studio/Projects/Canned Heat - strings (Frost Strings)/Canned Heat - strings.flp`: the record as one audio clip from bar 1, and the hook, run and outro as three patterns, every note on a sixteenth of its pattern; the hook and run clips at their bars, the outro clip 4 ticks (19.5 ms) after its bar, where the record plays it |
| The song folder (his FL library) | Packs > Samples > 7 Songs > `Jamiroquai - Canned Heat (strings)` |
| ... the record | `Full song/1 Canned Heat (Remastered 2006).wav`, and `Full song/2 Canned Heat - from beat 1 (the first 14 ms cut off, for the grid).wav` (the one in the FL project: its beat 1 at 0 s, so bar 1 of FL's grid is the record's) |
| ... its six Demucs stems | `Stems/1 Other - the strings are here, with the horns and keys (Demucs stem).wav`, then 2-6 |
| ... the record and the plugin, side by side | takes `1`-`6`: run, hook, outro, stereo (every take at -19 LUFS, true peaks -3.2 dBTP or under, 5 ms fades; the outro at the record's own time, see "The record's beat drifts") |
| ... the line as MIDI | `7 Canned Heat strings line (read off the strings, horns and keys stem) - hook, run, outro at their place, 128.1 BPM.mid` (73 notes counted from the record's beat 1: the hook's and run's 43 on the sixteenths, the outro's 30 each 37 ticks (18.1 ms) after one, where the record plays them; drop it at bar 1 over the record from beat 1) |
| ... the listening reel | `8 Record vs plugin - listening reel, hook, run and outro (spoken labels).m4a` (mono) |
| The window's photographs | `renders/window/*.png` (1200x588, drawn at 2x) |

The record and its stems are for his own music in FL only. They never ship anywhere public.

## The record

Canned Heat (Remastered 2006), 3:48. The strings are exposed enough to read in three stretches:

- **The hook**, 48.2-52.0 s (the last beat of bar 26 to bar 28): the first chorus's stabs and the chord they land on.
  Here the "other" stem still has the horns and keys in it, so which of these tones are the strings alone cannot be
  read. `reference/hook-notes.csv` is on the sixteenths; `reference/hook-notes-as-read.csv` keeps the first reading,
  where four of the seven chords sat 23-53 ms off them. One chord read at 49.725 s went to 49.661, not 49.778: it passes
  `tools/notes_vs_record.py` there and reads 2-7 dB louder, with a drum hit at 49.64; at 49.778 it fails.
- **The run and the held chord**, 137.2-141.4 s (bars 74-76): eighth notes up in octaves (D E F G G# A), a step back
  to F, then the held chord D F A, twice over. `reference/run-and-held-chord-notes.csv`. Its G#5/G#6 pair was read at
  138.170 s, 12 ms before the sixteenth at 138.182; it is on the sixteenth now (`tools/notes_vs_record.py` 15/15 after
  the move; control `--up 1`, every key a semitone up, fails 15/15).
- **The outro line**, 194.3-209.8 s (bars 104-112), under the last choruses. Here the "other" stem is at its most
  exposed in the song (`tools/where.py`: 1.9-6.7 dB under the loudest other stem, against about 9 dB in the run), and its
  held tones read like a section (`tools/section.py`: 18-25 cents wide, churning 4.4-5.6 dB about 9-11 times a second;
  one steady player reads 4.2 wide). Horns may double it. `reference/outro-line-notes.csv`.

How the notes were read: from the split-out "other" stem (Demucs 6-way), by eye on a spectrogram, with `tools/chord.py`
and `tools/lines.py` (the line on the sixteenth grid), then every key checked with `tools/notes_vs_record.py`: the hook
28/28, the run 15/15, the outro 30/30.

### The record's beat drifts

The lists are on one grid (128.105 BPM, beat 1 at 0.014 s), but the record was played by a band, not to a click.
`tools/drift.py` reads every drum hit within 40 ms of a sixteenth in each stretch and gives the median, against what the
same reading gives on a click placed exactly on the grid (its CONTROL: -1.0 to -1.1 ms in every stretch; a first
version of the tool read +12 to +19 there, because it took its 88-sample step for 2 ms, and was fixed before any number
below was kept):

| | Hook (44-56 s) | Run (132-144 s) | Outro (192-212 s) |
| --- | --- | --- | --- |
| The drums stem against the grid | -14.3 ms | -14.5 ms | +1.2 ms |
| The whole record | -13.8 ms | -15.7 ms | +6.8 ms |

So from the hook and the run to the outro, the record's beat moves 16-22 ms later. The reviewer's own reading of the
strings' rises, record against synth, agreed: -4 ms in the hook and the run, +18 in the outro. The hook's and run's lists
sit with the strings there, so `tools/render_takes.sh` renders only the outro 18 ms later, for the takes and the reel
(checked: the render's first sound moves from 269.5 to 287.6 ms). A direct reading of the strings' onsets against the
synth's was tried and dropped: sliding the synth by a known 20 ms moved its answer by 0 or 56 ms (its control failed).

### The octaves

Which keys of a stack sound is read with `tools/octave.py`, even-over-odd (dB) on the lower key, against a sawtooth: over
+12 dB the lower key is only a ghost of the upper and is left out; under +3 the upper key is only that note's own
harmonic and is left out; between, both play. On the run:

| Note | 137.245 D | 137.714 F | 138.170 G# | 138.416 A | 138.650 F | 139.400 D held |
| --- | --- | --- | --- | --- | --- | --- |
| The record | +5.1 | -4.3 | +3.9 | -1.1 | -3.3 | -1.4 |
| The render (the list as it stands, no octave desk) | +4.9 | -0.3 | +5.5 | -2.4 | -1.3 | +0.7 |
| Control: the octave desk on every key | +10.9 | +10.6 | +10.1 | +6.5 | +4.8 | +4.5 |

The record changes note by note, so its octaves are notes in the part, written into the list (D6 and G#6 are there).
They are not a desk doubling every key. The F6 that stood on the first F (137.714 s) is out: the record reads -4.3 there,
under the +3 line, and the render with it read +7.1. `tools/fit.py` leaned the other way, weakly (7.08 dB from the record
with it, 7.40 without, on an earlier row), and the octave reading is the check made for this question.

## The readings

Every reading has its tool and a control showing the tool can fail. In `src/sounds.hpp`, M means measured here and G a
guess.

| Reading | Value | Tool | Control |
| --- | --- | --- | --- |
| Tempo, bar 1 | 128.105 BPM, a beat at 0.014 s | `tools/grid.py` on the drums stem | +0.3 BPM collects 32.1, against 165.1 |
| Tuning | concert pitch: the record reads +6.6 cents on the run, -0.9 on the hook; the render +0.9 | `tools/tuning.py` | the render with Tune +50 reads +49.0 |
| Spread (how far out of tune the players sit) | 24 cents: held D5, D6 and F6 on the record read 18.7 to 28.6 cents wide, the outro 18-25; the sound 20-21 | `tools/section.py` (wide) | one player, no vibrato: 4.2 wide; the Spread knob from 0 to 3 reads 10.7 up to 28.5 (on an earlier row) |
| Vibrato rate | 5.8 Hz (the record's sway: 4.1 to 6.0 Hz) | `tools/section.py` (sway) | one player, no vibrato: 0.0 cents of sway |
| The octave up | none in the sound itself: the record's octaves are written notes | `tools/octave.py` | the Octave desk at 0 dB on every key reads +4.5 to +10.9 |
| Bow-on, the record | 10-90%: the chord 70 ms, the stabs 14-152 ms | `tools/bow.py on` | (it locks onto the second note of a render, so renders are read by the next row's tool) |
| Bow-on, the render | one player (Section 0, Spread 0, Vibrato 0, Room 0), ten notes each: hard (velocity 112) 10-90% 38 ms (36-44), soft (64) 75 ms (72-80), against the row's 36 / 260 ms blended by velocity; the full section, three seatings: 10-50% hard 21-28 ms against soft 47-59 (its 10-90% swings 28-504 ms with the players' beating, so it is not used) | `tools/bow_on_render.py` on `reference/test-ten-stabs-velocity-112.csv` / `-64.csv` | hard and soft read apart on every seating (the tool can tell a fast bow from a slow one); one hard player's 38 ms is inside the record's stabs, 14-152 |
| Let-go | a held note 110 ms, a stab 25 ms (see below) | `tools/bow.py off` | the old single 60 ms reads 435 on the stab, 312 on the chord |
| Touch (soft against hard) | 30 dB: the run plays about 7 dB over the held chord | `tools/fit.py` sweep | touch 0 leaves the run 7.0 dB under the record, 30 leaves 2.0 |
| Tone bands | `{0, 0, 7.2, 1.7, -1.3, 4.7, 10.0, 2.0, -6.5, -1.7}` dB at 200 Hz ... 12.5 kHz | `tools/fit.py --bands` | see "How close it is" |
| Width | the render's sides -9.7 dB against their sum; the record's -11.2 / -9.8 / -7.1 (Open 7), all on the "other" stem | `tools/bow.py wide` | Width 0 reads -21.7 |
| Room | 0.25: 0.5 s after the chord cuts, the render is 33 dB down; the record, after its cut at 161.9 s, 39 dB | `tools/bow.py off` | Room 2 is only 27 dB down |
| Level | trim -22 dB: eight keys at full velocity peak under full scale (at -20 they peaked at 1.09) | `tools/stringstest` | |

### Let-go

On the record, how fast the strings fall after they stop (`tools/bow.py off`, dB a second over the first 20 dB, on the
"other" stem) depends on the note. The stabs in the hook (held about 0.2 s) cut off at 769-833 dB/s. The hook's last
chord (held 0.79 s) falls at 182, and the cut at 161.9 s at 179. So the engine lets a note go in `offShortMs` if it was
held 0.25 s or less, in `offMs` if held 0.8 s or more, and blends between the two. A short stroke stops the bow on the
string; a held note lifts off.

| | Stab (0.93 s into the hook) | The hook's last chord | The run's held chord |
| --- | --- | --- | --- |
| The record | 769-833 | 182 | (another sound keeps playing there; 179 at 161.9 s) |
| The row (110 ms held, 25 ms short) | 833 | 227 | 156-244 |
| Control: one let-go of 60 ms | 435 | 312 | 312-385 |

The held chord's reading moves with where the players are seated. Seating is random: 156 for the chord alone, 179 with
the notes before it, 244 in the whole run. `tools/stringstest` holds it: a 0.2 s stab falls 20 dB at least three times
faster than a note held 1 s (21 ms against 78). Its control, built with `-DFS_LETGO_CONTROL` (every note lets go as a
held one), fails that check (76 against 78).

### How close it is

`tools/fit.py` scores the render against the "other" stem note by note. It reads the level of each note's own harmonics
(dB, root-mean-square, one level match for the whole stretch). Today's numbers, for the row and the lists as they stand:

| | Outro | Run and held chord | Hook |
| --- | --- | --- | --- |
| **The row** | **5.85 dB** (440 harmonics) | **7.31 dB** (228) | **8.23 dB** (277) |
| The record against itself (one held piece against the next) | 4.28 dB | 5.77 dB | (no held note long enough) |
| Control: a fifth sharp | 15.75 | 16.12 | 16.88 |
| Control: no body | 6.71 | 9.34 | 9.64 |
| Control: dark (Bright -2) | 11.23 | 9.15 | 10.16 |

On the outro, the row is 1.6 dB further from the record than the record is from itself; on the run, 1.5 dB. By octave
on the outro (synth minus record): 400-800 Hz +3.8, 800-1600 +1.8, 1600-3200 +0.7, 3200-6400 -0.8, 6400-10500 -4.1. So
the synth is a little heavy low and dull at the very top there, while on the run every band from 400 Hz to 10.5 kHz was
within 1.2 dB (the bands were fitted on the run and the hook, before the outro was read). On the hook, the horns and keys
left in that stem play in the same bands.

### Steadier than the record

The record's held notes move: on `tools/fit.py`'s floor (one 0.6 s piece of a held note against the next, the same way
the synth is scored) the run moves 5.77 dB and the outro 4.28; the synth 1.45-1.71. To try to close that, the engine got
a bow arm: each player's level wanders (`swellDb` either way, new targets `swellHz` times a second) and each key's
low-pass wanders (`shadeOct` octaves, `shadeHz`). All four at 0 skip it and render byte for byte as before (the engine
draws no random numbers for them then). Scored over five seatings each (`tools/render --seed N`, through `fit.py --seed`):

| Row | Outro | Run | Hook | The synth's own floor, outro |
| --- | --- | --- | --- | --- |
| **No wander (the row)** | **5.86** | **7.46** | **8.02** | 1.57 |
| Level 6 dB and brightness 1 octave, both 1.5 Hz | 6.31 | 7.41 | 8.40 | 3.44 |
| Brightness 0.4 octave, 1.5 Hz | 5.87 | 7.41 | 8.02 | 1.99 |

The strong wander brings the synth's own movement near the record's and moves it further from the record on the outro
and the hook. The mild one costs nothing on the match, but `tools/stringstest`'s let-go check failed with it: a held note
let go in 50 ms, not 78 (it needs the stab three times faster: 21 against 50 is not). So none ships. The numbers here
are five-seating averages; "How close it is" gives seating 0, the plugin's own.

## The sound's knobs

13 knobs, in the window's groups.
- **PLAYERS:** Section (one player a desk ... the sound's own ... full desks of 8), Spread, Vibrato, and Octave (the desk
  an octave up: -36 dB is none, 0 dB is as loud as the note).
- **THE BOW:** Attack, Release (it scales both let-go times; the window shows the held one), Bow (its noise), Bright.
- **BODY, ROOM AND OUT:** Body, Width (over 1 the sides are lifted too), Room, Tune, Volume.

The mod wheel adds vibrato. Starting points: As the record, Stabs, Slow and wide, One violin, String machine (the octave
desk in at -6 dB), Dry, up close.

The window's section picture draws one seat a player of the loudest key (the knobs say how many seats); a seat is filled,
with its bow across it, only while the engine has that player sounding (`FsLook.desk`). Turning Octave up during a held
note adds empty squares, because a desk is seated when a key goes down. It prints no count. A seat is at most 0.55 of
the way to the next and a bow reaches at most 0.42, so at full desks the seats stay apart and the bows stay one a
player. Every seat and bow stays inside the section's sunk well: the host test measures the box they were drawn in at
the longest bows (the sound's own section, the octave desk in, widest) and at full desks; with the seats' old margin
(the well's half-width less 30, not 52) it fails, 595 against the well's 610. The octave-up desk's key ("an octave
up") is dimmed while that desk is off.

## The window

His pick, 2026-11-25: the stone world of Creed's "One Last Breath" video (`concepts/4`, "Yes, rebuild it"). Drawn in
code (`au/StringsView.mm`) over stone baked once (`au/stone.h`: value-noise grey stone, never sepia or brown, with
chipped edges, a side face 7 pt deep, a bevel lit from the top left, a drop shadow, and two or three cracks a slab,
as in the concept: jagged straight hairlines across the open stone, starting where there is 10 pt clear and tapering to both tips, forking once at most, turning away from (or ending before) any word, square, plate, knob, reading or the keys; an overcast cloud sky; THE SECTION's well a shallow
sink in the same light stone, darkened 0.12, with an inner shadow; the chosen sound and starting point on pale raised
plates; BODY, ROOM AND OUT on the same row lines as the slabs beside it, Volume under Room on the fourth). The host test proves the cracks keep clear: it bakes the stone with and
without them and counts crack pixels inside everything kept clear, 0; built with `-DFS_CRACK_CONTROL` (the cracks
told nothing to keep clear, built from the same source at 16:52) the same count is 11734. The world between the slabs is
`au/res/vista.png`: the concept's middle (its pixels 282-740 across, 5-592 down), greyed, sharpened, with its edges
faded into the sky over 34 pt; `au/build.sh` copies it into the bundle and the host test fails if the window lost it.
Words on bare stone are cut in: dark ink with a light lip under them, made with a shadow, never by drawing the word
twice (the overlap sweep would count that as words on words). White keys are a neutral pale grey, never cream. 1200 x
588 points, drawn at 2x, resizable through the kit's `window_size.h`. Readings say "cents", never the cent sign; one too wide for its knob at 13 pt
(Tune at +100 or -100) goes on two lines, the number over "cents" (`renders/window/window-tune-up-100.png`).

## Build and check

```bash
au/build.sh                     # build, sign, install (it refuses while FL has Frost Strings open)
NOINSTALL=1 au/build.sh         # build only
clang++ -std=c++17 -O2 -arch arm64 -framework Accelerate tools/stringstest.cpp -o tools/stringstest && tools/stringstest
                                # the engine: 18 ok. Failing controls, built from the same file with
                                #   -DFS_LETGO_CONTROL (1 fails: the stab), -DFS_STALE_RESET_CONTROL (2 fail) and
                                #   -DFS_SNAP_CONTROL (3 fail: the click and knob checks)
clang++ -std=c++17 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit -framework AppKit \
  -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/hosttest   # rebuild after ANY engine change
tools/hosttest au/build/FrostStrings.component renders/window   # the plugin in a host, and its window: 27 ok
                                # (its knob, card and starting-point clicks use its own copy of the window's layout)
EXTRA=-DFS_TEXT_CONTROL OUT=/tmp/x/FrostStrings.component NOINSTALL=1 au/build.sh && tools/hosttest /tmp/x/FrostStrings.component /tmp/x/shots
                                # failing control: "no word is printed on top of another" FAILS (1 pair)
EXTRA=-DFS_CRACK_CONTROL OUT=/tmp/y/FrostStrings.component NOINSTALL=1 au/build.sh && tools/hosttest /tmp/y/FrostStrings.component /tmp/y/shots
                                # failing control: the cracks told nothing to keep clear, "no crack ... runs through" FAILS
tools/hosttest <bundle> <dir> --fresh-state reference/fresh-state.plist   # a fresh instance's state, for the FL project
auval -v aumu FStr FrML         # AU VALIDATION SUCCEEDED
node ~/RiderProjects/FrostSuite/tools/suite-check.mjs FrostStrings
clang++ -std=c++17 -O2 ~/RiderProjects/FrostSuite/tests/saw_test.cpp -o /tmp/saw_test && /tmp/saw_test
                                # kit/saw.hpp: 3 ok; -DSAW_NAIVE_CONTROL (a plain ramp) fails
clang++ -std=c++17 -O2 -arch arm64 -framework Accelerate tools/render.cpp -o tools/render   # the offline renderer
tools/render_takes.sh <dir>     # the three renders the takes and the reel use (the outro 18 ms later: "The record's beat drifts")
uv run -q --python 3.11 --with "numpy<2" --with soundfile python tools/drift.py "<song folder>/Stems/3 Drums (Demucs stem).wav"
                                # how far the record's beat sits off the grid in each stretch, with its click control
tools/make_reel.sh              # the listening reel (nothing is played). Re-measure its three gains if the sound changes
uv run -q --python 3.11 --with "numpy<2" --with scipy --with soundfile --with pyloudnorm python tools/takes.py \
  "<song folder>" "<song folder>/Stems/1 Other ... .wav" <dir with run-and-held-chord-notes.wav, hook-notes.wav,
  outro-line-notes.wav, each rendered with --from at its stretch's start: 137.0, 48.0, 194.0>
PY=~/.local/share/flstudio-mcp/.venv/bin/python
P="$HOME/Documents/Image-Line/FL Studio/Projects/Canned Heat - strings (Frost Strings)/Canned Heat - strings.flp"
$PY tools/fl_project.py "$P"           # the FL project (never over a copy FL has open)
$PY tools/fl_project.py --check "$P"   # 9 ok: every note on a sixteenth of its clip (control: 3 ticks late is off), the 73 notes
                                       # within 3 ms of the record (furthest 2.0; control: the outro not moved is 20 ms off; one note a sixteenth late fails),
                                       # the plugin named, colours, tempo, the record one clip from bar 1
tools/render <csv> <out.wav> --seed N  # another seating of the players (fit.py passes --seed through)
uv run -q --python 3.11 --with "numpy<2" --with soundfile python tools/bow_on_render.py <renders of reference/test-ten-stabs-*.csv>
```

The python tools run the same way (`uv run -q --python 3.11 --with "numpy<2" --with scipy --with soundfile python
tools/<tool>.py`); each one's first lines say what it reads. `tools/where.py` finds each stem by its kind in the file
name (other, bass, drums, guitar, piano, vocals); `tools/lines.py` reads a stretch from the song's start without running
off its front. Cost: a 6-key chord takes 2.2-2.6% of one core; 16 keys with full desks and the octave desk, 4.9%.

## Installing in FL (SUITE.md)

Check FL's process id and its open files first (`pgrep -x OsxFL`, then `lsof -p <pid> | grep FrostStrings`). Never
replace a copy FL has open. Never hand-write FL's plugin list. It is "in FL" only once FL's own scan lists it
(`Installed/Generators/AudioUnit/Frost Strings.fst`); then copy that (`cp -n`) into `Generators/Frost`. Both are done
(03:23 and 04:03); the 13:56, 15:42, 16:12, 16:28 and 16:54 reinstalls were made with FL not running.
