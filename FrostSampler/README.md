# Frost Sampler

A FrostSuite plugin, in the making (his ask, 2026-11-24: *"is it possible to create a plugin that does exactly what you did
with frost acoustic ... the sampling of my real guitar and turning it into a midi can that be a plugin by itself?"*, then
*"Build it plan on using it on the resonator a different accoustic and if those go well a banjo"*).

Put Frost Sampler Mic on the mic track and play what it shows (there is no RECORD button: it listens from the start, and
the RECORDING pill pauses it): it hears each pluck, counts the good ones, moves on by itself, cuts and tunes every pluck,
files them in his FL sample library (PLAY IT), and Frost Sampler on an instrument channel plays the result from MIDI.
No internet, no API.

The plan, with his picks and the window mock-up: `plan/Frost-Sampler-plan.pptx` and `.pdf` (`plan/make_deck.cjs` builds
it; `plan/render_slides.sh <dir>` builds it, photographs every slide without Keynote, which crashed on every scripted
open on 2026-11-24, and prints the PDF from those pictures with Chrome for Testing; copy `<dir>/slide-*.png` to
`plan/slides/`). The window mock-up is `plan/recording-window-mockup.html` and `.png` (2026-11-25: the checkerboard-edge
list he picked, the recording half's real words and its REDO LINE button); it is the picture on slides 1 and 4.
`plan/list-look-checkerboard.png` is kept as the picture he picked from.

## Half of it already exists: Frost Booth Sheet

The window's script list: DECIDED 2026-11-24 23:18, asked again with the three pictures sent full size and answered on the
question box: **the checkerboard edge** (`plan/list-look-checkerboard.png`: white list, checkerboard strip across the top).
The deck was rebuilt 23:24 with both picks, and again 2026-11-25 with piece 2 (slides 1, 2, 4, 5, 6, 8, 9). The mock-up
was redrawn to the checkerboard list in piece 2 and slide 2 now says in words what its photograph of Booth Sheet's own
(cream) window showed, so no picture in the deck shows a cream list. That photograph is set aside in
`plan/not-used/frost-booth-sheet-today.png`: it is a true picture of Booth Sheet, which stays as it is. Not picked:
cream, dark (`plan/list-look-dark.png`). (His clicked pick of earlier that day had been taken back; this one replaces it.)

`../FrostBoothSheet` (2026-11-23, his ask) already shows the line to play, hears each pluck (`boothsheet::HitFinder`),
checks the note (`judgeVotes`), counts and moves on after 9. It does not record, cut, save or play. **DECIDED 2026-11-24 23:18 (asked again on the question box, after his earlier clicks were taken back; he picked "Grow out of it"):** Frost Sampler grows out of Booth Sheet: its sheet, `HitFinder` and `judgeVotes` become the
recording half, included by path, with a list per instrument instead of one built-in `kLines`; Frost Sampler adds recording,
cutting, saving and playing. Never two recording windows. Booth Sheet stays installed and behaves the same (its lines move to data and its own check
must give the same results, below); the other way (Frost Sampler replaces it, Booth Sheet to the
attic) was offered and not picked.

FrostSuite's condition for the join (its session, 2026-11-24): `booth_sheet.hpp`'s `HitFinder` and `judgeVotes` by path only, never
pasted; when `kLines` becomes data, Booth Sheet's own lines stay in that data and its own check gives the same results
before and after; then tell the FrostSuite session so it updates both rows' uses in `suite.json`. **MET 2026-11-25 (piece 2,
below).** Still owed by the FrostSuite session, which alone edits `suite.json`: the FrostBoothSheet row's note that
`../FrostSampler/src` includes `booth_sheet.hpp` (`Sheet`, `kSheet`, `Line`, `judgeVotes`, `HitFinder`, `loudFor`,
`totalTakes`); Frost Sampler gets its own row when it has an Audio Unit (piece 3), with uses FrostBoothSheet, FrostTuner,
FrostSuite/kit/wav.hpp and FrostAcoustic.

"What note was this pluck" must have ONE owner. Until piece 2 there were two: Booth Sheet's `judgeVotes` (live: votes by
note name over 0.6 s, judged against the line) and the cutter's majority of three readings (offline, naming a note with no
line). **Since piece 2 there is one:** the cutter names no note. Its three readings are votes, and `frostsampler::judge`
(in `src/cutter.hpp`) hands them to Booth Sheet's `judgeVotes` against the line the pluck was played for.

## His picks (2026-11-24)

- **Hands-free**: it moves to the next note after 9 counted plucks; a wrong note or a clipped pluck is not counted, with the
  reason in words.
- **How many notes**: his "you chose based on how well you want it to be sampled". Picked: every string on its own at frets
  0, 3, 6, 9, 12, plus frets 15 and 18 on the B and high E (34 notes on a guitar, 9 plucks each: 3 soft, 3 medium, 3 hard).
  From the keyboard, no note up to the 19th fret is more than 1.5 frets from a recording. From the keyboard a key plays the string with the
  recording nearest that note (a tie goes to the lower fret); a click on the 3D model plays the string clicked, up to fret 13
  on the four low strings and 19 on the B and high E (within 1.5 frets of a recording); past that, the nearest recording. A banjo:
  its 4 long strings the same, the short 5th string open.
- **Slide later**: in the build after the first, before the resonator.
- **Grows out of Frost Booth Sheet** and **the checkerboard-edge note list** (both 2026-11-24 23:18, above).
- **A 3D model per instrument**, like the checkerboard Hagstrom in Frost Acoustic (made from his photos; credits asked first).

## Build order

1. **The cutter** (`src/cutter.hpp`). DONE 2026-11-24, graded below.
2. **Join Booth Sheet: the recording half** (`src/note_list.hpp`, `src/session.hpp`). DONE 2026-11-25, graded below: a
   list per instrument as data, counting, moving on after 9, the buttons, one note judge. His 17-minute Hagstrom take
   played in as if live comes out as the same one-shots the cutter test matches.
3. **The plugin in FL** (`src/recorder.hpp`, `src/player.hpp`, `au/`). BUILT 2026-11-25 on his word ("Build it"), graded
   below. First installed 2026-11-25 03:47; **the X and big-finish build (sha 723942c129da) is installed since
   2026-11-28 02:19Z** (FL closed; "Installed 2026-11-28" below). **In FL's plugin list since 2026-11-26 18:29 and in its Frost folders since
   2026-11-27 20:42Z; never opened in FL.** One bundle, two plugins:
   Frost Sampler Mic records on the mic's track, Frost Sampler plays what was recorded with Frost Acoustic's engine.
4. His other acoustic: photos, the 3D model, then he records it.
5. Slide, the resonator, the banjo.

## The cutter

