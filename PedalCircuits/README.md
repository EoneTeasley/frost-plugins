# PedalCircuits

Each pedal is its own files and its own bundle; one section per pedal below.

## BOSS PH-3 Phase Shifter — `src/ph3.hpp` (namespace `ph3`), FL name **Frost: PH-3 Phase Shifter**

On Mark Speer's (Khruangbin) board. A Frost suite pedal (`FrostSuite/kit/pedal.hpp` shape): its own plugin
`FrostPH3.component` (aufx / `PH3s` / FrML) and the same `ph3::Engine` in any chain that `#include`s it.

**This one is not a circuit sim, and says so.** The PH-3 is a digital pedal: analog buffers, an AD/DA, a
Roland-branded DSP and a 4.233 MHz CPU (board photos, mirosol.kapsi.fi/?p=2550). No PH-3 schematic or service notes
of the phasing are public (searched boss.info, manualmachine, music-electronics-forum, manualslib on 2026-11-22), so
`ph3.hpp` models the published behaviour:

| what | source |
|---|---|
| modes 4, 8, 10, 12 stage; Rise and Fall (barber pole, "entirely upward or downward"); Step | published, boss.info product page |
| controls RATE, DEPTH, RES and the stage/mode switch — **no effect-level knob**, so none here | published, boss.info Specifications |
| unity gain (-20 dBu nominal in and out), buffered bypass | published, boss.info Specifications |
| N stages mixed 1:1 with dry = N/2 notches, at fc·tan((2m+1)π/2N) | all-pass phaser theory |
| Rate 0.1–10 Hz exponential; sweep 80 Hz–3.2 kHz (each stage's 90° point), sine LFO; Res = feedback 0–0.8 | **modelled** (no published number) |
| Rise/Fall = three 8-stage chains a third of a cycle apart, sin² cross-fades; Step = 8 stages, random jumps 4×Rate per second, 3 ms slew | **modelled** |
| tap tempo, EXP pedal, the AD/DA's own sample rate | not modelled (FL automates Rate) |

Knobs (index order is saved in projects — append only): 0 Rate %, 1 Depth %, 2 Res %, 3 Mode (4 Stage, 8 Stage,
10 Stage, 12 Stage, Fall, Rise, Step).

```
clang++ -std=c++17 -O3 -arch arm64 -I src tools/ph3test.cpp -o ph3test && ./ph3test test
./ph3test render in.wav out.wav [mode rate depth res]     # files only, nothing played
NOINSTALL=1 au/build-ph3.sh                                # au/build-ph3.sh installs only when FL is closed
```

`ph3test test` (2026-11-22: GREEN, 0 FAIL, 6 of 6 controls red): notch count per mode = 2/4/5/6 against the
published stage counts typed into the test, each notch within 0.3 % of theory and >= 52 dB deep, peaks at 0 dB;
sweep 80.0 / 3199.9 Hz at full Depth, 201.2 / 1272.4 Hz at Depth 50; Rate 0.100 / 0.999 / 10.0 Hz read off the
OUTPUT audio (a 1 kHz sine's dips, autocorrelated) for knob 0 / 50 / 100; Rise only up and Fall only down, every
chain silent (weight < 1e-22) when it wraps, weights summing to 1; Step 38 jumps in 10 s at 1 Hz, 24 turns;
Res 100 adds a 9.5 dB peak and decays >= 222 dB by 0.95 s; 0.11–0.23 % of one core per mode at FL's 2–208-sample
slices. Mutants that must go red and did: "4 Stage" built with 6 stages, Rate mapping doubled. The AU, loaded from
the build folder in a test host, matches the engine sample for sample. **Nobody has listened to it.**

## Rotary Speaker — `src/rotary.hpp` (namespace `rotary`), FL name **Frost: Rotary Speaker**

A rotating-speaker cabinet, two cabinets on one knob: the **Fender Vibratone** (Leslie 16 design: one 10" speaker
firing into a rotating styrofoam drum; Stevie Ray Vaughan, "Cold Shot") and the **Leslie 122/147** (40 W tube amp,
800 Hz crossover, treble horn + bass drum; Jimi Hendrix, "Little Wing"). A Frost suite pedal (`FrostSuite/kit/pedal.hpp`
shape, `Io::Stereo`: L+R summed in, two mics out): its own plugin `FrostRotary.component` (aufx / `Rtry` / FrML) and
the same `rotary::Engine` in any chain that `#include`s it.

**Not a circuit sim, and says so:** the sound is mechanical and acoustic. Nothing is an LFO: each rotor's radiating
point moves on a circle; each mic reads that rotor's delay line at the acoustic travel time `dist(t)/c`, so the
Doppler shift (`1 - dist'/c`) and the swirl come out of the geometry and the mic distance. Amplitude modulation is the
radiator's directivity toward each mic (sharper for the bright band than the dark band) plus 1/distance; the cabinet
adds one wall reflection behind the rotors (an image source with its own Doppler). Each rotor's speed follows Slow/Fast
through its own first-order inertia (time = 0 to 90 % of the change). Drive is the amp in front: an asymmetric
`tanh` with first-order antiderivative anti-aliasing.

| what | value | source |
|---|---|---|
| Leslie horn fast / slow | 400 / 48 rpm | John Fisher's Leslie 147 measurement (HammondWiki), reported on diyaudio.com "leslie speaker spin speed"; Wikipedia "Leslie speaker": ~400 / ~50 |
| Leslie drum fast / slow | 342 / 40 rpm | same measurement; Wikipedia: 340 / 40 |
| Leslie horn spin-up / spin-down | 1.0 / 1.5 s | mantor.info "Leslie page" (DIY Leslie, 2008): "about one second", "approximately 1,5 second" |
| Leslie drum spin-up / spin-down | 5.0 / 7.5 s | mantor.info: ~5 s up, ~7 s down; organforum.com (2101 set to match a 122): drum 5 s up, 7–8 s coast down. Leslie 3300 manual (adjustable): horn 2 / 2.5, drum 8 / 8 |
| Leslie crossover, amp | 800 Hz, 12 dB/oct; 40 W tube | Henricksen, "Unearthing the mysteries of the Leslie cabinet", Recording Engineer/Producer, April 1981 |
| Vibratone fast / slow | 340 / 40 rpm | Guitar Player "Fender Vibratone"; Premier Guitar "Fender's Vibratone will set your head spinning" |
| Vibratone speaker / rotor | 10" Jensen into a 15" styrofoam drum | Premier Guitar; Wikipedia "Leslie speaker" (Model 16: "a single 10-inch speaker") |
| Vibratone crossover | 1st order at 200 Hz (lows off the 10") | **estimate**: groupdiy.com "Fender Vibratone crossover" (a 200 uF series cap), into the 4-ohm Jensen |
| Vibratone spin-up / down | 1.5 / 2.5 s | **chosen**: no published figure (light foam rotor, between the horn and the wooden drum) |
| radiating radius horn / drums | 0.18 / 0.15 m | **chosen**: no published figure; sets the Doppler depth (below) |
| directivity floors, split bands, wall distance and reflection gain, speakers' top-end corners | see `kCab` | **chosen** |

Not found (searched: the Wikipedia Leslie and Fender amplifier articles, Henricksen 1981, CCRMA "The Leslie" and
Doppler pages, the GRAIL Herrera/Hanson/Abel abstract, mantor.info, Premier Guitar, Guitar Player, groupdiy; not
searched: Leslie/Fender service manuals, the body of Smith et al. DAFx 2002, whose PDF would not convert here):
published horn radius, Doppler depth, AM depth, Vibratone spin times.

Knobs (index order is saved in projects — append only): 0 Cabinet (Vibratone (Leslie 16), Leslie 122/147), 1 Speed
(Slow (chorale), Fast (tremolo)), 2 Acceleration % (50 = the stock times; 0 = 4x slower, 100 = 4x faster),
3 Mic distance (cm) 30–300, 4 Mic spread (deg) 0–180, 5 Drive %.

```
clang++ -std=c++17 -O3 -arch arm64 -I src tools/rotarytest.cpp -o rotarytest && ./rotarytest test
./rotarytest render in.wav outL.wav outR.wav [cab=0 speed=1 accel=50 dist=90 spread=120 drive=20 switch=<sec>]
NOINSTALL=1 au/build-rotary.sh                             # au/build-rotary.sh installs only when FL is closed
```

`rotarytest test` (2026-11-22: GREEN, 0 FAIL, 5 of 5 controls red). Everything is read off the OUTPUT audio: a sine
through the cabinet is demodulated to instantaneous frequency at each mic; with mics 90 deg apart the two Doppler
deviations give the rotor angle by atan2, so its rate is the rotor speed. Speeds against the published numbers typed
into the test (not read from the engine): Vibratone 40.07 / 340.1 rpm, horn 48.11 / 400.0, drum 40.01 / 342.0.
Spin times 0–90 %: Vibratone 1.504 up / 2.531 down, horn 0.997 / 1.514, drum 4.967 / 7.513 s; drum up / horn up = 5.0;
Acceleration 100 gives the horn 0.271 s (4x). Doppler against the geometry worked out by hand (`dist' = w D r
sin / dist`): horn fast +37.95 / -38.80 cents (hand 37.64 / 38.48), Vibratone and Leslie drums fast ±27 cents (within
0.1 %); far-field reference horn slow 4.6 cents. Stereo: rotation phase between the mics 45.0 / 90.0 / 180.0 deg for
Mic spread 45 / 90 / 180. AM against the directivity by hand: horn 11.44 dB (hand 11.42), with 1/distance at 0.9 m
14.96 (hand 14.95); as shipped with the wall reflection, Vibratone 13.7 dB at 1 kHz, Leslie 25.2 dB at 3 kHz. Drive 0
THD 0.6 % at 0.05 peak, Drive 100 36.8 % at 0.3 peak. Level out/in at Drive 0: +0.7 dB Vibratone, +0.1 dB Leslie; L/R
correlation 0.04 / 0.07. FL slices of 2–208 samples are bit-identical to one 4096 block; 1.05 % of one core (Leslie,
48 kHz). Controls that must read wrong and do: a dry sine reads no 400 rpm rotation; Acceleration 100 does not read as
the stock spin-up; Mic spread 0 does not read as 90 deg; directivity off does not read the horn's AM; Drive 100 does
not read as clean. Mutant that must go red and did: the engine's horn at 380 rpm with a 3.0 s spin-down (speed,
spin-down and all four horn Doppler checks red). The AU, loaded from the build folder in a test host (dlopen +
AudioComponentRegister, nothing installed), shows the six knobs with their names, ranges and choice strings and matches
the engine sample for sample in FL-sized slices with a speed switch (control: the engine at Drive 36 vs the AU at 35
differs by 0.015). Offline renders of the Blitzkrieg guitar take: `renders/rotary/` (not played).
**Nobody has listened to it.** Not installed yet: built with `NOINSTALL=1` while FL was running.

## Tape Echo — `src/tapeecho.hpp` (namespace `tapeecho`), FL name **Frost: Tape Echo**
The Maestro Echoplex EP-3 from its schematic (`schematics/echoplex-ep3-12961-28591.png`, Maestro service manual,
serials 12961–28591; sources and quoted manual lines in `schematics/echoplex-ep3-SOURCE.txt`), with the Roland RE-201
Space Echo's echo-only head modes as a Machine choice (head times from UA's RE-201 manual; no RE-201 schematic used).
Bundle `FrostTapeEcho.component`, AU `aufx TpEc FrML`, MonoIn (both real machines have one output).
Knobs (index order is saved in projects — append only): 0 Time % (EP-3: the record head's slider, 80–800 ms;
RE-201: Repeat Rate = tape speed, head 1 69–177 ms), 1 Repeats % (ECHO SUSTAIN / Intensity; runaway from ~80 %),
2 Mix % (EP-3: the ECHO VOL pot that shunts dry or echo to ground; RE-201: echo added over the dry), 3 Wow/Flutter %
(50 = the manual's 0.3 % limit, 100 = 0.9 %), 4 Tape age %, 5 Machine (Echoplex EP-3, RE-201 mode 1/2/3/4,
RE-201 heads 1+2+3 = mode 11 without its spring).

```
clang++ -std=c++17 -O2 -I src tools/tapeechotest.cpp -o tapeechotest && ./tapeechotest
NOINSTALL=1 au/build-tapeecho.sh                           # au/build-tapeecho.sh installs only when FL is closed
```

From the drawing: the TIS58 input stage (22 V Zener rail, 22K drain, 3.3K source; square-law JFET solved in
closed form, no circuit solver in the plugin, per his 2026-11-22 ruling) biases at 14.67 V drain (drawing 14.4 V ±20 %) with 15.0 dB gain (manual 16.5 dB =
22K/3.3K) and inverts; the ECHO VOL network into a 1M amp gives the EP-3 "preamp" its real, mild +1.9 dB with Mix at 0;
record pre-emphasis .002u/47K (1.69 kHz) ahead of the tape; the .0015u + 470K echo feedback (178–226 Hz high-pass)
that thins the bass of every repeat. DESIGN values, not measurements (none published): tape bandwidth 6.0 kHz new →
2.2 kHz at Tape age 100 (RE-201 8 kHz, scaled with speed), head bump +1.5 dB at 90 Hz, the saturation curve and level,
single echo = dry at Mix 50, loop gain 1.25 at Repeats 100, wow 0.6 Hz / flutter 6.2 Hz. Not modelled: SOS head,
footswitch, hiss, bias oscillator, RE-201 preamp/EQ and spring reverb (modes 5–12 wait for the Spring Reverb pedal).

`tapeechotest` (2026-11-22: 27 passed, 0 failed). Delay: EP-3 Time 0/50/100 % → 80.04 / 440.04 / 800.04 ms; RE-201
mode 1 → 69.0 / 177.1 ms; mode 4 → 131.1 + 189.8 ms and 336.4 + 486.8 ms (UA: 337 / 489). Each repeat, treble/mid
2.2 → −0.6 → −2.8 → −4.6 dB and bass/mid −9.3 → −20.2 dB; Tape age 100 −6.6 dB vs 2.2 on the first echo. Repeats 100:
bounded (1.18 V then 1.23 V peak) and still oscillating at 30 s (0.60 V rms); Repeats 70 dies (5e-9 V); runaway starts
between 75 and 80 %. Wow/Flutter 50 → 0.304 % peak (0.163 % rms), rates 0.60 / 6.20 Hz; 100 → 0.909 %. 0.14 % of one
core at 48 kHz in 2–208 sample slices with Time moving every slice. Controls that must read wrong and do: a plain
digital delay fails the "loses highs" test (6.3 dB every repeat); the tape made linear runs past the bound (2e12 V);
Wow 0 reads 0.0000 %; the peak finder reads a known 123.00 ms. The AU, loaded from the build folder (au_lifecycle,
ASan build, nothing installed), shows the six knobs and passes open/render/state/reset/close: "lifecycle ok".
**Nobody has listened to it.** Not installed yet: built with `NOINSTALL=1` while FL was running.

## Fuzz Face — `src/fuzzface.hpp` (namespace `fuzzface`), FL name **Frost: Fuzz Face circuit**

The Dallas Arbiter Fuzz Face: Hendrix's main fuzz, also on Stevie Ray Vaughan's floor. A Frost suite pedal
(`FrostSuite/kit/pedal.hpp` shape): its own plugin `FrostFuzzFace.component` (aufx / `FzFc` / FrML) and the same
`fuzzface::Engine` in any chain that `#include`s it. **A light engine** (his rule, SUITE.md "Circuits are guides"):
no circuit is solved per sample. The schematic (`schematics/fuzzface-*.gif`, sources in
`schematics/fuzzface-SOURCE.txt`: 2.2 µF in, Q1 with 33k, Q2 direct-coupled, 100k feedback, Fuzz 1k B + 20 µF,
8.2k + 470 / 330, 0.01 µF, Volume 500k A, into 1 MΩ) is the guide: on a knob change the engine works out, from those
parts, the DC bias (Ebers-Moll + germanium leakage, four node equations), the small-signal gains and input impedance
around it, and the 20 µF's time constant. With the input driven, that cap is the only reactive part between Q1's base
and the output, so each gain is exactly first order; the audio path is a handful of biquads, Q1's saturation /
cut-off knees, Q2's junction as a looked-up curve (Ebers-Moll through its base resistance) and its saturation knee,
2x oversampled around the clipping only.

**The guitar is part of it**, because the pedal's input is only ~0.4-6 kΩ: the input sample is the pickup's voltage,
through `src/guitar.hpp` (one owner: a Strat-style single coil 2.5 H / 6 kΩ / 100 pF, 250k A tone with 47 nF, 250k A
volume, 330 pF of cable — typical figures, not one measured pickup), as a closed-form filter loaded by this pedal's own
frequency-dependent input impedance. Rolling **Guitar volume** back cleans it up because of that loading.

The part-by-part circuit is kept as the OFFLINE reference: `tools/fuzzfaceref.hpp` (the house solver, `mna::Ind` for
the coil) — test tools only, never in a plugin.

| knob | what it is |
|---|---|
| Fuzz | the 1k B pot; clockwise moves the wiper and the 20 µF toward Q2's emitter |
| Volume | 500k A (default 85) |
| Transistors | Germanium (NKT275 / AC128, PNP, gains 70 / 110, leakage) or Silicon (BC108C / BC183L, NPN, gain 500) |
| Guitar volume, Guitar tone | `guitar.hpp`'s knobs (the same names in every Frost chain) |
| Bias | the reissue trimmer as Q1's collector resistor, 11k..99k, 50% = the stock 33k |
| Temperature C | 0..45; germanium leakage doubles every 10 °C, so its bias drifts |

Test: `clang++ -std=c++17 -O3 -arch arm64 -I src tools/fuzzfacetest.cpp -o fuzzfacetest && ./fuzzfacetest test`
(0 failed, 2026-11-22; five controls fail as they should). Measured:

- DC, engine vs circuit: 0.00 %. Germanium Q1 collector 0.499 V (Keen "about half a volt"; Is fitted to it), Q2
  collector 5.69 V predicted (Analog Man "about 5 volts"). Silicon 1.27 / 3.51 V. Heat 25→40 °C: Ge +2.17 V, Si +0.27 V.
- Small signal through the loaded guitar, engine vs hand nodal analysis: within 0.08 dB at 100 Hz / 1 kHz / 5 kHz,
  Fuzz 100 and 0, both kinds (Ge Fuzz 100 at 1 kHz: 41.0 dB). Input impedance at 1 kHz: Ge 5.9 k / 397 Ω, Si 4.4 k /
  368 Ω (Fuzz 100 / 0).
- Guitar closed form vs the circuit solver: 0.002 dB; its digital filter at 88.2 kHz: within 0.36 dB to 8 kHz.
- Rolling the guitar back (30 mV of emf at 196 Hz, Fuzz 100), circuit → engine THD: Ge 45.0→43.0 % at 100, 3.2→4.0 %
  at 60; Si 50.9→42.9 % at 100, 2.3→4.3 % at 60; output levels within 0.8 dB. Hard pick at guitar 60: still fuzz.
- Plucked notes, worst third-octave band, engine vs circuit: Ge ≤ 3.2 dB, Si ≤ 5.5 dB (Si's lows with the guitar
  rolled back and a hard pick are where it is furthest).
- Speed: 0.20 % of one core at 44.1 kHz, 0.23 % at 48 kHz (FL's 208 buffers sliced 2..208; the suite's shared
  `audio::StreamOversampler`); a knob automated on every 64-sample call: 1.5 % (a knob move redesigns at most once per
  256 samples). Latency 32 samples at 44.1 kHz.

Not modelled: junction capacitances, the battery's resistance, the 100k's feedback while the stages clip (why
silicon's clean-ish settings carry ~4 % THD where the circuit has 1-2 %).

Renders: `renders/fuzzface/*.wav` — files only, **nobody has listened to them**. Build: `au/build-fuzzface.sh`
(`NOINSTALL=1` builds only; it refuses to install while FL runs).

## Spring Reverb — `src/springreverb.hpp` (namespace `springreverb`), FL name **Frost: Spring Reverb**

The Fender long spring tank (Accutronics / Hammond Type 4, **4AB3C1B**: the tank in the Deluxe Reverb, Super Reverb
and Vibroverb) with the reverb driver and recovery around it. Mark Speer of Khruangbin keeps it on all the time;
Stevie Ray Vaughan's and Hendrix's Fender amps all have it. A Frost suite pedal (`FrostSuite/kit/pedal.hpp` shape):
its own plugin `FrostSpringReverb.component` (aufx / `SpRv` / FrML), and the same `springreverb::Engine` inside the
blackface amp (`FrostAmps/src/blackface.hpp` calls `processWet()`, see LEVELS at the top of the header). MonoIn:
both springs share one input and one output coil, so the tank is mono.

**Knobs** (only ever append): **Dwell** 0-10 (drive into the tank; Amp voice: the amp's VOLUME, which sits before the
send), **Mix** 0-10 (Amp: the REVERB knob, 100K-L; 6G15: the MIXER, 250K-L), **Tone** 0-10 (6G15 only: its 50K-L
treble cut on the wet), **Voice** = *Amp tank (AB763)* / *6G15 unit*.

| what | number | source |
|---|---|---|
| spring delays | 33 ms and 41 ms | Accutronics Type 4 spec (Amplified Parts reprint; Soundtronics datasheet 7212-910) |
| decay, code 3 | 2.75 .. 4.0 s (model: 3.3 s) | 4AB3C1B listings (Tube Depot, CE Distribution) |
| input coil A | 8 Ω, 0.81 Ω DC, 1.27 mH, 28 mA RMS rated | Elliott Sound Products, *Care and Feeding of Spring Reverb Tanks*, Table 1 |
| output coil B | 2250 Ω, 200 Ω DC, 270 mH, ~6.5 mV RMS | ESP Table 3 |
| chirp structure | C_lf (delay peaks at fC) + C_hf (peaks at DC), stretched all-pass cascades, eq. 4, M = 100 / 200 | Välimäki, Parker, Abel 2010 (JAES); Parker 2011 (EURASIP 646134) |
| AB763 driver / recovery / mix parts | 500 pF + 1 M, 12AT7 pair, 2.2 k / 25 µF, 22.8 k : 8; 7025, 220 k, 100 k, 820, .003, 100K-L, 470 k, 220 k, 3.3 M ‖ 10 pF | Fender AB763 schematic, `schematics/ab763-super-reverb-fender.png` |
| 6G15 parts | 12AT7 ×2, 250K-L Dwell, .002 + 220 k, 6K6GT 1 k / 25 µF, 7.5 k : 8, 7025, 50K-L Tone + .01, 250 pF, 250K-L Mixer | Fender 6G15 schematic, `schematics/6g15-fender-reverb.png` |
| tubes | 12AT7, 12AX7/7025 | Koren 1996 constants; 6K6GT a Child-law fit to RCA's 32 mA / 2.3 mA/V point |

**Modelled** (picked, stated in the header, and the test holds the engine to the pick): fC 4400 Hz, all-pass
coefficients ±0.6, C_hf at −12 dB, a 5 kHz loss per round trip, the datasheet delay read as the low-frequency
traversal time, a spring as a waveguide (echo n after 2n+1 traversals, half the published chain per traversal).
Not modelled: spring modulation, mechanical pre-echo, coil/transformer saturation (the tube clips first), the
"crash" when the tank is kicked. Wet path runs at fs/2 (fs/4 at 88.2/96 k); zero latency.

**Test**: `clang++ -std=c++17 -O3 -arch arm64 -I src tools/springtest.cpp -o springtest && ./springtest test`
(green 2026-11-22, every check with a control that fails): the chirp's group delay against eq. 4 at 300..3000 Hz and
its slope (control: a spring with no dispersion), the longest delay at fC (control: fC 3600), the echo period per
spring 33.03 / 41.03 ms (control: swapped delay), RT60 2.9..3.5 s at 500 / 1k / 2k Hz at 44.1 and 96 kHz (control:
a 1.5 s tank), idle voltages against Fender's drawings (±20 %, their tolerance), no subnormal floats after 120 s of
silence (control: flush off → ~7000), bit-identical output for random 2..208-sample blocks, 0.4–0.6 % of one core.
Two bench numbers are printed beside the model, not gated: ValveWizard's 28 mA at 250 mV (model 20 mA: Koren's
12AT7 has an effective µ of ~43 there) and Robinette's 115 mV of reverb at V4B (model 325 mV at REVERB 10, i.e. his
reading matches the knob at ~3.5; his knob position is not stated). `./springtest render in.wav out.wav dwell=5
mix=3 tone=6 voice=0` writes a file; nothing is played. **Nobody has listened to it.**

