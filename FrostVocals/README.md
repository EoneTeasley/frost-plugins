# Frost Vocals

A vocal effects rack for FL Studio (Audio Unit, arm64), started 2026-11-25 from Travis Scott's
"Drugs You Should Try It" (DAYS BEFORE RODEO, 2014). The first effects are the ones on that record's voice,
measured from it. More vocal effects follow as more blocks.

One bundle, `FrostVocals.component`, holds four plugins (manufacturer `FrML`):

| In FL | Code | What it is |
|---|---|---|
| Frost: Vocals | `aufx FVoc` | the rack: TUNE > DEEP > COMPRESSOR > FILTER > TELEPHONE > DOUBLE > ECHO > REVERB, each block with its own On switch, plus OUTPUT, CLIP (903), LIMIT (902) and ORDER (any of the 40,320 orders of the eight blocks, param 901; 0..119 are the old five-block orders, unchanged, with DEEP, COMPRESSOR and TELEPHONE where the record has them) |
| Frost: Tune | `aufx FTne` | the pitch corrector alone (`src/tune.hpp`), with the cave window showing its one station |
| Frost: Vocal Double | `aufx FVDb` | the doubler alone (`src/double.hpp`), with the cave window showing its one station |
| Frost: Deep Voice | `aufx FDep` | the whole voice moved down (or up) by whole semitones, no key (`src/deep.hpp`: Frost: Tune's shifter with `shiftOnly`, live, no latency): PITCH (default -5), TONE (a 24 dB high cut from 1.2 kHz, open at 100), MIX; the cave window with its mirror |

The rack's FILTER is Frost EQ's engine (`FrostEQ/src/frost_eq.hpp`), ECHO and REVERB are Frost Reverb's
(`FrostBoothFX/src/boothfx.hpp`), COMPRESSOR is Frost Compressor's (`FrostCompressor/src/frostcomp.hpp`, its HIT
and its own knob names: Hit, Mode, Auto gain, Mix, Output; no look-ahead, so no latency), TELEPHONE is Frost EQ's OLD
TELEPHONE and RADIO starting points (`FrostEQ/src/eq_params.h`) with a crunch, DEEP is Deep Voice; all included by path and never copied (the suite's one-source rule,
`FrostSuite/SUITE.md`). The echo time follows FL's tempo.

**LIVE switch (on TUNE):** on means almost no delay, for monitoring while you sing (the reading is predicted
forward). Off means 27 ms of look-ahead for recorded takes, reported to FL as latency so it lines up.

