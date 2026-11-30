# Frost Booth Sheet

A recording-booth session sheet as an Audio Unit for FL Studio, made 2026-11-23 from his ask: *"put the list on some
kind of voice booth voice acting sheet and put that as a plugin in fl studio"*. Part of the Frost plugin suite.

- Plugin: `FrostBoothSheet.component`, aufx **FBSh** FrML, shown in FL as **Frost Booth Sheet** (vendor Frost).
- Put it on the mic's mixer track (in his `Acoustic Guitar Samples` project: track 6, Acoustic Mic). Sound passes
  through untouched.
- The sheet: `src/booth_sheet.hpp` `kLines`, the recording list in that project's `Reference/Recording list.txt`
  (13 notes x 9 takes, muted notes, body hits, noises, harmonics: 30 lines, 169 takes). Append lines, never insert:
  the Line control is an index FL saves.
- It hears the notes with Frost Tuner's pitch finder, `../FrostTuner/src/frost_tuner.hpp`, included by path (SUITE.md
  rule 1).

## What it does

Each pluck is a hit (a fast envelope 6 dB over a slow one, above -50 dBFS, 0.15 s apart; loudness = the peak over the
next 60 ms). For 0.6 s after a hit the window collects the pitch finder's readings by note name. The take counts if
the line's note was heard even once (any octave), or if no clear note was heard (muted, short, too high). It is
refused only when four or more readings all named other notes: the card says `HEARD C3. Wanted G2: not counted.`
Nine takes on a line (or its count) move the sheet to the next line. The take boxes show each take's peak in dB.

Controls (normal parameters, so FL saves where you are): **Line**, **Take**, **Listen**. Window buttons: BACK,
UNDO TAKE, +1 TAKE, NEXT, START OVER (double-click), the LISTEN switch, and a click on any script line jumps to it.
Counting happens in the window: with the window closed nothing is counted.

He is colour-blind: done = filled box with a tick, next = thick frame, done lines struck through with a tick, the
current line has an arrow and a frame, a wrong note has a cross and words. No word under 13 pt.

## Build and check

```
au/build.sh                       # builds, signs, installs (a REINSTALL refuses while FL Studio is open)
NOINSTALL=1 au/build.sh           # build only
clang++ -std=c++17 -O2 -arch arm64 tools/sheettest.cpp -o tools/sheettest && tools/sheettest
clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/hosttest
tools/hosttest au/build/FrostBoothSheet.component renders   # plays plucks into the built plugin, photographs the window
clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/close_check.mm -framework AudioToolbox -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/close_check
tools/close_check au/build/FrostBoothSheet.component
auval -v aufx FBSh FrML
node ../FrostSuite/tools/suite-check.mjs --only FrostBoothSheet
```

2026-11-23: sheettest 21/21 (36 plucks = 36 hits, quiet noise = 0, every pitched line's note counted and a fourth below
refused on all 18), hosttest 17/17, close_check 4/4 and 5/5 --at-once, auval passes, installed. suite-check RED only on
REGISTER at first; registered in suite.json later that day, suite-check --only FrostBoothSheet GREEN. Synthetic plucks only: nobody has recorded a real guitar into it, and it
was scanned into FL and loaded on Acoustic Mic (insert 6, slot 1) at 15:07; nobody has seen its window open in FL yet.

2026-11-24 23:18, his pick: Frost Sampler (`../FrostSampler`) grows out of this plugin. It will include `booth_sheet.hpp`'s
`HitFinder` and `judgeVotes` BY PATH: do not rename, move or fork them without changing Frost Sampler in the same change.
When `kLines` becomes data for it, this plugin's own lines stay in that data and `sheettest` must give the same 21/21.

2026-11-25, done (Frost Sampler piece 2): `booth_sheet.hpp` gained `Sheet` (a recording list as data: id, instrument, lines,
count), `kSheet` (this plugin's own list: `kLines`, word for word) and `totalTakes(sheet)` / `takesDone(sheet, line, take)`;
the old `totalTakes()` and `takesDone(line, take)` are those on `kSheet`. Nothing was renamed or removed. `sheettest` prints
the same 21 lines before and after (diffed); the plugin built from the edited header into a scratch folder passes `hosttest`
17/17. NOT reinstalled (FL Studio was open): the installed plugin and `au/build` are still the 2026-11-23 build, which behaves
the same. Frost Sampler includes from this header: `Line`, `Sheet`, `kSheet`, `judgeVotes`, `HitFinder`, `loudFor`,
`totalTakes`, `noteName`.