**Build**: `au/build-springreverb.sh` (`NOINSTALL=1` while FL is open). Built 2026-11-22, not yet installed (FL was
open); smoke-tested by registering the built bundle in-process and rendering through the AU API.

## BOSS CE-2 Chorus — `src/ce2.hpp` (namespace `ce2`), FL name **Frost: CE-2 Chorus circuit**

On Mark Speer's (Khruangbin) board. A Frost suite pedal (`FrostSuite/kit/pedal.hpp` shape): its own plugin
`FrostCE2.component` (aufx / `CE2c` / FrML) and the same `ce2::Engine` in any chain that `#include`s it. Its numbers
come from the ElectroSmash schematic and analysis (`schematics/ce2-electrosmash*.png`, from the archived
electrosmash.com/boss-ce-2-analysis; the live site did not resolve on 2026-11-22).

**Light engine, graded against the circuit** (SUITE.md "Circuits are guides"): `src/ce2.hpp` solves no circuit while
it plays. The same pedal part by part on the solver is `tools/ce2ref.hpp` (test only); both share one header's part
values and one bucket-brigade core, so they cannot drift apart on a part.

**Mono in, mono out, because the circuit is.** One OUTPUT jack: the wet line (R22 47k) and the dry line (R21 47k)
sum 50/50 into IC1b, which de-emphasises and drives it. No effect-level knob, so none here.

