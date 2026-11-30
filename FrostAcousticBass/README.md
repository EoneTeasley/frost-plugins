# Frost Acoustic Bass

An acoustic bass guitar for FL Studio (Audio Unit instrument, `aumu FABs FrML`, shown in FL as **Frost: Frost Acoustic
Bass**). His ask, 2026-11-24: *"can you make an accoustic bass sounding instrument as a plugin liek the one the violent
femmeds uses so download one of their songs to ocmpare"*. Read `~/RiderProjects/FrostSuite/SUITE.md` before changing
anything here.

It is a model, not samples: a plucked string (a delay line with an all-pass for the fraction of a sample, and a one-pole
low-pass in the loop that makes the top die faster than the low end) into a hollow wooden body (a high-pass for the
lows the box cannot make, five resonances, the mic's top). On top of that it has fret buzz on hard plucks, the finger's
scrape, and a hand's unevenness: every strike is a little different in force, softness, place and tuning (the Life knob;
0 makes every strike alike). Notes land ON the grid; the Late knob adds a hand's lateness on purpose, one lateness per
instant so a chord stays together. One note a string, as a bass player's hand does it: each new note goes on the
lowest-fret string that reaches it (to the 24th fret) and is not holding a note, so a chord spreads over the strings; that
string's last note is damped in 30 ms, and a held note is stopped only when every string that could play the new one is
held. The pitch wheel bends every sounding note (±2 semitones; the Bend knob sets up to ±12). The squeeze is Frost
Compressor's, included by path.

## The bass

Brian Ritchie is written up playing an **Ernie Ball Earthwood**, the big hollow-body acoustic bass guitar (a web search
on 2026-11-25 turned up Guitar World saying he has used his Earthwood for years, and Salon's 2023 piece on the 40th
anniversary edition). **No source read here says which bass is on the 1983 album.** One encyclopedia entry says the
album was made with just acoustic guitar, acoustic bass, snare and "tranceaphone". So the sound is fitted to the record,
not to a spec sheet of the Earthwood.

## The record

- **Asked for: a song of theirs to compare.** First choice was "Blister in the Sun" (official audio, Universal's YouTube
  upload, `reference/record-source.txt`). **It could not be used.** Both Demucs models (htdemucs, and htdemucs_6s with
  its own guitar stem) put the acoustic bass almost entirely into "other"/"guitar". The "bass" stem was near-empty and
  its notes did not transcribe (`reference/record-bass-*`: kept as the record of trying, not used).
- **Used: the bass solo in "Please Do Not Go"**, same album, 2:20-2:38 of the 40th anniversary official audio
  (`reference/solo-please-do-not-go-2m20.wav`, `solo-source.txt`). The bass is almost alone there, so the mix itself is
  the reference, with no split stem.
- Its 82 notes (G1 to C3) were read by `tools/notes_from_stem.py` (pYIN pitches, onsets). Its control: the notes as
  read match the record's own spectrum better than the same notes a semitone up or down (0.713 against 0.618 and
  0.632). `reference/solo-notes.csv`.

## Femmes: the fitted sound

`tools/fit.py` renders the record's own notes through the engine with a candidate row, measures it the way it measures
the record (`tools/measure.py`), and keeps the closest. It starts with a random search, then tries each number a step up
and down. What it measures:

- the third-octave shape (dB)
- how each note falls in its first 120 ms (dB)
- brightness over the note (semitones)
- partials 1-10 (dB)
- the scrape
- how uneven strike to strike is

| | distance to the record (lower is closer) |
|---|---|
| **the record's first half against its own second half** (as near as two takes of one player get) | **5.09** |
| first try, by hand | 25 |
| **Femmes as shipped, on the whole solo** | **3.53** (shape 2.07 dB, fall 0.72 dB, brightness 0.59 st, partials 1.32 dB) |
| fitted on the first half only, scored on the second half it never saw | 6.38 (`tools/fits/fit5-a.json`) |
| Femmes Thumb (35.4 before the review) | 7.00 |
| Femmes Pick (21.7 before the review) | 11.74 |
| the control: Femmes with Body at 0 (the bare string, no wooden box) | 18 |

The hold-out number is the honest one for Femmes: on notes it was not fitted to it is 6.4, a little past the record's
distance from itself (5.1). The control matters as much: take the box away and the same notes score 18, so the measure
does tell a hollow body from a bare string.
`tools/score.py femmes <ref.wav> <notes.csv>` re-scores the shipped row.

**What is still off, and why:**
- The record's top (1-4 kHz) does not die over a note's first 120 ms; the model's does (-2.7 dB). That is likely the
  room, or Gordon Gano's guitar bleeding into the mix, not the bass.
- Several fitted numbers sit at the end of their range: finger scrape 2.91 of 3, the 1.6 kHz resonance at -12 dB, the
  440 Hz resonance at its widest. They are probably making up for that bleed and the room. A row fitted to a clean bass
  recording would be more trustworthy; there was none.
