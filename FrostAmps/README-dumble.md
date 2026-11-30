# Frost: Dumble SSS #002 — the Dumble Steel String Singer head

FL name **Frost: Dumble SSS #002** (aufx `DmSS` `FrML`, bundle `FrostDumbleSSS.component`). Engine
`src/dumble.hpp` (namespace `dumble`, the suite's pedal shape, mono in). Tube curves come from the shared
`src/tubes.hpp` (the Plexi session's file). The Dumble's own filter network, table curve and oversampler are in
`src/tubes_dumble.hpp`. Test
`tools/dumbletest.cpp`, sources `schematics/dumble-sss-002/SOURCE.md`. Build: `au/build-dumble.sh`
(`NOINSTALL=1` to only build, `TEST=1` to run every check first).

**HEAD ONLY.** Output is the voltage at the 8-ohm speaker tap divided by 40: 0 dBFS peak = 40 V = 100 W of sine.
Put a cab or speaker after it. Input: 1.0 in FL = 1 V at the guitar jack.

## Which amp this is

Serial **#002**: 100 W, 4 x 6L6GC, built for Jackson Browne, later in Japan, now John Mayer's. It is the one Steel
String Singer with a full machine-readable drawing (Colgan & The Amp Garage's LTspice file of Masahiro's 2007 trace).
**It is not Stevie Ray Vaughan's amp.** His (150 W, 4 x 6550) has no published schematic in any source searched (the
list is in SOURCE.md). It serves his clean Dumble sound only as its closest documented relative, and says so in its
name.

## Knobs (in this order for good: saved projects keep values by index)

| # | Knob | Range | What it is on the drawing |
|---|---|---|---|
| 0 | Volume | 0-10 | 1M audio pot after the tone stack |
| 1 | Treble | 0-10 | 250k audio pot, 360p |
| 2 | Middle | 0-10 | 100k linear rheostat, 0.047u |
| 3 | Bass | 0-10 | 250k audio pot, 0.1u |
| 4 | Bright | off/on | 250p across the volume pot |
| 5 | Deep | off/on | the 270k/270k + 0.01u bass network |
| 6 | Input | Guitar / Mic | the GUITAR/MIC switch (Guitar = the Fender-style wiring) |
| 7 | High filter | 1-7 | the 7-way HIGH switch: short, 150p, 330p, 1000p, 2400p, 5100p, 0.01u |
| 8 | Low filter | 1-7 | the 7-way LOW switch: taps of the 39k...390k ladder with 0.01u and 300 mH |

## Window (2026-11-23)

`au/DumbleView.mm` is the plugin's own window (FROST_PEDAL_AU_WINDOW in `au/DumbleAU.cpp`, compiled by `au/build-dumble.sh`):
the real amp, Frost version, from the photo its header names, with FROST where the maker's logo was. The plugin gained
one parameter, **#9 "On"** (the footswitch, after the knobs above: saved projects open with it on); off passes the
dry signal, with a 5 ms fade. Drawn without a plugin by `PedalCircuits/tools/design-views.sh ../FrostAmps/au/Dumble`;
checked built, not installed, by `PedalCircuits/tools/window_check.mm` (10/10, 2026-11-23). REVERB, SEND, RETURN, ACCENT and MASTER are on the photographed amp but not in this engine: dim. Their names are the drawing's, laid on the photo's nine knobs and five toggles (the photo's words are not legible); schematics/dumble-sss-002/SOURCE.md says #002 has no master and no accent, which this photo contradicts or is not #002. HIGH and LOW: click the left or right half to step.
Installed 2026-11-23 (FL closed); window_check and `auval -v` pass on the installed copy. Nobody has seen it in FL or listened.

## How it is built (his rule: circuits are guides, not the engine)

No circuit is solved per sample. Every value comes from the drawing:
- **Tubes**: the drawing's own Koren models (5751, 7025, 6L6GC), from `tubes.hpp`. Operating points are solved once
  from the supplies. Before the switch, the shared curves matched the Dumble's old ones exactly over every voltage it
  uses: triodes within 3e-34 A, the 6L6GC within 0.
- **Each preamp stage** is a static curve (2048-point table) times its Thevenin gain.
- **The passive networks** (stack, filters, mix) are fixed linear state-space filters, rebuilt only when a knob moves.
- **Both local feedback loops** of the drawing are kept, one sample late at 2x.
- **Phase inverter, drivers, 4 x 6L6 and the global feedback** are one closed-loop table, built once per FL process.
- **Oversampling** is 2x, around the whole amp.

The plate-to-plate load is fitted so the head makes the documented 100 W at 5% THD: 4120 ohm. The drawing's generic
5k transformer gives 82 W. The fit also stands in for sag and OT losses.

Not modelled: the reverb (its own Frost plugin), power-supply sag, grid-current blocking, the output transformer's
frequency response, the FET input board.

## Checks (`build-dumble/dumbletest all`, 2026-11-22: GREEN, 0 failed)

The reference is a small-signal solve of the drawing's own netlist (`SSS-No-002.tsv`, with the unit slips listed in
SOURCE.md fixed). The engine is measured with a 0.1 mV sine at 14 frequencies, 31.5 Hz-12.5 kHz. The limit is 1 dB up
to 5 kHz and 2 dB above, because the local loops run one sample late.

- **ops**: V1A plate 212.5 V against the drawing's 207-209 V. V1 supply 349.8 V against 348.8 V. 6L6 bias -48.2 V for
  35 mA idle.
- **stack** (V1A grid to V1B grid), 16 knob settings: worst 0.76 of the limit.
- **filter** (V1B grid to V2A grid), all 49 HIGH x LOW positions: worst 0.08.
- **preamp** (V1A grid to PI grid, both loops), 4 settings: worst 0.89 of 1.5x the limit.
- **control**: treble cap 360p to 250p turns 6 of 16 stack settings red. One HIGH cap 2400p to 1000p turns exactly the
  7 HIGH-5 positions red. Both mutations are counted as applied (224 and 686 times). A do-nothing mutation stays green.
- **power**: 99.9 W at 5% THD at the fitted load. VOLUME 10 reaches 101 W before 5% THD, so a clean head clips in the
  power stage.
- **cpu**: 0.76% of one core at 48 kHz in FL-style 2-208 sample slices, steady. 0.84% with VOLUME and TREBLE moving
  every slice. First-instance table build 62 ms. The suite budget for an amp head is 3%.
- **safety**: 44.1/48/96 kHz; silence stays silent (2e-8); 20 V in at VOLUME 10 stays finite (peak 1.15 FS).

Loaded in-process from the built bundle (never installed, FL was open): all 9 parameters read back with their
ranges, 0.40 ms latency, stereo out L == R. At VOLUME 5, 0.1 V in gives about 32 W. Moving a knob gives no thump.

**Nobody has listened to it.**