**The BBD is an MN3007 (1024 stages) clocked by an MN3101**, not an MN3207: the schematic and ES's parts list both
say MN3007 + MN3101. Delay = 512 / clock (the MN3101 halves its oscillator).

| stage | light engine (`src/ce2.hpp`) | reference (`tools/ce2ref.hpp`) |
|---|---|---|
| A. input buffer Q1 2SC732TM + pre-emphasis IC1a uPC4558 | one high-pass, one biquad, one low-pass from the parts' transfer function; IC1a's output range | MNA at the host rate |
| B/D. anti-aliasing (Q2) and reconstruction (Q3) Sallen-Keys | exact 4-state linear systems from the parts (hybrid-pi follower), at 4x, the BBD's steps at their exact edge times | the same code |
| C. MN3007 | a FIFO of 512 clock periods; S/N 80 dB and THD 0.5 % at 0.78 Vrms from the datasheet figures ES quotes; no compander (the CE-2 has none) | the same code |
| C. MN3101 clock: D1, R38 150k, C22 47p, Q5, D2 | `kClock`: 31 numbers, clock against Q4's emitter | simulated part by part at 5 ns steps (`ce2test table` writes `kClock`) |
| F. LFO: TL022 Schmitt + integrator, Rate and Depth pots, R35/C21, Q4 | closed form: a triangle between the Schmitt thresholds at the Rate pot's slope; Q4 solved for its base current | MNA at host/8 |
| E. mix R21/R22, de-emphasis IC1b, R25/C17 into 1 MΩ | one high-pass, one biquad, one high-pass; IC1b's output range | MNA at the host rate |
| picked, not read off a sheet | TL022 swing 1 V inside each rail, device models (2SC732 β 300, 2SC945 β 200, 1S1588), MN3101 threshold 4.5 V, linear pots; the light engine leaves out the 4558's 3 MHz gain-bandwidth (0.3 dB at 15 kHz) | — |

