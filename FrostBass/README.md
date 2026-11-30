# Frost Funk Bass

A bass synth for FL Studio (Audio Unit instrument, `aumu FFnk FrML`, shown in FL as **Frost: Frost Funk Bass**).
His ask, 2026-11-24: *"can you make a synth that does what thunder cats bass does in his hit? i think its a synth not
an actual bass"*. The hit is "Them Changes". This plugin is a synth that does what that bass does: plucked bass strings
into one envelope filter that every pluck throws open and that then sweeps shut. Read
`~/RiderProjects/FrostSuite/SUITE.md` before changing anything here.

**Bass or synth on the record? A real bass, by his own account.** Song Exploder's episode on the song has a transcript
(songexploder.net/transcripts/thundercat-transcript.pdf, linked from songexploder.net/thundercat). In it Thundercat says
the chords are him on a custom six-string bass, and of the bassline that goes with them that it goes through a
Moogerfooger Envelope Filter, a pedal he says is like "playing a synth". That is why it gets taken for one. The tab
agrees: its tracks are named "Bass - Root Notes (Effects ON)", "Bass - Secondary (Effects ON)" and "Bass Main (Effects
OFF)", and a note in it reads "effects could be a phaser or a envelope filter". No source gives a pedal setting.
(Before a review pointed at the transcript this file said "likely, not proven": I had read the episode's page and not
the transcript one click from it.)

## The sounds (rows of `src/sounds.hpp`; a new sound is one row appended, ids never change)

| id | name | what it is |
|---|---|---|
| `changes` | Changes | the string through the envelope filter, as he picked it by ear ("4 is right, build it": more quack, wider sweep) |
| `bare` | Bare String | the same string with the filter off, for the record's clean main part and its chords |
| `record` | Record Match | fitted to the bass Demucs split out of the record (2026-11-24 evening, after "the synth still sounds very far off"): a dark round string into a low, gentle envelope filter |
| `recordclean` | Record Clean | the Record Match string with the filter off, for the main part |
| `played` | Played | Changes as he picked it, played by a hand: no two strikes alike, each a little off the grid, the finger's scratch, a fuller low end (2026-11-24 night, after "sounds like a synth") |
| `playedclean` | Played Clean | Bare String played the same way, for the main part |
| `soft` | Soft | Changes softened (2026-11-25, after "still too synthy too rough needs to soften up"): a round thumb, no drive, 9 dB less middle. His pick, "Version 4, less middle" |
| `softclean` | Soft Clean | the Soft string with the filter off, for the main part |
| `softdeep` | Soft Deep | Soft with the note itself up front (2026-11-25, after "the octaves need to sound right"): a dark pluck (bright 0) struck nearer the middle of the string (pluckAt 0.28) with the sub 15 dB up (+7). Soft's roots carried more of the octave above than of the note; Soft Deep's 2nd/3rd/4th harmonics read -1.5 / -8.7 / -12.8 dB against the note, the record's bass -2.4 / -7.9 / -13.4. Heard by him only in reels 14 and 15 |

His pick "4" was the measured-match row with the sweep 1.3 times as wide and the quack up; the row holds exactly
that (`openHz` 2018.3 = 300 x (1300/300)^1.3), not a rounded number.

## The knobs (`au/fb_params.h`, append only)

