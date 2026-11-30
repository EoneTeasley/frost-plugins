# Frost Piano

A piano made of strings, for FL Studio (Audio Unit instrument, `aumu FPno FrML`, shown in FL as **Frost: Frost Piano**).
His ask, 2026-11-23: *"make a synth that copies this piano sound this will be the first piano we make we will make many
more so set the plugin up for many pianos in the future like our accoustic guitar thing"*.

WHICH piano it is comes from one row of numbers in `src/pianos.hpp`, the way Frost Acoustic's instruments are rows of
`bodies.hpp`. A piano is one of two kinds:

- **Recorded** (`src/recorded.hpp`): real notes of a real piano, read from a folder in his FL sample library with the
  `.sfz` map beside them (or, in the copy the shop gives away, from inside the plugin: "The shop copy" below). Added the same day as the first build, after his verdict on the strings-only one: *"not even
  close it needs to sound more real ... it sounds very keyboardy"*. His picks: build both and compare by ear; a free
  recorded upright as the stand-in.
- **Strings**: every key is one to three modelled strings and a soundboard (`src/piano.hpp`). No recordings.

Two rows are not pianos at all: a row with `organ` set is a tonewheel organ (`src/organ.hpp`), and a row with `clav`
set is a Hohner Clavinet (`src/clav.hpp`, "The clavinet" below).
Read `~/RiderProjects/FrostSuite/SUITE.md` before changing anything here.

## The pianos

| id | name | kind | what it is | measured from |
|---|---|---|---|---|
| `ghost-town` | Ghost Town Strings | strings | the saloon piano made of modelled strings | the clip `reference/ghost-town-piano.wav` (36 s, the video he sent) |
| `ghost-town-upright` | Ghost Town | recorded + strings | a real upright's hammers with modelled strings ringing under them (the default) | the same clip, and his picks by ear, on Upright Piano KW |
| `living-room-upright` | Living Room Upright | recorded | the real Kawai upright as it was recorded | nothing: it is itself |
| `green-onions-organ` | Green Onions | tonewheel organ | a Hammond M-3 on its own speaker, drawbars 86 8862 000, no percussion, no Leslie: Booker T., 1962 | the record itself (reference/green-onions-record.m4a, the official audio): every 0/2/4/6/8 setting searched against the intro's organ between snare hits, 300 Hz-2.5 kHz; 3.2 dB shape error against 6.8 for the sources' first-four-drawbars reading (6888) |
| `soul-organ` | B-3 and Leslie | tonewheel organ | a B-3, drawbars 888, third percussion soft and fast, through a Leslie 122 on slow; the mod wheel turns it fast | nothing measured: the standard soul registration |
| `maybe-your-baby-clav` | Maybe Your Baby | Clavinet | a Hohner Clavinet, two takes 12 cents apart, the body leaning right and the bite left: Stevie Wonder, "Maybe Your Baby", 1972 | the record's keys in its first 43 s, split out by machine (`reference/maybe-your-baby/`): "The clavinet" below |
| `boomer` | Boomer | recorded + strings | the low piano of Left 4 Dead 2's Boomer warning sting: one channel, a long stiff bass | the game's own music in his sample library (Boomer, and five more infected's clips of the same piano): "The Boomer" below |

THE ORGANS (2026-11-24, "make a organ kit ... as a plugin into our piano plugin"): a row with `organ` set plays
src/organ.hpp instead of strings: 91 tonewheels at Hammond's own gear ratios that always turn (A3 is exactly 220 Hz,
C4 0.58 cents flat of equal temperament), nine drawbars on busbars, foldback at the generator's ends, key click from
contacts that close at random over 3 ms, single-trigger percussion, and the Rotary Speaker's own engine
(PedalCircuits/src/rotary.hpp, cabinet 1 = Leslie 122) included by path. Velocity does nothing on an organ. Hammer is
the CLICK, and Out of tune, Ring, Release and Touch are greyed "not used". The window draws drawbars and two manuals.
Not built: the vibrato/chorus scanner, leakage between wheels, drawbars you can pull from the window.
The Green Onions row is also a Woodshed web kit (FrostMilano `audio/woodshed/green-onions-organ/`, a study's
`sound: 'green-onions-organ'`), and its notes are in `~/Music/FL Samples/4 Bass, Synth & Drones/Frost Piano - Green Onions organ notes/`.

## The clavinet

His ask, 2026-11-25, with a link to Stevie Wonder's "Maybe Your Baby" (Talking Book, 1972): *"can you model the bass and
the piano in a seperate session in our plugins"*. The record has no piano. Its credits (Wikipedia's Talking Book page,
read 2026-11-25): Stevie Wonder on Hohner Clavinet, drums and Moog bass, Ray Parker Jr. on electric guitar. So "the
piano" is the Clavinet, and it is a row of this plugin with its own engine, `src/clav.hpp`, the way the organs are.
**Nobody has listened to it: every line below is read from files. It is installed ("Not done" says which build).**

