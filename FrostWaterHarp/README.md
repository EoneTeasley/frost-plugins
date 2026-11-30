# Frost Water Harp

A bowed **waterphone** (the "water harp" from a hundred horror films) as an Audio Unit instrument for FL Studio on this
Mac, made in code with no samples. Part of the Frost plugin suite.

- Plugin: `FrostWaterHarp.component`, aumu **FWHp** FrML, shown in FL as **Frost Water Harp** (vendor Frost). Built
  2026-11-21 from his ask *"can you create a frost water harp simulator pllugin"*.
- His answers, word for word: instrument **Waterphone**; playing *"3d you can spin it and yoiu use a bow"*; window
  **painted concepts first**, then one concept only: *"Froze Water harp on a pedestal with water flowing beneath it.
  just that one"*; MIDI keys **bow the matching rod** (velocity = how hard the bow presses).
- Sound: `src/frost_waterharp.hpp`, header-only C++17, namespace `fwh`, no Audio Unit or Apple code. Its top comment
  says how it works (37 bowed rods as modes, a friction bow, sloshing water that bends the rods, a ringing bowl, the DJ
  booth's reverb from `../FrostBoothFX`). Include it, never copy it.
- Concept pictures (Meshy, gpt-image-2): `concept/frozen-pedestal.png` (his pick, 9 credits) and
  `concept/empty-plate.png` (the same picture with the harp painted out, 12 credits). The window's frame, knobs, moons
  and backdrop are cut from these by `tools/make_art.py` into `au/art/`.

## Playing it

| What | Does |
|---|---|
| **A key** (C3 to C6) | bows the rod for that note, round the rim low to high; velocity = bow pressure (soft = airy, hard = gritty) |
| **Pitch wheel** | ±2 semitones |
| **Mod wheel** | tilts the bowl: the water runs to one side and the rods there bend down |
| **Press near a rod** in the window, then keep moving | bow it with the mouse: faster = faster bow. The rod a press will catch shows LIGHTER under the mouse (the nearest one within 30 pixels). Once caught, the bow stays on that rod wherever the mouse goes, over other rods or out of the window, until you let go |
| **Drag anywhere else** | spin the harp (it keeps turning after you let go); up/down tips the view. Spinning throws the water about, and the sound pans with where each rod stands |

## The controls

| Knob | What it does |
|---|---|
| **BOW** | bow speed: low = slow swells, high = quick hard starts |
| **PRESSURE** | how hard the bow presses: low = breathy, high = scratchy, biting |
| **WATER** | how much water is in the bowl: none = steady pitch, full = deep bends and a lower bowl |
| **SLOSH** | how restless the water is: still to stormy |
| **SPACE** | the icy room: dry to huge |
| **VOLUME** | output level |

Two more are plugin parameters FL can automate but have no knob: **Turn** (which way the harp faces, set by spinning)
and **Ring** (how long a rod rings after the bow lifts, 1.5 to 13.5 s; each moon sets it).

The six **moons** down the right are starting points; the one matching the knobs wears a thick white ring, the others
are dim, and hovering one shows its name in a dashed ring. Picking one never changes which way the harp faces.

| Moon | Name | |
|---|---|---|
| 1 | THE WAIL | the horror-film waterphone: bowed, water rolling (the default) |
| 2 | STILL ICE | no water: pure singing rods |
| 3 | DEEP BOWL | a full bowl: deep, slow bends |
| 4 | STORM | hard bow, water thrown about |
| 5 | WHISPER | the lightest bow, far away |
| 6 | GLASS NIGHT | long rings in a huge cold room |

He is colour-blind: nothing in the window is told by hue. A sounding rod is LIGHTER (and shivers), the chosen moon wears
a white ring, and the status line says in words which rod is being bowed.

## Build and check

```
au/build.sh                       # builds, signs, installs (refuses while FL Studio is open)
NOINSTALL=1 au/build.sh           # build only
clang++ -std=c++17 -O2 -arch arm64 -Wall tools/fwhtest.cpp -framework Accelerate -o fwhtest
./fwhtest test                    # the sound: 27 checks
./fwhtest reel renders/water-harp-reel.wav
clang++ -std=c++17 -O2 -arch arm64 -fobjc-arc tools/au_check.mm -framework Cocoa -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework SceneKit -framework Accelerate -o tools/au_check
tools/au_check au/build/FrostWaterHarp.component renders/window/fwh   # the built plugin + window, photos in renders/window
auval -v aumu FWHp FrML
```

2026-11-21: fwhtest 20/20 (every rod's pitch within ~1.1 cents at 44.1/48/96 kHz; the water bends 34.7 cents against a
0.9 cent control; every moon sings with a soft key and a slow mouse bow, with a control proving that check fails on the
old bow); au_check all ok (keys light the right rod, the knob drag, the STORM moon, a mouse bow on rod 7, spinning
sets Turn, the 3D view draws frames on its own: 162 in 1.5 s). Nobody has listened to it; every sound check is numbers
on a silent run.

⚠ **The window check must stand on a real screen.** SceneKit only runs its clock (the waterfalls, the shimmer) on a
window that is on a display; at -20000,-20000 it drew one frozen frame with no waterfalls. `au_check` now opens it
see-through (alpha 0) at desktop level, so nothing shows on his screen.

## 2026-11-21, second pass: the haunting part, and a bow that stays put

His words after playing it: *"it does not make the haunting noises as well"* and *"its also really hard to handle the bow
with mouse i keep hitting the other things and losing it"*.

Measured against his own waterphone samples (FL Samples > Scary: `waterharp_sustain_18_07.wav`,
`waterharp_fx_full_2-note_22.wav`) and the Waters-Hubbert demo in Downloads; `renders/before-after-vs-sample.png` shows
the three as spectrograms. What was different, and what changed:

| | his samples / the demo | before | now (THE WAIL, one key held) |
|---|---|---|---|
| lines sounding at once | 10 peaks within 24 dB | 1 within 40 dB | 10 within 20 dB (check 15: 30 peaks within 24 dB) |
| pitch wander | still: 13-17 cents; demo moans 96-470 cents | 25-36 cents | 66-170 cents |
| swell while bowed | 11-14 dB | 3-4 dB | 7-15 dB |
| scratchiness (spectral flatness) | 0.16-0.18 | 0.10-0.16 | 0.12-0.18 |

- **The rim rings along**: every rod not being bowed answers the bow's scrape at its own pitch, strayed 25-45 cents off
  its key (real rods are not tuned to each other; exactly in tune, the octave rod rang louder than the bowed one), bent
  by the water where it stands. A rod being bowed does not ring along with itself.
- **The bow's own force** is heard through the rim: the whole-number overtones of the note (his sample's loudest line is
  the 3rd overtone).
