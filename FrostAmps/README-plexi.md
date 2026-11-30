# Frost: Plexi Super Lead 100 — the Marshall 1959 head

FL name **Frost: Plexi Super Lead 100** (aufx `Plx9` `FrML`, bundle `FrostPlexi.component`). Plugin engine
`src/plexi.hpp` (namespace `plexi`, the suite's pedal shape, mono in), the shared tube curves `src/tubes.hpp` (every
FrostAmps amp includes it; this session owns it), FrostAmps' one DK solver `src/dk.hpp` (this session owns it too), the circuit reference
`src/plexi_circuit.hpp` (namespace `plexi::circuit`, never in the
plugin), test `tools/plexitest.cpp`, schematic `schematics/marshall-1959-unicord-1970.gif` (+ `.txt` for where it came
from). Build: `au/build-plexi.sh` (`NOINSTALL=1` to only build, `TEST=1` to run every check first).

**HEAD ONLY.** Output is the voltage on the 16-ohm tap into 16 ohms: 0 dBFS = 100 V, so 100 W of sine is about
-4.9 dBFS peak. Put Frost Cab after it. Input: 1.0 in FL = 1 V at the guitar jack, times Input level.

## Which amp this is

The 1969-70 "late plexi" 1959 Super Lead 100 — Hendrix's amp: Unicord drawing 70-6-11 rev B (July 1970) from
drtube.com, checked against Roe Fremstedal's history of the 100 W circuit. 2.7k/0.68u on the High Treble cathode,
33k/500p tone stack with a 250k treble pot, 22n PI coupling, four EL34 at about 470 V, 1.75k OT, 47k feedback.

## Knobs (in this order for good: saved projects keep values by index)

| # | Knob | Range | What it is on the drawing |
|---|---|---|---|
| 0 | Presence | 0-10 | 5k pot + 0.1u in the feedback return |
| 1 | Bass | 0-10 | 1M pot, 22n |
| 2 | Middle | 0-10 | 25k pot, 22n |
| 3 | Treble | 0-10 | 250k pot, 500p |
| 4 | Volume I (High Treble) | 0-10 | 1M audio pot, 5n bright cap |
| 5 | Volume II (Normal) | 0-10 | 1M audio pot |
| 6 | Jumpered | 3 ways | guitar in High Treble / guitar in Normal / both channels jumpered (the usual way) |
| 7 | Input level | -24..+24 dB | a pickup trim before the jack |

## Window (2026-11-23)

`au/PlexiView.mm` is the plugin's own window (FROST_PEDAL_AU_WINDOW in `au/PlexiAU.cpp`, compiled by `au/build-plexi.sh`):
the real amp, Frost version, from the photo its header names, with FROST where the maker's logo was. The plugin gained
one parameter, **#8 "On"** (the footswitch, after the knobs above: saved projects open with it on); off passes the
dry signal, with a 5 ms fade. Drawn without a plugin by `PedalCircuits/tools/design-views.sh ../FrostAmps/au/Plexi`;
checked built, not installed, by `PedalCircuits/tools/window_check.mm` (10/10, 2026-11-23). OFF/ON on the panel is On and the INDICATOR lights with it; STANDBY is dim; click a jack to move the leads (Jumpered); Input level sits below the amp.
Installed 2026-11-23 (FL closed); window_check and `auval -v` pass on the installed copy. Nobody has seen it in FL or listened.

## How it is built (his rule: circuits are guides, not the engine)

No circuit is solved per sample. Every value comes from the drawing, at 2x oversampling (96 kHz):
- 2x oversampling through the suite's one streaming oversampler, `audio::StreamOversampler` (32 taps a phase, Kaiser beta 9: the Plexi's own filter);
- each V1 half: its cathode bypass as a shelf, then a table of the 12AX7's plate voltage on its own load line
  (grid current through the input resistor included), built once from the tube model;
- the volume pots, bright cap, coupling caps and 470k mixer: one fixed linear filter, rebuilt only when a Volume moves;
- V2a and the DC-coupled V2b cathode follower: one table (the follower's grid current is where a plexi's preamp clips);
- the tone stack: Duncan's TSC Marshall transfer function, exact, as a 3rd-order IIR;
- the phase inverter's 22n coupling, its grid conducting on hard playing so the cap charges and shifts its bias;
- the power section: closed-loop gain with the 47k feedback and the Presence network, a soft ceiling at the EL34s'
  swing that falls as B+ sags, the output transformer's DC block, and the sag (10 ms attack, 25 ms release).

The full circuit (`plexi_circuit.hpp`: every part, Dempwolf 12AX7, Koren EL34 refitted to the Philips point, the OT
with its leakage and magnetising inductance, the supply) runs at about 24 % of a core. It is only the yardstick.

## What the test proves (`tools/plexitest.cpp`, 37 checks, GREEN 2026-11-22)

- Tube models at datasheet points (12AX7 Ip 1.201 mA / gm 1.561 / rp 64.1k at 250 V −2 V; EL34 Ia 100.0 mA), and
  the other amps' tubes in tubes.hpp: 7025 1.170 mA, 5751 0.983 mA / μ 70.9, 6L6GC 72.2 mA, 12AT7 10.01 mA, 6V6GT 45.0 / 4.50 / 34.0 mA.
- Tone stack against TSC (guitarscience.net/tsc/marshall.htm, 6 settings × 10 frequencies): circuit worst 0.021 dB,
  plugin worst 0.17 dB (bilinear warping at 5 kHz). **Control:** a 1000 pF treble cap is caught at 2.9 dB in both.
- One V1 stage of the circuit: gain 58.43 against the hand formula gm·(rp‖RL) 58.46.
- High Treble brighter than Normal, and jumpering adding the Normal channel's lows — in both engines.
- Plugin against circuit, 1 mV, 6 knob settings, 50 Hz–5 kHz: worst 1.14 dB.
- Plugin against circuit, −50 to −2 dBV in, 3 settings: output fundamental worst 1.11 dB, clipping onset within 4 dB.
- Full power, all on 10, 1 V in: circuit 144 W, plugin 160 W. Sag: circuit 470 → 401 V, plugin 470 → 404 V, both
  back to idle within 1.5 s. Feedback: cutting the circuit's 47k raises its gain 10.0 dB (**second control**).
- **Control for the plugin:** its power ceiling made 40 % too high is caught (2.95 dB off the circuit).
- CPU of the plugin at 48 kHz: **0.90 % of one core** in 208-sample blocks, 0.91 % in random 2–208 slices
  (SUITE.md budget for an amp head: 3 %). The circuit converged on every step it ran.

**Known difference, measured:** past full drive the circuit's THD falls back (45 % at volumes 10/10) as its PI
bias shifts, while the plugin holds about 58 %: up to 13 points more harmonics at the extremes. No setting of the
fitted ceiling in a 48-point grid closed it below 12.3 points; the test's limit is 15.

**Nobody has listened to it.** Every number above is a silent offline render.
