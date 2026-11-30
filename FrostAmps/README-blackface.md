# Frost: Blackface AB763 head — Vibroverb, Super Reverb, Deluxe Reverb

FL name **Frost: Blackface AB763 head** (aufx `BfAB` `FrML`, bundle `FrostBlackface.component`). Engine
`src/blackface.hpp` (namespace `blackface`, the suite's pedal shape, mono in); every tube curve from FrostAmps' one shared
set `src/tubes.hpp` (namespace `tubes`, the Plexi session's); offline circuit reference `src/blackface_circuit.hpp` on
FrostAmps' one solver `src/dk.hpp` (neither ships; this session wrote it as `tubes_blackface.hpp`, now `attic/`), test `tools/blackfacetest.cpp`, schematic notes
`schematics/AB763-NOTES.md` (every value with its source tag) and `schematics/SOURCES.txt`. Build:
`au/build-blackface.sh` (`NOINSTALL=1` to only build, `TEST=1` to run every check first).

**HEAD ONLY.** Output is the voltage at the speaker terminals divided by 40: 0 dBFS peak = 40 V. Put a cab or speaker
after it. Input: 1.0 in FL = 1 V at the guitar jack (the high-gain jack 1 of the chosen channel).

## Which amps

| Model | Schematic | Power section | Load | Who |
|---|---|---|---|---|
| Vibroverb AB763 | `vibroverb-ab763-fender-reprint.pdf` | 2 x 6L6GC, 125A7A 4k:8 | 8 ohm | Stevie Ray Vaughan |
| Super Reverb AB763 | `super-reverb-ab763.pdf` | 2 x 6L6GC, 125A9A 4.2k:2 | 2 ohm (4 x 10") | Stevie Ray Vaughan |
| Deluxe Reverb AB763 | `deluxe-reverb-ab763.pdf` | 2 x 6V6GT, 125A1A 6.6k:8 | 8 ohm | Mark Speer (Khruangbin) |

Differences carried per model: supply voltages and filter caps, bias, mid cap (.047 / .022), the Super's Middle pot on
the Vibrato channel, bright caps (switched 120 pF on the 6L6 amps, a fixed 47 pF on the Deluxe Vibrato channel, none on
the Deluxe Normal), feedback shunt (47 / 100 ohm), tubes, transformer and load.

## Knobs (in this order for good: saved projects keep values by index)

| # | Knob | Range | What it is on the schematic |
|---|---|---|---|
| 0 | Model | Vibroverb / Super Reverb / Deluxe Reverb | the three AB763 sheets |
| 1 | Channel | Normal / Vibrato | which channel's jack 1 the guitar is in |
| 2 | Volume | 1-10 | 1M audio pot (bright cap across it) |
| 3 | Treble | 1-10 | 250k audio pot, 250 pF |
| 4 | Middle | 1-10 | the Super Reverb Vibrato channel's 10k audio pot; everywhere else the sheets have a fixed 6.8k and this knob does nothing |
| 5 | Bass | 1-10 | 250k audio pot, .1 uF |
| 6 | Bright | off/on | the bright switch (6L6 amps); the Deluxe has none (its Vibrato channel's 47 pF is always in) |
| 7 | Reverb | 1-10 | 100k reverb pot (Vibrato channel) |
| 8 | Speed | 1-10 | 3M reverse-audio rheostat in the oscillator's phase-shift ladder |
| 9 | Intensity | 1-10 | 50k reverse-audio pot over the LDR |
| 10 | Vibrato pedal | off/on | the footswitch (on = the oscillator runs) |

Fender's knobs read 1 to 10: 1 is fully counter-clockwise. The pots' tapers are A = 30% of the track at half a turn
(Duncan's assumption for Fender audio pots [D]; with it Robinette's measured chain comes out within 1 dB).

## Window (2026-11-23)

`au/BlackfaceView.mm` is the plugin's own window (FROST_PEDAL_AU_WINDOW in `au/BlackfaceAU.cpp`, compiled by `au/build-blackface.sh`):
the real amp, Frost version, from the photo its header names, with FROST where the maker's logo was. The plugin gained
one parameter, **#11 "On"** (the footswitch, after the knobs above: saved projects open with it on); off passes the
dry signal, with a 5 ms fade. Drawn without a plugin by `PedalCircuits/tools/design-views.sh ../FrostAmps/au/Blackface`;
checked built, not installed, by `PedalCircuits/tools/window_check.mm` (10/10, 2026-11-23). Model and Channel sit beside it; the chosen channel's knobs are live, the other's dim; the jewel is On; click a channel's input to move the guitar.
Installed 2026-11-23 (FL closed); window_check and `auval -v` pass on the installed copy. Nobody has seen it in FL or listened.

## How it is built (his rule of 2026-11-22: circuits are guides, not the engine)

No circuit is solved per sample. Everything is a number from the schematics and the tube data, turned into cheap DSP
in `prepare()`:
- **Tubes**: `src/tubes.hpp`, the suite's one set, nothing of our own: the 7025 (a low-noise 12AX7) is its Dempwolf
  triode `tubes::k12AX7` with its grid current, the 12AT7 its Koren `k12AT7`, the 6L6GC and 6V6GT its Koren pentodes
  (screen current includes the plate's unused share at low plate volts). The test checks each against its data sheet.
- **Each preamp stage** (V1A, V2B, V4B) is a 2048-point table of plate volts against grid volts, built from its plate
  load, its cathode's operating point and the grid-current clamp through its own source resistance.
- **The tone stack, volume and bright cap** are the schematic's own linear network driven by V1A's output resistance
  and loaded by V2B's Miller capacitance, reduced to a small IIR filter whenever a knob moves.
- **Coupling caps, the dry feed (3.3M // 10 pF into 220k) and the mixer** are first-order filters and resistor
  dividers from the parts, with the Intensity pot and the LDR on node T as on the amp.
- **Phase inverter + two power tubes + output transformer + negative feedback** are one closed-loop table (PI grid
  volts to speaker volts) solved from the same tubes: the long-tail pair clips by itself, the power grids clamp
  through the PI's output resistance and the 1500 ohm stoppers, the screens sit on their 470 ohm, the plates behind the
  primary's copper. The PI plates are solved loaded by the power-grid networks (.1 uF, 220k to the bias, 1500 ohm into
  the grid's diode).
- **Grid blocking**: the grid current a hard note draws charges the .1 uF caps, the power grids sit further below
  their bias and the tubes draw less (the circuit reference: -55 V -> -82 V on a Vibroverb at full tilt) until the
  220k bleeds it back. One state; the power table is built at 8 offsets (0 to 98 V) and read between them.
- **Sag**: rectifier, first filter (node A), choke and screen filter (node B) run as three state variables; the
  power table's clipping level follows node A.
- **Vibrato** is a tremolo, as on every AB763 sheet: an LFO lights the neon lamp on each up-swing and the same LDR
  model as the circuit reference shunts the Vibrato channel through the Intensity pot. The lamp, LDR and mixer gains
  run at 12 kHz (every 8th sample at 96 kHz) and ramp between. It never touches the power-tube
  bias (bias "wiggle" is the 1963 brown 6G16 Vibroverb, not AB763). Its rate per Speed position is MEASURED from the
  circuit reference's full oscillator (V5A, V5B, neon, ladder) by `blackfacetest --speed-table`: V5B's grid clamps the
  ladder on each up-swing and V5A's cathode is only part-bypassed at these rates, so no linear formula gives it. The
  neon's peak current per Speed position is measured the same way (it runs harder at slow speeds: deeper tremolo).
- **Reverb**: `PedalCircuits/src/springreverb.hpp`'s own AB763 send-to-wet path (`processWet`, another session's
  code, included by path) on the send at node N, the Reverb knob setting its mix. Called once per block, never per
  sample: the preamp runs the block into a buffer, the tank processes it, then the rest of the amp runs. Any block size
  gives the same samples as one at a time (the test checks it).
- **Oversampling** is 2x (about 96 kHz) around the whole amp.

The whole circuit, solved by the DK method part by part (`src/blackface_circuit.hpp`), is kept as the OFFLINE
reference: the test grades the shipping engine against it where nothing was published.

## Not on any sheet (ESTIMATES, marked where they are set)

The choke's inductance and resistance; the output transformer's magnetizing inductance (20 H) and primary copper
(90 ohm a half); the second stage's source resistance (150k, the volume wiper at mid travel); the neon lamp in the
circuit reference (strike voltage and knee; the shipping engine takes its peak current per Speed position and its lit
share, 24% of each cycle, from that reference) and the LDR (10 Mohm dark, 6 kohm lit, gamma 0.9, 5 ms / 40 ms); the
reverb driver and vibrato idle currents in the supply. The reverb transformer is the Hammond 1750A (22,800:8, the
listed 125A20B replacement); its 10 H primary and a 220k core loss across it are ESTIMATES (the core loss gives the
driver's flyback somewhere to go when a hard note cuts the driver off; the circuit reference needs it to stay bounded).

## Test results (tools/blackfacetest.cpp, 2026-11-22: 162 passed, 0 failed)

Every check has a CONTROL: a deliberately wrong circuit or engine that must fail, and does.

**Tubes** (`src/tubes.hpp` against the data sheets): 12AX7 1.20 mA at 250 V / -2 V (RCA 1.2); 12AT7 10.0 mA (RCA 10);
6L6GC 72.2 mA at 250/250/-14 V (GE 72; its screen reads 11 mA against GE's 5: Koren's screen form, tubes.hpp's note);
6V6GT 45.0 mA and 4.50 mA screen (RCA 45 / 4.5), 34.0 mA at 315/225/-13 V (RCA 34).

**The circuit reference against the schematics and published numbers**:
- every idle voltage on all three sheets within Fender's +-20%;
- the tone stack against an independent solve of the same values within 0.07 dB, Treble = Bass = 0 losing 26.2 dB at
  1 kHz (Robinette: "about 25 dB");
- the Deluxe gain chain against Rob Robinette's measurement at 37 mV, stage by stage within his tolerances;
- Deluxe 26.0 W at 5% THD (rated 22 W); the 6L6 amps ~50 W at 1 dB compression ("about 40 W");
- the reverb send against `springreverb.hpp`'s own wet path, -2.1 dB (+-3);
- driven hard (volume 10, 1 V) every model and channel stays bounded.

**The shipping engine against the circuit reference** (what you hear):

| What | Result |
|---|---|
| Frequency response, 18 settings x 7 frequencies, 80 Hz-10 kHz | worst +1.4 dB (at 10 kHz), tolerance 1.5 |
| Deluxe gain chain vs Robinette, 7 stages | all within, the speaker +0.4 dB |
| Power, Normal volume 10 | Vibroverb 57.9 W / Super 56.4 W at 1 dB compression (circuit 50.0 / 49.0, +0.6 dB); Deluxe 26.7 W at 5% THD (circuit 26.0) |
| Clean headroom (gain 1 dB down), 12 settings | within 0.7 dB of the circuit everywhere |
| Tremolo, Deluxe, Intensity 10 | Speed 1: 3.71 Hz, 25.9 dB swing (circuit 3.70, 25.9); 5.5: 5.21 Hz, 23.0 dB (5.20, 22.9); 10: 11.25 Hz, 12.0 dB (11.25, 11.9) |
| Sag, hard 1 V note | node A drops Vibroverb 97 V / Super 99 V / Deluxe 29 V (circuit 81 / 83 / 26) |
| Reverb tail 0.3-0.6 s after a burst | Reverb 10: -0.8 dB; Reverb 1: -119 dB |
| Any block size 2..208 against one sample at a time | identical (0 difference) |
| CPU at 48 kHz, 208-sample blocks (this thread's CPU time) | Normal 1.3-1.4%, Vibrato (with the tank) 1.8-2.1% of one core; budget 3% |
| prepare() | 59 ms for all three amps' tables, once, off the audio thread |

**Where it is known to differ** (said, not hidden):
- Sag recovers faster than the circuit: 90% back in about 40 ms on the 6L6 amps (the circuit 145-161 ms), 16 ms on
  the Deluxe (27 ms). The drop itself is within 20%.
- The 6L6 amps make about 0.6 dB more power than the circuit (both above Fender's "about 40 W").
- The Deluxe makes 26.7 W at 5% THD against the rated 22 W (+22%); the circuit reference makes 26.0 W, so it is the
  tube curves and the 420 V supply, not the shipping engine.
- At the onset of clipping the shipping engine's THD at a third of the headroom is a little lower than the circuit's
  on the 6L6 amps (3.2% vs 4.0% Vibroverb): the power amp is one static closed-loop curve, so its crossover is
  slightly cleaner.

## Install (waits on FL being closed)

FL Studio was open when this was built, so it is built but NOT installed. After FL is closed:

```bash
cd ~/RiderProjects/FrostAmps && au/build-blackface.sh
```

```bash
auval -v aufx BfAB FrML
```

Then in FL: Options > Manage plugins > Find plugins, and put the new entry's `.fst` into
`Plugin database/Effects/Frost/` with the rest of the suite.

**Nobody has listened to it.**