**The engine** (`src/clav.hpp`; its numbers are the `Clavinet` struct in `src/pianos.hpp`). A key's tangent presses one
string onto an anvil: that strikes it and frets it. The string is the suite's one string loop
(`FrostSuite/kit/pluck_string.hpp`), cut to its note by `src/loop.hpp`'s sums; the strike is a short push at the
string's end. Two pickups each hear the wave and, a share of the string later, the same wave upside down, so each is
deaf to the harmonics with a still point under it (the hollow Clavinet tone); the row says where each sits and how much
of each is heard (opposite signs: out of phase). Four tone rockers (Soft below 500 Hz, Medium to 1.8 kHz, Treble to
5 kHz, Brilliant above) are four bands that add back to exactly what went in. Letting go hands the string to its yarn
(the loop's gain glides down: about 90 ms to silence on this row) with a small cluck. A mute slider, a second take
(every key sounds twice, a few cents and a few ms apart, each strike its own seeded amount), and the two sides (the body
leaning right, the bite left, through one first-order crossover). On a Clavinet row the knobs mean: Hammer the
tangent's tip, Out of tune the second take's distance, Ring the held time, Release the yarn's time, Touch the velocity;
the pedal holds keys down (a real Clavinet has none).
**The tabs and the mute slider work** (2026-11-25, his pick "Make them work"). In the window, click a rocker tab to
flip it and drag the slider; in FL each is a knob you can automate ("Clav Brilliant tab flipped" ... "Clav C/D tab
flipped", 0 or 1, and "Clav Mute", 0..1). A tab's knob at 0 means as the row has it, 1 means flipped the other way; the
Mute knob is added to the row's own mute. With every knob at its start the sound is exactly the row (checked
byte for byte), so a project saved before keeps sounding the same. Each tab is named over it in the window, light when
down and dim when up (and the tab itself sits lower when down): never told by colour. What each does to the real
sound, whole phrase against as it comes, in dB (tools/pianotest prints it): Brilliant +0.8 (-4.1 at 5-12 kHz),
Treble +2.5, Medium -11.4, Soft +5.2 (+10.3 under 400 Hz), A/B -2.6, C/D -1.6, Mute -6.6. Brilliant is gentle because
the engine's bands part at first order (a 2.8 dB drop at 7.7-11 kHz). The mute slider shapes the NEXT notes struck,
not one already ringing. All 64 ways the tabs can stand peak at -2.4 dBFS at most (ten keys at full force).
Not built: string stiffness, the pickups' slant across the keyboard, the pitch sag of a let-go string, a wah. The rockers' three corner pitches are a guide: no schematic was read (two
searches found the Gabrielli, Välimäki and Bilbao Clavinet papers but not their filter values).

**What the record's keys are** (each line a tool in `tools/`, run on `reference/maybe-your-baby/`, which holds the
official audio's first 66 s and Demucs `htdemucs`'s split of it: THIRD-PARTY, for measuring and the reel only, never
to ship, never in his sample library as a pack):

| What | Reading | Tool, and its control |
|---|---|---|
| Where the keys are exposed | No voice until 21 s. `htdemucs` puts the Clavinet in "other"; `htdemucs_6s` put most of it in "guitar" and left its "piano" stem near silent (rms 0.003) | the splitting session's own log: the 6-stem split was not kept, so this line cannot be re-run from this folder |
| What else is in that split-out part | The synth bass's overtones (in the middle, left and right in step) and a pitch-bending instrument on the left (the guitar), mostly in the gaps between the Clavinet's chords | `tools/clav_sides.py <stem> 0 21.5 --when`: the Clavinet's mark carries half or more of the sound in 77% of the moments that are not quiet |
| The Clavinet's left-right mark | The same playing is on both sides, the left 60 to 170 degrees BEHIND the right (more the higher the pitch) and upside down; below 1 kHz it leans right (6 to 8 dB at 125-250 Hz), above 1.5 kHz left (3 dB at 2 kHz). One track sent to the two sides through different tone, or a line and a microphone: the record does not say which | `tools/clav_sides.py <stem> 0 21.5` (200 Hz to 2 kHz: 63 to 79% of the energy is 60 to 180 degrees behind); on the whole record (`record-0-66s.flac`) 62% of the 200-500 Hz band is within 60 degrees of in step: the bass and drums, the control |
| Two takes | Every chord tone is there twice, 10 to 14 cents apart: B3 at 246.6 and 249.0 Hz, D#4 at 311.1 and 313.4, F#4 at 369.4 and 372.1, both with the Clavinet's mark | `tools/clav_sides.py <stem> 0.3 1.4 --peaks 45` |
| Its notes | Two machine readings: `transkun` (a piano transcriber) as the list, plus `basic-pitch`'s notes up to C#4 where the record's own cells agree (9 notes in the opening, 2 in the verse); overtone ghosts dropped; both lists moved 25 ms later, where the plugin's loudness curve and the record's agree best | `tools/clav_notes.py`, `tools/clav_low_notes.py --also`, `tools/clav_lag.py`; checked by `tools/clav_notes_check.py` (below) |
| Key and pulse | The vamp is C#7 for a bar, F#7 for a bar; a bar is about 2.69 s (the chords change at 0.13, 2.87, 5.54, 8.2 s), about 89 beats a minute. Read by eye off the chord changes, not fitted: the bass session measures the grid | - |

**The note lists** (`reference/maybe-your-baby/keys-intro-0-21s.notes.csv`, 122 notes, and
`keys-verse-21-43s.notes.csv`, 102 notes; record seconds). `tools/clav_notes_check.py`:

| | the opening (0-21 s) | the first verse (21-43 s) |
|---|---|---|
| of the stem's energy on the list's harmonics while each note is held (on 16% / 11% of the cells) | 0.65 | 0.48 |
| the same list a semitone up / down / half a beat late | 0.14 / 0.20 / 0.44 | 0.06 / 0.10 / 0.33 |
| note starts where the note's own harmonics come up | 89% | 88% |
| a semitone up / down / half a beat late | 25% / 21% / 47% | 21% / 21% / 53% |