`src/cutter.hpp`, namespace `frostsampler`: `Cutter::findPlucks` (every pluck: onset, 10 ms RMS peak, how long it sounds,
its note readings), `judge(pluck, line)` (the one note judge: the readings as votes through Booth Sheet's `judgeVotes`),
`Cutter::refusal(pluck, kind, line)` (why a pluck cannot be a one-shot of its kind on that line: too quiet, not the line's
note by `judge`, too short; `keep` is "no refusal"), `Cutter::cutPluck` (where its one-shot starts and ends),
`strengthWords` (soft / medium / hard by thirds of a group), `nameOneShots` (numbers, names and levels a list of
one-shots). Its numbers are `CutSettings`. `findPlucks` is four steps the recording session also runs one at a time while
he plays: `levels`, `floorOf`, `onsets`, `measure`. The readings are Frost Tuner's pitch finder
(`../FrostTuner/src/frost_tuner.hpp`, by path), taken 120, 300 and 600 ms after the onset, and for a HARMONIC every 20 ms
from 40 to 600 ms (`readNotes`; why is below). A clear reading up to 1400 Hz counts (Frost Tuner calls everything over
1250 Hz unpitched, but its search reaches 1333 Hz at 48 kHz, which covers a guitar's E6 harmonic). A line with a note
keeps a pluck only when one of its readings is that note IN ITS OWN OCTAVE: `judgeVotes` gives the name, and `judge`
adds the octave, because Booth Sheet counts a right name in any octave and a sampler cannot (the open low E and the
12th-fret E are two lines of one list).

It is the four scripts that cut the Hagstrom on 2026-11-23, kept in `reference/hagstrom-2026-11-23/` with their report
(`cut-report.txt`, the 189 one-shots now in `~/Music/FL Samples/My Acoustic Guitar`) and their event list (`events.json`).

**What was specific to that one take:** which pluck belongs to which line of the list. The scripts used a table of times
written by hand for that take (E2 from 0 to 61 s, and so on); `tools/cuttest.cpp` keeps it only as a stand-in. The cutter
does not know it and cannot sort a new instrument's take by itself: in the plugin, the line of the list he is on when he
plays is what says which note a pluck is meant to be.

```bash
cd ~/RiderProjects/FrostSampler
clang++ -std=c++17 -O2 -arch arm64 tools/cuttest.cpp -o tools/cuttest
tools/cuttest              # re-cuts the 17-minute take, grades every cut; nothing written, nothing played
tools/cuttest --control          # a pluck needs a 14 dB jump instead of 9: must FAIL
tools/cuttest --control-pitch    # the note read once at 120 ms, the scripts' way: must FAIL
tools/cuttest --control-keep     # Cutter::keep's muted floor 10 dB too high: must FAIL
```

2026-11-24: **7 ok, 0 failed**, and the same on 2026-11-25 after the note judge moved to `judgeVotes` (its seven checks
are now `tools/grade_hagstrom.hpp`, shared with the session test). The limits: every one of the 189 one-shots found again
in its folder with its start within 10 ms, its length within 10 ms and its level within 0.2 dB (after each group's own
offset, and no group offset over 0.05 dB), and exactly two strength words changed. Measured: worst length 5 ms, worst level
0.068 dB. `--control` fails 4 of 7, `--control-pitch` 3 of 7 and `--control-keep` 1 of 7 (9 palm mutes go missing), so
the check can tell.

Three changes came with the one judge (2026-11-25), in the cutter test and the session test alike:

- **A second real pluck added: a soft E5 at 667.82 s.** The scripts dropped it twice over: their table of times began
  the E5 part at 668 s, 0.18 s after it, and their one reading heard A2 (the sixth below). The three readings are A2 and
  E5, and its spectrum peaks at 661 Hz with 1320 Hz above it, the same as the E5s at 675 and 681 s. The test's table now
  starts the E5 part at 667.5 s. That moves the E5 at 685.77 s from soft to medium.
- **The octave is checked.** The line's note has to be read in its own octave at least once. Measured on the take: 104
  of his 105 notes have such a reading; the same 105 plucks name the octave ABOVE their own 0 times (so an open string
  is never taken for its 12th fret) and the octave BELOW 5 times (the finder's slips go down, so about 1 in 20 plucks
  played an octave too HIGH for a line would still pass). Reading notes more often was tried and is looser, not tighter
  (17 and 3 instead of 5 and 0), so notes keep three readings.
- **A harmonic's note is read every 20 ms, not three times.** The scripts never checked a harmonic's note. Checked
  with three readings, a weak E5 harmonic he really played (963.35 s) is refused: it reads A3 and A2, because a weak high
  harmonic flips between its note and notes a twelfth and more below. Read every 20 ms from 40 to 600 ms, E5 turns up in
  4 of its 17 clear readings. With the octave checked, harmonics played for another line do not get through: his B3
  harmonics on the E4 line, B5 on the E5 line and E5 on the B5 line all count 0 (`sessiontest` holds that).

**Two plucks are refused by that judge and kept by hand**, because the finder never reads their note in its own octave:
a C#5 at 654.85 s (read C#4, B1, C#4) and a weak B5 harmonic at 994.08 s (15 clear readings, mostly G and A; the name B
only as B3 and B1). In the plugin that is "HEARD C#4, an octave under C#5: not counted." and the +1 TAKE button; both
tests keep those two by hand (`hagstrom::kKeptByHand`) and say so when they run. 2 of his 191 plucks.

The first pluck added (2026-11-24): a real E4 at 469.68 s that the scripts dropped (their one reading heard A2; Frost Tuner's three read A2, E4,
E4, and an FFT puts it at 327-328 Hz). It was stopped by hand about 0.8 s in, so its one-shot is 1.37 s and ends hard. That
moves one E4 from medium to soft. Still dropped, like the scripts: an E4 at 472.83 s at -40.2 dB, under `Cutter::keep`'s -40 dB floor
for a note. Later: a "stopped early" flag for a pluck cut short.

On the way, the first version (Frost Tuner's reading at 120 ms alone) missed 10 of the 189: at the start of a pluck it can
read an octave or a fifth low (544.5 s: C3, then G4, G4), and the E6 harmonics sat over its 1250 Hz top. Both fixed above.

## The recording half (piece 2)

`src/note_list.hpp` and `src/session.hpp`, namespace `frostsampler`, header-only, no Apple code. Booth Sheet's code is
included by path (`../FrostBoothSheet/src/booth_sheet.hpp`), never copied.

**The lists are data.** A list is Booth Sheet's own kind of sheet: `boothsheet::Line` for each line, and the new
`boothsheet::Sheet` (id, instrument, lines, count; `kSheet` is Booth Sheet's own 30 lines, word for word, and its counting
functions take any sheet). On top of each line a `NoteList` says what kind of sound it is, where its one-shots are filed,
and which string and fret it is. `allLists()` gives three:

- `booth-sheet-2026-11-23`: Booth Sheet's own list, read from its header as it stands (30 lines, 169 takes).
- `guitar-34`: his pick. 6 strings at frets 0, 3, 6, 9, 12 plus 15 and 18 on the B and high E = 34 notes, 9 plucks each,
  then the plan's mutes, body hits, noises and harmonics, which are Booth Sheet's own 17 lines read from its header
  (51 lines, 358 plucks). A note two strings hold (E4: G string fret 9, open high E) is two lines under two file names
  in the one pitch folder.
- `banjo-21`: 4 long strings the same way, the short 5th string open. Notes only. Open G tuning is assumed; if his is
  tuned another way it is five numbers in `kInstruments`.

A new instrument is one row of `kInstruments` (its strings as MIDI notes): no code.

**Where the sounds are filed is Frost Acoustic's layout,** because its engine is what plays them: `1 Notes/<pitch>/`
for plucked notes, `2 Palm mutes`, `3 Chk (muted strums)`, `4 Body hits`, `5 Noises (squeaks, scrapes, taps)`,
`6 Harmonics`, file names ending `NN (soft|medium|hard).wav`. The folder names and the note-name reader come from
`../FrostAcoustic/src/acoustic.hpp` and `bodies.hpp` by path, and `sessiontest` checks every line of every list against
them. A guitar's standard tuning is read from Frost Acoustic's Hagstrom row, not typed again.

**The session** (`Session`): `feed()` takes the sound in blocks and keeps the whole take. Each pluck is found, measured and
judged ONCE, while he plays, by the cutter's own steps against the line he is on, and says in words what happened
("HEARD C3, 4 cents sharp. Take 4 counted.", "HEARD D3. Wanted C3: not counted.", "TOO LOUD, it clipped: not counted.",
"HEARD E2, an octave under E3: not counted.", "Rang 0.5 s. Let it ring 1.0 s: not counted.", "Too quiet (-43.0 dB, it
needs -40): not counted.", "E2 has its 9. REDO LINE to play it again: not counted."). A sound too quiet to keep is told
as that, never as a wrong note, and `lastLoud()` is the pluck whose words belong on the window: the newest one judged
that was not just such a sound, or the one a button last changed. A line never holds more plucks than it
asks for. A line that has its plucks sends it to the next line that still needs some (and if he has already plucked
again before the window moved, that pluck is the new line's first); when none does, the list is finished. Once no line
owes a pluck the sound stops being kept 8 s later (the longest a one-shot can be), until UNDO TAKE or REDO LINE makes a
line owe again. `cut()` then files exactly the counted plucks:
it finds each one again in the whole take to set where it starts and ends. So the count on the window and the sounds in
the folder are the same plucks, by construction.

The buttons: `back`, `next` (skip), `goTo` (a click on a line), `undoTake` (the pluck he just played if it is still
ringing, otherwise the last pluck counted, wherever it is, and it goes to that line; with nothing to take back nothing
changes), `plusTake` (count the refused pluck whose words are on the window anyway, if it was played for this line),
`redoLine` (this line again from nothing, a pluck still ringing included), `pause` / `resume` (sound is not kept while
paused, and no one-shot crosses the join), `startOver` (a pause stays a pause). His pick stands: a clipped pluck is not counted (`Options::keepClipped` is off; the
Hagstrom test turns it on because that day's cut kept clipped body hits and marked them).

A note is judged about 1.25 s after it is plucked (it must ring 1 s to count), a mute or a body hit after 0.4 s.

**Three things measured on the way, each of which changed the design:**

- Booth Sheet's `HitFinder` cannot do the counting. On the 17-minute take it hears 364 plucks where the cutter finds 302,
  and they disagree on 132. Only the cutter's plucks become sounds, so the cutter counts; `HitFinder` (by path, in the
  session as `hits`) is the instant "something was played" and the level meter.
- The room's noise is not known until a take is over. The cutter's figure is the level 10% of the WHOLE take is quieter
  than (-65.1 dB on that take); while he plays, that figure drifts between -65.9 and -62.4 dB as notes ring over each
  other, and a quiet G3 at 332 s was judged "rang 0.5 s" live though the whole take says 1.4 s. So live the session keeps
  the lowest that figure has been since the first second (-65.9), and where a sound ends is set at the end from the whole
  take. Digital silence (a track not armed yet) is left out of the figure.
- **The room, after the review (2026-11-25, round 2).** Four changes, each with a check in `sessiontest` ("THE ROOM"):
  - It starts from a room of -60 dB (`SessionOptions::startFloorDb`) and goes down from there as soon as something
    quieter is heard, so a pluck in the first 0.05 s counts and rings as long as it does in the plain session (it used
    to be refused: the room was whatever was sounding). Before a room has been heard, any sound that is not digital
    silence wakes the session, so the kept take is the same as before: still 189 + 2 of his plucks, sample for sample.
  - The room is learned while it is quiet too (every 10 quiet steps), not only from sound that was kept.
  - START OVER keeps the room it has learned. Pressed while his 4th E2 still rings, the next pluck's length comes out
    within 0.05 of the plain session's, and the room figure does not go up.
  - A room that gets LOUDER (a fan comes on) is seen: the quietest 1% of the last 30 s standing more than 6 dB over the
    learned room raises the figure by that much until it falls back. On his take that 1% figure rose at most 2.6 dB
    from playing alone (the 10% figure rose 11 dB, which is why it is the 1% one), so 17 minutes of his playing never
    read as a louder room. Checked: 20 s of room, then 120 s 15 dB louder (keeps under 50 s of the fan, and listens
    only); when the fan stops, his E2s count and the figure comes back within 1.5 dB. And (round 3) his nine E2s played
    OVER that fan: 8 of 9 count, each within 30 ms of the same pluck's quiet-room length; his softest (peak -35 dB, about
    12 dB over the fan) is lost under it. With the louder-room figure cut out it would count, but the whole fan would be
    kept and judged as sound, so the window says it instead: "The room got about 15 dB louder (a fan? an air
    conditioner?). A soft pluck can be lost under it: play a little harder, or turn it off." and "The room is quiet
    again." when it stops (rectest).
  - The cutter's look-back for a pluck's start now reaches the first steps of a take, so a pluck at 0.05 s is cut from
    where it starts (within 10 ms), not 0.1 s late.
  One thing left: where a sound ENDS is still set at the end from the whole take's room, so plucks played under a fan
  may be cut a little long.
- With that, live and whole-take see the same plucks almost everywhere: of 308 heard live, 267 start on the same 10 ms
  step as in the whole take, 35 within 0.31 s, and 6 are heard only live: 5 quieter than -50 dB, and the second half of
  one pluck (685.5 s) that is split in two live. That half is the one counted; `cut()` finds a counted pluck by the
  nearest start, or else inside the pluck that holds it.

```bash
cd ~/RiderProjects/FrostSampler
clang++ -std=c++17 -O2 -arch arm64 tools/sessiontest.cpp -o tools/sessiontest
tools/sessiontest                        # the lists, every button on real plucks, then the whole take as if live; ~40 s
tools/sessiontest --control-count        # the list asks for 8 G2, not the 9 he played: must FAIL
tools/sessiontest --control-note         # the list's first line asks for F2, not E2: must FAIL
tools/sessiontest --control-harmonics    # a harmonic read three times, not every 20 ms: must FAIL
tools/sessiontest --control-hands        # the two +1 TAKE presses left out: must FAIL
tools/sessiontest --control-seed         # the room starts unknown, as before round 2: the early pluck must FAIL
```

2026-11-25: **52 ok, 0 failed**; **57 ok** at 03:40 with the five checks added after the review (ten minutes of a quiet
room keep 12 s, and ten more after the plucks add 11.8 s; a 30-second cap pauses at 30.0 s and refuses to resume; 3 E2
already in the folder make the next one "Take 4" and REDO LINE throws all of them away; a line full from before is
skipped). The controls fail 1, 6, 6 and 4; with the quiet-spell line cut out on purpose both quiet checks fail. The take is played in as if live in blocks of 256 samples, against the list as he played
it that day (`asPlayed()` in the tool: his order, how many plucks of each, C#3 and D#3 in turns; it is the one thing in
the test that belongs to that take). No line button is pressed: the session counts and moves down all 32 lines by itself.
The only presses are two +1 TAKE, on the two plucks above. Result: all 189 reference one-shots, in their folders, starts
and lengths within 10 ms (worst 5 ms), levels within 0.2 dB (worst 0.068 dB), plus the two real plucks the scripts
dropped; 191 counted, 191 cut; the same 191 sample for sample when the take comes in blocks of 208 (FL's) or 4096.
`--control-count` fails 1 check (one G2 goes missing), `--control-note` 6 (the session never leaves line 1),
`--control-harmonics` 6 (it stops at the weak E5 harmonic) and `--control-hands` 4 (it stops at the C#5).

Before the take the tool checks the lists (Booth Sheet's own read from its header, the guitar's 51 lines, the banjo's 21
against Frost Tuner's BANJO row, each filed where Frost Acoustic reads) and the buttons on real plucks from the take,
pressed slowly AND 0.7 s after a pluck: UNDO TAKE, REDO LINE, +1 TAKE (with a finger noise after the refused pluck, and
with another line's pluck on the window), a wrong octave (his open E2 on the guitar list's E3 line: 0 of 5 counted),
wrong harmonics, a clipped pluck, a full line, PAUSE, NEXT / BACK / a click on a line, START OVER (also while paused), a
G2 played 1.15 s after the ninth E2, the end of the list; and the guitar's list and Booth Sheet's own list each played
the take's first three notes (nine, nine, nine, then on to line 4).

Booth Sheet itself: `booth_sheet.hpp` gained `Sheet`, `kSheet` and the sheet-taking `totalTakes` / `takesDone`; nothing
was renamed or removed. Its `sheettest` prints the same 21 lines before and after (diffed), its plugin built from the
edited header into a scratch folder passes `hosttest` 17/17, and the installed plugin was not touched (FL Studio was
open): the installed copy is still the 2026-11-23 build, which behaves the same.

`node ../FrostSuite/tools/suite-check.mjs --only FrostSampler` and `--only FrostBoothSheet`: GREEN, 2026-11-25. It does
walk this folder (an `au/` folder is enough, even empty): in a scratch copy, Booth Sheet's `judgeVotes` and `HitFinder`
pasted into `src/` are caught as COPY and a local WAV writer as TWIN. It still cannot see a rule that was re-typed in
other words. The whole-suite run went RED and GREEN that night with other sessions' new plugins, never on this one:
RED at 00:15 (Frost Synth Bass not registered, and 8+ lines of its window shared with Frost Bass's) and at 00:50 (Frost
Acoustic Bass not registered), GREEN at 00:53 and at 01:09 once both were in `suite.json`.

## The plugin (piece 3)

**One bundle, two plugins** (`au/build/FrostSampler.component`, built by `au/build.sh`):

- **Frost Sampler Mic** (effect, `aufx FSmM FrML`): goes on the mic's mixer track. Sound passes through untouched.
  Its window is the recording window.
- **Frost Sampler** (instrument, `aumu FSmp FrML`): goes in the channel rack. It plays an instrument the Mic face saved,
  from the keys, and reads the folder again by itself whenever the Mic face saves.

Why two: FL sends a mic's sound to mixer tracks only and notes to instrument channels only (its manual's routing page:
instrument channels feed mixer tracks, never the other way; Image-Line's forum also has AU plugins not receiving MIDI
as effects). That was looked up, NOT tested in his FL: it needs FL to scan a plugin. The two faces work either way.

**The recorder** (`src/recorder.hpp`): the audio thread mixes each block to mono into a ring and does nothing else; a
worker takes the ring every 10 ms and feeds the `Session`; the window's buttons are queued presses the worker runs in
order; the window reads a `Snapshot`. Only the worker touches the session.

**Saving** (PLAY IT, never on the audio thread): every counted pluck cut, levelled (its group's loudest at -1 dBFS),
faded in 2 ms and out 30 ms, written by the suite's one writer into `~/Music/FL Samples/6 My Recordings/<instrument>/`
in Frost Acoustic's folders, with the sitting's take in `0 Full takes` and a `Frost Sampler.txt` that says which list it
was recorded from and lists every file written, each with the SITTING that wrote it. Taking the plugin off the track
with plucks no save holds saves them on the way out.

**Several sittings, one instrument** (added 2026-11-25 after the review found a second sitting under the same name
wrote over the first's files): a sitting is everything from the plugin starting (or START OVER) to the next START OVER.
A save touches only its own sitting's files: one it no longer makes is MOVED into `_replaced <time>`, never deleted;
another sitting's files are never written over or moved, and its own are numbered after them (`E2 04 (soft).wav` after
three). When a sitting starts on a name that already has sounds of the same list, those count toward each line: the
window says so ("already holds 13 of this list's plucks from before"), full lines are skipped, and it carries on. REDO
LINE throws a line's earlier takes away too (the save moves them to `_replaced`). A folder recorded with another list,
or holding sounds Frost Sampler did not make, is refused before anything is written, and the window says why as soon as
the name is typed. Soft, medium and hard are named within each sitting (each sitting's own loudest at -1 dBFS).

**What is kept** (added 2026-11-25: it used to keep every second from the moment it loaded): nothing while the room is
quiet. Until something sounds 12 dB over the room, and again after 12 s with nothing over it, the sound is only looked
at (meter, room noise) and its last second held; the next sound opens a new stretch of the take with that second in
front of it. Ten minutes of a quiet room keep 12 s (sessiontest). A track sending digital silence keeps nothing. Since
2026-11-29 the take is a file as it is played ("The take on disk" below): it stops only at what one 24-bit WAV holds
(about 8 hours 17 minutes at 48 kHz; the pill says FULL) or when the disk has under 2 GB free (the pill says DISK FULL);
either way the window says why and to PLAY IT, then START OVER.

**The player** (`src/player.hpp`): Frost Acoustic's `Engine` and its own `load()` by path, on a body row made at run
time from the list. Its knobs are Frost Acoustic's own (`kAcParams`). Notes sit on C2 to B6, each key playing the
nearest recorded pitch; mutes, body hits and noises on C1 up, one key a line; harmonics on C7 up in pitch order (these names put middle C
at C4; FL's piano roll calls the same keys C2, C6, C8 and so on, one octave higher). His
pick "a tie goes to the lower fret" is kept: where two strings hold one pitch the key plays the lower fret's takes, and
the other string's are set aside by name for the click on the 3D model.

**The windows** (`au/SamplerMicView.mm`, `au/SamplerView.mm`, their shared base `au/fs_view.mm`): drawn in code on the
kit's ink, 13 pt or more everywhere. The recording window is the mock-up: NOW PLAY, the neck with a ring on the string
and fret (a drawing until the instrument has a 3D model), a box a pluck, the last two things it said, the mic's level,
the checkerboard-edge list, BACK / UNDO TAKE / +1 TAKE / REDO LINE / NEXT / PLAY IT / START OVER (two clicks). A muted sound on the strings
gets an X at the nut on each muted string, as a chord chart marks one (a palm mute: its one string; a chk: all six;
body hits and noises none), with "X = THE MUTED STRING" over the neck. When every line has its plucks, the neck gives
way to the big finish: a checkerboard frame, a big tick, ALL DONE, the instrument's name and how many plucks are saved
or waiting for PLAY IT (his picks of 2026-11-27). A click
on RECORDING pauses; a click on the name renames the instrument; a click on the list's name (an arrow in its box while
it can) steps through the lists while nothing is counted in this sitting. The player's window is its keyboard: full keys make a sound (only what was recorded: an
unrecorded extra or harmonic is an outline and is not named), a sounding key gets a white bar and a thick frame, a click on a key plays it, the arrows step through the instruments that have been saved.
Photographs of both, taken by the host test: `renders/`.

```bash
cd ~/RiderProjects/FrostSampler
clang++ -std=c++17 -O2 -arch arm64 tools/disktest.cpp -o tools/disktest
tools/disktest [--long] [--small-disk]   # the take on disk = in memory, kills mid-take, two Mics, left-overs; --long 70 min, --small-disk a 1 GB image
tools/disktest --control-disk     # one sample changed on its way into the file: must FAIL
tools/disktest --control-locks    # left-overs looked for without the locks: must FAIL
tools/disktest --control-memory   # nothing let go: must FAIL
clang++ -std=c++17 -O2 -arch arm64 tools/rectest.cpp -o tools/rectest
tools/rectest                 # the take through the recorder's threads, saved to a scratch library, read back, played; ~40 s
tools/rectest --control-gain  # the files written without their gain: must FAIL
tools/rectest --control-key   # a key asked for the wrong take: must FAIL
NOINSTALL=1 au/build.sh       # build the bundle; without NOINSTALL it installs (ask him first)
clang++ -std=c++17 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/hosttest
tools/hosttest au/build/FrostSampler.component renders   # the BUILT bundle as a host loads it; windows off screen, silent
EXTRA=-DFS_POP_CONTROL OUT=/tmp/popcontrol/FrostSampler.component NOINSTALL=1 au/build.sh && tools/hosttest /tmp/popcontrol/FrostSampler.component /tmp/pc   # the ALL DONE pop switched off: its two checks must FAIL
clang++ -std=c++17 -fobjc-arc -arch arm64 tools/close_check.mm -framework AudioToolbox -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/close_check
tools/close_check au/build/FrostSampler.component [--at-once]
node ../FrostSuite/tools/suite-check.mjs --only FrostSampler
```
The test tools find the take and the reference beside their own folder: run them in place. A copy run from another
folder reports "matched 0/0" and failures that are not real.

2026-11-25:

- **rectest 22 ok** at 03:40 (its three controls fail 1 each; `--control-sittings` saves a second sitting under the
  first's name the old way and loses 13 of its 14 files). Three sittings under one name keep every earlier file byte for
  byte, number after each other, and a banjo list on a guitar folder is refused before anything is written. The whole take through the ring and the worker comes out as the same
  189 + 2 one-shots, 0 samples dropped. Saved and read back, the files stand beside HIS OWN 189 one-shots of 11-23 (the
  files in My Acoustic Guitar, read only): lengths the same to 0.00 ms, peaks to 0.000 dB, every one faded in and out.
  Frost Acoustic's engine plays the saved folder (14 pitches, soft and hard takes by velocity, F#2 from G2); the guitar
  list's tie between two strings goes to the lower fret.
- **Round 2 of the review (later the same night), on the built bundle** (NOT the installed one): see "The run after
  round 2" below for the numbers. Window changes: "ring out" only on lines that ring; body hits say ON THE BODY, NOT THE
  STRINGS (before any muted-strings words); a harmonic is a DIAMOND on the fret wire with TOUCH OVER FRET n, a fretted
  note a ring between the wires, the banjo's short string drawn from its own peg at the 5th fret with its open note on
  that peg; the list shows whole rows only (a row that does not fit at the bottom is not drawn half); the "grown from
  Frost Booth Sheet" line is gone. Player: a dot on each key that has its own recording (dark on white keys, white on
  black keys), and the NOTES bracket says "a dot is a recording, every other key plays the nearest one". Folder names
  collapse runs of spaces and stop at 60 bytes without cutting a letter in half.
- **Round 3 of the review (13:20-13:50), on the built bundle:** a sample-rate change says why on the window ("FL changed
  its sample rate, so nothing new is kept. PLAY IT saves what you have, then START OVER goes on at the new rate.") and
  the corner says "waiting for START OVER" (a full take: "this take is full", no minutes left); the banjo neck's dots sit
  between strings and at a banjo's frets (3, 5, 7, 10, 12, ...); a list heading is drawn only with its first row whole
  under it; "take 1 of 5" never breaks across lines; the player says how its note names line up with FL's: "Names here:
  middle C is C4, the low E string E2. FL's piano roll names each key one octave higher (C5, E3)." Every Frost plugin
  names notes this way (Bass, Piano, Strings, Synth Bass, Acoustic Bass, Booth Sheet), so the player keeps it and says it.
- **hosttest 28 ok** at 03:40 on the built bundle (its control, a bundle built with `EXTRA=-DFS_TEXT_CONTROL`, fails 5,
  the player's window among them; the two new checks: switching lists with sound coming in keeps 0.60 s, and a list
  click after plucks are counted is refused in words; the player draws exactly the 60 keys that have sound): both
  faces load; his nine E2 through the plugin count nine and move on; the sound comes out exactly as it went in; a wrong
  note is refused in words on the window; the buttons clicked where they are drawn; PLAY IT saves; a saved project
  brings back the name and the list; the player finds the saved instrument, plays it (rendered peak 0.35) and reads it
  again after a second save; every line of every list drawn with no word under 13 pt, cut, or on another.
- **close_check 8 ok** (10 with `--at-once`): both windows' timers stop however a host lets go.
- suite-check GREEN for FrostSampler and the whole suite (02:40), and `--only FrostSampler` GREEN again at 03:40; both
  faces are rows in `suite.json`, written by this session because no FrostSuite session was listed to report to.
- **Installed 03:47** (a first install, with FL open, as SUITE.md allows): `auval -a` lists `aufx FSmM FrML - Frost:
  Frost Sampler Mic` and `aumu FSmp FrML - Frost: Frost Sampler`, no "Cannot open"; `auval -v` on each: AU VALIDATION
  SUCCEEDED.
- NOT run: anything inside FL (no window opened there, no note played into it).

Three things the tests caught while it was built:

- Handed two seconds of sound at once (a worker that stalled), the session judged late and the count drifted: 169 of
  191. `Session::feed` now works through whatever arrives in fixed 50 ms steps, so its answer does not depend on how the
  sound arrives (the same 191, sample for sample, in blocks of 208, 256, 4096 or two seconds).
- AppKit's `monospacedSystemFontOfSize:weight:` returned NO FONT 77 times in one host-test run, and a nil font throws
  inside the drawing, which in FL takes FL down. Both windows now ask for Menlo by name with fallbacks; a font is never nil.
- Long cues and places ("PALM MUTE E", "high E string, touch over the 5th fret") were shrunk under 13 pt: they wrap now,
  and a list row grows a line when its place needs two.

### The last run (after round 3), 13:47-14:14, every tool in place on a fresh build

`NOINSTALL=1 au/build.sh` and freshly compiled tools, each run from `tools/` in place (the machine was at load 160-200
from other sessions, so it took 27 minutes):

- **cuttest 7 ok** (controls `--control-keep` fails 1, `--control-pitch` fails 3).
- **sessiontest 62 ok** (controls: count fails 1, note 6, harmonics 6, hands 4, `--control-seed` 1). Mutations, each
  restored from a copy and byte-compared: the room not carried over START OVER fails 1; the louder-room figure cut out
  fails both fan checks.
- **rectest 24 ok** (gain, key, sittings each fail 1). New: the sample-rate words, and the louder-room words coming
  and going. (After round 2 it had failed 2 for one reason: it expected the old folder name with two spaces.)
- **hosttest 41 ok**, and 41 ok four runs in a row before. It steps through every line of all three lists checking
  each line's words and neck mark by kind (guitar: 6 harmonics, 28 fretted notes, 4 body hits, 2 noises; banjo: 16
  fretted notes and the short string's open line; too FEW checked is a failure), the player empty, its dots, no list
  heading without its row (128 drawings), and no photograph showing "NO SOUND IS COMING FROM FL". Controls: the
  `EXTRA=-DFS_TEXT_CONTROL` bundle fails 7; the harmonic diamond mutated to a ring fails 2; the old heading rule put
  back fails 1 (12 lone headings). Sources restored from copies, byte-compared, no MUTATION left.
- **close_check 8 ok**, 10 ok `--at-once`. Booth Sheet **sheettest 21 ok**.
- **suite-check `--only FrostSampler` GREEN.** The whole suite is RED at 14:14 with 2 findings from other plugins'
  work in progress: Frost Vocals' new "Deep Voice" face not in `suite.json` (its Info.plist changed 13:35), and 10+
  lines shared between Frost Piano's and Frost Synth Bass's `tools/statecheck.mm` (Piano's changed 13:41).
- Photographs: `renders/` (25), each looked at full size.
- NOT run: the installed copy (older), anything inside FL.

### 2026-11-27: the muted-string X and the big finish (his picks), on a fresh build

`NOINSTALL=1 au/build.sh` (binary sha1 `723942c129da`), every test recompiled and run in place, after three review
rounds (round 3, the last, said NO only on the install and the take on disk, both waiting on him, and on five small
window points, all fixed here):

- **hosttest 49 ok.** The kind sweep checks every muted sound on the strings for its Xs (guitar list and Booth Sheet's
  list: 5 each, a palm mute 1 X, a chk 6, never "OPEN STRING"). The finish cases:
  - a folder holding the whole list: "All 189 plucks are saved in its folder", the pill NOT RECORDING and nothing kept,
    no mic meter under the frame, "nothing left to record"; every click answers (START OVER once, PLAY IT, +1 TAKE,
    UNDO TAKE "Nothing to take back", the pill "Click a line, then REDO LINE"), and +1 TAKE, REDO LINE, NEXT, UNDO TAKE
    and PLAY IT are drawn dark (lightness and outline, no hue);
  - a full line clicked there: THIS LINE IS DONE, "Line 12 has its 9 plucks. REDO LINE records it again." (+1 TAKE dark),
    and REDO LINE listens again;
  - the guitar list played to its end with 9 not saved: "9 new plucks recorded, not saved yet." and one big white PLAY
    IT in the frame (the bar's stays outlined); a click on it saves: "All 358 plucks are saved in its folder.";
  - NEXT past the last line with 18 lines owed: WHAT NOW, "18 LINES / LEFT", the list header "3 of 21 done", "NEXT goes
    to the first: line 4, B3.", and NEXT goes there.
  **Controls:** the 11-25 installed bundle fails the 10 new or changed checks (39 ok); a bundle built with
  `EXTRA=-DFS_SWALLOW_CONTROL` (round 2's regression: every click's reply hidden on the finish) fails only the click
  check (48 ok).
- `src/session.hpp`: with nothing owed and nothing ringing, the session stops keeping sound (it said RECORDING for ever
  beside ALL DONE before); a rename that leaves a line owing wakes it. **sessiontest 62 ok** (controls count, note,
  harmonics, hands all fail), **rectest 24 ok** (controls gain, key fail). Run after that edit; later edits were window only.
- **close_check 8 ok, 10 ok `--at-once`** (the flag goes after the bundle path). suite-check `--only FrostSampler` GREEN.
- The frame is whole 16 pt squares only (40 x 18 of them, 640 x 288), centred where the neck was (corners looked at 2x).
- Photographs: `renders/11-palm-mute.png`, `12-chk.png`, `21-all-done.png`, `21b-finished-not-saved.png`,
  `21c-finished-saved.png`, `21d-past-end-lines-owed.png`, `21e-full-line-clicked.png` (each looked at full size).
- Not done: a pop or grow animation on ALL DONE (offered as a later choice; it is drawn still).
- Installed 2026-11-28 02:19Z with FL closed; on the installed copy auval passes on both faces, close_check 8 and 10 ok,
  hosttest 49 ok ("Installed 2026-11-28" below). Not yet opened in FL.

## The take on disk (2026-11-29, his pick "Full: no limit + crash-safe")

`src/take_file.hpp`. Each Frost Sampler Mic keeps its take in a file of its own, `~/Music/FL Samples/6 My Recordings/
.Frost Sampler takes in progress/Take-XXXXXX.fstake` (a dot folder: hidden in Finder and FL's browser), written by the
worker thread only, never the audio thread. The file is a 16 KB head (the instrument's name, the sitting, the list, the
rate, when it began, how many samples are fully written) and then the raw samples: it is mapped into memory, so the
session reads it exactly as it read the vector before, and a sample is in the file the moment it is kept. It is not a
WAV on purpose: the suite has one WAV writer (`kit/wav.hpp`), and a second one that keeps its header current would be
its twin.

- **No 60-minute cap.** The most is what one 24-bit WAV holds (the full-take save is one), about 8 h 17 min at 48 kHz.
  Under 2 GB free on the disk it stops within 5 s of sound and says so; space is set aside 64 MB at a time
  (`F_PREALLOCATE`) before a sample goes in, because writing into a mapped file the disk cannot hold kills the process,
  and in FL that would be FL.
- **Memory stays small.** Every 30 s the part older than the last minute is written out and let go: a 17-minute take
  held at most 14.7 MB of the file in memory (it used to hold all 187 MB), 70 minutes at most 16.5 MB.
- **Crash-safe.** FL killed mid-take (SIGKILL, nothing tidied) leaves the file; the next Frost Sampler Mic finds it and
  says so on the window, in words: what was being recorded, when, how long. **KEEP IT** writes it through the suite's
  writer as a 24-bit WAV in `6 My Recordings/0 Recovered takes/<instrument> <date> <time> (recovered).wav`, checks its
  size, and only then removes the take file; **NOT NOW** leaves it, and the next Mic asks again. Several are offered
  oldest first ("N more after it").
- **Two Mics never share a file.** Each Mic's file is its own (`mkstemps`) and locked (`flock`) for as long as it lives;
  a left-over is only a file whose lock is free, so a Mic recording in another FL is never offered. A Mic closed
  cleanly removes its file; one closed with plucks no save holds saves them on the way out (as before) and keeps its
  file only if that save failed.
- **Same sound, sample for sample.** The 17-minute take fed as if live: the take on disk is the take in memory to the
  sample (read through the map and straight off the file), and the cut gives the same 191 one-shots, every sample of
  each. `FROST_SAMPLER_TAKE_IN_MEMORY=1` keeps it in memory as before (60 minutes at most).
- Also fixed on the way: after FL changed its sample rate with a take held, START OVER went on at the OLD rate; it now
  starts the new sitting at FL's rate.

The ALL DONE pop (same day): when a pluck he counts in this sitting finishes the list, the finish pops once, 0.9 s: the
checkerboard frame springs from 80% to full size, the tick pops in, ALL DONE grows in, and two white rings ripple out from the tick inside the frame, thinning and fading (squares flying out sat inside the letters mid-pop, so they went). Not on opening a project or naming a folder that is already
done, never with Reduce motion on, and once it ends the picture is the still finish to the pixel. Its film:
`renders/pop.mp4` from the host test's frames.

## What is left of piece 3, and what piece 4 needs

1. **FL's scan: DONE.** On 2026-11-25 two headless Plugin Manager scans (`open -g -n .../PluginManager.app --args
   -deepscan`, SUITE.md's route) sat idle and wrote nothing, and he declined computer use on the Plugin Manager (do not
   ask again); he said he would run FL's scan himself. FL's database has both faces since **2026-11-26 18:29**
   (`Installed/Effects/AudioUnit/Frost Sampler Mic.fst`, `Installed/Generators/AudioUnit/Frost Sampler.fst`). They
   were copied with `cp -n` into `Effects/Frost/` and `Generators/Frost/` on **2026-11-27 20:42Z** (byte-identical to
   FL's; control: `Frost Booth Sheet.fst` and `Frost Acoustic.fst` beside them). A second `Installed/Effects/AudioUnit/
   Frost Sampler Mic 2.fst` + `.nfo` (2026-11-25 15:01, the same plugin ID) is FL's own and is left alone. The
   reinstall: asked on 2026-11-25 21:12Z whether to close FL for it, he said **"Later"**; it happened anyway on
   2026-11-27 at 20:01Z with FL closed, by the restarted Frost Bass session ("Installed 2026-11-27" below), and the X
   and big-finish build on 2026-11-28 02:19Z ("Installed 2026-11-28" below). A
   REINSTALL from here on needs FL closed (`build.sh` refuses under OsxFL).
2. **The first time in FL** is the real test of the two faces: Frost Sampler Mic on the mic's mixer track, Frost Sampler
   on an instrument channel. Nobody has seen either window in FL or played a note into it live.
3. (Solved in round 2: the plugin starting and START OVER no longer need a breath before the first pluck; "The room,
   after the review" above.)
4. **DONE 2026-11-29: the take is on disk** ("The take on disk" above). What this item said before: the take is held in memory while he plays (11.5 MB a minute of PLAYING now: quiet is not kept; at most 60
   minutes). Streaming it to disk with `frost::wav::Writer` while recording is not written. **He said yes to it on
   2026-11-27.** Why it is its own piece: the session's live judging and the end cut read the take from memory
   (`Session::x`, from each stretch's start), and `closeStretch()` trims its tail, so only `db.size() * hop` samples
   are final at any moment; a take that survives a crash needs its WAV header kept current while it grows, which
   `kit/wav.hpp`'s `Writer` (FrostSuite's file) cannot do today; and two Mic instances in one FL must never touch
   each other's file.
5. **Zones by string.** Frost Acoustic's engine has one zone a pitch. The keys already follow his pick (the lower
   fret), but "a click on the model plays the string clicked" needs the engine to play a named string's takes; the file
   names carry the string and fret, `LineInfo::string` / `fret` say it in data, and `Recorded::otherString` lists them.
6. **The 3D model** (piece 4): his photos, then Meshy credits he has to say yes to first. Until then the recording
   window draws a neck.
7. The player repeats Frost Acoustic's five knob-to-engine lines (`SamplerAU.cpp takeKnobs`); they belong in one helper
   in `FrostAcoustic/au/ac_params.h` that both call, which is that plugin's file to change.

## Not done yet

- **The 2026-11-29 build is NOT installed.** `au/build` (binary sha e21753a69c4e: the take on disk, crash recovery,
  DISK FULL, the ALL DONE pop) passed `hosttest` 61 ok, `disktest` 25 ok (its three controls each fail),
  `sessiontest` 62, `rectest` 24, `cuttest` 7, `close_check` 8 and 10 `--at-once`, and the suite check is green. He said
  "I'll close FL now", but FL was still open 20 minutes later, so the installed plugin is still the 2026-11-28 build.
  To install it: with FL closed (`pgrep -x OsxFL` empty), copy `au/build/FrostSampler.component` over
  `~/Library/Audio/Plug-Ins/Components/FrostSampler.component`, then run `auval -v aufx FSmM FrML` and `auval -v aumu FSmp FrML`.

- **Installed (the X and big-finish build, sha 723942c129da, since 2026-11-28 02:19Z), `auval`-passed and in FL's
  plugin list and Frost folders, but never opened in FL** (item 1 above). Nobody has seen the X or ALL DONE in FL. Everything above was run by tools on the built and the installed bundle, windows off screen,
  silent.
- Nobody has listened to anything it cut or played; it is graded by numbers only. Nobody has played into it live: "as
  if live" is his recorded take fed in blocks.
- Not registered by a FrostSuite session: this session wrote its own two rows in `FrostSuite/suite.json` (status
  "built", notes corrected 2026-11-27 20:44Z) and one sentence on the Frost Booth Sheet and Frost Acoustic rows. No
  session owns FrostSuite by name; the rows and what they say were sent 2026-11-27 20:46Z to the nearest one, "Frost
  Cab + Pedals Director" (queued, no answer yet).
- A "stopped early" flag for a pluck cut short by hand (the E4 at 469.68 s ends hard) is not written. The E4 at 472.83 s
  (-40.2 dB) is still under the -40 dB floor for a note.
- A room that gets louder part-way is now seen live (round 2), but where each sound ends is still cut against the whole
  take's room, so plucks under a fan may come out a little long.
- The octave check leaks one way: about 1 pluck in 20 played an octave too HIGH for its line is read an octave low
  and passes (measured on his 105 notes). An octave too LOW never passed. Two real plucks of his 191 need +1 TAKE.
- The octave check is NOT measured at the top of the new guitar list (F5, G5 and A#5: the take stops at E5, and the one
  note it missed was a C#5), nor on any instrument but the Hagstrom. High notes may need +1 TAKE more often there.
- +1 TAKE counts whatever refused pluck is on the window, loud junk included (a 0.2 s knock at -34 dB on a harmonic
  line would be counted): he reads the words before pressing.
- 44.1 kHz is not tested with real sound (the take is 48 kHz); a sample-rate change with a take held keeps the
  take and takes nothing new until START OVER, which now goes on at FL's new rate (it stayed on the old one until
  2026-11-29).
- The take on disk is tested by tools (kills, two Mics, a 70-minute take, a 1 GB disk), not in FL: a real FL crash
  mid-take, and a take of hours, have not happened. A Mac that loses power (not an app crash) may lose up to the last half minute: the file is forced to the disk every 30 s, asked every second.
- His picks 2026-11-27 20:50Z (question tool, after round 3's two leftover points): **"Big finish"** (the finished
  screen gets a big checkerboard-framed ALL DONE in place of the empty neck, with the instrument's name, how many plucks
  are saved and PLAY IT) and **"Yes, draw the X"** (an X at the nut on each muted string: palm mute E one X, CHK all
  six; body hits and noises unmarked). Built 2026-11-27 (below).
- His answers 2026-11-27 ~21:05Z: reinstall "I'll close FL now"; the take "Yes, write to disk" (item 4 of "What is
  left"); piece 4, the 3D model, "Not yet". Writing the take to disk is NOT built: it needs a header refresh on
  FrostSuite's `kit/wav.hpp` `Writer` (asked of the Frost Cab + Pedals Director 2026-11-27, a public `flushSizes()`),
  then its own session for `Session::x` / `closeStretch()`, a left-over `.part` found at start, and two Mic instances.
  Asked again with the real size (several hours, not just a test run), he picked **"Full: no limit + crash-safe"**.
  **Built 2026-11-29** ("The take on disk"), without touching `Writer`: the take is a mapped file of its own, and only a
  recovered take goes through `Writer`, once, whole.
- The banjo's list has notes only, in open G (gDGBD): his answer on 2026-11-25, asked through the question tool. The
  resonator has no list yet (its tuning is his to say).

## Installed 2026-11-28 (the muted-string X and the big ALL DONE)

The tested `au/build` of 2026-11-27 17:27 local (sha 723942c129da, the bundle hosttest 49 ok was run on; no file in
`au/` or `src/` is newer) was copied in at 2026-11-28 02:19Z with FL Studio closed (`pgrep -x OsxFL` empty right
before; he had closed it after "I'll close FL now"). Copied, not rebuilt, so the installed bytes are the tested ones:
the installed binary's sha is 723942c129da. On the installed bundle: `auval -v aufx FSmM FrML` and `auval -v aumu FSmp
FrML` pass, `tools/close_check` 8 ok and `--at-once` 10 ok, `tools/hosttest` 49 ok, 0 failed. Same IDs as before, so
FL needs no rescan. The round-3 copy it replaced is kept at `attic/FrostSampler.component.installed-522109`. Never
opened in FL; nobody has listened.

## Installed 2026-11-27 (the round-2 and round-3 fixes)

The tested `au/build` of 2026-11-25 13:49 (sha 522109f47979, the bundle "The last run (after round 3)" was run on) was
copied in at 20:01:53Z on 2026-11-27 (the installed binary's file date; same sha) with FL Studio closed (no OsxFL
process), by the restarted Frost Bass session ("Thundercat bass FL project, then install waiting plugin fixes"); no
source file was newer than it. He had answered "Later" to closing FL for this on 2026-11-25 21:12Z. The 03:45 copy is kept at `attic/FrostSampler.component.installed-0345`.
`auval -v aufx FSmM FrML` and `auval -v aumu FSmp FrML` both pass; `tools/close_check` on the installed bundle 8 ok.
FL's plugin list has both faces since 2026-11-26 18:29 (his scan) and its Frost folders since 2026-11-27 20:42Z
("What is left" item 1). Never opened in FL; nobody has listened.
