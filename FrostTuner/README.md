# Frost Tuner

A tuner for **bajo sexto**, bajo quinto, bass, banjo, guitar or any note, as an Audio Unit for FL Studio on this Mac.
Part of the Frost plugin suite.

- Plugin: `FrostTuner.component`, aufx **FTun** FrML, shown in FL as **Frost Tuner** (vendor Frost). Built 2026-11-20
  from his ask *"can you make a bajo tuner plugin"*.
- Pitch finder: `src/frost_tuner.hpp`, header-only C++17, namespace `frosttune`, no Audio Unit or Apple code: include it
  in another Frost plugin, never copy it.

## The controls

| Control | What it does |
|---|---|
| **Instrument** (arrows top right, or click the name) | CHROMATIC (any note), **BAJO SEXTO** (the default), BAJO QUINTO, BAJO SEXTO SOLO, BASS 4, BASS 5, BANJO, GUITAR, BANJO LOW A |
| **A =** (bottom left) | the reference A, 430 to 450 Hz; arrows step a hertz, scroll nudges, double-click for 440 |
| **MUTE** (bottom right) | no sound comes out while you tune; it still hears you |

All three are normal plugin parameters, so FL saves and can automate them.

## What the window shows

The big letter is the string (or, on CHROMATIC, the note) you are nearest; under it the note you actually played, with
its octave and frequency. The needle and the number beside the letter say how far off it is in cents. Under that:
**TUNE UP** with chevrons running right when flat, **TUNE DOWN** with chevrons running left when sharp (faster the
further off), and **IN TUNE** with a tick in a thick white frame within 2 cents. The row along the bottom is the
instrument's strings, low to high, with their numbers; the one you are tuning is a filled plate.

He is colour-blind: no state is told by hue. Flat/sharp is words and arrow direction, in tune is a white frame and a
tick, the string being tuned is filled vs outlined, MUTE is a filled switch and the word MUTED.

## The tunings (Wikipedia's Bajo sexto, Bajo quinto and Stringed instrument tunings pages, read 2026-11-20)

| Instrument | Strings, low to high |
|---|---|
| Bajo sexto | 6 E · 5 A · 4 D · 3 G · 2 C · 1 F (all fourths; the low three courses are octave pairs, the top three unison) |
| Bajo quinto | 5 A · 4 D · 3 G · 2 C · 1 F (a sexto without the low course) |
| Bajo sexto solo | 6 E · 5 A · 4 D · 3 G · 2 B · 1 E (the "solo" / Bass VI tuning) |
| Bass 4 / Bass 5 | E A D G / B E A D G |
| Banjo | 5 g · 4 D · 3 G · 2 B · 1 D (open G) |
| Guitar | E A D G B E |
| Banjo low A (added 2026-11-20 for Hard Rain) | 5 a · 4 A · 3 E · 2 A · 1 E: his 4th string already on A (A2); 3rd down from G, 2nd down from B, 1st up from D, 5th up from g. A and E only, so the low A drones under a minor or major tune |

The sources disagree about which OCTAVE the bajo's courses sit in (and which string of an octave pair is the higher).
So strings are matched by **note name**, not octave: an E is the E course whether you play its low string or its octave
string. On an all-fourths bajo every course is a different note, so this never confuses two courses. A string more
than about a semitone off reads as its neighbour, like every tuner.

## How it works

- The audio thread passes the sound through and low-passes a mono copy into a ring; nothing else. The finding happens
  when the window asks (~30 times a second): YIN on a copy decimated to ~11-12 kHz finds the period, then the same
  difference function at the full rate around it, with a parabola through the best three lags. 0.11 ms a reading.
- Range 28 Hz to 1.25 kHz: a 5-string bass's low B (30.9 Hz) up past a banjo's high g. A note is held (dimmed) for
  1.2 s after it stops; a host that stops sending sound clears it.
- A reading is the median of the last five, restarted when the note changes.

## Build and check

```
au/build.sh                       # builds, signs, installs (a REINSTALL refuses while FL Studio is open)
NOINSTALL=1 au/build.sh           # build only
clang++ -std=c++17 -O2 -arch arm64 -include chrono tools/tunetest.cpp -o tools/tunetest && tools/tunetest
clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/hosttest
tools/hosttest au/build/FrostTuner.component renders     # plays tones through the built plugin, photographs the window
tools/close_check au/build/FrostTuner.component          # the window stops when a host closes a song with it open
auval -v aufx FTun FrML
```

2026-11-20: tunetest 80/80 (every bajo, bass, banjo and guitar string at 44.1/48/96 kHz within 0.3 cents; controls
7 cents sharp and 23 flat read as such), hosttest 9/9, close_check 4/4, auval passes. Installed. Not yet opened in FL;
nobody has tuned a real instrument with it.

⚠ **Adding an instrument moves a saved pick.** 2026-11-20 the Instrument range grew from 0-7 to 0-8 (BANJO LOW A), and
Frost Chip.flp, saved with Frost Tuner on Insert 64, reopened on BANJO LOW A: FL looks to restore an AU's list control
by its SHARE of the range (7 of 7 = the top = 8 of 8), not its number. Before adding more, raise the range once to a
fixed size (e.g. 0-31, the spare numbers reading as CHROMATIC) so later additions stop moving saved songs.