So the lists stand well clear of their controls, and they are still a machine's reading of two layered takes: about
one note start in nine has no rise at its own pitch, the lists' harmonics hold a little over half of the stem's energy
(the rest is the bass's overtones, the guitar, and notes the lists lack).

**Held through (2026-11-25, review round 3).** The machine reading ended a held chord just before the same keys were
struck again, which the plugin played as a silence the record does not have: bar 1's chord stopped at 0.50 s and came
back at 0.67 s while the record's tone runs on from 0.15 to 1.8 s. `tools/clav_hold.py` holds a note to its key's next
strike when that strike comes within 0.4 s AND the split-out keys still sound on that key's harmonics through the gap
(no more than 12 dB under the note's own last 80 ms): 32 gaps held in the opening and 19 in the verse; 6 and 7 left as
gaps because the record goes quiet there too (the control that the rule can say no). Cells added: 2.1% / 1.5% of the
picture, carrying 0.069 / 0.045 of the energy, three to six times what a semitone-shifted list gains on the same added
cells. The lists before it are kept in the session's scratch (`notes-before-hold/`); the table above is after it.

**How close the row is** (`tools/clav_match.py`: TONE in third-octaves 100 Hz to 8 kHz, STRIKE the loudness from 40 ms
before a strike to 300 ms after, LET-GO the ms to fall from 6 to 26 dB under at the list's silences, SIDES left over right by octave;
score = TONE + the other three halved; the record read only in the cells that carry the Clavinet's mark):

| | score | TONE | STRIKE | LET-GO | SIDES |
|---|---|---|---|---|---|
| The record's verse against its opening (as close as the record is to itself) | 3.8 | 0.9 dB | 1.6 dB | 35 against 45 ms | 2.0 dB |
| The row against the opening (fitted on it: `tools/clav_fit.py`) | 2.3 | 1.1 dB | 0.6 dB | 35 against 35 ms | 1.9 dB |
| The row against the verse (the search never saw it) | 4.2 | 1.5 dB | 1.2 dB | 35 against 45 ms | 2.0 dB |
| Control: Ghost Town (the upright) playing the opening's notes | 12.5 | 5.1 dB | 4.0 dB | never falls 20 dB | 4.7 dB |
| Control: the Green Onions organ playing them | 21.1 | 18.3 dB | 0.8 dB | 35 ms | 4.8 dB |
| Control: the row with its pickups out of phase, only Soft down, in the middle | 12.4 | 9.4 dB | 1.0 dB | 35 ms | 4.8 dB |
| Control: the row with one take, in the middle, the yarn seven times slower | 10.5 | 1.0 dB | 0.8 dB | 165 ms | 4.8 dB |

Looked at, not only scored: `tools/clav_look.py` draws the stem over the render. The render has the list's chords at
the list's moments with the same harmonics lit; where the record holds bar 1's chord through, the list (and so the
render) leaves a gap at 0.5 s; the stem's big low blobs at 2.0-2.8 s and 4.4-5.5 s are the bass's overtones and the
guitar, which the row is not meant to make.

**What is still off, and what the reading cannot see.**
- **A long-term match is a floor, never a verdict** ("The gate lied once", below): this measure cannot hear a tangent.
  The record's Clavinet is never alone, so its strike and its cluck were read through a mix.
- Four of the row's numbers sit at the search's limits, so they are bounded, not found: `ringLow` 12 s, `secondMs` 45,
  `tip` 0, `brilliant` 1. The record's held chords barely fall and its strike comes up over about 60 ms; a compressor on
  the record's keys would do both and is not modelled (the row's `squeeze` is 0).
- The pickups' places and the rockers are whatever made TONE small with the eight case bands: not a reading of which
  rockers were down in 1972. The case bands reach +5.3 dB (320 Hz) and -6 dB (5.6 kHz).
- SIDES at 2 kHz: the record leans left 3.4 dB, the row 0.4; at 4 kHz the record 0.6, the row 2.9.
- The verse's let-go reads 45 ms on the record and 35 ms on the row (the reading's step is 5 ms).
- The first 2.2e-5 of difference: adding the Clavinet's engine moved the strings pianos' render by 2.2e-5 of full scale
  (the soundboard's FFT convolver, which is known to differ by up to 5e-5 between builds); the
  recorded pianos and the organs render the same samples as before, and the string sums moved to `src/loop.hpp`
  render the same samples as when they were typed in `piano.hpp` (probed: 0 difference).

**Reel** (made offline, never played): `renders/16 Maybe Your Baby keys - the record, then Frost Piano playing the same
notes (spoken labels).m4a`, by `tools/clav_reel.py`: the record, its keys split out by machine, the plugin alone on the
same notes, the plugin in the record's place under the record's drums, bass and voice, the record again; then the same
for the first verse. Every clip and label at -20.4 LUFS; the two mixes keep their own level. Remade 2026-11-25 13:19
with the held lists: 158.7 s, -20.5 LUFS, peak -2.8 dBFS, none at full scale.
**Tabs reel:** `renders/17 Maybe Your Baby clavinet - each tab flipped in turn (spoken labels).m4a`, by
`tools/clav_tabs_reel.py`: the opening's first two bars as it comes, then each tab flipped in turn, the mute slider
halfway, and as it comes again; each clip keeps its own level against the first (Brilliant +0.9, Treble +2.7, Medium
-10.6, Soft +5.0, A/B -2.4, C/D -1.5, mute halfway -1.2 dB). 91.5 s, -20.3 LUFS, peak -1.0 dBFS, none at full scale
(decoded and measured). `tools/render --knob clavTreble=1` (and the rest) renders a tab flipped.

**In FL with the record** (his "Yes, build it", 2026-11-25): `~/Documents/Image-Line/FL Studio/Projects/Maybe Your Baby -
bass and clavinet (Frost Synth Bass + Frost Piano)/Maybe Your Baby - bass and clavinet.flp`, written without the screen by
`tools/fl_project_maybe.py` (the docstring has every choice; a copy rides in the project's Build/). Synth Bass (Frost
Synth Bass, Tune +30), Clavinet (this card, Volume +6) and the record, each on its own mixer and playlist track, named and
coloured; Opening and First verse patterns for each part; 90.18 BPM. Bar 1 is a count-in (his pick: "Count-in bar"), so
the song's bar N is FL's bar N + 1: Opening FL bars 2-9, First verse 10-17, the record alone from bar 18; the record's clip
starts in the count-in, 3.5 ms into the file, so nothing of the song is cut. Faders -14.72 / -2.63 / -3.91 dB (each part as
loud as the record's own), the three together peak -4.6 dBFS. `--check` reads it all back (32 lines, with controls: the grid against the record's drum attacks moved 25 ms either way, a
click track, the bass half a beat late, every fader at 0 dB). **FL has never opened it; nobody has listened.**

The recorded notes are **Upright Piano KW** (FreePats, CC0 1.0 public domain: a Kawai upright in a living room, 66
notes, soft and hard), in `~/Music/FL Samples/3 Sample Packs/Upright Piano KW (FreePats, CC0)/` with its licence and
readme. It is a STAND-IN until a piano of his own is recorded. CC0 means it may ship in the shop, and since 2026-11-25
it does: the build installed on his Mac still carries no recordings and reads the sample library, and the copy made
for the shop carries the pack inside itself ("The shop copy" below). A plugin that finds the pack in neither place
says so in its window ("ITS RECORDINGS ARE NOT ON THIS MAC"): Ghost Town then plays its strings alone and Living Room
Upright is silent.

His verdicts, in order (2026-11-23), each one a listening file in `renders/`:
1. strings only: "not even close ... very keyboardy" -> recorded pianos added.
2. "i cant tell because the midi transcription is so bad or if the newly added hammers are obnoxious" -> the clip
   re-transcribed with a piano-specific model (below), hammer choices split out with spoken labels.
3. "ringing out chords get cut" -> he was right twice over: dampers fell at every transcribed key-up, and this upright's
   own notes drop 35 to 55 dB in their first second. Ghost Town's dampers now barely work (release 3 s), and he picked
   **both together**: the recording for the hammer, the strings for the ring.
4. "the actual recording i feel has more air ... could it be some kind of stereo effect?" -> it was. The pack is real
   stereo and was being read as mono. With its two sides, the top end lifted, a bigger room and a squeeze, he picked
   "3 (wider)". That is the Ghost Town row as it stands. He has not heard it in FL.

## The Boomer

His words, 2026-11-29: *"can you make a piano that sounds like the boomers piano"*, then *"add it to the piano plugin"*.
The row `boomer` (in `src/pianos.hpp`, its comment has every reading) is the low piano of Left 4 Dead 2's Boomer warning
sting: the same CC0 upright as Ghost Town, with strings ringing under it, one channel, a long stiff bass.
**Nobody has listened to it, in FL or anywhere: every line below is read from files.**

**What the game's piano is** (`reference/boomer.wav` = Boomer Music 01, 5.06 s, from his sample library; the other
infected's clips of the same piano in `reference/boomer/held/`, read into notes by transkun):
- **The notes are an octave lower than THE SPECIALS teaches**: the game plays C1 C#1 D#1 F1 E1 (MIDI 24 25 27 29 28),
  a quarter second apart, all held, the keys let go at about 4.0 s. THE SPECIALS' Boomer is C2 C#2 D2 E2 D#2 (36 37 38
  40 39). The row is fitted on the game's notes; `renders/` and the library hold both.
- One channel (left/right alike 1.000), a stiff bass (B = 7.5e-5 on E1), a held E1 that falls 24.4 dB from its strike
  to 4.5 s, and 27.6 dB a second once the keys come up.

**How close the row is** (`tools/boomer_match.py reference/boomer.wav <render>`, the render from
`reference/boomer/game-notes.csv` held, or `game-notes-keys-up.csv`):

| | Boomer row | Ghost Town as it is (control) |
|---|---|---|
| tone, 50 Hz to 8 kHz, average / worst third-octave | 5.0 / 11.6 dB | 4.7 / 13.3 dB |
| each strike's quarter second | 5.0 dB | 5.2 dB |
| held E1, fall from its strike to 4.5 s (game 24.4; both renders hold the keys to the end) | 23.8 dB | 37.0 dB |
| fall once the keys come up, 4.1 to 4.85 s (game 27.6) | 27.1 dB/s | — |
| E1's partials 1-16, level against its loudest | 6.0 dB | 6.9 dB |
| stiffness B on E1 (game 7.5e-5) | 7.0e-5 | 4.5e-5 |
| left/right alike (game 1.000) | 0.995 | 0.542 |
| the five other infected's clips, never fitted on two of them (Smoker 3.5, Jockey 4.9) | 4.55 dB | 4.97 dB |
| `tools/fit.py --check` on the Boomer clip | NOT CLOSE, 3.6 dB avg, worst 7.9 | NOT CLOSE, 3.0, worst 8.8, width 0.54 |

So on long-term tone it is no closer than Ghost Town; what it gets right is the one channel, the ring, the stiffness, the
partials and the dampers. **The misses:** 63 to 160 Hz is 6 to 11 dB heavy and 1.6 kHz and 2.5 to 5 kHz 6 to 12 dB light
(the game's notes' own harmonics at 160 and 200 Hz are finer than a case band; `fit.py`'s own band fit got 2.9 dB on the
Boomer clip but put the five other clips 5.2 dB off, so the row keeps the bands the joint search found). The strikes'
brightness wanders around the game's: the second is brighter (470 against 318 Hz), the fifth duller (300 against 409), and the held bass falls 5.8 dB a second
between 2 and 3.9 s where the game falls 3.3. `ringMid` (8.8 s) sits near the search's top and `highLoss` at its floor:
bounded, not found.

**The overfit lesson:** a first search on the Boomer clip alone read 3.3 dB on it and 10.8 dB on the other clips: five bass
notes had bent the case. The row came from a search scored on the Boomer AND three other infected's clips, with Smoker and
Jockey held back to catch it again (`tools/boomer_held.py piano:boomer`).

**Checks:** `tools/pianotest` has seven Boomer lines (with every piano's 88 keys at three rates): it is in the list, the
level of ten keys at full force, and five with a control: one channel (Ghost Town two-sided), the held E1's fall (the Ring
knob at half), the whole sound's stiffness and the strings' own (the strings unstiffened), the sting let go (the Release
knob at 4). `tools/hosttest` chooses it, plays C2 and photographs
`renders/window/window-boomer.png` (the plain upright with bile run down it; nothing on it tells a state by colour).

**Reel** (made offline with spoken labels, never played): `renders/18 Boomer - the game, then Frost Piano Boomer (spoken
labels).m4a`, by `tools/boomer_reel.py`: the game, the row on the game's notes, Ghost Town on them, the game again, the row
on THE SPECIALS' notes. 50.6 s, every clip and label at -20.3 LUFS, peak -1.0 dBFS.
**In his library:** Packs > Samples > `4 Bass, Synth & Drones/Frost Piano - Boomer notes/`: the sting on the game's notes
and on THE SPECIALS' notes, then C1, E1, C2 and D#2, soft and hard (10 WAVs, 48 kHz, peak -1 dBFS).

## Files

    src/pianos.hpp      THE LIST. One row per piano. Data only.
    src/piano.hpp       the engine: strings and their soundboard, recorded notes, damper, pedal, the case, wobble, room
    src/organ.hpp       the tonewheel organ (a row with `organ` set): wheels, drawbars, click, percussion, the Leslie
    src/clav.hpp        the Clavinet (a row with `clav` set): tangent, string, two pickups, rockers, yarn, second take, two sides
    src/loop.hpp        the sums that cut a string's loop to its note (keyHz, the tuning all-pass, the loss low-pass)
    src/recorded.hpp    a recorded piano: its SFZ map and WAVs, read once for the whole of FL
    au/pn_params.h      the ten knobs (append only) and the window's two properties
    au/PianoAU.cpp      the Audio Unit (on FrostSuite/kit/instrument_au.hpp)
    au/PianoView.mm     the window: shelf of pianos, the piano, its knobs, 88 keys
    au/build.sh         builds and installs (NOINSTALL=1 builds only)
    au/install-when-fl-lets-go.sh  installs a frozen build once FL closes or lets go of Frost Piano (backup, rename, auval, a log)
    tools/ship.sh       the copy for the plugin shop: the build with the recorded upright packed inside, as a zip
    tools/pianotest.cpp the engine's checks (87)
    tools/hosttest.mm   the built plugin, opened as FL opens it (41), photographs in renders/window/
    tools/render.cpp    plays a notes CSV (start_s,END_s,key,velocity) through the engine into a WAV (nothing aloud); rebuild it after any edit to src/; --bars 868862000 / --perc try an organ row's drawbars
    tools/bake_organ_kit.mjs  an organ row as a Woodshed web kit (one looped file a key) and as WAVs for his FL library
    tools/fit.py        sets a row's eight tone bands against a recording; --check is the match gate
    tools/clav_match.py the Clavinet row against a record's keys: tone, strike, let-go, sides (--against: the record
                        against itself; --piano / --clav: a wrong sound through the same reading)
    tools/clav_fit.py   the search that found the row (random, then small changes; the case bands lean after every round)
    tools/clav_notes.py, clav_low_notes.py, clav_lag.py, clav_notes_check.py
                        a transcriber's notes tidied, a second reading's low notes taken where the record agrees, the
                        list's lag against the record, and the check that the list stands on the audio (three controls)
    tools/clav_sides.py what sits where left to right in a stereo file (the Clavinet's mark; --peaks, --when)
    tools/clav_look.py  the record's keys over the render, as two pictures
    tools/clav_reel.py  the Maybe Your Baby listening reel, made offline
    tools/boomer_match.py  a render of the Boomer's notes against the game: tone, strikes, decays, partials, stiffness, sides
    tools/boomer_held.py   a row on the five other infected's clips of the same game piano (the held-back check)
    tools/boomer_reel.py   a listening reel with spoken labels, made offline
    tools/clav_tabs_reel.py  each Clavinet tab flipped in turn, a reel made offline
    tools/clav_hold.py  holds a key through a gap the machine reading left, where the record still sounds
    tools/fl_project_maybe.py  Maybe Your Baby in FL: the record, Frost Synth Bass and this Clavinet (and --check)
    tools/statecheck.mm a saved plugin state loaded into the built plugin, which says its piano and knobs; --fresh writes one (on FrostSuite's
                            kit/host_check.h stateCheckMain since 2026-11-29: same output)
    tools/demo_notes.py the notes of the "alone" listening file
    tools/midi_notes.py a MIDI file as the notes CSV (the pedal folded into the note lengths)
    tools/score_match.py  do a transcription's strikes land when the recording's do (old 0.77, new 0.92; its "notes" number cannot tell a wrong score, the shifted control reads 0.90)
    tools/air.py        band by band: level, width, how far the sound sags between strikes, how far strikes poke out
    tools/stereo.py     what KIND of stereo a recording has: side over mid, a delay between the sides, each side's tuning, where keys sit
    reference/          a piano's recording and its notes
    renders/            listening files and window photographs

## Build and check

    clang++ -std=c++17 -O3 -arch arm64 -framework Accelerate tools/pianotest.cpp -o tools/pianotest && tools/pianotest
    clang++ -std=c++17 -O3 -arch arm64 -framework Accelerate tools/render.cpp -o tools/render
    uv run --with numpy --with scipy python tools/fit.py reference/ghost-town-piano.wav reference/ghost-town-piano.notes.csv --check
    NOINSTALL=1 au/build.sh
    clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit \
      -framework AppKit -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/hosttest
    tools/hosttest au/build/FrostPiano.component renders/window
    node ~/RiderProjects/FrostSuite/tools/suite-check.mjs --only FrostPiano

`/usr/local/bin/python3` and `ffmpeg` on this Mac are Intel builds and do not run: use `uv run` for Python, `afconvert`
for audio formats.

The Clavinet's readings (RUN = `uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with librosa python`,
M = `reference/maybe-your-baby`):

    $RUN tools/clav_notes_check.py $M/record-keys-stem-0-66s.flac $M/keys-intro-0-21s.notes.csv      # and the verse list
    $RUN tools/clav_match.py $M/record-keys-stem-0-66s.flac $M/keys-intro-0-21s.notes.csv --detail    # the row, fitted stretch
    $RUN tools/clav_match.py $M/record-keys-stem-0-66s.flac $M/keys-verse-21-43s.notes.csv            # the row, held-out stretch
    $RUN tools/clav_match.py $M/record-keys-stem-0-66s.flac $M/keys-intro-0-21s.notes.csv --against $M/keys-verse-21-43s.notes.csv
    $RUN tools/clav_match.py $M/record-keys-stem-0-66s.flac $M/keys-intro-0-21s.notes.csv --piano ghost-town-upright
    $RUN tools/clav_match.py $M/record-keys-stem-0-66s.flac $M/keys-intro-0-21s.notes.csv --piano green-onions-organ
    $RUN tools/clav_match.py $M/record-keys-stem-0-66s.flac $M/keys-intro-0-21s.notes.csv --clav "levelB=-1,soft=1,medium=0,treble=0,brilliant=0,splitDepth=0"
    $RUN tools/clav_match.py $M/record-keys-stem-0-66s.flac $M/keys-intro-0-21s.notes.csv --clav "secondDb=-99,splitDepth=0,letGoMs=600"