- **Strokes**: a key held is a hand drawing the bow one way and back, 1.2-2.8 s a stroke (quicker with BOW), dipping as
  it turns round at each end.
- **Ripples**: waves run round the rim a few times a second, so each rod wobbles a little after its neighbour, more while
  the water is moving; the lean bends harder (up to about 2.6 semitones).
- **Twin pairs** beat 4-13 cents apart (his sample: 1764/1799 and 1893/1916 Hz), the bowl hums at 112 Hz (his: 111-117).
- A leveller ahead of the ceiling keeps a six-rod chord off it (0.09% of samples).
- 60 s of a six-rod STORM chord renders in 2.3 s on this Mac (under 4% of one core).

Checks: `fwhtest` 27/27, new 14-17 (the key stays loudest within a semitone; the forest; the moan; the swells), each
with a control. Check 4c's limit went from 4 to 20 cents: a bowed rod in still water drifts as the bow turns, and his
still sample drifts 13-17. Checks 1 and 4 read the bowed rod with the forest switched off (`forestOn`), because a 0.4 s
window cannot tell D3 from a strayed rod 55 cents away. `au_check` adds the sweep: a press beside rod 7, then sawing over
rods 3 and 13 and 200 px off the window, stays on rod 7 for 120 of 120 moves; the OLD plugin, same check, 57 of 120.
Window classes are now `_2`. At the window's size neighbouring rods are only about 8 pixels apart on screen, which is
why the rod a press will catch lights up first. Nobody has listened to it.

## 2026-11-21, third pass: four knobs to control it

His words: *"there needs to be a way for me to control it"*, and (asked what sounded weird) *"i found it actually made the
noises i wanted if i held it down long enough but there seems to be alot going on ... it sounds better at low tones but
the pacing it which the automatic midi bow goes is too fast i need to be able to control that"*. He picked all four.

Four new knobs down the left panel (over the branch), parameters 8-11, appended so older songs keep theirs. Hovering or
turning one puts what it does on the status line. The middle of each is the sound as he first liked it, except STROKES:

| Knob | Does | Middle |
|---|---|---|
| **RIM** | how much the other rods ring along: down = one clean rod, up = twice the cluster | as built |
| **WOBBLE** | the water's ripples, how far and how fast: down = only the slow lean | as built |
| **STROKES** | the pace of a held key's bow: all the way down = one endless steady bow; then strokes of 12 s (slow) to 1 s (fast) | default 0.3 = about 5.7 s a stroke (was about 1.9 s, and tied to BOW; BOW no longer sets it) |
| **GRIT** | the bow hair's scrape: down = glassy, up = scratchy | a breath of scrape |

The bow's turn at each end of a stroke now lasts about 0.13 s however long the stroke. Each moon sets all four.
Checks 18-21 prove each knob moves what it says (STROKES 0 / 0.3 / 1: 0 / 3 / 13 turns in 13 s; RIM 0 / 0.5 / 1: 2 /
30 / 35 lines; WOBBLE 0 / 0.5 / 1: 46 / 359 / 730 cents a second; GRIT 0 / 0.5 / 1: -55 / -35 / -22 dB above 6 kHz),
and au_check drags each new knob and proves it moves its own parameter and no other. Window classes are `_3`.
fwhtest 31/31, au_check all ok. Nobody has listened to it.

## Fourth pass: PACE (2026-11-21)

He said "the speed control thing does not work". Measured: a held low key pulsed **3.18 times a second at every
STROKES setting** (key 48, THE WAIL, 40 s). Two sources, neither one the bow:

| Source | What it was | Now |
|---|---|---|
| the water's ripples | 2-5 a second, set by SLOSH and WOBBLE | speed = PACE (0.15-1.1 x), WOBBLE is only how deep |
| the twin tones of each rod | fixed in cents, so the high rods beat 3-7 a second on any key (rod 30: 3.19/s, rod 29: 4.73/s) | so many beats a second, times PACE: 0.05-0.2 down, 0.1-0.4 as shipped, 0.25-0.9 at the top |
| neighbouring rods strayed into each other | rods 27/28 15 cents apart (5.4/s), 13/14 (4.7/s) | a rod sits at most 30 cents lower than the rod below it does (70+ cents apart) |
| the bow's stroke | kept the old length till the stroke ended (up to 14 s of nothing after a knob turn) | follows the knob mid-stroke |

STROKES is renamed **PACE** (same slot, parameter 10, so saved songs keep their value). The held key's strongest pulse is
now 0.70 / 2.60 a second at PACE 0 / 0.7. View classes are now `_4`.
Checks: `fwhtest` 34/34 (new 18b pace with its 1.5/s reader control, 18c a mid-note turn: 8 turns against 1 left alone;
16's moan now listens 20 s, 87.5 cents, as over 8 s it read 54-81 by chance); `au_check` all ok, the four knobs drag
(PACE 0.30 -> 0.48). Nobody has listened to it.

## Fifth pass: ANGLE on the mod wheel (2026-11-22)

He asked to choose when it does its foghorn: "you should be able to angle the bow and depending on the angle makes
different sounds like the squeal the foghorn and others", on the **mod wheel**. The wheel now tilts the bow (it used
to tip the water); the **Angle** setting (parameter 12, automatable in FL, default 0) parks it, and the further of the
two wins. Presets leave it alone, like TURN.

| Wheel | Sound | What the bow does (`bowTone` in the engine) | Measured |
|---|---|---|---|
| rest | SING | the sound it always had | bit-identical to the old engine with float fusing off (30.8 MB render; GRIT +0.001 control differs) |
| 1/4 | FOGHORN | flat and heavy: the grab-and-slip buzz darkened, lowest modes, the bowl booms | key 40: centroid 232 vs 371 Hz, 96% under 400 Hz |
| 1/2 | GROAN | sticky, catches every other cycle | octave-down -13 dB under the note vs -40 for SING |
| 3/4 | GHOST | light, near the tip: the hollow 6.27x pair and breath | the bowed rod's loudest line at 6.27x |
| full | SQUEAL | tilted along the rod: the 17.5x mode | loudest line 17.2-17.5x, still on top with every rod ringing (key 60) |

Each way of bowing is as loud as SING on the bowed rod alone (within 3 dB); SQUEAL and GHOST shake the rim less, so the
low rods do not drown them. The window leans the 3D bow with the tilt and writes "BOW TILTED: FOGHORN" etc.
View classes `_5`. Checks: `fwhtest` 42/42 (5-5i replace the old "wheel tips the water", which had gone false-green:
a squeal reads as a pitch change); `au_check` all ok incl. the wheel through MIDI (angle 0.25 / 1.00 / 0.00, the words).
Photos: renders/window/fwh-2b-wheel-foghorn.png, fwh-2c-wheel-squeal.png, fwh-bow-tilt-rest-foghorn-squeal.png.
Nobody has listened to it.