**Starting points** (FL's preset menu): Clean tune · Drugs hook · Drugs verse · Drugs intro · Gauntlet narrator
(the window's GAUNTLET button; 2026-11-26, the narrator of Gauntlet Dark Legacy, below).

## Build, check, install

```bash
cd ~/RiderProjects/FrostVocals
clang++ -std=c++17 -O2 -arch arm64 tools/vocaltest.cpp -o build/vocaltest && ./build/vocaltest test
clang++ -std=c++17 -O2 -arch arm64 tools/racktest.cpp -framework Accelerate -o build/racktest && ./build/racktest test
node ~/RiderProjects/FrostSuite/tools/suite-check.mjs --only FrostVocals
cd au && ./build.sh            # NOINSTALL=1 builds only; refuses to install while FL has the bundle open
auval -v aufx FVoc FrML; auval -v aufx FTne FrML; auval -v aufx FVDb FrML; auval -v aufx FDep FrML
```

State on 2026-11-26 (night, the Gauntlet narrator after review round 1): vocaltest 29/29, racktest 74/74, windowtest
207/207 twice (`build/windowtest-2026-11-26-review1a/b.txt`), installed ~23:50 (the tested bundle's binary = the
installed one), auval passes for all four (`build/auval-*-2026-11-26e.txt`), suite-check --only FrostVocals GREEN.
Flaky mouse drags: two runs out of about 15 that day missed ONE real drag each (22:21 OUTPUT down, 23:05 ECHO in front of
DOUBLE in the ORDER strip), each the first run on a new build, at load 10-16; five more cycles of build or install +
auval + windowtest did not repeat it (`build/windowtest-2026-11-26-cycle1..5.txt`, 205/205 each), so its cause is not found (searched: fresh build vs install, the run after auval,
loads 8-18; not searched: a cold reboot, FL as the host). A third flaky pair (the FILTER pane read before it redrew) was
a fixed 0.4 s wait, now a wait for the redraw. Backup from before the narrator work:
`~/RiderProjects/FrostVocals-backup-2026-11-26-before-narrator/`.
Before that, 2026-11-25 (night, after review round 3): vocaltest 29/29, racktest 54/54, windowtest 191/191 (run win25), installed, auval passes for all four; suite-check --only FrostVocals GREEN, the whole suite RED with 2 findings, neither in this folder (FrostBass's trial copy of sounds.hpp, FrostPiano/FrostSynthBass statecheck paste)
(`build/auval-*.txt`). Right after the install auval could not find the components for a while; a later run passed
with nothing killed.

Render a file through the rack: `./build/racktest render in.wav out.wav "Drugs hook" 140.5 6`.
`./build/racktest list` prints every parameter id (block slot x 100 + index; index 0 is the block's On).

## How the record was measured (tools/, run with tools/py.sh)

Song and Demucs stems: `~/Music/FL Samples/7 Songs/Travis Scott - Drugs You Should Try It/`.

| Reading | Record's voice | Control | Frost Vocals render |
|---|---|---|---|
| Tuning, median cents off the note | 2.1-2.5 | an untuned live singer: 14-18 | Drugs hook 2.1, Clean tune 0.9 (dry 18.0) |
| Echo | 0.2135 s (an eighth at ~140.5 BPM), crossing sides, ~10 dB under | a planted 0.31 s echo is found at 0.3096 s | 0.2136 s, crossing sides |
| Reverb tail RT60 | 3.0 and 3.6 s, dark (little above 2.5 kHz) | | 3.29 s hook, 3.18 verse, 3.43 intro |
| Hook band (5%-95%) | ~330 Hz to 2.5 kHz | | 242-312 Hz to 1.5-2.6 kHz |
| Hook width (L/R alike) | 0.12-0.66 | verse 0.93 | hook 0.46-0.49, verse 0.89-0.91 |
| Squeeze: spread of the 400 ms level (95th-10th percentile of the sung windows), median of 10 s windows 5 s apart, PER SECTION | intro 0-15 s 14.3 dB, hook 10-60 s 14.5, verse 60-100 s 10.2 (the verse is the MOST evened out; its 10 s windows swing 5.5-23.5, so these are aims, not exact) | a 20 dB swell reads 19.1, squeezed 6.8; the dry take 22.6 | COMPRESSOR in PUNCH mode: hook HIT 92 -> 14.6, intro HIT 95 -> 14.6; verse HIT 95 + RIDE 100 -> 6.3 (10.2 without RIDE) |
| Crest (peak over RMS, 400 ms) | intro 11.1, hook 10.4, verse 12.8 | dry take 12.6 | with the rack's LIMIT (beside OUTPUT): hook LIMIT 12 -> 10.9 (12.4 without), intro LIMIT 8 -> 11.1, verse 12.1 |
| Verse squeeze, the dense verse only (72-100 s: the 60-72 s window is a break where the stem drops out, so the old "verse 60-100" read 10.2 only because of it), each section gated 30 dB under its own loudest | 72-100 s: spread 6.0 whole, 6.3 median of 10 s windows | dry take 22.4 | verse HIT 95 alone 13.5 / 10.2; with RIDE 100 (COMPRESSOR's slow fader ahead of the squeeze) 8.0 / 6.3, and with the preset's LIMIT 2 (it takes back one onset RIDE pushed 2.4 dB over the take's highest peak) 8.2 / 6.7. Part of what is left is the performance: the test take is sung, the record's verse is rapped |

Not measured on the record: distortion, chorus or phaser on the voice, or a low octave layer (the reading was
unproven). All renders are of one live singer's dry vocal, not Travis Scott's.

## The Gauntlet narrator (2026-11-26)

His ask, with the YouTube video of every narrator line of Gauntlet: Dark Legacy: *"can you set up a voice chain to help me
sound like this put any new effects andf the whole chain in our frost voice plugin vst"*. The video's lines ARE the
disc's (`~/RiderProjects/GAUNTLET_DARK_LEGACY_RESEARCH/PS2/`: `voice1.vbk` / `voice2.vbk`, SPU-ADPCM, decoded by
`tools/audiodec.py` there into `audio-extract/wav/voice*-bank/`: 145 lines, 114 at 12 kHz and 31 at 18 kHz; video
against disc: same rate, residual -21 to -37 dB). So every number below is from the disc files; the video and the disc
audio stay in that research folder, never in a deploying repo. Measured against his own 58 announcer takes
(`~/Music/Voice booth takes/will/tdm.*.webm`).

New in the rack for it:
- FILTER's BOOM, BOX and HONK (ids 104-109, three bells of the same Frost EQ engine: BOOM Q 0.9 60-500 Hz, BOX Q 1.6
  200-1000 Hz, HONK Q 1.2 500-4000 Hz, each -12..+12 dB, 0 = the FILTER it was). The pane draws them. Main row: LOW CUT,
  HIGH CUT, BOOM, BOX, HONK; MORE (4): SLOPE under LOW CUT and each Hz under its own bell.
- CLIP (903, between OUTPUT and LIMIT, 0-18, 0 = OFF): a SOFT CLIPPER on the finished voice. It is grit, not only peak
  rounding: its line stands (16 - CLIP) dB over the voice's running level (rises over 300 ms, falls over 3 s), the wave is
  left alone up to half the line and bent by tanh above it, so at CLIP 12 a vowel's own peaks bend too. racktest
  measures it on a steady tone: 0.6% THD at CLIP 12, 4.6% at 15 (the review's own run of the same maths: 12% at 18). It comes after REVERB, so the room's
  tail is bent with the voice. No look-ahead, no delay, no make-up. Why it exists: the narrator's peaks are even top and
  bottom (0.0 dB apart on all 145 lines; his dry takes 2.5) and stand 5.6 dB over the loudness, the mark of a clipped
  master; LIMIT cannot get there (it leaves the first 40 ms after a rest alone, and one-word lines are all starts).
- The meter's warning now says OVER 0 dB (it said CLIPPING, the new knob's word); CLIP and LIMIT read OFF at 0.

GAUNTLET = COMPRESSOR (VOCAL, HIT 100, auto gain) > FILTER (LOW CUT 100 Hz, HIGH CUT 6.5 kHz at 48 dB, BOOM +7.5 @ 180,
BOX -1.5 @ 405, HONK -6 @ 1800) > REVERB (a stone room: size 50, decay 37, pre-delay 5 ms, early 30, wet 100) >
OUTPUT +2.5 > CLIP 12 > LIMIT 12. No DEEP: the narrator speaks higher than him (two pitch readers that fail
differently, `tools/voice_pitch.py`: about 119 Hz; the review's pYIN read 140; his takes about 87), so the narrator's
weight is chest, squeeze and room, not a lower voice. OUTPUT +2.5 brings the chain back to the loudness the take went in
at (dry -26.9 LUFS a line, through GAUNTLET -26.7). The steep HIGH CUT copies the game files' missing top (the 12 kHz
files hold nothing over 6 kHz); HIGH CUT OFF is the same voice with a modern top.

Why CLIP 12 and not 15 (review round 1): 15 reaches the narrator's peak over loudness (6.2 against 5.6) but overshoots his
short crest (5.0 against 6.4, his p25 5.0) and is seven times grittier; 12 lands on his short crest (6.1) and leaves peak
over loudness at 7.8. Both are in the listening folder, with CLIP 0, to pick by ear.

| Reading (tools/, `tools/py.sh`) | Narrator (145 disc lines) | His dry takes | Through GAUNTLET (CLIP 12) |
|---|---|---|---|
| Tone gap, third octaves 100 Hz-5 kHz smoothed 2/3 octave, rms (`fit_tone.py`) | - | 3.43 dB | 0.72 dB |
| Tone centre (`measure_voice.py`) | 531 Hz | 793 | 510 |
| Tone slope | -3.09 dB/oct | -2.26 | -3.23 |
| Presence (2-5 kHz) re the middle | -4.85 dB | -5.60 | -4.20 |
| Room: late tail RT60, 1-4 kHz (`voice_detail.py`) | 1.07 s | 0.63 (the booth) | 1.07 |
| Room level 100-400 ms after the last word | -22.7 dB | -27.4 | -24.3 |
| Peak over loudness per line (`voice_plr.py`) | 5.6 dB (p25 5.0, p75 6.4) | 15.8 | 7.8 (CLIP 0: 11.3, CLIP 15: 6.2) |
| Short crest, 50 ms frames (`voice_squeeze.py`) | 6.4 dB (p25 5.0, p75 8.8) | 10.0 | 6.1 (CLIP 15: 5.0) |
| Loud spread (how even the loud frames are) | 12.5 dB | 14.0 | 14.2 |
| Line to line loudness, sd (`voice_lines.py`) | 1.5 LU | 5.7 | 4.0 |
| A line's first 60 ms under the rest of it | -1.2 dB | -14.9 | -18.0 |
| Pitch | ~119 Hz | ~87-92 | his own, kept |

What is still not like the narrator, and he will hear it in the reel (file 3):
- His lines jump around in loudness far more (4.0 LU apart against 1.5). The narrator's lines were each levelled as
  separate game files. RIDE (4.6), FILTER before COMPRESSOR (3.9) and CLIP did not change it: a live effect cannot know
  a whole line's loudness. In FL, normalise or clip-gain each line.
- His words start soft (the first 60 ms 18 dB under the rest; the narrator's hit at full level, 1.2 under). Part of it
  is how the takes were spoken (dry 14.9); the chain adds 3 dB of it (CLIP 0: 16.1). A faster rise for CLIP's level
  (100, 30, 10 ms instead of 300) lifts the starts only to -17.0 / -16.4 / -15.3 and gives back what CLIP is for (peak
  over loudness 9.2 / 10.2 / 10.8, short crest 7.1 / 7.7 / 8.1), so the 300 ms rise stays.
- Less even frame to frame (loud spread 14.2 against 12.5), the tone centre 4% low, the presence 0.65 dB bright, the
  room 1.6 dB quieter (inside the narrator's p25-p75 of -25.9 to -20.4).
How it was fitted: `WORK=<folder> FFMPEG=<arm64 ffmpeg> tools/fit_narrator.sh <label> [id=value ...]` renders all 58
takes through the starting point plus overrides and prints these readings (re-run from a clean folder 2026-11-26: the
same numbers). Renders: `renders/out/gauntlet/` (and `-clip0/`, `-clip15/`). Nobody has listened to any of it, and it
has not been opened in FL.

Files for his ear: **Packs > Samples > 5 Vocals > Gauntlet Narrator Voice Tests** (`tools/narrator_set.py`):
0 his 12 lines dry (-23.2 LUFS, 7 dB quieter than the rest: its raw peaks), 1 the same 12 through GAUNTLET, 2 twelve
narrator lines from the disc, 3 a reel of 6 narrator lines then 6 of his through GAUNTLET, 4 file 1 with CLIP 0 (no
grit), 5 file 1 with CLIP 15 (more grit). 1-5 at one loudness, -16.1 LUFS, peaks <= -1.7 dBFS.

## Test files for his ear

FL browser: **Packs > Samples > 7 Songs > Travis Scott - Drugs You Should Try It > Frost Vocals tests** (7 files, made
by `tools/library_set.py`): the dry vocal, the four starting points, a reel of the record's hook vocal then the plugin's
hook, and the hook with DEEP on at -5. ALL at one loudness, -17.5 LUFS (the loudest DEEP -5 can be with its peak at
-1 dBFS), so an A/B between any two is never a loudness difference; every peak <= -1.01 dBFS, none clipped. Re-made
2026-11-25 (late) after the per-section COMPRESSOR settings. Nothing here has been played out loud.

## Window: the ice cave (concept B, his pick)

He picked the ice-cave booth, made realistic: the studio mic and the ice arch are Meshy models (`meshy/` holds the
originals, `web/models/` the window copies, textures shrunk to 1024 by `tools/shrink_glb.mjs`). The cave, the
stations, the plates and the knobs are three.js r185 (copied from FrostMilano origin/main at build time), served out of
the bundle on the private scheme `frostvocals://app/` (kit/web_view.h): the same engine as Frost Acoustic's guitar.
Meshy credits: 75 of his ~90 (two first tries that came apart, then the mic with textures, and the arch).

- Eight stations, each with its plate (spots picked so no station stands over another's plate: each one's shape and
  plate projected through the camera, then checked in the photos): DEEP (a tall silver standing mirror, leaned back and
  turned to face the mic: the mic is IN it, a real reflection drawn every other frame through a lens narrowed to the glass;
  the deeper the pitch, the darker the glass and the lower the mic sinks in it), TELEPHONE (a black rotary phone standing on a
  small ice table; its handset rattles with the voice, harder with CRUNCH), COMPRESSOR (a silver-grey cast bench vise with its
  own lamp, rounded jaws with gripping grooves, the crank turned toward you, a block of clear ice in its jaws: the jaw closes
  on it by the dB the voice is squeezed, 12 dB as far as it goes, and the dB stands over it; off, it goes dark and the ice
  stays), and the five from before: TUNE (a silver tuning fork that shakes as hard as it pulls; over it the note it
  sings and "you sang X +-cents"), FILTER (a frosted pane with the band drawn on it), DOUBLE (2 or 4 ice copies of the
  mic), ECHO (a window onto a canyon; a ring goes out through it on every repeat, side to side in ping pong; its plate hangs OVER
  the window, because under it, it covered the vise in front), REVERB (the
  arch behind the mic; the tunnel glows with WET, the air thickens with ROOM SIZE).
- Click a station or its plate to set it (its knobs fill the bottom row); double-click to switch it on or off. The
  plates are screwed metal plaques: on is bright silver with a dot, off dark gunmetal with an x (lightness and shape,
  never hue). Drag the cave to look around.
- The look after the first review (2026-11-25): dark rock under pale frost (concept B's contrast, grey-ice, never navy),
  thin icicle curtains, a long ribbed gothic corridor behind the arch whose light and fog follow the reverb, a dark
  polished floor that mirrors the cave, a lattice rug, frozen drips on every block, a pop filter by the mic.
- His ruling on the cave (2026-11-25 evening): keep our 3D cave, no more Meshy. Tuned toward concept B by hand: colder
  ice tint (still grey-ice, never navy), thick carrot-shaped icicles with ripples in the roof only (tips kept high near
  the camera so none stands in front of a station), none on the echo window (they read as teeth).
- The knob row shows each block's five main knobs; MORE (n) opens a second row lined up under them (smaller knobs so
  both rows fit), LESS closes it.
- ORDER strip over the cave: drag a block's word left or right to move it in the chain (FL sees the Order param
  change, so it saves with the song and can be automated); a click on a word picks that block. A starting point puts the
  record's order back. Order 0 is the record's order, sample for sample (racktest).
- START FROM: Clean tune, Drugs hook, Drugs verse, Drugs intro, GAUNTLET (each sets every knob; a button's word is
  short so the row fits the window: GAUNTLET NARRATOR pushed the page past it, and a windowtest check with a control now
  catches anything standing past the right edge). LIVE SINGING: no look-ahead.
- IN and OUT meters and the OUTPUT, CLIP and LIMIT knobs, in the rack's order (the column is 248 px so the three fit). Every word, the pane's drawn words included, is 13 px or more at the full
  1200 x 760 size. The corner grip scales the whole window, bigger as far as he likes, smaller only down to that
  size (kit/window_size.h `fit(view, 1.0)`: below it the words would fall under 13 pt; 900 wide was 9.75 pt).
- Frost: Tune, Frost: Vocal Double and Frost: Deep Voice open the same cave aimed at their own station, titled FROST TUNE /
  FROST VOCAL DOUBLE / FROST DEEP VOICE, with only their knobs and only their station (the DOUBLE station, built after the
  mic loads, used to stand in the Tune window too; fixed 2026-11-25 and checked).

Check: `build/windowtest au/build/FrostVocals.component renders/in/live-vocal-dry-40s.wav <outdir>` (build line at the
top of `tools/windowtest.mm`). It opens the built window as a host does, sings the dry vocal through it (nothing aloud),
works it with real mouse events and photographs it: 102/102 on 2026-11-25 evening (44/44 that morning) (each knob at both ends must fit its row, the pane's
words must be 13 px, plates must not overlap, every check with a control). It found two bugs, both fixed that day: GLTFLoader
needs SkeletonUtils.js (build.sh now checks every relative import was copied), and the corner grip shrank the page a
second time into a corner (fixed in kit/window_size.h for every web window; Acoustic 24/24, Voice Booth 20/20 after;
both reinstalled the same day, auval ok). Photos: `renders/window-2026-11-25-v3/`.

The black mic in the second review's photos: the window now re-bakes the light the metal reflects whenever WebGL hands
back a dropped context, and every photo checks the mic and the wall are lit. But the test's control shows a dropped
context only DIMS the mic (71 to 56 brightness), it does not blacken it, so what blackened it that time is not proven.
WebKit gives a dropped context back only when asked after the drop has finished (a restore asked in the same task never
comes).

Not from the concept: the cave itself is three.js, not Meshy (Meshy's cave came out flat; he chose to keep ours); only
the mic and the arch are Meshy. Concept B's DEEP, TELEPHONE and COMPRESSOR stations are built (2026-11-25), by hand in three.js.

FL: scanned 2026-11-25; Vocals, Tune and Vocal Double are in `Plugin database/Effects/Frost/`.

## Still to do

- He has not seen the window in FL, and nobody has listened to the plugin.
- LIMIT (param 902, beside OUTPUT, the rack's last step; 2026-11-25): a peak limiter that holds peaks at most 16-LIMIT
  dB over the voice's own running level and never past -1 dBFS, no look-ahead (no delay), the first 40 ms after a rest
  left alone so a phrase's first syllable is not squashed. Hook LIMIT 12 brings its crest to 10.9 (record 10.4), intro 8
  to 11.1 (record 11.1). racktest checks the -1 dBFS line (control: LIMIT 0 goes over), a plain sung tone left alone
  (control: without the 40 ms pass its crest rose 6.3 -> 7.7) and a spiky voice losing 2 dB or more of peaks.
- RIDE (COMPRESSOR's sixth knob, param 706; 2026-11-25, review round 3): the limiter changes peaks, not how even the
  lines are, and HIT 100 left the verse at 12.9 dB spread against the record's 6.0. RIDE is a slow hand on the fader
  ahead of the squeeze: it hears ~250 ms, remembers the sung level (up over 2 s, down over 4 s) and turns each line
  toward it by up to 12 dB; in a rest it goes back to 0 dB. Drugs verse has RIDE 100 and LIMIT 2: 8.2 dB whole, 6.7 by 10 s windows
  (record 6.0 / 6.3). racktest: the take's spread 22.4 -> 11.8 with RIDE alone (control RIDE 0: 22.4), a line 12 dB
  quieter comes up 7.3 dB in its first second (control 0.0), the rest after it is not pulled up (+0.0 dB).
- From the third review (2026-11-25): done since: a 5-knob main row per block with MORE (n) for the rest (TUNE 8,
  ECHO 7, REVERB 11; checked by a real click, every knob fits), the echo window's rock ring smoothed (welded before the
  noise, so it no longer splits into facets), the floor and corridor darker. The canyon is now a picture (round 3, below); still open: the roof
  icicles have flat tops; the walls are smoother than the concept's.
  (src/tune.hpp's namespace is now `vocaltune`, so it no longer clashes with FrostTuner's `frosttune`.) CPU: racktest's "all eight blocks on" reads 3.6% to 9.3% of
  one core across runs on this loaded Mac (suite aim: 1% a pedal). windowtest now presses LIVE SINGING, the footer ON/OFF, a plate's
  ON/OFF word, OUTPUT and drags the view, each with a real mouse. It found a real bug: the footer ON/OFF button and a
  plate's ON/OFF word did nothing when clicked, because the panel rewrote their words about 30 times a second and
  WebKit drops a click whose text changed under the pointer. Fixed (words are written only when they change); with the
  old writes put back both checks go red.
- Round 3 of the review (2026-11-25), done: the phone's handset hops off its cradle on each loud syllable and chatters
  between (its far end travels 9.6 px at window size; the old 0.05 rad tilt was 0.9 px, now a windowtest check with that
  control); the echo rings are thicker, ice-blue and added onto the picture, inside the window's hole, two or three at
  once (checked by photographing the window with them drawn and hidden: 7790 px change, the old thin white rings 2804);
  the canyon is a picture (meshy/canyon/, made from words with Meshy, cooled to the ice palette) behind the rocks at its
  foot, the painted grey cliff layers gone. FL's 03:23 duplicate scan entries for Tune, Vocal Double and Vocals went to
  the Trash. Still open: the title plaque is top-left, not top-centre as in concept B; FL's Installed list says "Tune"
  (the AU's name, "Frost: Tune") while the Frost folder's copy is "Vocal Tune".
- More blocks: DRIVE (Frost Distortion), Harmony, Robot, De-ess, Gate, Throw, Stutter, Reverse, Whisper, Megaphone, Wobble. Each with its own check and control.
- Video of the window singing (10 s at 30 fps, real speed: each frame at the sound's exact time and the page drawn on that clock (window.__filmT), DEEP and TELEPHONE on
  beside the hook's vise and echo): `renders/window-singing-2026-11-25.mp4` (`FILM=10 build/windowtest ...` makes the frames).
- The plan deck: `plan/Frost Vocals plan.pptx`.
