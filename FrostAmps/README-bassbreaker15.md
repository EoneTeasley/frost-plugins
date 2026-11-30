# Frost: Bassbreaker 15 — HIS amp, the Fender Bassbreaker 15

FL name **Frost: Bassbreaker 15** (aufx `BB15` `FrML`, bundle `FrostBassbreaker15.component`). Engine
`src/bassbreaker15.hpp` (namespace `bassbreaker15`, the suite's pedal shape, mono in), window `au/Bassbreaker15View.mm`,
test `tools/bassbreaker15test.cpp`, build `au/build-bassbreaker15.sh` (`NOINSTALL=1` to only build, `TEST=1` to run
the test first). It includes, never copies: `plexi.hpp` (the 12AX7-on-a-load-line tables, the small filters), `dk.hpp`
(the network compiler), `tubes.hpp`, the kit's biquad and the suite's one oversampler.

**He owns the real amp** (2026-11-23: "i have a bassbreaker 15"). It replaced a Bassbreaker 30R built that morning from
his link, on his word ("Replace it with the 15"): `attic/bassbreaker-30r/`.

## What it is built from

- **Fender's service manual** (`schematics/bassbreaker-15/`, every part in `BB15-NOTES.md`): the four 12AX7 stages, the
  GAIN / BRIGHT network, the STRUCTURE switch's three paths, the tone stack with R122 / C76 and MASTER, the phase
  inverter, the feedback network, the two cathode-biased EL84s, the line out and its CABINET EMULATION filter.
- **13 recordings of his amp's line out** (`measure/README.md`; `~/Music/FL Samples/6 My Recordings/Bassbreaker 15
  measurement/Takes/`), read by `tools/bbmeasure_read.hpp`.
- **The reverb's room fitted to his take 13** (REVERB all the way up, the interface's gain at noon): `revDecay` 2.6 s,
  `revDampHz` 14 kHz, `revHiHz` 6 kHz. Read from the ring after the test file's last chug (`tools/bb15_reverb.hpp`), 350 Hz to
  5 kHz in 0.1 s steps: 1.1 dB from his amp on average; the first guess (2.1 s, dark) was 14.2 dB off.
- **Three more numbers fitted to those recordings** (each marked FITTED in `struct Circuit`): `c56Fit` 1.3 (his amp's lows sit
  as if the first coupling cap were 30 % larger than drawn), `lineLpHz` 5000 (the cabinet emulation's low-pass: its
  parts give 4.47 kHz), `potEnd` 0.00015 (what a pot keeps at its end: tone knobs all down is 40 dB under noon).
- **Estimates** (marked [E]): the output transformer (the manual gives no primary impedance), the EL84s' curve past
  clipping, sag, the reverb card's room, the speaker's box and the mic. The line out is tapped BEFORE the power amp, so
  his recordings say nothing about the EL84s or the speaker: only the manual's figures hold that half.

No circuit is solved per sample (his ruling 2026-11-22). 8x oversampled; each tube stage is a table; each network between
stages is the schematic's own parts compiled once into a small filter (`dk::Net::linearMatrices`, added for this).

## Controls (in this order for good: saved projects keep values by index)

| # | Control | Range | On the real amp |
|---|---|---|---|
| 0 | Bright | off/on | BRIGHT push button |
| 1 | Gain | 0-10 | GAIN |
| 2 | Structure | Low / Medium / High | STRUCTURE (two, three or four tube stages) |
| 3-5 | Bass, Middle, Treble | 0-10 | the tone stack |
| 6 | Master | 0-10 | MASTER |
| 7 | Reverb | 0-10 | REVERB (digital hall) |
| 8 | Output | own speaker mic'd / head only / line out with cab emulation / line out flat | not on the top panel. Head only = speaker volts (0 dBFS = 40 V) for Frost Cab; the line outs are the amp's rear LINE OUT with its CABINET EMULATION button in or out |
| 9 | Input level | -24..+24 dB | a pickup trim before the jack (1.0 in FL = 1 V) |
| 10 | On | off/on | POWER (the window kit's footswitch): off passes the dry signal |

## What the test proves (`tools/bassbreaker15test.cpp`, GREEN 2026-11-23)

- The four 12AX7s idle at 167 / 183 / 157 / 157 V against the schematic's +158 / +186 / +154 / +157.
- The manual's test chain (5 mV in, GAIN 12:00, LOW): V5-A's plate 250 mV (manual 272), V4-B's plate 926 mV (1140), top
  of MASTER 75 mV (87), speaker 1.80 V (1.98). The manual allows itself 20 %.
- The manual's max-output test (15 / 3 / 0.3 mV in on LOW / MEDIUM / HIGH, everything at max): 17.3 / 17.3 / 18.6 W,
  clipped (manual: a clipped 15 W, +-20 %). 17.5 W at 15 % distortion, 26.6 W flat out. Control: an output stage 50 %
  too tall is caught.
- **His amp**, the same test file through the engine's line out, read by the same code, one level set at take 1's
  1 kHz. Response, 100 Hz to 10 kHz, on average: LOW at noon 0.3 dB, BRIGHT in 0.3, tones all up 0.3, reverb on 0.4,
  MEDIUM 0.6, HIGH 1.0. Where each structure stops being clean (the 440 Hz staircase): 0.3 to 0.6 dB. LOW, MEDIUM and
  HIGH against each other: within 0.7 dB. Control: a 100k slope resistor instead of its 47k is caught (2.7 dB).
  The takes with GAIN or MASTER set off noon by eye sit 0.5 to 3 dB off in level (9 o'clock: 2.9 dB; MASTER 3 o'clock:
  2.0 dB); they are printed and not asserted, because a dial set by eye is his hand as much as the amp.
- The file's full scale at the amp's INPUT is 3.27 V peak (the Scarlett's +15.5 dBu halved by a guitar lead): with 6.53 V
  the staircases are 2 to 5 dB off, with 3.27 V under 1 dB.
- **His amp's reverb**: the ring after the last chug, engine against take 13, 1.1 dB apart on average. Control: the
  first guess at the room (too short, too dark) is caught (14.2 dB).
- Reverb on 0 is the dry amp to the bit; reset() == a fresh engine to the bit; block size does not matter; silence in is
  silence out; turning STRUCTURE does not click; 44.1 and 96 kHz give the 48 kHz level.
- Aliasing with HIGH and everything on 10, 3137 Hz: 38.6 dB under the sound.
- CPU at 48 kHz, reverb and speaker on: **2.1 / 2.4 / 2.6 % of one core** (1.7 / 2.3 / 2.5 an hour earlier: the Mac's load moves it) on LOW / MEDIUM / HIGH, measured on a Mac
  other sessions were loading (the Plexi read 2.05 % in the same hour against its own 0.90 % on a quiet machine).

`PedalCircuits/tools/window_check.mm` on the built bundle: 10/10. Installed 2026-11-23 19:30 (a first install; FL was
open and had no Bassbreaker file open); `auval -v aufx BB15 FrML` passes; FL's Plugin Manager registered it at 19:33
(`Installed/Effects/AudioUnit/Bassbreaker 15.fst`, copied into `Effects/Frost`). Reinstalled 19:51 the same evening with the
fitted reverb (FL closed; same name, codes and parameters, so no new scan), `auval` passes again. The 30R's bundle and my copy of its FL
entry are in `attic/bassbreaker-30r/`; FL's own scanner still wrote a "Bassbreaker 30R" entry at 19:33.

**Nobody has listened to it.** Every number above is a silent offline render or a reading of his recordings.

## Known gaps

- The reverb below 350 Hz is not measured: his amp's hum covers the ring there, so the reverb's low corner (180 Hz) is
  still a guess. Its pre-delay and early pattern are not measured either (the test file's click rides on the ring of
  the burst before it: a file made for the reverb alone would settle both).
- The engine's fully clipped level on the line out is 1.7 dB above his amp's (take 1's loudest steps).
- The power amp and the speaker rest on the manual and on estimates: a microphone on his speaker is the only check.
- The Input level knob in the window is marked 0 and 10 by the kit's knob; it is -24..+24 dB (its value shows under it).
- MUTE, the effects loop, IMPEDANCE SELECT and GROUND LIFT are not modelled.
- Not on Frost Cab's board (a row in `FrostCab/src/frostcab.hpp` `kAmps` and a picture: the FrostSuite session's files).