Knobs (index order is saved in projects — append only): 0 Rate %, 1 Depth %. Latency 32 samples (the 4x polyphase
up/down sampling around the BBD; the dry line is delayed to match).

```
clang++ -std=c++17 -O3 -arch arm64 -I src tools/ce2test.cpp -o ce2test && ./ce2test test
./ce2test render in.wav out.wav [rate=50 depth=50 inpeak=]     # files only, nothing played
./ce2test table                                                 # kClock, from the part-by-part clock
NOINSTALL=1 au/build-ce2.sh                                     # au/build-ce2.sh installs only when FL is closed
```

`ce2test test` (2026-11-22: GREEN, 0 FAIL, 7 of 7 controls red). Sources: [ES] ElectroSmash's analysis;
[F3D] DIYstompboxes topic 89044 reply #6 (a CE-2 clock measured: "DEPTH=0 ~110KHz / DEPTH middle from 100KHz to
128KHz"); [U2] another unit measured in DIYstompboxes topic 120428 (printed, not checked: it disagrees with [F3D]).
- The circuit: pre-emphasis vs a hand model within 0.01 %, [ES] shelf 0 dB low / x5.7 high; both filters vs a separate
  hybrid-pi nodal solve 30 Hz–110 kHz 0.00 %, [ES] bare Sallen-Key poles 6.6 / 6.9 kHz within 1 % (in circuit 7.19 kHz
  and a pair at 7.00 kHz), high-passes 44.6 Hz / 14.5 Hz ([ES] 48.2 / 14.6, which leave out the follower's input);
  LFO 3.58 Hz at full Rate ([ES] formula 3.56), 0.319 Hz at none, triangle 2.42 V; clock at Depth 0 109.5 kHz = 4.67 ms
  ([F3D] ~110 kHz), half Depth 100.0–121.1 kHz ([F3D] 100–128), full Depth 92.8–139.5 kHz ([U2]'s unit swept wider:
  113–233 kHz). Control: R38 150k → 100k goes red.
- Both engines: dry path flat to the hand model within 0.04 %; wet delay = 512 clock periods + filters within
  0.02 µs at 150 / 600 / 2000 Hz, wet/dry within 0.06 %; clock image at fcp − 1 kHz −115 dB, matching sampling + hold
  + reconstruction by hand within 0.13 %; hiss 12.5 µV = −98.1 dBV at the output, within 1 % of the hand integral (the
  de-emphasis takes 10.1 dB off); BBD 2nd harmonic 0.322 % through the output filters (hand 0.323 %). Controls on
  each: 800 stages, reconstruction left out.
- Light vs circuit: `kClock` = the clock simulated now (control: R38 100k goes red); LFO 3.561 Hz / 0.321 Hz (circuit
  3.581 / 0.319); clock sweep within 1.03 % at Depth 0 / 50 / 100 (light: 109.6 kHz; 99.7–121.9; 92.3–140.9 kHz;
  [F3D] passes on it too); output on plucked chords, clock held alike, −63.7 dB RMS difference at 0.3 V peak and
  −48.5 dB at 2 V (IC1a clipping). Control: a light engine with 800 stages goes red.
- **0.79 % of one core** at 48 kHz in FL-style 2–208-sample slices (the circuit version was 6.3 %); slices are
  bit-identical to 208 at a time; knobs moved every buffer stay finite.
- The AU, loaded from the build folder by `tools/au_lifecycle.cpp` (AddressSanitizer build of host and bundle):
  lifecycle ok, params Rate/Depth 0–100 default 50; the wrong factory name is refused.
- Renders (files only): `renders/ce2/` (plucks in; Rate/Depth 50/50, 100/100, 15/80). **Nobody has listened to
  it.** Not installed yet: built with `NOINSTALL=1` while FL was running.

## Tube Screamer (TS808, TS9, TS10) — `src/tubescreamer.hpp` (namespace `tubescreamer`), FL name **Frost: Tube Screamer circuit**

The Ibanez Tube Screamer for Stevie Ray Vaughan, with a **Model** switch: TS808 (built 2026-11-18), TS9 and TS10
(added 2026-11-22). A Frost suite pedal (`FrostSuite/kit/pedal.hpp` shape): `FrostTubeScreamer.component` (aufx /
`TS80` / FrML, factory `tubescreamer_PedalAUFactory`, `au/TubeScreamerAU.cpp` is one line) and the same
`tubescreamer::Engine` in any chain that `#include`s it.

**Light engine, circuit as the guide** (SUITE.md, his ruling 2026-11-22): the plugin solves no circuit. Every stage
is worked out from the schematic's parts (one table, `part::` in the header) into cheap DSP: the input buffer and
both coupling caps as one exact 2nd-order filter, the clipping amp's 1N914 pair in closed form (Wright omega,
D'Angelo et al. DAFx-19) at 2x, the tone stage as one biquad from its nodal equation, the level pot, Q2 and each
model's output network. The 4.5 V reference is not stiff (10k/10k with 47 µF), and the stages' currents ripple it in
the bass; the engine runs that node too, which is what makes it agree with the circuit below 100 Hz. The full
circuit, every part on the solver, is `src/tubescreamer_circuit.hpp`: offline only, it grades the engine. Device
numbers (1N914, 2N4401, JRC4558D, VT) come from the suite's one parts list, `src/parts.hpp`, in both.

| model | what changes (sources: `schematics/ts9-ts10-SOURCES.txt`) |
|---|---|
| TS808 | output: R15 100 Ω series, R13 10k to ground (GGG ITS8 schematic) |
| TS9 | output: R15 470 Ω, R13 100k (GGG ITS8 mods p.5; Keen: the only differences from the 808 are the op-amp and these two resistors) |
| TS10 | output 470 / 100k; R4 220 Ω in series with IC1a's + input; the input buffer biased from its own 8.2k / 22k divider (10 µF) through 510k, base 4.54 V vs 3.17 V; the tone stage's 10k to +9 V, so IC1b sits at 4.90 V; Level coupling 1 µF (808/9: 0.1 µF). Read off Nuvoli's 1997 trace (schems.com); its 510k from Q2's base to ground is a known drawing error on the bypass side and is left out |

Not simulated: the op-amp brand differences (JRC4558D modelled for all three), the TS10's extra bypass follower
and the footswitching.

Knobs (index order is saved in projects — append only): 0 Drive %, 1 Tone %, 2 Level %, 3 Input volts at 0 dBFS
(0.25–10, default 2), 4 **Model** (TS808 / TS9 / TS10, default TS808: a project saved before 2026-11-22 opens as the
808 it was).

```
clang++ -std=c++17 -O3 -I src tools/tstest.cpp -o tssim && ./tssim test
./tssim render in.wav out.wav [drive tone level 0..1] [inVoltsAt0dBFS] [model 0/1/2]           # files only
NOINSTALL=1 au/build-ts.sh                     # au/build-ts.sh installs only when FL is closed
clang++ -std=c++17 -framework AudioToolbox -framework CoreFoundation tools/tsparams.cpp -o tsparams   # param readback, old vs new bundle
```

`tssim test` (2026-11-22: GREEN, 0 FAIL, 17 controls rejected as they must be; the same numbers to every printed
digit before and after the switch to `parts.hpp`):
- Circuit vs hand math from the schematics, all three models: DC bias, clipping-amp gain at 100 / 720 / 3000 Hz and
  drive 0 / 50 / 100 (within 0.09 %), tone stage (within 0.25 %), output stage at 2 Hz and 1 kHz (808: 0.775 at 2 Hz,
  TS9/TS10: 0.991, each with a control against the other's resistors), the TS10's R4 divider (0.978), its pin-3
  coupling at 20 Hz, its Level coupling at 10 Hz (0.998 vs 0.816 on the 808), its own bias and IC1b's 4.90 V.
- Light engine vs circuit, small signal, ten tones 50 Hz–8 kHz, six knob settings x three models: worst 0.22 dB
  (at 8 kHz). TS9 vs TS808 at 1 kHz: circuit +0.127 dB, engine +0.127 dB; TS10 −0.003 / −0.007 dB.
- Clipping, 196 Hz at 0.1 and 0.5 V: harmonics 1–9 within 0.15 dB, THD 17.5 % (circuit) vs 17.3–17.4 % (engine) at
  drive 100; control: the engine at drive 70 against the circuit at 100 is rejected (1.21 dB).
- A plucked E2 + A2, third-octave bands 63 Hz–8 kHz: within 0.51 dB (808 drive 100), 0.04–0.24 dB elsewhere.
- As FL runs it: 2–208-sample slices bit-identical to 4096-sample calls; **0.70 % of one core at 48 kHz** by CPU
  cycles (budget 1 %; one M4 Pro performance core at 4.5 GHz; the circuit engine it replaces cost 15.9 % in FL).
  Wall clock on this shared Mac reads 0.8–1.5 % for the same code depending on the neighbours' load, so the check
  counts cycles, with a control that the counter counts; 64 samples latency; Model switched while playing: no jump,
  and from 0.5 s later it matches the TS10 alone by 107 dB above 20 Hz.
- The AU, loaded from the build folder: `tsparams` reads the old bundle's 4 parameters and the new one's 5 — the first
  4 identical, Model appended — and an old project's state (73 / 21 / 64 / 3.5) restores with Model = TS808;
  `au_lifecycle` ok on the release bundle and on an AddressSanitizer build.
- Renders (files only): `renders/tubescreamer/` (his Blitzkrieg take; drive 50, tone 50, level 75, each model).
  **Nobody has listened to it.** Not installed yet: built with `NOINSTALL=1` while FL was running.

## Wah — `src/wah.hpp` (namespace `wah`), FL name **Frost: Wah circuit**

The two-transistor inductor wah in two models behind one **Model** knob: **Vox V846 (1967)** (Hendrix, Stevie Ray
Vaughan) and **Cry Baby GCB-95** (Mark Speer of Khruangbin). A Frost suite pedal (`FrostSuite/kit/pedal.hpp`
shape): its own plugin `FrostWah.component` (aufx / `FWah` / FrML) and the same `wah::Engine` in any chain that
`#include`s it.

**Light engine** (SUITE.md, "Circuits are guides, not the engine"): nothing is solved per sample. The whole circuit,
part by part, is `src/wah_circuit.hpp`, run only by the test. Its small-signal response has one moving pole pair
(the tank resonance, C2 multiplied by Q2's feedback, Miller-style, by 1 + A·wiper); every other pole and zero is
fixed by part values (234 Hz = R1 68k with C1 10n; ~8 Hz = C5 into the pot). So the plugin runs one fixed biquad
and one resonant state-variable filter (TPT, safe to sweep), fed from a 17-row table over the wiper that
`wahtest fit` makes from the circuit. Hot signals go through a peak-follower gain (the circuit's loop compressing
at the heel) and a lopsided tanh clip after a v² term (Q1 at the toe), both fitted to the circuit's sines from
0.02 to 1.5 V.

**The guitar is in front**, as the shared `src/guitar.hpp` (the Fuzz Face session's; never a second guitar here):
the input is the pickup's voltage, through the Strat coil, its pots and the cable, loaded by what the circuit says
each wah's input is. The V846 is R1 68k in series with C1 10 nF at every rocker position, which damps the pickup's
~5 kHz peak: the darker top of an unbuffered vintage wah. The GCB-95's MPSA13 buffer is 10 nF into ~930k ‖ 22 pF,
which the guitar barely notices (Dunlop's spec says 800k).

| what | source |
|---|---|
| V846 parts, R4 470, R8 82k; Q1 collector 3.0–5.0 V on real pedals | R.G. Keen, *The Technology of Wah Pedals* (geofex) |
| part list of the circuit (R1 68k … L1 500 mH) | Electrosmash, *Vox V847 Wah Analysis* (`schematics/wah-vox-v847-electrosmash.png`) |
| GCB-95 MPSA13 buffer, R4 390, R8 82k | Electrosmash, *Cry Baby GCB-95 Circuit Analysis* (`schematics/wah-gcb95-electrosmash.jpg`) |
| V846 toe 2.22 kHz (510 mH, 10 nF); heel Q ~10, toe Q ~2.5; Film Can 15 Ω; BC109B hFE ~240; ICAR 100k lin; Hot Potz extreme S; red Fasel 650 mH | "Helmholtz", MEF thread *A Vox-Wah project* (2021), measured on two 1967–70 V846s |
| GCB-95 heel 350–450 Hz, toe 1.5–2.5 kHz, gain +19.5 / +19.0 dB | Dunlop GCB95 manual, specifications |
| red Fasel 17.5 Ω | Tubetown (Dunlop red Fasel 563 mH / 17.5 Ω) |
| C3's loss 45 Ω (tan δ 0.16 at 120 Hz) | Nichicon UVR datasheet |
| **ours**: the Hot Potz S curve's exact shape; the hot-signal stage's form (fitted to the circuit, not to a pedal) | — |
| not modelled: footswitch, supply zener, inductor core saturation | — |

Knobs (index order is saved in projects — append only): 0 Pedal % (0 heel .. 100 toe), 1 Model (Vox V846 (1967) |
Cry Baby GCB-95), 2 Auto % (how far your picking pushes the pedal toward the toe), 3 Auto speed % (0 slow swell ..
100 fast quack: attack 30→2 ms, release 1.2 s→60 ms), 4 Guitar volume %, 5 Guitar tone % (both `guitar::kParams`,
the same knobs every Frost pedal with a guitar in front shows).

```
clang++ -std=c++17 -O3 -arch arm64 -I src tools/wahtest.cpp -o wahtest && ./wahtest test
./wahtest fit                  # re-fit the engine's table from the circuit (prints it; paste over @@TABLE@@ in src/wah.hpp)
./wahtest sweep <model> <pos>  # circuit vs engine response at one rocker position (the wah alone)
./wahtest render in.wav out.wav [model=0 pedal=50 auto=0 speed=50]   # files only
NOINSTALL=1 au/build-wah.sh    # au/build-wah.sh installs only when FL is closed
```

`wahtest test` (2026-11-22: GREEN, 0 failed, 40 s, re-run after the transistors moved into `src/parts.hpp`; the circuit's, the engine's and the guitar-load controls all go
red as they must). The wah checks drive it from a signal generator, as the published measurements were taken:
- The circuit against the published numbers: V846 heel 435.7 Hz Q 9.85, toe 2211 Hz Q 2.50 (Helmholtz: 433–440 Hz,
  2.22 kHz, Q ~10 / ~2.5); GCB-95 heel 356.4 Hz +18.2 dB Q 10.8, toe 1955 Hz +18.8 dB Q 2.36 (Dunlop: 350–450 Hz,
  1.5–2.5 kHz, +19.5 / +19.0 dB). The middle is graded against Keen's mechanism (C2 × (1 + A·w)), since nobody
  publishes the middle at a known wiper. DC: Q1 collector 4.90 V (V846) / 4.57 V (GCB-95), inside Keen's 3–5 V.
- Circuit control: C2 15 nF, R7 100k and a 350 mH inductor each turn published checks red (2, 1 and 3 of them).
- The engine at 48 kHz against the circuit: peaks within 0.6 % in frequency, 4 % in Q, 0.3 dB in gain; whole curve
  50 Hz–8 kHz within 0.46 dB at six rocker positions, on and between table rows. The engine passes the published
  checks directly too. Engine control: the table with every f0 × 0.91 (as if C2 were 12 nF) turns 9 checks red,
  every Q × 1.25 turns 11 red.
- Hot signals at the peak, 0.1 / 0.4 / 1.0 V in: fundamental within 1.1 dB of the circuit, h2 + h3 within 0.59–1.5×
  of it (a static stage after the filter, where the circuit compresses inside its loop: the heel's h2 at 1 V is
  3.2 % against the circuit's 5.7 %, the toe's 17.6 % against 28 %).
- The guitar in front: the load handed to guitar.hpp matches the circuit's input impedance within 0.88 dB (V846) /
  0.11 dB (GCB-95), 40 Hz–8 kHz, at three rocker positions. Guitar + wah against the circuit with the guitar's parts
  wired in front, guitar 100/100, 50/100 and 100/0, heel / middle / toe: within 1 dB (tightest: V846 toe at guitar
  100, 0.99 dB at 2.5 kHz, where the circuit's input rises to ~85k at its resonance). Control: the guitar into
  1 MΩ instead of the V846's 68k + 10 nF misses by 7.4 dB at 5 kHz. guitar.hpp's OWN digital error at 48 kHz is taken
  out of that comparison and printed: up to −1.7 dB at 8 kHz (tone 0) against its exact analog response, −0.4 dB
  at 96 kHz — its bilinear warp, the owner's to fix, not this pedal's.
- AUTO: from the heel at 100 %, a pick takes the rocker to 0.90 (fast) / 0.78 (slow); fast speed falls back to 0.40
  as the note fades; with AUTO on, the attack's spectral centroid is 1.99× the tail's (1.05× with it off).
- Plugin path: **0.098 % of one core at 48 kHz** (guitar included) in FL's 2–208-sample slices (SUITE.md budget: 1 %); random slices
  equal fixed 208 blocks exactly; latency 0; 44.1 vs 96 kHz within 0.12 dB in every third-octave band to 12.8 kHz
  (control: a 3 % rocker move reads 3.7 dB); a model switch mid-note fades over 20 ms (biggest step 0.48× the
  playing's own). The AU, loaded from the build folder in a scratch host: 6 parameters with their names and the
  Model choices, latency 0, 600 blocks of 2–1024 frames finite.
- **Nobody has listened to it.** Not installed yet: built with `NOINSTALL=1` while FL was running.

## Uni-Vibe — `src/univibe.hpp` (namespace `univibe`), FL name **Frost: Uni-Vibe circuit**

The Shin-ei Uni-Vibe (Hendrix's "Machine Gun" and "Message to Love"; SRV used one). Knobs: **Speed** (the foot
pedal, heel 0 % to toe 100 %), **Intensity**, **Volume**, **Chorus/Vibrato**. Subtype `UVib`, bundle
`FrostUniVibe.component`.

- **Light engine** (SUITE.md "Circuits are guides"): no circuit solve while it plays. Each phase stage is a cubic IIR
  whose coefficients come from its parts and its LDR now (Cp, the 1 µF + LDR + 4.7K leg, the splitter's
  collector/emitter ratio, the bootstrapped 100K bias); the followers' Vbe from their bias and load; Q3's dry-leg
  current solved inside the sample; the mixer's coupling caps as two biquads. The sweep runs at 8 kHz: one cycle of
  lamp current baked from the circuit's LFO + driver (`univibetest bake`, 9 Speeds × 5 Intensities), a tungsten
  filament with a temperature (heats fast, cools slow), Wien light, four CdS LDRs with fast-on / slow-off, fitted to
  DAFx-19 Table 1.
- **Circuit reference** `src/univibe_circuit.hpp`: every part of the NeoVibe/Unicord schematic on `mna.hpp`, offline only.
- Sources: `schematics/univibe-SOURCES.txt` (Keen's "Technology of the Univibe" and NeoVibe, DAFx-19 Darabundit et al.).

```
clang++ -std=c++17 -O3 -arch arm64 -I src tools/univibetest.cpp -o univibetest && ./univibetest test
./univibetest bake        # re-bake the lamp-drive table from the circuit (paste over kDrive in src/univibe.hpp)
./univibetest calibrate   # re-fit the four LDRs to DAFx-19 Table 1 (prints the kLdr line)
./univibetest render in.wav out.wav [speed=40 intensity=70 volume=80 vibrato=0]   # files only
NOINSTALL=1 au/build-univibe.sh    # installs only when FL is closed
```

`univibetest test` (2026-11-22: GREEN, 54 checks, each group with a control that goes red):
- The circuit against the sources: stage-1 DC 4.8 / 3.4 / 11.6 V at 15 V (Keen), the LFO bias 11.7 V (NeoVibe label).
- Notches against the stage values (ideal-splitter theory): 1.6–5.9 % at 100K / Table-1 / 20K LDRs, 10.5 % at the
  4.6 kHz notch (the real splitters run 1.03–1.14× unbalanced); Phase-90 and Keen's-mod caps never fit.
- Speed: heel 0.85 Hz, toe 4.17 Hz (Intensity 100 %). Stock-value breadboard 0.76 / 5 Hz; DAFx's 0.99 Hz setting is
  reachable. **KNOWN GAP:** DAFx's original reached 7.6 Hz; the schematic values reach 4.17 Hz, not tuned.
- Lamp: light lags the lamp current 24 / 43 / 56° at 0.85 / 1.73 / 4.17 Hz (control, lag off: 0.08°). The sweep's
  rise/fall: 0.45 with both, 0.65 lamp only, 0.39 LDR only, 1.00 with neither and a symmetric drive (control);
  Intensity 50 %: 0.75 (DAFx: more intensity, more asymmetry). LDR min/max within 1.5 % of Table 1.
- Light engine vs circuit: all 12 responses (both modes, 3 LDR sets, 2 volumes) within −32 dB of the circuit,
  40 Hz–10 kHz (control, Keen's caps: −6.6 dB); gain within 0.23 dB and THD within its allowance up to 1 V
  (3.3 % vs 4.1 % at 1 V in Vibrato); LFO and every LDR swing within 2.1 %. **KNOWN GAP:** past 0 dBFS the circuit's
  stages saturate and the engine compresses up to 2.5 dB less at 3 V in.
- Chorus notch spread 17.2 dB, Vibrato 2.0 dB; Volume 50 % −20.7 dB, 0 % −94 dB. 44.1 / 96 kHz within 0.015 dB.
- **0.5 % of one core** at 48 kHz in 2–208-sample slices (the circuit as a plugin was 11 %); slices equal blocks.
- reset() is a fresh start (SUITE.md rule 3): lamp cold, LFO at phase 0, LDRs dark; the 3 s warm-up runs in the first
  block after it at the knobs then (0.7 ms, once); played + reset == fresh, max diff 0 (control without reset: 0.56).
- The built AU loaded in a scratch host (registered in-process only): 4 parameters with names and defaults,
  latency 0, 10 s in random 2–1024-frame calls finite and sample-identical to the engine.
- **Nobody has listened to it.** Not installed: built with `NOINSTALL=1` while FL was running.

## Octavia — `src/octavia.hpp` (namespace `octavia`), FL name **Frost: Octavia**

The octave-up fuzz on the Purple Haze solo. A Frost suite pedal (`FrostSuite/kit/pedal.hpp` shape): its own plugin
`FrostOctavia.component` (aufx / `Octv` / FrML) and the same `octavia::Engine` in any chain that `#include`s it.
**A light engine** (SUITE.md "Circuits are guides"): no netlist and no Newton solve per sample. Two real circuits,
one **Voicing** knob (schematics and where each came from: `schematics/octavia-SOURCES.txt`):

- **Tycobrahe** (default): the 1970s US Octavia, said to be traced from a Roger Mayer unit and named as SRV's
  favourite. Fuzz Central's trace with the original part numbers: MPSA18 + 2N6519 feedback pair, a Xicon 42TM022
  transformer as the phase splitter, two 1N34A germanium diodes as the full-wave rectifier.
- **Roger Mayer**: Mayer's own all-silicon redesign after 1970 (Divos's 2007 drawing): 2N3906 + MPSA13 Darlingtons,
  a transistor phase splitter, two 1N4148s, a Q4 follower.
- Not found (searched 2026-11-22): a schematic of Mayer's own 1967-69 transformer units, so there is no third voicing.

In both, the rectifier comes after the fuzz, so the octave is made from an already squared-up note. The engine solves
the feedback pair as two node equations in closed form at 4x (176.4 / 192 kHz). Each transistor's cut-off and
saturation are the rails, and the Tycobrahe's Q2 and the Mayer's Q1 are re-linearised every step about their last
junction voltage. Capacitors and the transformer are one-step states, and the two diodes into their resistor are
exact in closed form (Wright omega). `src/guitar.hpp`'s pickup is inside, loaded by this pedal's own input. The
part-by-part circuits are kept as the OFFLINE reference, `src/octavia_circuit.hpp` (the house solver); test tools
only, never in the plugin. What is not modelled, and every device constant's source, is at the top of `src/octavia.hpp`.

| knob | what it is |
|---|---|
| Boost | Tycobrahe 1k B rheostat in the pair's emitter bypass / Mayer Drive 10k reverse log (default 100) |
| Volume | 500k A / 1M log (default 60) |
| Voicing | Tycobrahe (transformer) / Roger Mayer (transistor) |
| Guitar volume, Guitar tone | `guitar.hpp`'s knobs (the same names in every Frost chain) |

Test: `clang++ -std=c++17 -O3 -arch arm64 -I src -I tools tools/octaviatest.cpp -o octaviatest && ./octaviatest test`.
On 2026-11-22: **95 ok, 4 failed**. The four failures are listed under Speed, Core rate and Guitar volume below.
`./octaviatest render in.wav out.wav [voicing boost volume ref]` renders a file offline (`ref` = the circuit).

- DC: the reference against the walk by hand, within 0.40 % (Tycobrahe) and 0.00 % (Mayer). The engine starts on
  that point: silence in gives 0 out (Tycobrahe) and a 7.5e-8 peak (Mayer).
- Fuzz-stage gain at 1 mV, engine vs circuit, Boost 0 / 50 / 100 at 40 Hz to 5 kHz: within 0.24 dB, both voicings.
- The octave, six notes at 50 mV, Boost 100, as even/odd harmonic energy:
  - Tycobrahe: the engine is within 1.6 dB of the circuit on every note. Above the 12th fret it reads +1.3 dB
    (circuit +2.6), so the octave is the stronger pitch; open strings −3.7 (circuit −4.5). Control: with one diode
    cut, the high notes fall to −18.7 dB.
  - Mayer: within 1.3 dB on every note. Above the 12th fret −3.1 (circuit −3.0), open strings +4.8 (+4.2).
    Control: with one diode cut, the open strings fall to −4.6.
- Notes, engine vs circuit, 24 settings (82 / 196 / 659 Hz, 50 / 300 mV, Boost 30 / 100): level within 1 dB, worst
  third-octave band 2.1 dB (Tycobrahe) and 2.5 dB (Mayer).
- **Core rate (FAIL, one of eight):** 176.4 kHz against 705.6 kHz is within 0.22 dB everywhere except the
  Tycobrahe's low E at 300 mV, which reads −0.54 dB at 100 Hz against a 0.5 dB rule. 2x would not do: an earlier build at 2x
  failed the same check by 1-1.7 dB.
- **Guitar volume (FAIL):** through the guitar model, G4 note, default knobs:

  | | 100 % | 70 % | 40 % |
  |---|---|---|---|
  | Tycobrahe, circuit | −26.9 dB | −27.8 dB | −28.7 dB |
  | Tycobrahe, engine | −27.3 dB | −27.7 dB | −28.1 dB |
  | Mayer, circuit | −22.6 dB | −23.8 dB | −24.7 dB |
  | Mayer, engine | −23.9 dB | −23.9 dB | −25.2 dB |

  The Mayer engine is 1.3 dB short at full guitar volume and flat from 100 to 70 %, so its "rolling back is
  quieter" check fails. Hot input into the Mayer is where the engine is furthest from the circuit. A model of the
  saturated Q2's base holding Q2's collector (C1) was tried and made the bands worse, so it is not in.
- Plugin path: random 2-208-frame slices equal whole blocks, reset equals a fresh power-up, a 1 V low E stays finite,
  and switching voicing mid-note stays under full scale. Latency 32 samples at 44.1 and 48 kHz.
- **Speed (FAIL):** the test's wall-clock check read 1.48 % (Tycobrahe) and 2.29 % (Mayer) of one core at 48 kHz,
  but the machine sat at load 15-49 through every run, so that number measures the neighbours. Per-process cycle
  counts for 20 s at 48 kHz (setup subtracted) give 0.91-1.03 % Tycobrahe and 1.28-1.45 % Mayer at 4.5-4.0 GHz.
  The Mayer is over the suite's 1 % aim.
- The built AU, loaded in a scratch host (registered in-process only): 5 parameters with names, defaults and the
  Voicing names; latency 32; sample-identical to the engine on both voicings.
- **Nobody has listened to it.** Not installed: built with `NOINSTALL=1` while FL was running.

Transistors come from the shared parts list (SUITE.md rule 5): `parts::kBC109B` (appended 2026-11-22, hFE 240 from
Helmholtz's measured V846s) for the V846, `parts::kMPSA18` and `parts::kMPSA13` for the GCB-95, built in
`src/wah_circuit.hpp` with `parts::bjt` from `parts_mna.hpp`. `node ~/RiderProjects/FrostSuite/tools/suite-check.mjs
--only wah` (and `--only Wah`): GREEN, 0 findings.
`tools/wahtest.cpp` takes its lock-in and its dense solve from the suite's `tools/testkit.hpp` (same build command).

## Light rebuilds, 2026-11-22: DS-1, Blue Box + Phase 90, Bass Maker

His pick 2026-11-22, "Rebuild them light" (FrostSuite/SUITE.md, "Circuits are guides, not the engine"): the three
pedals that still solved a circuit (or carried the heavy octaver) in FL now run light DSP, every number taken from
the circuit simulations, which stay here as the OFFLINE reference their tests grade against. Each keeps its name,
AU subtype and parameter order, so his saved FL projects open them unchanged. Nobody has listened to any of them:
every result below is a number from a silent offline render. CPU is the share of one core at 48 kHz in FL's
208-sample buffers sliced 2..208 at random (this Mac was at load 15-35 from other sessions while measuring, so
read the numbers as upper bounds).

### DS-1 -- `src/ds1.hpp` (namespace `ds1`), FL name **Frost: DS-1 circuit** (FrML / DS1c, `FrostDS1.component`)
Suite pedal shape; the stages are listed at the top of `src/ds1.hpp` (booster as one table lookup, IC1A/IC1B with
their swing and slew, the clipper + tone stack + level as one 5-cap network with the diode pair solved in closed
form). The part-by-part circuit it replaced is `src/ds1_circuit.hpp` (`CircuitEngine`, offline only).
`ds1test test <take>`: 0 failed. Reference vs hand math within 0.4 % (clip level 3.7 %); engine vs the circuit at
4x: small signal at every knob corner within 0.36 dB, sines 50 mV..1 V within 0.1 dB RMS (r >= 0.998), his take at
Dist 20/70/100 % RMS -0.08 / +0.00 / +0.09 dB, worst third-octave 0.44 dB, r 0.984-0.998. Control: `-DDS1_PLANT` (VR
held stiff) fails 12 sine grades; the take grades stay inside their looser limits under it (-0.3 dB RMS, 1.7 dB worst band). **CPU 0.92-1.00 % of a core** (0.98-1.00 % with Dist and Tone automated); the
circuit version cost about 17 %. Built `NOINSTALL=1` (FL was open).

### Blue Box + Phase 90 -- `src/bluebox90.hpp` (namespace `bluebox90`), FL name **Frost: Blue Box + Phase 90** (FrML / BBP9, `PedalCircuits.component`)
Octaves -> fuzz -> phase, twelve knobs in the old order. How each part is modelled is the comment at the top of
`src/bluebox90.hpp`; the AU is the suite adapter plus the drawn window (`au/PedalAU.cpp`, `au/params.h` is now a
shim over `bluebox90::kParams`, so the window reads the engine's table). The old circuit path (`src/circuits.hpp`,
`src/octaves.hpp`, `src/mna.hpp`, `src/engine.hpp`, `src/rig.hpp`) is the offline reference.
`bbp90test test <take>`: **0 failed** (60+ checks). Fuzz vs the circuit at 2x: sines 20/100/500 mV x 82/220/660 Hz
x Output 30/70/100 % within 0.31 dB RMS, decaying note within 0.18 dB, his take +0.14 dB (r 0.998). Phase 90 vs the
circuit: LFO rate at Speed 0/40/100 % 0.12728/0.79582/11.532 Hz against 0.12723/0.79551/11.521 (0.04-0.10 %), sines
within 0.03 dB (r 1.0000), noise graded at 2x (RMS +0.00 dB, r 1.0000; 1x printed as context, the reference splits
its steps there), his take r 1.0000; VB's swing on his take within 10 %. Bypass exact, latency 64 (the fuzz's 2x
filters). Controls: `-DBBP_PLANT_JFET` fails 12 checks, `-DBBP_PLANT_VB` fails the VB check.
The octaver (`src/octaver.hpp`) was made lighter without changing its numbers: the 90 bands are laid out one array
per quantity and worked two at a time (NEON), with the old algebra reduced (|zc| = |z2|, the arrow from unit vectors).
The old one is kept as `tools/octaver_ref.hpp`; `bbp90test` grades every voice, POLY and MONO, against it: worst
sample difference 1.6e-7 of the voice's RMS (control, the new one fed 0.1 % hotter: 6e-3, all 8 fail). polytest and
basstest print the same numbers as before, byte for byte.
**CPU at his defaults 6.3 % of a core** (was 10.0 %); octaves alone POLY 4.9 % (was 8.3 %), MONO 3.8 % (was 7.0 %);
**fuzz alone 0.73 %, phase alone 0.77 %.** The window opens and every click test passes (`tools/render_view.mm`);
the AU passes `au_lifecycle` built with AddressSanitizer. Built `NOINSTALL=1` (FL was open).

### Bass Maker -- `src/bassmaker.hpp` (namespace `bassmaker`), FL name **Frost: Bass Maker** (FrML / BsMk, `FrostBassMaker.component`)
Already digital; it rides the lighter octaver above and is now a suite pedal: the sound is `bassmaker::Core` (was
`Engine`), and `bassmaker::Engine` is the suite shape around it with the knob table (`kParams`, nine knobs in the
old order; `au/bass_params.h` is a shim over it for the window) and the footswitch's 10 ms crossfade, which used to
be in the AU. `au/BassAU.cpp` is the suite adapter plus the window.
`basstest engine <take>` (new): the Engine in buffers sliced 2..208 equals Core with the old plugin's crossfade
exactly (0.0); after `reset()` the same take renders bit for bit the same (control without reset: differs by 0.14);
switched off, after the fade the output is the guitar exactly. `basstest line / attack / take / chord / sines`
print the same as before the rebuild, byte for byte (chord: ROOT gives the root an octave down in 22 of 22 windows).
**CPU 3.7-3.8 % of a core** sliced 2..208 (fixed 208 buffers 4.0-4.3 %, was 5.4-5.8 %). The window opens and its
click tests pass (`tools/render_bass_view.mm`); `au_lifecycle` with AddressSanitizer passes. Built `NOINSTALL=1`.

### Installing them
Close FL first (reinstalling under a running FL crashed it once), then `au/build-ds1.sh`, `au/build.sh`,
`au/build-bass.sh`, and `auval -v aufx DS1c FrML`, `auval -v aufx BBP9 FrML`, `auval -v aufx BsMk FrML`.

### The offline references on the shared pieces (2026-11-22)
`src/engine.hpp` (the old Blue Box / Phase 90 streaming path) and `src/ds1_circuit.hpp` (`CircuitEngine`) run
`audio::StreamOversampler` with 64 taps per R instead of their own polyphase loops; `tools/ds1test.cpp` and
`src/main.cpp` take LockIn (and ds1test csolve) from `tools/testkit.hpp`. Every ds1test, pedalsim test, octtest
threads and bbp90test result is unchanged. `pedalsim plugin-path` agrees with the offline render more closely than
before (Blue Box 10.9 -> 41.0 dB signal-to-difference, Phase 90 44.6 -> 58.3 dB). At R = 1 (the Phase 90 at 44.1 kHz)
the shared loop is a plain wire: the old 65-tap filter and its 64-sample delay are gone from that reference path.

### One home for each shared piece (2026-11-22, the suite check's PARTS / COPY / TWIN findings)
- **Device numbers**: `src/ds1_circuit.hpp`, `src/circuits.hpp` and `src/octaves.hpp` build every transistor, diode,
  JFET, op-amp and the Phase 90's zener from `src/parts.hpp` through `src/parts_mna.hpp` (`parts::bjt / diode / jfet /
  opamp / zener`); their local wrappers (`Q2SC2240`, `D1N4148`, `M5223`, `kSwitchOn`, `MPS2222`, `PNP2N4125`, `D1N914`,
  `J2N5952`, `RC4558`, `LM741`) are gone. The zener (`parts::kZener5V1`, breakdown 4.70 V in the model, holds VZ at
  5.146 V) is new in `parts.hpp`, with `parts::zener` in `parts_mna.hpp`. The Blue Box's supply and front end, built
  the same way by `BlueBox()` and `BlueBoxFuzz`, is one function, `blueBoxFront()` in `circuits.hpp`.
- **Bass Maker's filters** are the suite's `frost::Biquad` (`FrostSuite/kit/biquad.hpp`); the render of his take is
  byte-identical to the build with its own Biquad (control: Tone 0.51 instead of 0.5 differs).
- **Test helpers**: `yin` (pitch) lives once, in `tools/lighttest.hpp`, for basstest, polytest and au_octcheck.
- **The two windows** draw with one kit, `au/pedal_view.h` (knob, stomp switch and LED, slide switch, screws,
  enclosure, mouse, hit tests, the factory); `au/PedalView.mm` and `au/BassView.mm` are only their layouts and words.
  Window class names moved to `FrostPedalCircuitsView(Factory)_4` and `FrostBassMakerView(Factory)_2`. All seven
  photographed states are byte-identical PNGs to the windows before the kit, and every click test passes.
- **The window photographs**: `tools/render_view.mm` and `tools/render_bass_view.mm` open the bundle through
  `tools/window_host.h` and photograph / click / drag with `frost::hostcheck` (`FrostSuite/kit/host_check.h`).
After all of it: ds1test, pedalsim test and plugin-path, octtest threads, bbp90test, every basstest mode and every
polytest mode print the same numbers as before (only wall-clock timings move); 0 failed everywhere; both AUs pass
`au_lifecycle` under AddressSanitizer. `node ~/RiderProjects/FrostSuite/tools/suite-check.mjs --only PedalCircuits`
names no PARTS or COPY finding in these files; what it still names is `au/health.hpp` pasted into FrostCompressor and
the own Biquads of `src/guitar.hpp` and `src/springreverb.hpp`.

## Micro Amp — `src/microamp.hpp` (namespace `microamp`), FL name **Frost: Micro Amp circuit** (FrML / MAmp, `FrostMicroAmp.component`)

His ask 2026-11-25, "i need a clean boost pedal"; asked, he picked the MXR Micro Amp (M133), in FL, on Frost Cab's board and on the
shop. Sources: `schematics/microamp-SOURCES.txt` (ElectroSmash's analysis through the Internet Archive, the TI TL061 datasheet).

- **What it is:** one TL061 non-inverting stage. Gain (1 + R4/(R5+R6)) with R5 the real 500k REVERSE-LOG pot, then R9 470 into the
  amp's input: +0.5 dB at 0, +5.9 at noon, +26.3 at 10. The input high-pass (C1/R2, 0.16 Hz), the feedback leg's low cut (C3,
  12.5 Hz at full gain), C2 47p across the feedback, the op-amp's own 1 MHz gain-bandwidth solved as the exact closed loop (a cubic),
  the output cap C5. A 9 V single supply: the output swings to about ±2.9 V at the jack and clips softly there, 4x oversampled.
- **Knobs:** Gain (the real one), and Input volts at 0 dBFS (2 V by default), drawn beside the pedal under NOT ON THE REAL PEDAL.
  The GAIN knob is drawn as the real M-133's plain black knurled knob with a white line and no scale (`capKnob` chrome NO);
  its boost in dB shows only while you turn it. Clean until pushed, like the real 9 V pedal: at noon THD -80 dB at -12 dBFS
  in but -18 dB at 0 dBFS, and at full gain anything over -24 dBFS clips (reviewer's measure, 2026-11-25).
- **Not modelled:** the footswitch and LED (Frost's On switch does that), D1, the battery switch, hiss, hum. The 3.5 V/us slew
  limit never binds here (a full 6 V swing at 20 kHz needs 0.4 V/us).
- **Checks:** `tools/microamptest.cpp` (`clang++ -std=c++17 -O2 -arch arm64 -o build/microamptest tools/microamptest.cpp`), 9 groups,
  each against a nodal solve of the schematic: gain within 0.001 dB at 1 kHz, response 10 Hz-18 kHz within 0.11 dB at 44.1/48/96 kHz,
  THD -128 dB at 0.2 V, the rails, aliasing -129 dB (control: the same pedal not oversampled, -48.7 dB), reset, knob glide, latency,
  cost (0.36% of a core). `au/build-microamp.sh` builds and installs (refuses while FL is open; NOINSTALL=1 builds only); auval ok;
  window_check 10/10 (`build-design/window_check <bundle> microamp_PedalAUFactory MAmp shots/microamp`). A new AU's auval "didn't
  find the component" until the USER's AudioComponentRegistrar is killed by PID.
- **Frost Cab:** board slot 14, after the Fuzz Face and before the Tube Screamer; preset "Boost: Micro Amp into a clean Deluxe" (GAIN
  70%, the Deluxe at Volume 2, clean without it). cabtest group 7 checks that preset is louder (+7 dB) and compressed against the same
  preset without the pedal.

## Pedal windows (2026-11-23)

The eleven suite pedals that opened with FL's plain slider list now each have a window DESIGN, drawn in code with the
pedal window kit (`au/pedal_view.h`): `au/{TubeScreamer,DS1,CE2,PH3,FuzzFace,Octavia,UniVibe,Wah,TapeEcho,SpringReverb,Rotary}View.mm`.
`tools/design-views.sh [Name]` draws each at its defaults, at 2x, into `renders/pictures/windows/` without building a
plugin; `DESIGN_SET="idx=val,..." tools/design-views.sh Name` sets parameters first (e.g. `DESIGN_SET=5=1 ... TapeEcho`
draws the RE-201, `DESIGN_SET=0=1 ... Rotary` the Leslie).

**The rule (owner, 2026-11-23): "the boss pedals should also stay the color and keep the knobs where they are but
clearly be frost versions".** Every window draws the REAL pedal -- its colour, shape and knob places measured off a
photo (each file's header names it) -- with FROST where the maker's logo was. The model name stays (DS-1, Space Echo
RE-201, Fuzz Face...). Controls the real pedal does not have sit beside it under "NOT ON THE REAL PEDAL". A pedal with
two real models (Tape Echo: EP-3 / RE-201; Wah: Vox / Cry Baby; Spring Reverb: 6G15 / blackface Deluxe Reverb;
Rotary: Vibratone / Leslie 122) draws the one its setting picks. A real knob the engine does not have is drawn dim and
does not turn. Every name the engine has is its own `kInfo.name` / `kParams[].name`; every word is 13 pt or more;
choices read by frame and lightness (he is colour-blind).

Kit additions (the Blue Box + Phase 90 and Bass Maker windows draw byte-identical, checked against the old kit with a
control that does go red): `_ink`, `_minPt`, `initSuiteWithAU`, `title:sub:`, `led:`, `picker:` (`Picker`,
`pvPickerAt`, `choiceAt:`, `picker:names:chosen:`), `treadle:` (+ `strips:`, `treadleMark:`), `plate:`,
`capKnob:...chrome:`, `bossBody:...panel:jack:`, `aside:`, `vtext:`, `wedge:`, `hammertone:`, `stompSwitch:`,
`sliderAcross:` (a slider dragged sideways, the EP-3's lever), `jack:`, `screw:`, `lamp:`.

**Wired 2026-11-23 (his yes).** Each of the 11 plugins is `FROST_PEDAL_AU_WINDOW(ns, "<bundle id>", "<view factory>")`
(FrostSuite/kit/pedal_au.hpp): FL is handed the drawn window (kAudioUnitProperty_CocoaUI), and the pedal gets one more
parameter, **"On"**, after its own (index kInfo.paramCount: saved projects keep every knob and open with it on). Off
passes the dry signal; the switch fades over 5 ms; the engine never sees it. The Blue Box + Phase 90 and Bass Maker still use
plain `FROST_PEDAL_AU` and are unchanged (their windows draw byte-identical after every kit change below, against a
control that goes red; both build).
`au/build-*.sh` compiles `<Name>View.mm` into the bundle.

The check, per built bundle, without installing or opening FL (`tools/window_check.mm`, how to build it in its header):
the window opens, the last parameter is "On", the footswitch drawn in the window toggles it with a real click, off is the
input to 1e-5 while on is not (the control), switching off does not click; it writes `<out>-on.png` / `-off.png`. All 11:
10/10. It went red on 9 of them before the kit fix it found: `set:to:` and `norm:` read `kParams[p]` one past the end for
the footswitch, so a click wrote 1.4e-45 and the pedal could not be turned back on. `tools/au_lifecycle.cpp` (ASan) ran
clean on DS-1, Tape Echo and Rotary.

**The three FrostAmps heads, same day (his yes: "do the amps next").** `../FrostAmps/au/{Plexi,Blackface,Dumble}View.mm`,
drawn here with `tools/design-views.sh ../FrostAmps/au/<Name>`, wired the same way (`FROST_PEDAL_AU_WINDOW` in each
`*AU.cpp`, the view in each `build-*.sh`), window_check 10/10 on all three: the 1969 Marshall 1959 Super Lead (OFF/ON
is the plugin's On, the INDICATOR lights with it, a click on a jack moves the leads), the AB763 Fender combo as Model
says (Vibroverb, Super Reverb with its Middle, Deluxe Reverb without Bright; the chosen channel's knobs live), the
Steel String Singer from a photo of John Mayer's (the knob names past LOW are the #002 drawing's, since the photo's
words are not legible). Their controls that are not on the real amp sit under "NOT ON THE REAL AMP". The Spring
Reverb's amp view now uses the Blackface's photo fractions and width (its labels ran together at the old width).
Kit additions for them: `aside:y:thing:`, `fender:...ring:`, `tolex:color:strap:`, `plug:to:`, `plug:to:drop:`,
`plug:to:c1:c2:`, `toggle:up:`, the Fender pieces moved in from the Spring Reverb; the silver grille is lighter (as in the
photos). Lesson: `design-views.sh` now deletes the old picture first; with build output thrown away, a window that did
not compile left last run's PNG and it read as "identical".

Installed 2026-11-23 with FL closed: all 14 (11 pedals, 3 amps); window_check and `auval -v` pass on the installed copies. Not done: (1) nothing; (2) the rotary's
mics are not draggable yet; (3) nobody has seen these in FL, and nobody has listened; (4) the ASan lifecycle run was not repeated on the amps.