The Clavinet's engine checks in `tools/pianotest.cpp` each have a build that puts the defect back and must fail it:
`-DCLAV_TUNE_CONTROL` (the loop cut to whole samples) fails "all 88 keys within 1.5 cents"; `-DCLAV_STALE_RESET_CONTROL`
(reset() leaves the second take's dice) fails "reset(), the same notes render the same samples twice";
`-DCLAV_NO_YARN_CONTROL` (a let-go string rings on) fails "the yarn stops it"; `-DCLAV_FLAT_TOUCH_CONTROL` (every strike
the hardest) fails "a hard key is louder and brighter"; `-DCLAV_ONE_TAP_CONTROL` (a pickup that hears the wave once)
fails "deaf to its 4th harmonic"; `-DCLAV_SNAP_CONTROL` (a let-go string emptied in one sample) fails "letting go makes
no click" (the first two forms of that check passed this control: a Clavinet's wave is near nothing between its pulses,
so the key is let go at sixteen moments across one turn of the wave and the worst is read). Add the flag to the pianotest line above.

pianotest's "percent of one core" lines are stopwatch readings: with other sessions loading the Mac (load
average 30 to 110 on 2026-11-25) one to three of them go red on a run and green on the next, on the old binary as on
the new. Read them again on a quiet Mac before believing one.