- The record is mixed and squeezed; the model's notes have sharper peaks. At the same loudness (BS.1770 LUFS) the record
  peaks at -5.3 dBFS, Femmes -1.5, Thumb -2.4, Pick -1.0 (the library files below).

## The sounds (rows of `src/sounds.hpp`; a new sound is one row appended, ids never change)

| id | name | what it is |
|---|---|---|
| `femmes` | Femmes | fitted to the record (above) |
| `thumb` | Femmes Thumb | the fitted row played softer, no fret buzz: rounder (7.0 from the record) |
| `pick` | Femmes Pick | the fitted row played harder and nearer the bridge (11.7 from the record) |

Thumb and Pick are BOUNDED moves off Femmes, chosen by `tools/variant.py` (a grid over two or three numbers, each scored
against the record), so they stay the same bass. The first versions were set by hand and were 35 and 22 from the record
(Thumb near a sine above 700 Hz, Pick 20 semitones too bright); a review caught both.

## The knobs (`au/ab_params.h`, append only)

| knob | does |
|---|---|
| Volume | -36..+12 dB |
| Body | the wooden box: 0 the bare string, 100% the sound's own, 200% its resonances doubled |
| Boom | the box's lowest resonance, ±12 dB |
| Bright | a thumb (-100) ... a pick (+100): how soft the strike is and how fast the top dies |
| Ring | how long a note rings, 25%..300% |
| Buzz | fret buzz on hard plucks, 0..200% (square-root curve, so its first quarter is heard) |
| Finger | the finger's scrape and the hand's knock on the top, 0..200% |
| Squeeze | compression ADDED to the sound's own: "as it is" at 0 |
| Release | how fast a let-go note is damped by the hand, 0.02..1 s (it glides over 3 ms, so it never ticks) |
| Pluck | where on the string: -100 by the bridge (thin) ... +100 over the sound hole (round) |
| Late | each strike up to 0..30 ms late at random, one lateness per instant (0 = on the grid, the default) |
| Life | x the strike-to-strike unevenness: 0 every strike alike ... 100% a hand's |
| Bend | how far the pitch wheel reaches either way, 0..12 semitones (default 2) |

`tools/abtest` checks that every knob changes the sound over every quarter of its travel.

## The window

The bass itself, lying on its back (1180 x 600): click a string at a fret to play it, or just past the nut for the open
string. Strings are drawn at their gauges (G thinnest) and run from the bridge over the nut to a 2+2 headstock's posts. A
sounding note is shown by lightness and shape, never hue alone (he is colour-blind): its string goes thick and pale, and
a pale marker with a dark ring sits on its fret; a note lower or higher than the drawn neck shows as a pale arrowhead at
that end. The sound hole's rings follow the level. The chosen sound card has a thick light frame and the word PLAYING.
The hand's three knobs (Late, Life, Bend) sit under the sounds, headed THE HAND. Pictures: `renders/window/`.

## Build and check

```bash
clang++ -std=c++17 -O2 tools/abtest.cpp -o tools/abtest && tools/abtest           # the engine: 28 checks
clang++ -std=c++17 -O2 -DAB_RELEASE_CONTROL tools/abtest.cpp -o /tmp/ab && /tmp/ab  # must FAIL "no tick at the let-go"
clang++ -std=c++17 -O2 -DAB_TUNE_CONTROL tools/abtest.cpp -o /tmp/ab && /tmp/ab     # must FAIL "in tune"
clang++ -std=c++17 -O2 -DAB_BEND_CONTROL tools/abtest.cpp -o /tmp/ab && /tmp/ab     # must FAIL the two pitch-wheel checks
clang++ -std=c++17 -O2 -DAB_CHORD_CONTROL tools/abtest.cpp -o /tmp/ab && /tmp/ab    # must FAIL "a chord struck in one sample"
clang++ -std=c++17 -O2 -DAB_LATE_CONTROL tools/abtest.cpp -o /tmp/ab && /tmp/ab     # must FAIL "Late 0 lets go at once"
(cd au && NOINSTALL=1 ./build.sh)
clang++ -std=c++17 -O2 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/hosttest
tools/hosttest au/build/FrostAcousticBass.component renders/window              # the built plugin as a host uses it: 26 checks
(cd au && OUT=/tmp/abtext/FrostAcousticBass.component EXTRA=-DAB_TEXT_CONTROL NOINSTALL=1 ./build.sh) && tools/hosttest /tmp/abtext/FrostAcousticBass.component /tmp/abtext   # must FAIL "no word is printed on another"
node ~/RiderProjects/FrostSuite/tools/suite-check.mjs --only FrostAcousticBass     # GREEN before any install
(cd au && ./build.sh) && auval -v aumu FABs FrML                                    # install; refuses while FL has it LOADED (lsof)
```