## Sixth pass (2026-11-22): a better angle, and a harp that answers the mouse

His words: "the camera and playhing is not intuitive i ahsould be at a better angle and the harp should react to mouse
movements more".

- **The camera looks down 45 degrees** (`kCamTip -0.78`, `kCamDist 7.1`, `kCamPivotY 2.2` in WaterHarpScene.h), so the
  rods stand as a crown instead of a fence. Measured on the rods' screen lines, from the bow point of each front rod to
  the nearest other rod: the old 7 degree view 2.2 px median, 11 of 37 rods mostly clear; 45 degrees about 23 px, about 29
  of 37. The drag still tips it between -1.15 and -0.05.
- **Picking is honest about cover**: a press goes to the nearest rod within 30 px, but a rod that is in FRONT within 5 px
  wins, so you get the rod you can see.
- **Hover shows the bow waiting**: rest the pointer on a rod and a faint bow (opacity 0.4) sits on it, the rod lightens and
  the words say "ROD 7 · F#3 · PRESS AND MOVE TO BOW IT".
- **The rods sway with the pointer**: rods within 70 px of a moving pointer lean away from it on a spring (up to about 8
  degrees) and settle in about 4 s.
- **The bow saws with your hand** while you hold it (the stroke follows the drag instead of a fixed back-and-forth).
- The water is a dark blue disc that brightens as the rods sing; the dark pool under the bowl is fainter.

View classes `_6`. Checks: `fwhtest` 42/42 (engine unchanged); `au_check` all ok, new: the press uses the window's own
picker (3 px beside rod 7, 120 of 120 moves stay on it), the hover bow (0.40, 12 px from the pointer), the sway (lean
0.000 before, 0.137 while sweeping, 0.000 4 s after; no key held). Photos: renders/window/fwh-1-idle.png,
fwh-5b-hover-ghost-bow.png, fwh-5c-rods-sway.png. Nobody has listened to it.

## Seventh pass (2026-11-22): PACE really goes from slow to fast

His words: "the pace thing also does not work it should go from slow to fast im not sure what it even does now".

Measured on the shipped build, key 48 held, level in 10 ms frames: the level swung the same ~6 dB at every PACE and its
strongest pulse did not follow the strokes. Two causes. The strokes only ran 12 s down to 1 s (5.7 s as shipped). And
the rods ringing along are about 11 dB louder than the bowed rod itself (-14 dBFS in all, -25 for the bowed rod alone),
and they rang straight through every turn of the bow, so nothing the bow did could be heard. Muting the rod at each turn
was tried and dropped: quick turns starved the bow's grip and the rod fell silent (-35 dBFS at the top).

- **A stroke lasts 8 s just above the bottom, 0.14 s at the top** (about 7 a second); 0.3 is 2.4 s. All the way down is
  still one steady bow.
- **Each stroke is a swell of the whole harp**, 12 dB from the turn to the middle (made back up so the loudness holds),
  the rods ringing along included: the harp eases as the hand slows to turn.
- At a quick pace the bow does not stop dead at the turn (down to 66% of its speed at the top), so the rod keeps singing.
- **The 3D bow saws stroke for stroke with the sound** when you hold a key (it used to saw at its own speed).

Measured after (fwhtest 18d): strongest pulse 0.40/s at PACE 0.3 (strokes 0.41), 2.08 at 0.7 (2.11), 7.16 at 1.0 (7.14);
6.7-7.5 dB deep against 4.9 for a steady bow; within 1.2 dB as loud. Control: built without the swell, 18d fails (1.36 /
2.60 / 7.18 a second, 4.5 dB deep). au_check: the plugin's hand and the window's bow both 7.3 saws a second at PACE 1.
View classes `_7`. Checks: `fwhtest` 43/43 (18 and 18c moved to the new range), `au_check` all ok. Nobody has listened.

## Onto the Frost suite's kit (2026-11-22)

Builds against `../../FrostSuite/third_party/AudioUnitSDK` (the one SDK); the folder's own copy is in
`attic/AudioUnitSDK-own-copy`. The is-the-plugin-alive guard is the suite's `frost::live` (FrostSuite/kit/live_au.hpp:
born/gone in the plugin, `with` and `onGone` in the window); the window includes `FrostSuite/kit/host_window.h`, and
`tools/au_check` registers the bundle with `frost::hostcheck::registerBundle`. View classes `_8`. Sound unchanged:
`fwhtest` 43/43 from a byte-identical binary. Nobody has listened to it.