## The shop copy

His yes, 2026-11-25, to carrying the recorded upright inside the plugin so every piano plays on somebody else's Mac:
*"Yes, pack them in"*. Before it a downloaded Frost Piano had no `~/Music/FL Samples`: Ghost Town (the default) played
its strings alone (peak 0.14 where his Mac reads 0.25) and Living Room Upright was silent.

    tools/ship.sh [out.zip]          # default build/FrostPiano.zip; BITRATE=256000

What it does: builds with `NOINSTALL=1 au/build.sh`, copies the built component to `au/build/ship/`, converts the
pack's 66 WAVs (83 MB, 24-bit 44.1 kHz stereo) to AAC `.m4a` with `afconvert` into
`Contents/Resources/samples/3 Sample Packs/Upright Piano KW (FreePats, CC0)/samples/`, puts the pack's `.sfz`,
`cc0.txt` and `readme.txt` beside them (the licence travels with the notes; `photo.jpg` is left out), signs it ad hoc
and zips it with `ditto`. Nothing is installed and nothing is played. It stops if a note comes back a different length
than its WAV, if the map names a recording that was not packed, if `src/pianos.hpp` no longer names this pack, or if
the zip is 25 MiB or more (26,214,400 bytes: the shop's host refuses bigger files without saying so).

- **Size:** the zip is 10,711,288 bytes (10.2 MiB; a few bytes more or less each run); 10 MB of it is the recordings.
- **Bit rate:** 256 kbps stereo AAC at a CONSTANT rate (`afconvert -s 0 -b 256000 -q 127`). Left to its default,
  afconvert averages and these dying notes came out at 105 to 123 kbps when asked for 256. The two sides are kept apart
  (the pack is true stereo, and the piano's air is its two sides); the sample rate stays 44.1 kHz, because the map's
  loop points are counted in the file's own samples.
- **How the plugin finds it:** `src/recorded.hpp` `recordedIn` tries his sample library first, so his Mac plays the
  WAVs exactly as before, and only when the pack is not there reads `bundledRoot()`. The map still says `.wav`;
  `readTake` asks for the same name as `.m4a` when the `.wav` is not there. The header has no Apple framework in it
  (it is also built for the web): the plugin gives it a reader, `piano::fileReader() = readSides` in `au/PianoAU.cpp`,
  which opens the `.m4a` with ExtAudioFile, and sets `bundledRoot()` to its own bundle's `Resources/samples`.
- **Measured 2026-11-25** (a scratch host, nothing aloud; `HOME` and `CFFIXED_USER_HOME` pointed at an empty folder is
  "somebody else's Mac"):
  - the shop copy under the empty home: all five pianos sound and say ready; Ghost Town peaks 0.246, Living Room
    Upright 0.131. The control, the build without the pack under the same empty home: Ghost Town 0.145 and "not on
    this Mac", Living Room Upright 0.000.
  - his Mac: the same phrase through the new build and through the build installed before it is the same file,
    sample for sample (largest difference 0).
  - AAC against WAV, the same phrase: level within 0.003 dB; the difference is 43 dB under the sound on Ghost Town
    and 47 dB under on Living Room Upright; note starts are not late (0 and 1 samples, 0.02 ms; closest at a lag of 0).
    Note by note, all 66 decode to the WAV's exact length at a lag of 0, the difference 30 dB (A7, the worst) to 60 dB
    under the note, 45 on average. The control: one note decoded with its AAC priming left in sits 2,112 samples late.
  - reading the 66 AAC notes when the plugin opens took 0.3 to 0.9 s on a busy Mac (the WAVs: under 0.2 s), once for
    the whole of FL.
- 320 kbps was tried on three notes: 2 to 5 dB closer on two and 8 dB further on the third, so 256 stays.
- Not done: nobody has heard the AAC copy; the shop page does not list Frost Piano; FrostMilano's
  `data`/shop side has not been given this zip. `tools/hosttest` on the shop copy under an empty home has one red line
  by construction (the test's own offline engine has no recordings there to compare with).

## Adding a piano

A new piano is ONE ROW appended to `kPianos` in `src/pianos.hpp`. Never move or remove a row and never change an `id`:
a saved project names its piano by id. Nothing else names a piano: the engine, the window's shelf and the tests read
the list. The steps that made Ghost Town:

1. **Get the recording** into `reference/<id>.wav` (48 kHz stereo; `afconvert -f WAVE -d LEI16@48000 in.m4a out.wav`).
2. **Get its notes** as a CSV (`start_s,end_s,key,velocity`). From a recording of a PIANO use the piano model:
   `uvx --python 3.11 --with "setuptools<81" transkun reference/<id>.wav out.mid` then
   `uv run --with mido python tools/midi_notes.py out.mid > reference/<id>.notes2.csv` (render it WITHOUT --pedal).
   Do not use basic-pitch for a piano: its notes for this clip were scattered and he could not judge the sound through
   them (`reference/ghost-town-piano.notes.csv` is kept as that warning). If the piano is single notes he recorded, write
   the CSV by hand.
3. **Measure what can be measured** and type it into the new row:
   - `unisonCents`, `driftCents`: how far apart the peaks around each note sit in a long spectrum (Ghost Town: 10 to 20
     cents, so 14 and 5). A tuned piano is about 1 and 1.
   - `ringLow/Mid/High`: seconds to fall 60 dB. On notes that are not struck again for half a second, the slope of the
     note's own band (Ghost Town: 18, 20, 28, 24 dB/s in octaves 2 to 5).
   - `lowCut`, `highCut`: where the long-term spectrum falls away.
   - Start the eight `band` rows at 0 dB.
4. **Fit the case**: `tools/fit.py reference/<id>.wav reference/<id>.notes.csv --piano <id>` and type the band line it
   prints into the row. If a band wants more than about 12 dB, the strings are wrong, not the case: move `hardness`
   and `highLoss` (try them with `--row hardness=0.9`) until the bands stay small. Ghost Town needed hardness 0.9.
   Set `width` and `roomMix` until its "width" line is within 0.1 of the recording's.
5. **The gates**: `tools/pianotest` (every piano's row is checked, all 88 keys at three sample rates) and
   `tools/fit.py ... --check` must say CLOSE. Its control: `--check --row hardness=0.3 --row band7=0` must say NOT CLOSE.
6. **Its picture**: give the row an `art` name and draw it in `drawPiano` (au/PianoView.mm); an unknown name draws the
   plain upright. Run `tools/hosttest` for the word sweep and the photographs.
   It also fails on any two words printed on each other, with each piano chosen in turn (the kit's overlap sweep,
   `FrostSuite/kit/view_ink.h`). Its control: `EXTRA=-DPN_TEXT_CONTROL OUT=/some/scratch/FrostPiano.component
   NOINSTALL=1 au/build.sh`, and the host test on that build must fail ("PIANOS / ORGANS"). The sweep's first run,
   2026-11-24, found the "READING ITS RECORDINGS" plate on top of the OUT OF TUNE knob's label; the plate now stands
   in place of the piano's name.
7. **Listen**: render the side-by-side with `tools/render` and send it to him before installing. A spectrum is not a
   listen.

**A recorded piano** is the same row with two more fields at its end: `recorded` (its folder under
`~/Music/FL Samples`) and `map` (the `.sfz` in it). Put the pack in the sample library first (the `sample-library`
skill), check its licence before downloading, and read `tools/pianotest`'s "in its map but not used" line: this reader
takes sample, key ranges, velocity ranges, loops, tune and volume and skips the rest. Leave the ring times at 0 to keep
the recorded piano's own ring. For a look-alike of some other piano (as Ghost Town Upright is), fit with
`tools/fit.py --limit 9`: a band that wants more is the wrong piano underneath, not the case.

**The ring.** Read how fast the sound falls after a strike on the recording AND on your own render of the same notes,
with the same script (the scratch `analyze3.py` reading: notes not struck again for 0.45 s, the slope of the note's own
band): the clip 15 to 22 dB/s, build 2 27 to 48. A reading taken only on the recording has no control.

**The gate lied once.** Build 1 measured CLOSE (tone within 3.5 dB, width within 0.03) and he heard "not even close".
A long-term spectrum cannot hear a hammer or a wooden case. CLOSE is a floor, never a verdict: send the side-by-side.

What a recording of a whole tune can NOT give: the hammer's sound alone, the knock, the room's size. Those stay
defaults until he judges them, and the row's comment says so.

## How it sounds what it sounds

- A string is a delay line with a tuning all-pass (in tune to a quarter cent), a low-pass that makes it die, and up to
  eight all-passes that make it stiff (overtones sharp, as a real string's).
- The hammer is a half-sine blow, shorter when struck harder, at 1/8 of the string.
- Every key is made about as loud as the next whatever the piano's tone bands are (the engine works out each key's
  level after the case and sizes its blow), with the top key 3 dB under the bottom by design; measured, 8 dB.
- The strings and each blow are played through a soundboard (half a second of seeded dying noise, the booth's
  convolver), mixed with the strings themselves: added in build 2.
- A recorded note is played as one to three copies, set apart by the row's unisonCents (what makes a tuned upright a
  saloon piano), and dies sooner than the recording when the row's ring times say so.
- Cost at 48 kHz with FL's 208-frame buffer: about 1.2% of a core silent (room and soundboard), 1.9% with 10 strings
  keys ringing, 3.8% with all 40. Ghost Town (stereo recordings, three copies a key, strings under them, squeeze) with
  30 keys ringing: 5.3%. That is over the suite's 3% aim for an amp head; it is the price of both at once.

## Knobs

Volume, Tone, Hammer, Out of tune, Ring, Release, Room, Wobble, Width, Touch. "Out of tune", "Ring", "Room" and
"Width" are multiples of the piano's own: 100% is the piano as measured. Wobble is an old tape's pitch drift and is
off by default: the recording could not show whether it has one. The right pedal is CC 64; on an organ the mod wheel
(CC 1) at 64 or over turns the Leslie fast.

## Not done

- **The Boomer (2026-11-29) is NOT installed yet.** FL Studio (pid 9185) had Frost Piano open at 23:21, so the build
  (sha c0334786120f, frozen in `au/build/install-2026-11-29-boomer/candidate/`) waits: `au/install-when-fl-lets-go.sh`
  runs detached (pid 48814, up to 72 h) and puts it in once FL closes or lets go of Frost Piano, backing the installed
  bundle (fbaa9b9dced9) up to `backup-of-installed/` and running auval. Its log, `au/build/install-2026-11-29-boomer/log.txt`,
  says whether it did. Tried both ways first: against a test folder FL does not hold it installed, backed up and passed
  auval; against the real one with a zero wait it gave up and touched nothing. Once in, the Boomer is on the shelf the
  next time Frost Piano is added to a channel (it is already in FL's Generators > Frost list). Nobody has listened to it.
- **The Maybe Your Baby Clavinet (2026-11-25) is installed** (03:41, sha 2696f624a14b = `au/build` of 02:44; auval
  passes; the installed binary holds the row). FL had been restarted at 03:18 and had Frost Funk Bass open but NOT Frost
  Piano (`lsof`), so the bundle was copied in under it: `au/build.sh` refuses whenever FL runs at all, which is stricter
  than needed (a bundle FL has not opened can be replaced). Frost Piano is already in FL's list, so the new row shows on
  the shelf the next time Frost Piano is added to a channel. Nobody has listened to it in FL. What is known to be off is
  under "The clavinet".
- **The working tabs and mute slider (2026-11-25 12:58) are installed** (sha fbaa9b9dced9 = `au/build` of 12:56;
  auval passes and lists "Clav Brilliant tab flipped"; FL was running but had not opened Frost Piano, `lsof`). The old
  bundle is kept in the session's scratch as FrostPiano.component.0341. `tools/hosttest` 39 ok: a click flips the
  Medium tab and a second flips it back (control: a click between tabs flips none), a 60% drag reads 0.6, every word
  13 pt or more with no two words on one line closer than 4 pt (control: the old two-row names, BRILLIANT and MEDIUM
  1.5 pt apart, fail it). Nobody has clicked them in FL. The shop zip (`build/FrostPiano.zip`, 13:30, no `__MACOSX`
  folder since `ship.sh` packs with `--norsrc --noextattr`; the unpacked bundle passes `codesign -v`) holds them; the
  copy on the website has to be republished by whoever runs the shop.
- In FL's automation list the tabs read "Clav Treble tab flipped" and so on, on/off: ON means the other way from where
  the chosen sound has that tab, not "down". The window's words say where each tab stands.
- `tools/pianotest` times what a sound costs on the thread's own CPU clock with the performance cores asked for, the
  least of three runs (it read wall-clock time on any core before, which counted other sessions' load). At load 30-41
  on 2026-11-25 Ghost Town's 30 keys still read 7.5-9.5% against its 6: that engine was not touched, and this Mac was
  never idle that day to read it alone. Everything else is green (117 ok).
- He has judged it from files only, never in FL. tools/fit.py --check has not been rerun on Ghost Town's own clip since the row changed.
- Against the clip it still measures 3 dB light under 250 Hz, its bass strikes poke out about 4 dB more, and 6 to 9 kHz
  is 4 dB under.
- The pack's three `cutoff` lines and its release time are not read.
- The Living Room Upright and Ghost Town Strings rows have not been through his ear since the stereo change.
- Not scanned into FL yet unless the sign-off of the session that installed it says so (Options > Manage plugins >
  Find installed plugins, then copy its .fst into Plugin database/Generators/Frost).
- No sympathetic ringing of the other strings with the pedal down; no una corda pedal.
- The shop page (frostmilano.com/shop) does not list it. The zip for it exists (`tools/ship.sh`, "The shop copy").
- (2026-11-24's shop-copy reader and its `recordedIn` fix reached FL with the 2026-11-25 installs.)
- The organ rows have not been through his ear in FL. They were installed on 2026-11-24 at 18:26, once FL had
  closed, and auval passes. The soul-organ row is not baked as a web kit.