Results on 2026-11-25:
- abtest: 28/28 (silent, sounding, gone; in tune to 3.7 cents; no tick at let-go; on the grid with Late 0; a chord lands
  together with Late on; the wheel bends to 0.0003 cents and an octave thrown at once does not click; one note a string;
  a chord struck at once (C3 E3 G3, A1 C2 E2, the four open strings) keeps every note within 0.5 dB of itself alone;
  turning Late back to 0 leaves no lateness on the let-go; every knob over every quarter). Each control fails only its
  own check (Release 23.7 dB, Tune 215 cents, Bend 93 cents, Chord 35 dB lost, Late 7.5 dB louder after the let-go).
  The first chord rule gave every key one fixed string, and a chord above G2 played only its top note: a review caught
  it, and no check asked for a chord until then.
- hosttest: 26/26, including the plugin rendering the same as the engine with a pitch-wheel event in the stream; the
  text control fails only on BUZZ/LOUD.
- suite-check: GREEN.
- auval: passes. Installed 2026-11-25 (binary sha 81524aa8d77c) while FL was running: FL had never loaded it.
- Cost: 0.2% of one core with eight notes at 48 kHz in 208-sample blocks.

The tuning check runs on a deliberately dull string, so a loop delay left in shows: the AB_TUNE_CONTROL build is 215
cents out. The first version of the check used the fitted string, whose loop filter is almost nothing, and could not
fail. Making it able to fail found a real bug: dulled strings were up to 49 cents flat on the lowest keys. The low-pass's
delay is now taken at the note's own pitch and capped; the worst is now 3.7 cents, on a string far duller than any
sound here.

Listening reel (`renders/reel-record-vs-plugin.wav`, `tools/reel.py`): the record's solo, then Femmes, Thumb and Pick
playing the same 82 notes, then the record again, each with a spoken label. Every part is at the record's loudness by
BS.1770 (`tools/loud.py`, written here: it reads the standard's 997 Hz test sine at -23.01 LUFS, the standard says -23.0),
labels 6 LU under, then one gain for the whole reel to a -1 dBFS peak.

In his FL library (`tools/library.py`), **Packs > Samples > 7 Songs > Violent Femmes - Acoustic Bass**:
- 1 the record's solo, 2-4 Femmes, Thumb and Pick on the same notes: all four at -18.9 LUFS (one gain for the four, the
  loudest peak -1 dBFS), starting at the same instant, so dropped at one spot in the playlist they line up note for note
- 5 the listening reel
- `Full songs/`: Blister in the Sun, Please Do Not Go (the solo is at 2:20), Promise, each at peak -1 dBFS (the official
  40th-anniversary uploads; for his own use in FL only)

**Nobody has listened to any of it**; the levels, timing and peaks were measured.

## Getting it into FL

FL lists a new Audio Unit only after its own scan: **Options > Manage plugins > Find installed plugins**. It is then under
**Plugin database > Installed > Generators > AudioUnit > Frost Acoustic Bass** (add it from the channel rack's +). Then
copy that `Frost Acoustic Bass.fst` (FL's own file, never a hand-written one) into `Plugin database/Generators/Frost/` so
it sits with the other Frost instruments. The FL bridge cannot load a generator or start a scan. ("Frost Acoustic" in that
list is a different plugin, the acoustic GUITAR, FrostAcoustic.component.)

DONE 2026-11-25 02:20, without the screen. He answered "Let a session do it"; the screen-control request for FL Studio was
declined in its dialog, so the scan ran through FL's own Plugin Manager instead, which `open` can start in the background
with no clicks:

    open -g -n "/Applications/FL Studio 2026.app/Contents/Resources/FL/System/Tools/Plugin Manager/PluginManager.app" --args -deepscan

It wrote `Installed/Generators/AudioUnit/Frost Acoustic Bass.fst` (and its .nfo) about two minutes later, and that file was
copied unchanged (`cp -n`, `cmp` identical) to `Plugin database/Generators/Frost/Frost Acoustic Bass.fst`. Quit the
Plugin Manager by its PID once the .fst is there. FL was open during the scan, and its plugin browser may only show the new
entry after FL is restarted (not checked). The same scan also listed a peer's new Frost Synth Bass, which is that
session's to file.

## The string is the suite's one

The plucked string (the delay line, its all-pass fraction, the loop's one-pole low-pass, the let-go glide, the pluck and
its echo) is `FrostSuite/kit/pluck_string.hpp`, shared with Frost Funk Bass. He was asked on 2026-11-25 whether the two
copies should become one and picked "Share one". Each engine still sets its own string up at a strike (how long it rings,
how dull, how it is tuned); the kit is the part every sample runs, with Funk Bass reading the fraction in a straight line
and echoing at 0.9 as it always did. The proof that nothing changed: Funk Bass's six sounds on a test riff and on the whole
song, and Changes at Bright 1, render byte for byte as before (a control with the kit's echo 0.001 off differs), and this
plugin's three takes render byte for byte as before. suite-check's TWIN "plucked string loop" goes red on a third copy
(checked with a probe file holding the old loop line).