Volume, Quack (0..2), Sweep (0.25..2), Speed, Bright, Sub, Octave, Drive, Squeeze, Release, Filter. Every one changes
the sound over EVERY QUARTER of its travel (`tools/basstest`: five settings a knob, neighbours at least -30 dB apart,
which is a 3% change of the waveform; the least of the 44 is Sub's first quarter at -24 dB). Its control is a build
with `-DFB_BRIGHT_CONTROL` (Bright as it was), which must fail on "Bright (last quarter)". What two reviews on
2026-11-24 found dead, and what each knob does now (`src/sounds.hpp` holds what Quack and Bright mean; the window's
picture of the filter reads the same resonance the engine plays):

- **Quack** past 100% also lets the soft ceiling on the resonant peak go; the picture of the filter grows with it.
- **Sweep** stops at 200% (past it the filter is above hearing).
- **Bright** at +100 reaches the brightest pluck there is (it used to stop moving at +50 on these sounds).
- **Squeeze** past 100% holds the pluck's spike too: a soft cap comes down on it with make-up gain, so the level
  stays within about 2 dB and the spike over it falls (crest on a phrase: 11.7 dB at 100%, 7.1 at 200%; Bare String
  13.1 and 8.8). Its first version only lowered the compressor's threshold and came out 10 dB quieter and spikier.
- **Drive** is faint over its whole travel (a first guess, never measured against the record).

On Bare String the four filter knobs are drawn dim and read "off". With the knobs where they start, the sound is
sample for sample what he picked (a render before and after these fixes compares equal).

## Record Match (2026-11-24 evening)

His word after hearing Changes: *"the synth still sounds very far off"*. Measured against the record's bass stem
(`reference/record-bass-stem.flac`) over the whole song, the three parts on Changes / Bare String, level-matched at
40-250 Hz, were 7-13 dB short under 63 Hz and 10-22 dB too loud above 250 Hz; the spectral centre (40 Hz-4 kHz) sat
near 300 Hz against the record's 96, and each strike fell 2-3 dB in its first 350 ms where the record's swells about
1-2 dB. A bright spiky pluck where the record is a dark round one. (The earlier sweep reading looked only above 250 Hz,
which is why it never showed this.)

`tools/record_fit/` (`build.sh`, then `fit.py`): a renderer that matches `tools/render` to 6e-8 (control: one setting
changed moves it), and a score against the stem of the third-octave shape 30 Hz-2.5 kHz, the level 0-350 ms after each
roots strike with 0.4 s clear, and the centre over time. Score: Changes 23 (25 on the whole song). A random search
of 200 settings, then local rounds, fitted on 5.9-96 s, reached 5.0; on 96-180 s, which it was not fitted on, it read
11.7 against Changes' 32. Refitted on the whole song: 4.7 (`best_full.json`), the rows `record` and `recordclean`.
Where it lands: third-octaves within about 3 dB from 30 Hz to 2.5 kHz, centre 94-113 Hz against 89-100. On the reel's
Verse 1 clip (29.4-44.4 s), against the record: as it was -10.3 / +13.6 / +18.6 dB in 30-63 Hz / 250 Hz-1 kHz /
1-4 kHz, centre 319 Hz; Record Match -0.2 / +2.0 / +2.7 dB, 107 Hz; with Quack 150% and Sweep 130%, -0.5 / +3.7 /
+4.0 dB, 121 Hz; the record 96 Hz. The settings it found: the string plucked near its middle (0.49) and as dull as the
engine goes (Bright 0), ring 8.3 s, sub -0.6 dB, the filter resting at 171 Hz and opening to 770 with quack 0.41, open
in 11 ms and shut over 181, more drive (0.56), little squeeze (0.1). Trim -3.9 dB: as loud as Changes at Volume 0.
Several landed on the end of their range (Bright 0, squeeze 0.1, pluck point 0.5): the record is darker than this
string can be made, and the leftover top (+2 to +3 dB from 250 Hz up) is that.
The window's sound cards are 58 pt tall so six fit; a name and one short line each.

**What the review found after (2026-11-24 night), and why Played came next.** The split-out bass is DARKER than the
record: Demucs moves much of the bass's 250 Hz-2.5 kHz strike into its "other" stem. Read against the record with its
other instruments (`reference/record-bass-plus-other.flac`) above 250 Hz, Changes is only +3.7 dB too bright there and
Record Match is -9.8 dB too dark (`tools/record_fit/compare.py`, which reads under 250 Hz against the split bass and
above against the record). Record Match also lost the quack: its filter barely moves. So Record Match overshot, and
his ear then named the real gap, which no band shape shows: *"sounds like a synth"*. The hold-out reading above
(11.7 on 96-180 s) came from a half-song fit whose settings file was not kept; `holdout.py <settings.json>` re-runs it
on any settings, but that exact number cannot be re-run.

## Played (2026-11-24 night)

His answer when asked what is far off: *"Sounds like a synth"*. He could pick from: too bright, wrong wah, notes or
timing, sounds like a synth.

Measured with `tools/record_fit/played.py` (final build, renders of 22:40), strike by strike, on the roots' strikes that
have 0.15 s clear before them. "Three parts" is the FL project's mix: roots and octave line at Volume -4, main at -7.

| | the record (bass + other) | split-out bass | Changes, three parts | Played, three parts | Played, roots alone |
|---|---|---|---|---|---|
| level, strike to strike (dB) | 1.57 | 4.35 | 2.34 | 2.52 | 1.02 |
| brightness, strike to strike (semitones) | 3.63 | 2.79 | 2.47 | 3.50 | 3.66 |
| where strikes land against the note list (ms spread, median) | 16.0, +15.0 | 15.8, +18.8 | 0.2, -0.4 | 13.2, +24.8 | 13.6, +26.2 |
| the finger: 2-6 kHz, first 15 ms against the next 45 (dB) | +2.1 | +2.4 | +2.9 | +3.2 | +1.3 |
| the strike: 250 Hz-1 kHz / 1-2.5 kHz, 40-100 ms after it against 0-15 ms (dB) | -1.6 / -3.5 | +0.7 / -3.5 | -3.0 / +2.1 | -2.8 / -4.5 | -3.2 / -2.9 |

Control: on Changes' roots alone the script reads 0.00 dB / 0.00 semitones / 0.1 ms. An earlier onset reader read
+50 ms there and was replaced.

Band shape (`compare.py`, dB against the record: under 63 Hz / 63-250 Hz / 250 Hz-2.5 kHz):
- Changes: -10.0 / +1.9 / +3.7
- Played: -1.8 / +0.9 / -0.1, every third-octave from 63 Hz to 2.5 kHz within 2.5 dB except 200-250 Hz (+4.5)

What it was: every strike of Changes a copy of the last, on the grid to the sample, and its filter still OPENING 40-100
ms after the strike (it opened over 30 ms: about 100 ms to get there), so the top RISES where the record's falls.

The engine's three new row fields in `src/sounds.hpp` are 0 on every older row. Those rows render as before to within
4e-7 (-128 dBFS: the voices are now summed in another order).
- **life** 0..1: each strike is drawn afresh.
  - How hard it is played (+-3.5 dB into the filter).
  - That NOTE's own loudness, +-6 dB before the squeeze. A first try scaled the whole output, so every strike moved
    the notes already ringing (the third review measured a held E stepping 4 dB). `-DFB_LOUD_CONTROL` puts that back,
    and basstest fails it.
  - The pluck's brightness (+-0.4), where along the string it is plucked (+-30%), and +-4 cents.
  - The draws come from a seed set when the plugin is reset. Whether FL resets it before each play or bounce is not
    checked, so a bounce is not promised to repeat.
- **lateMs**: a strike lands 0..lateMs after its note.
  - ONE lateness per instant: a chord, or the three parts on one beat in three copies of the plugin, lands together.
  - It is drawn from the instant itself (the engine's sample clock), so copies whose clocks started together agree.
  - The first try drew one per key and smeared chords up to 45 ms; `-DFB_FLAM_CONTROL` puts that back, and basstest
    fails it.
  - The let-go is held back the same, so every note keeps its length.
  - **Played from a keyboard, every key lands 0-45 ms late too.** There is no knob for it yet; pick Changes to play live.
- **finger**: a 6 ms high-passed scratch at the strike, added AFTER the envelope filter. The filter is still shut at
  the strike.

Played is Changes, his pick, with these changes:
- life 1, late 45 ms, finger 1.
- The sub at +6 dB (from -8).
- The filter opening in 6 ms (from 30). His quack amount (0.97) and sweep width (to 2018 Hz) are unchanged.

Played Clean is Bare String the same way. Trims are -3.6 and -3.8 dB, so each is as loud as Changes / Bare String at
Volume 0 (roots -18.4 / -18.4 LUFS).

The window holds six cards: `renders/window/window-played.png`.

`tools/basstest` holds it (53 checks), each with its control:
- Life's strikes differ in level; no-Life sounds don't.
- Late's strikes land 0..45 ms late; no-Late sounds land on the note.
- A chord lands as one: 0 ms, and 33 ms on the control build.
- Two copies agree on an instant (and fail on the control).
- A held low E keeps its level under six other strikes: 0 dB, and 10.3 dB on the control build.
- Nothing is left stuck after notes shorter than the lateness.

**The reel:** `renders/5 the record, then Changes, then the new Played sound, then the record again (spoken labels).m4a`.
- 29.4-51.4 s of Verse 1, each clip brought to the record's loudness.
- Peak -0.9 dBFS, nothing at full scale.
- **He has not heard it.**

**The FL project:** `Projects/Them Changes - three bass parts (Played)/`, built with
`FB_SOUNDS=played,playedclean tools/fl_project.py`.
- `--check` passes.
- Its saved states read played / played / playedclean through `tools/statecheck` on the installed copy.
- FL opened it at 22:43 with build 814df585c44c loaded (lsof).

## Soft (2026-11-25)

**His words:** "whow me both back to back" (Changes, then Played), then "the first one was way better but still too synthy
to rough needs to soften uo". Of four softer versions of Changes (`renders/9 ...m4a`) he answered "4 but show me it next
to the actual song"; `renders/11 ...m4a` put version 4 into the song in place of the record's bass (stereo, the bass
matched by loudness, the record's "other" stem high-passed at 110 Hz so its share of the old bass goes, a limiter to the
song's own ceiling), as is and with less middle, and he picked **"Version 4, less middle"**.

**What changed, three things against Changes:**
- **A round thumb** (`thumbMs` 0.8, a new row field). The strike's push is a raised cosine at least 0.8 ms long instead of
  a sharp triangle, so the strike has no corner in it. On the whole song's three parts the bursts above 6 kHz louder than
  -40 dBFS fell from 14,742 (worst -23 dBFS) to 667 (worst -36).
- **No drive** (`drive` 0): the grit.
- **Less middle** (`middleDb` -9, a new row field): one bell from the suite kit (`frost::BiquadF::peak`, 500 Hz, Q 0.9),
  after everything else so the squeeze cannot win it back. Before it, version 4 had about 13 dB more 250 Hz-1 kHz than
  the record's split-out bass. The reel's cut was 0.6 of a 250 Hz-1 kHz band taken out with zero phase; this bell is
  within 1.1 dB of it in every third-octave from 31 Hz to 2.5 kHz, measured on the summed three parts (fresh renders) (`tools/record_fit/middle_fit.py`).

**Proof that it is what he heard:**
- Soft with the middle cut left out (`render --middle 0`, Volume -4 / -4 / -7 as in reel 11) is version 4 byte for byte, on
  all three parts; with the cut on, each differs (the control). Checked on fresh renders after the last change to the rows.
- Changes renders byte for byte as before, because every older row has `thumbMs` and `middleDb` at 0.
- basstest checks the thumb on a low key and a high one: at least 6 dB less above 6 kHz in the first 15 ms than the same
  row with the old push (`render --thumb 0`), and the body within 2 dB. It also checks that the middle is down by
  `middleDb` at 506 Hz and not at 78 Hz, and, as a control, that every row without a cut plays the same samples with it
  left out. Mutation controls: with the bell switched off 4 checks go red; with the thumb's round push switched off
  (left as a long triangle) 3 thumb checks go red, and the low key on Soft still passes, because a longer push alone
  already cuts some of the fizz.

**Level:** both trims are -3.0 dB, as Changes and Bare String have, so the parts keep the balance he heard in reel 11.
(A first try raised Soft's trim to match Changes' loudness; that put the roots and octave line 1.3 dB hotter against
the chords than what he picked, which the review caught, and raising Soft Clean's as well made six keys at full force
peak at +0.7 dBFS, because with the drive off nothing rounds the peaks.) At Volume 0, Soft is about 3 LU and Soft Clean
about 4 LU under their old pairs. The FL project makes that up with its knobs: -1 / -1 / -4 (Changes' project: -4 / -4 /
-7), which keeps the balance; the three parts then come out 0.2 LU quieter than the Changes project (pyloudnorm on one channel of the summed parts: -19.0 against -18.8; a stereo reading is -16.0 against -15.8) and peak at -2.3 dBFS, against -2.5
for the Changes project.

**Drive on Soft:** the row has no drive of its own, so "x the sound's own" would leave the knob dead. On a sound with no
drive (`fbass::driveOf`) the knob reads "none" up to 100% (the sound as he picked it) and its top half adds the grit back,
up to Changes' own at 200%. basstest checks that 0% and 100% are the same samples and 150% and 200% each differ; with the
knob made dead again (a mutation) it goes red.

**The window** holds eight cards now: the shelf is 14 px taller (it still ends above the keys), each card 46 px, all
text 13 pt or more (hosttest 28/28, `renders/window/window-soft.png`).

**INSTALLED 2026-11-25** (sha 11fbf1746905, auval passes, hosttest 28/28 on the installed copy); FL reopened on the Soft project with it loaded.

**The FL project:** `Projects/Them Changes - three bass parts (Soft)/`, built with `FB_SOUNDS=soft,softclean
FB_VOLUMES=-1,-1,-4 tools/fl_project.py`; `--check` passes; its saved states read soft / soft / softclean through `tools/statecheck` on the
built plugin.

### The MIDDLE knob and the octave line (2026-11-25, later)

**His words:** "yeah but also the octaves need to sound right now" ("yeah" = add the MIDDLE knob), then, asked what is
wrong with them, "idk can you focus on the part of the song without vocals so i can hear the original better".

**MIDDLE** (knob 12, appended to `au/fb_params.h`): -18 to +12 dB at 500 Hz, added to the row's own `middleDb`. It reads
"as it is" at 0. On Soft, +9 dB gives version 4 back exactly (basstest); on the older rows it adds a bell where there was
none. The window holds twelve dials (`kDialStep` 73, `renders/window/window-soft.png`). basstest 78 of 79 on a Mac at load 90-117: the one red is its CPU check (5.5% of a core, the least of three runs, against a limit of 2; it measures the Mac too). Side by side in one run Soft costs 1.03x Changes, so the bell adds about 3%; Changes alone read 0.6-0.8% on a quiet Mac. hosttest 28/28 on the build.
**Built, NOT installed** until FL is closed on his OK.

**The octave line, measured in the intro** (5.9-29.2 s, the only stretch with no singing), each octave-line note's own
pitch against the root note sounding just before it (`tools/record_fit/octave/octread3.py`; octave notes follow their
roots rather than sounding over them, which is why a first reading that looked for them on top found none):

| | octave note against its root |
|---|---|
| the record, whole song | -12.1 dB |
| the record, bass + other stems | -12.7 dB |
| the record, bass stem alone | -21.7 dB (the split puts part of it in "other") |
| Soft as he picked it | -3.5 dB |
| Soft with the octave line's Volume 12 dB down | -12.1 dB (`octgain.py`) |

**That first reading was on the whole song with everything in it** (keys and all), as a review found; on the bass stem
alone the record reads -21.7. So it settled nothing by itself, and the next reading covers the whole MIDI.

**The whole MIDI against the record, the whole song** (his "you should be comparing it to our whole midi";
`tools/record_fit/octave/wholemidi.py`). Every note of all three parts is read by its own pitch, 30-170 ms after the strike, where no
note of another part sits on it or an octave/twelfth below (1105 of 1848 notes). Each source is set so the roots part's
median is 0, which leaves the balance of the parts. The record is read without its singing, two ways, because the split
is a machine's: bass + other stems (which also hold the keys, so they read the record's upper notes too loud), and the
bass stem alone (which loses the bass's upper notes to "other", so it reads them too quiet). The truth lies between.

| whole song, against the roots | record, bass + other | record, bass stem | ours as it is | ours, octave line + chords 15 dB down | 22 dB down |
|---|---|---|---|---|---|
| octave line (261 notes) | -12.9 dB | -20.0 | +3.7 | -11.0 | -17.9 |
| main part, the chords (772 notes) | -18.5 dB | -34.3 | -1.4 | -16.8 | -23.8 |

- **Our octave line AND our chords each stand 14 to 30 dB too loud against the roots.** The chords are the bigger miss,
  and the 12 dB on the octave line alone left them as they were.
- By section the record moves: verse 1 has the octave line at -9.7 and the chords at -16.3; verse 2 to the end -16.2 and
  -22.5. **The interlude's chords are loud on the record (-5.9)**, so a fader turned down for the whole song leaves them too
  quiet there. The chords' lowest notes (below key 40) read -8.1 on the record and their upper notes -18 to -20.
- **Per-note loudness from the record was tried and NOT used** (`velfit.py`). Each note's reading against its part's
  middle spreads about 30 dB, but notes of the same pitch at the same sixteenth of the two-bar riff do not agree from one
  pass to the next: grouping them that way explains 0-20% of the spread. Its control: a "record" made of our own three parts with the octave line's key 43 planted at velocity 127 and key 39 at 30 reads 1.00 explained and gives back 125 / 29 / 88 (planted 127 / 30 / 88), so the test can find a real pattern. So the spread is mostly the split's noise, and
  velocities made from it would be noise too. (Soft's velocity curve, measured: velocity 8 is 19 dB under 88, 127 is
  +1.8; the squeeze evens it.)
- **Where the strike lands** (each note's pitch reaching half its peak): the record's roots land 18 ms after ours (the
  record plays them late: "Played" measured the same); the octave line and chords on time.
- **Tone of the octave notes:** 2nd harmonic against the note's own pitch: record bass stem -8.9 dB, bass + other +1.3,
  Soft +4.8. So ours is 3.5 to 14 dB brighter on those notes. No knob moves it more than 2 dB (Bright -1 +4.3, Quack 0
  +5.5, Sweep 0 +5.9, Middle -12 +2.9, Sub +6 +4.6): it comes from the string itself, so the fix would be a row of its
  own, not a knob. Not done.
- The tab's 25 slides into octave-line notes are still not played.

**Reel 13** (`renders/13 verse one with no singing ... .m4a`, 229 s, peak -0.7 dBFS, 0 samples at full scale,
`versereel.py`): the first eight bars of verse 1 with the singing stem taken out, eight clips with spoken labels: the
record; ours as it is; ours with the octave line and chords 15 dB down; 22 dB down; then the record's bass alone and
ours alone at the same three settings. As FL Volume knobs those are -1 / -16 / -19 and -1 / -23 / -26. Nobody has listened.

**Our roots sound an octave up (found by the second review).** Measured on the 216 root notes of 0.3 s or more, each
harmonic against the written note (30-300 ms; `tools/record_fit/octave/roots_tone.py`; `octave_tone.py`, `bands.py`; the trial rows, row p28, now in `attic/sounds-with-trial-rows.hpp.trial-2026-11-25`: p28 became the real row Soft Deep): the
record's bass stem 2nd/3rd/4th -2.6 / -8.3 / -14.1 dB; Soft +7.1 / +6.6 / +3.0. So on ours the note an octave up is
louder than the note itself, and turning other parts down cannot change that. Knobs do not reach it (Sub at its top,
+12: +1.1 / +0.6 / -3.2; Bright, Quack, Sweep, Filter, Middle each move it under 2 dB): it is the string. A trial row
(a scratch copy, not in the plugin): Soft with the pluck dark (`bright` 0) and struck nearer the middle of the string
(`pluckAt` 0.28, from 0.18; 0.22 / 0.25 / 0.33 / 0.36 were tried), the sub 15 dB up (`subDb` +7): **-1.5 / -8.7 / -12.8
dB, within 1.3 dB of the record.** On the octave line it gives 2nd/3rd -3.9 / -12.6, between the record's two readings
(-8.9..+1.3, -17.5..-2.5; Soft +4.8 / +2.7). With it on the roots and octave line, the octave line 15 dB down and the
chords 4 dB down, the whole song's balance is the record's (bass + other reading): octave line -13.1 (record -12.9),
chords -18.6 (-18.5), and verse 1's energy per octave from 28 Hz to 220 Hz is within 2 dB of the record's bass stem
(-5.5 / -4.8 / -6.7 against -3.6 / -4.9 / -7.0; Soft as it is: -13.8 / -6.2 / -3.4). The interlude's chords stay too
quiet with one fader (-19.6 against the record's -5.9). **Reel 14** (`renders/14 verse one with no singing ... .m4a`,
171 s, peak -0.77 dBFS, 0 at full scale): the record with the singing out, ours as it is, ours deeper at the record's
balance; then each bass alone. Every song clip has the same 110 Hz high-passed "other", so only the bass changes. Not
heard by him. If he picks it, it becomes a row (Soft Deep) and the shelf must fit a ninth card.

**Which instrument on the record plays each part** (his "i was talking about the whole song the other parts of the bass
and the chords ... that low bass is playing the other part you separated out in mid form and then i think maybe it is
even playing the high part or that may be a guitar"; `tools/record_fit/octave/whoplays.py`). For every note of each
part, how far its pitch (harmonics 2-6, 30-330 ms) stands above the semitones beside it, in each split-out stem and the
whole song. Controls: our own render of the part (plays every note) reads 19-21 dB; the same notes a semitone up read
-11 to +4; the drums read 2-3. (A first version read the fundamental alone in 140 ms; at 40 Hz a semitone is 2.4 Hz, our
own render read the same as its control, so it was thrown out.)

| part | bass stem | other stem | whole song | stereo, other stem (+ = left) |
|---|---|---|---|---|
| roots | 14.1 dB | 14.6 | 12.9 | -2.5 (right of centre) |
| octave line | 9.4 | 10.0 | 9.5 | -0.3 |
| chords below E2 (191 notes; no guitar can play them) | 7.6 (control 4.8) | 8.0 | 7.0 | -0.6 |
| chords E2-B2 (570) | 8.3 | 9.7 | 8.6 | +1.0 |
| chords C3-B3 (297) | **1.2** (control -2.3) | **5.6** | 5.1 | **+1.3** (a quarter of notes +3.6 or more) |

- **He is right that the record's low bass plays more than the roots:** the octave line and the chords up to B2 are in
  the same centred bass stem as the roots. One player can play both lines: 212 of the 232 root notes ring while an
  octave-line note sounds (a root left ringing under its octave).
- **The chords' top notes (C3-B3) are not in the bass at all.** They are only in "other", a little left of centre. That
  is either a guitar/keys or the six-string bass's top string, which the split cannot tell apart. Reel 15 clip 5 plays
  "other" on its own so he can hear which.
- So the tab's split (roots and octave line through the effect, chords clean) may not be how the record is made. A
  version with all three parts on ONE sound (the trial deep row, octave line -15, chords -17, which puts the chords at the
  record's balance) has verse 1's energy per octave at -5.2 / -4.5 / -6.7 / -9.1 / -20.0 against the bass stem's -3.6 /
  -4.9 / -7.0 / -16.3 / -20.2 (the tab's split, deep: ... -8.3 / -16.2).

**Reel 15** (`renders/15 verse one with no singing ... .m4a`, 205.5 s, peak -0.77 dBFS, 0 at full scale): 1 the record
with the singing out; 2 ours as ONE bass; 3 ours split as the tab has it; 4 the record's bass alone; 5 the record's other
instruments alone (where the chords' top notes are); 6, 7 ours alone, each way. Not heard by him.

**FL project** (from the first reading, octave line only): `Projects/Them Changes - three bass parts (Soft, quieter
octave line)/`, `FB_SOUNDS=soft,softclean FB_VOLUMES=-1,-13,-4 tools/fl_project.py`; `--check` passes, statecheck reads
soft -1 / soft -13 / softclean -4. The Soft project (-1 / -1 / -4) is kept beside it.

**Reel 12** (`renders/12 the intro with no singing ... .m4a`, 184 s, peak -0.7 dBFS, no samples at full scale,
`tools/record_fit/octave/introreel.py`): the intro six times with spoken labels: the real song; the song with Soft in
place of the record's bass; the same with the octave line 12 dB down; the record's bass alone; Soft's bass alone; Soft's
bass alone with the octave line quieter. Nobody has listened to it.

## What the record's bass turned out to be (2026-11-24)

- My first reading had ONE bass line an octave low. He heard it: *"i think you got the midi wrong there is two basses
  playing at the same time ... look at tabs online"*. A full tab of the song (three bass tracks, kept in `reference/` as
  the tab site's player data: somebody's transcription, never to ship) has **roots**, an **octave-bouncing line**, and
  a **main six-string part with chords**. The tab names the first two "Effects ON" and the main part "Effects OFF",
  which is how the sounds are given out here; the record's low and middle bands read the same way.
- **The notes** (`reference/notes/whole-song-{roots,secondary,main}.csv`, seconds from the start of the official
  audio; 65 bars as played, 232 / 558 / 1058 notes). `tools/tab_notes.py` unrolls the tab's repeat (written bars 3-6
  twice, with a first and second ending), gives a grace note no time of its own, and leaves a tuplet's length alone.
  **Its first version did none of that, so every note after the tab's bar 6 was three bars early; an independent
  review caught it.** It now refuses a bar that does not add up to its time signature.
- **Checked against the record** (`tools/notes_vs_record.py`): the roots part's pitch is the strongest of the twelve in
  the record's bass for 96 / 97 / 88 / 83 / 89 / 97 / 100 / 96 % of its notes, 24 s stretch by stretch (chance is 8%).
  The control (`--control`: the tab without its repeats) falls to 0% in the late stretches. That check is conclusive
  for the roots part only: the other two share the stem with it.
- **Tempo** (`tools/tempo_fit.py`, all 232 roots strikes over the whole record): **81.70 a minute**; at 83.2 (my first
  guess) the fit scores -0.09 against 1.85. Where bar 1 sits is known to about 10 ms: the files use 0.0648 s (bar 3,
  the first bass strike, at 5.940 s), the fit's own best is 0.076 s, and moving the kept start 45 ms late drops the
  score from 1.85 to 1.48. The record is 188.5 s; the main part's last notes run a little past its end.
- **The sweep** (`tools/sweep_read.py`, the same reading on the record and the synth, bars 3 to 14, the roots and
  octave-line strikes that have 0.3 s clear after them, 58 of them). Brightest region between 250 Hz and 4 kHz:

  | after the strike | 10 ms | 30 | 60 | 100 | 150 | 220 | 300 |
  |---|---|---|---|---|---|---|---|
  | the record (bass + everything-else stems), middle strike | 366 | 377 | 490 | 474 | 371 | 312 | 280 Hz |
  | the record, upper quarter of strikes from | 452 | 536 | 821 | 622 | 541 | 466 | 396 |
  | the synth as he picked it, middle strike | 328 | 539 | 891 | 1125 | 539 | 422 | 352 |
  | the synth with the filter off (control) | 609 | 527 | 422 | 398 | 398 | 387 | 398 |

  Made with `$RUN tools/sweep_read.py reference/record-bass-plus-other.flac 5.9 40 "reference/notes/whole-song-roots.csv+reference/notes/whole-song-secondary.csv"`
  (and the same on a mix of `tools/render` of those two parts, on Changes and on Bare String). A window ending at
  41.2 s takes 60 strikes and reads the record 495 / 377 / 318 in three of the columns; the rest are the same.

  So the synth he picked opens about an octave higher than the record's middle strike (1.1 kHz against about 480 Hz;
  about half an octave over the record's upper quarter) and shuts at the same time. His
  ear chose it over the narrower rows, and his ear is the ruling. **An earlier version of this file said the record
  swells to 700-900 Hz: that was the upper quarter of 18 strikes I had picked by onset detection, not the middle of the
  tab's 58.** The reading is coarse: the keys are in the same stem and three parts overlap.
- **Level** (`tools/level_read.py`, same stretch): the record's crest is 12.7 dB; the synth's two filtered parts
  together 13.4 dB; with the filter off 15.5 dB.
- The tab's player data pans the roots hard right and the octave line hard left. The stems did not confirm it, so the
  FL project leaves all three in the middle.

## Files

    src/sounds.hpp        the sounds
    src/bass.hpp          the engine: strings, sub, octave, the envelope filter (a closed-form four-pole ladder), drive, squeeze
                          (the string loop itself is the suite's one plucked string, FrostSuite/kit/pluck_string.hpp, shared
                          with Frost Acoustic Bass since 2026-11-25 on his "Share one"; every sound renders byte for byte as before)
    au/                   fb_params.h (12 knobs, append only), BassAU.cpp, BassView.mm (its window), Info.plist, build.sh
    tools/render.cpp      notes CSV -> WAV, silently (--thumb <ms> and --middle 0 try a sound without its own thumb or middle cut)
    tools/basstest.cpp    the engine's checks (79)
    tools/hosttest.mm     the built plugin as a host uses it (28), photographs in renders/window/
    tools/record_fit/played.py   what makes a bass sound PLAYED, note by note, on any file (see "Played")
    tools/record_fit/compare.py  third-octave shape of three-part renders against the record
    tools/record_fit/reel2.py    a listening reel with spoken labels, made offline and never played
    tools/statecheck.mm   loads a saved plugin state into the built plugin and says what it is set to
    tools/tab_notes.py    one track of the tab's player data -> notes CSV (--sections: where the tab's sections start)
    tools/notes_vs_record.py, tempo_fit.py, sweep_read.py, level_read.py    the readings above, each with its control
    tools/fl_project.py   the three parts as an organized FL project (and --check: its notes against the tab's)
    reference/            the tab's three bass tracks, notes/ (the three parts as CSV), fl-blank-with-frost-funk-bass.flp
                          (his blank FL project with the plugin on a channel: what fl_project.py starts from),
                          record-bass-stem.flac and record-bass-plus-other.flac (the record's stems, split by Demucs,
                          half sample rate: THIRD-PARTY, for checking only, never to ship or go in his sample library)
    renders/              the listening files, and window/ (photographs of the window)

The window's lettering helpers are the suite kit's (`FrostSuite/kit/view_ink.h`), included by path. The kit header also
counts words printed on top of each other (`inkBeginPass`, `gOverlapWorst`, `gOverlapPair`): the host test opens the
window at nine Sweep settings on each sound and fails on any pair. Its control: `EXTRA=-DFB_TEXT_CONTROL
OUT=/some/scratch/FrostFunkBass.component NOINSTALL=1 au/build.sh` puts OPEN back on the "1 kHz" label, and the host
test on that build must fail (it does: "1 kHz / OPEN").

## Build and check

    clang++ -std=c++17 -O3 -arch arm64 -framework Accelerate tools/basstest.cpp -o tools/basstest && tools/basstest
    clang++ -std=c++17 -O3 -arch arm64 -framework Accelerate tools/render.cpp -o tools/render
    NOINSTALL=1 au/build.sh
    clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit \
      -framework AppKit -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/hosttest
    tools/hosttest au/build/FrostFunkBass.component renders/window
    node ~/RiderProjects/FrostSuite/tools/suite-check.mjs --only FrostBass
    RUN="uv run --python 3.11 --with numpy --with scipy --with soundfile --with librosa python"
    $RUN tools/notes_vs_record.py && $RUN tools/notes_vs_record.py --control      # the second must fail
    $RUN tools/tempo_fit.py

A test binary embeds the engine: rebuild `tools/render`, `tools/basstest` and `tools/hosttest` after any change to
`src/`. The cost check takes the least of three runs: a clock reading on a busy Mac measures the Mac too. `au/build.sh` without NOINSTALL installs, and refuses while FL Studio is running with an older copy installed.
Never run `auval -a` (it hung for five minutes); `auval -v aumu FFnk FrML` is the check.
Cost: all 8 voices replucked, 0.6 to 0.8% of one core at 48 kHz with FL's 208-frame buffer, measured on a quiet Mac; 1.2 to 1.3% on
2026-11-25 with the Mac at load 26-45 (it moves with what else the Mac is doing). The check plays Changes, which has no middle bell:
the bell is one biquad a sample after the squeeze.

## Soft Deep, installed, and everything side by side in FL (2026-11-27)

His answer to reel 15 (2026-11-25): *"can you put this all in fl studio so i undestand what is going or in our fake fl
studio so its not as heavy even on my website make that really good at just being the playlist part of fl studio"*,
and *"I saved, close it now"*. (The website half is its own session.)

- **Soft Deep** is row `softdeep` (the trial row p28 of the reels, unchanged), the ninth card. The shelf fits nine at 42
  points a card from 40, a 4-point gap, the PLAYING outline 2 points so it does not cut the name
  (`renders/window/window-soft-deep.png`). basstest 89/89: two of its checks were taught Soft Deep rather than loosened
  for everyone: sixteen strikes with no Life may spread 0.7 dB (not 0.4) on a sound whose sub is louder than the string,
  because that sub rings on from the strike before and adds to or takes from the next by its phase (Soft Deep 0.60,
  every other sound 0.05-0.29); and the thumb check passes a pluck so dark that even the sharp push has nothing above
  6 kHz (Soft Deep: -105 / -101 dB, both silent). Loudness at Volume 0 on 40 s of each part: Soft Deep -20.4 / -17.7 LUFS
  (roots / chords), Soft -21.5 / -20.2, Changes -18.6 / -15.1.
- **Installed 2026-11-27 ~19:45Z** with FL closed (sha 61b47abbe77f = `au/build`), `auval` passes, hosttest 29/29 on
  the installed bundle. The MIDDLE knob reaches FL with it. The 11-25 13:14 copy is `attic/FrostFunkBass.component.installed-2026-11-25-1314`.
- **The FL project** `Projects/Them Changes - everything side by side/` (`tools/fl_compare_project.py`, `--check`
  reads it back with two controls): our three parts three ways, each part on its own channel, mixer track and playlist
  track, named by the plugin's own cards: **Soft (before)** (Soft / Soft / Soft Clean), **Soft Deep** (all three on Soft
  Deep; octave line 14 dB and chords 15 dB under the roots, measured RMS) and **Soft Deep + Clean** (the chords on Soft
  Clean, 8 dB under). Under them the record split by Demucs: Record - Bass first, then drums, other (guitar, keys),
  singing, whole song (the files are in his sample library, Packs > Samples > 7 Songs > Thundercat - Them Changes, each
  6 dB under the record). **One switch, the playlist track's light:** every channel-rack switch is on, and a track that
  does not play has its light off, so FL draws it dim (a lightness cue, which a colour-blind eye reads). Plays at first:
  Soft Deep (its tone measured closest to the record's bass), the record's drums and other. Each version's knobs put it
  at the record bass file's loudness (-25.1 LUFS, all three measured on `tools/render`), so a swap is fair; with drums
  and other each mix peaks -2.2 to -2.4 dBFS, at FL's alignment and 61 ms either side (an offline sum: FL's channel
  volume, -0.2 dB, and the Master's Emphasizer are not in it). Our notes start at bar 2 and the record 61 ms before (8
  ticks), so the tab lands 3.6 ms early. `tools/separate.py` is the Demucs split, kept here now.
  (Round 1 of this, earlier the same day, said "peaks -0.61 dBFS, none over 0": wrong. It had placed our notes 61 ms
  late; placed as FL plays them the mixes went +0.9 to +1.3 dBFS. Everything is 3.5 dB lower since.)
- **Every clip used to be MUTED in FL** (found when it was opened in FL, 2026-11-27): `fl_project.py`'s `CLIP` wrote
  item flags 0x3040, and 0x2000 is FL's clip mute (a grey clip with an X). It is 0x0040 now here and in
  FrostSynthBass (whose `CLIP` FrostStrings and FrostPiano reuse); `--check` fails on any muted clip, with a control.
  The older projects built from it (Them Changes - three bass parts and its copies, Canned Heat - strings, Maybe Your
  Baby - bass and clavinet) had muted clips on disk; FL's autosaves show him un-muting some by hand. Asked first (his
  own songs, Angel, Demon, Final Chorus..., have clips he muted on purpose), he said "Unmute all 7": the mute bit is off
  in every clip of those seven files only (50 clips; before-copies in `attic/unmute-clips-2026-11-27/`). The record's
  channels also wear their family colours now, not the purple copied from Bass Maker. Seen in FL after the rebuild:
  `renders/fl/side-by-side-bass-lines.jpg`, `renders/fl/side-by-side-record-lines.jpg`; the singing starts at bar 11.97
  and the drums stop at bar 27.1 in the files, where FL draws them, so FL plays the record at its own speed.

## The FL project with the record's three parts

`~/Documents/Image-Line/FL Studio/Projects/Them Changes - three bass parts (Frost Funk Bass)/Them Changes - three bass
parts.flp`, written by `tools/fl_project.py` without the screen: three channels of this plugin (Bass Roots and Bass
Octave Line on **Changes**, Bass Main (clean) on **Bare String**), each on its own mixer track, bass blue and named
everywhere, a pattern per part per section, the tab's section names as markers (Intro bar 1, Verse 1 bar 11, Interlude
bar 27, Verse 2 bar 35: the tab's names, not the song's real form), 81.7 BPM. The Volume knobs are -4 / -4 / -7 dB:
at 0 / 0 / -3 the three together peak at +1.5 dBFS and would clip FL's Master; as written, -2.5 dBFS.

Proved without FL: `fl_project.py --check` (the file's clips play the tab's 1848 notes at the same steps; one note
moved one step reads as different), the FL bridge's own file reader lists the same ten patterns, and
`tools/statecheck` loads each channel's saved state into the installed plugin (changes / changes / bare, -4 / -4 / -7).
**FL opened it on 2026-11-24 at 19:48** (after a 513 s start held up by FL's own settings files being in iCloud only;
see the memory note): the FL bridge read 81.7 BPM, 10 patterns and the three channels by name, and `lsof` on FL's
process showed the installed FrostFunkBass binary loaded. Nobody has looked at its window or played it in FL.
`renders/3 the whole song's three bass parts, the FL project's notes and settings rendered outside FL.m4a` is the same
notes and plugin settings through the engine offline (no spoken labels; its first 5.9 s are the two bars of rest). It
is not FL's output: the project's Master carries the Emphasizer his blank template puts there, which this render does
not have. **The same project on Record Match:** `Projects/Them Changes - three bass parts (Record Match)/`, built with
`FB_SOUNDS=record,recordclean tools/fl_project.py <out>` (same notes, colours, names and Volume knobs), `--check` the
same, its saved states read `record / record / recordclean` through `tools/statecheck`. FL opened it at 21:50.
The keys in the plugin's window are lettered with C4 as middle C; FL's piano roll calls that key C5.

## Not done

- The tab's 25 "slide from below" marks in the octave line are not played (the note starts on pitch).
- `tools/notes_vs_record.py` reads the roots part only (the octave line reads 69-82% on the shared stem, and the main
  part's chords sit above the band it reads), and it cannot see a slip of exactly two bars, because the roots repeat
  every two bars. The bar count is held another way: 64 bars of notes end at 188.1 s and the record is 188.5 s.

- **Squeeze from 0 to 100% is not a leveller by the numbers.** On the whole-song roots, 0 / 50 / 100% read -18.7 /
  -20.5 / -21.0 dBFS and a crest of 12.2 / 13.1 / 14.0 dB: a little quieter and spikier as it goes up, because the
  compressor reads the average level and lets the pluck's spike through. The 100% point is the sound he picked by ear,
  so it stays; only past 100% does the knob hold the spike (README "The knobs"). A third review measured this.
- **Record Match has not been heard by him.** The reel `renders/4 ...m4a` (the record's bass, the sound as it was,
  Record Match, Record Match with more wah) is for his ear; the search only matches the measured shape.
- Record Match does not swell after the strike as the record does (1 to 2.5 dB in 30-200 ms, two readings): no setting in the search
  made it, and the cause is not known (the record's envelope follower may open more slowly than a pluck rises).
- He has judged the sound from listening files only. Nobody has listened to it in FL. Soft Deep and the side-by-side
  project are installed and built (2026-11-27), not heard in FL.
- **Let-go glide: INSTALLED 2026-11-24 21:47 with Record Match** (sha 2f30c4732ef1, auval passes). Was: On a let-go the string's loop gain fell from 1 to about 0.25 in one sample:
  a -49 dBFS burst above 8 kHz in the 4 ms after each Bare String release (242 of the main part's 694 free let-gos rose
  6 dB or more there). It now glides there over 3 ms (`src/bass.hpp` `run`): 6 of 694, the loudest at a let-go
  -85.5 dBFS. Held notes are bit-identical up to the first let-go; a repluck of a note still dying now glides back up over 3 ms
  (at most 0.05 dB different in its first 50 ms across the song; a made-up high-E staccato loses up to 0.55 dB). Levels and timing are unchanged (whole song, three parts summed: peak -2.5 dBFS, 0 samples at
  full scale, every strike within 0.2 ms of its note). basstest holds it (19/19 then, 23/23 with the new rows; `-DFB_RELEASE_CONTROL` puts the old
  drop back and fails, -58.8 against the limit of -75 dB); hosttest 22/22 then (24/24 with the four sound cards), whose engine match now lets go and replucks: the 19:39 installed copy fails it (0.17 apart), so it proves
  which build is in (the 21:47 install passes it). The listening file `renders/3 ...m4a` is this engine on Changes /
  Bare String; the one before is in `attic/renders/`.
- No phaser, no pitch-shifting octave pedal (Octave is a second string an octave up).
- The pluck's own brightness and the drive are first guesses, never measured against the record.
- Not on the shop page.
