# FrostSuite tests

Silent checks of the kit: numbers only, nothing is played. Run them from this folder.

## kit/biquad.hpp

**biquad_parity** — each round-2 addition (2026-11-22) against the old copy it was made for, bit for bit (allpass and
the floor/ceiling: FrostCompressor; `BiquadF`: FrostDistortion, FrostRoom; `highshelfS`: FrostRoom; `BiquadDF1F::run`:
FrostTuner; `BiquadDF1::runRawOut` + `webLowpass`/`webHighpass`: FrostBoothFX; `analog`: Tube Screamer; `zeroPole`/`lp1`/
`hp1`: Tape Echo; `leadLag`, `response`: Spring Reverb; `analogHiFirst`: guitar.hpp + Fuzz Face; and the Spring Reverb's designs as it now
writes them). It includes each old copy by path: the live header where the plugin still has it, otherwise the copy in
that plugin's `attic/` (Distortion, Room, Tuner, booth, Spring Reverb and guitar.hpp moved onto the kit 2026-11-22).
Exit 0 = every case bit-identical (73 ok on 2026-11-22); "info" lines measure known differences (`analog` against
guitar.hpp's and univibe.hpp's other summing order).

    clang++ -std=c++17 -O3 -arch arm64 -o /tmp/biquad_parity biquad_parity.cpp && /tmp/biquad_parity

**biquad_existing_render** — every design the kit had BEFORE round 2 (identity, lowpass, highpass, peak, lowshelf,
highshelf, onepoleLow, onepoleHigh, magnitude, run, reset), rendered with moving coefficients at 44.1/48/96 kHz to one raw
file. Build it against the kit and against the pre-round-2 copy in `attic/`, then the two files must be identical
(FrostCab depends on it):

    clang++ -std=c++17 -O3 -arch arm64 -DKIT_HEADER='"attic/biquad-before-round2.hpp"' -o /tmp/er_before biquad_existing_render.cpp
    clang++ -std=c++17 -O3 -arch arm64 -o /tmp/er_after biquad_existing_render.cpp
    /tmp/er_before /tmp/er_before.raw && /tmp/er_after /tmp/er_after.raw && cmp /tmp/er_before.raw /tmp/er_after.raw && echo IDENTICAL

The control for both: mutate ONE character of a copy of `kit/biquad.hpp` (in a mirror tree, never the live kit), build
against it, and the comparison must fail; restore by copying the saved file back.

## kit/host_check.h

**host_check_test** — every helper in the file, each with a control: `check()`'s three line shapes and its counters;
`snapshot`/`writePNG`/`shot` (2x and 1x, the same bytes from `shot` and `writePNG(snapshot(v, 2))`); `click` and
`clickDrag` against a view that records every event; `floatFormat`, `Src`/`feed`; `openInstrument`/`render` on Frost
Chip's BUILT bundle (a key sounds, no key is silent, the one sample clock); `openEffect` on Frost Compressor's BUILT
bundle (a tone comes through, silence stays silent, the side chain opens, 9 channels are refused); and `closeCheck` on
the Compressor (4 lines plus the at-once line). Nothing is installed or played aloud; the bundles are registered in this
process only. Exit 0 = all pass.

    clang++ -std=c++17 -fobjc-arc -arch arm64 -Wall host_check_test.mm -framework AudioToolbox -framework AppKit -framework CoreAudio -o /tmp/host_check_test
    /tmp/host_check_test /tmp/host_check_out [<FrostChip.component> <FrostCompressor.component>]

(the bundles default to `~/RiderProjects/FrostChip/au/build/` and `~/RiderProjects/FrostCompressor/au/build/`; pass copies
if a build may be running there.)

## kit/window_size.h

**window_size_test** — a 1000x600 view in a window with a made-up FL frame around it: half size keeps the drawing in its
own coordinates, the window and FL's frame shrink with their top-left kept, clicks land at 2x in the drawing, the grip is
18 points on screen and takes the corner, a real grip drag gives 750x450 and saves it, the next window opens at the saved
size, double-click resets and clears it, never under 40%, a too-big window opens fitted to the screen (not saved).
22 ok on 2026-11-23. Control: `-DWINSIZE_CONTROL` (no fit) fails 14.

    clang++ -std=c++17 -fobjc-arc -fvisibility=hidden -arch arm64 window_size_test.mm -framework AppKit -o /tmp/window_size_test && /tmp/window_size_test

**window_size_plugins** — every BUILT plugin's own window (host_check `openWindow`): has the grip, a grip drag halves it,
the host window follows, a photo at half size is written, double-click restores, no saved size left behind. 174 ok across
all 29 bundles on 2026-11-23.

    clang++ -std=c++17 -fobjc-arc -arch arm64 window_size_plugins.mm -framework AudioToolbox -framework AppKit -framework CoreAudio -o /tmp/window_size_plugins
    /tmp/window_size_plugins /tmp/half ~/RiderProjects/FrostChip/au/build/FrostChip.component [...]

## kit/wav.hpp

**wav_test** — `readChannels` (added 2026-11-23 for Frost Piano's stereo pianos) on made files with known samples
(16-bit stereo, 24-bit 3-channel, float with -0/inf/-5, EXTENSIBLE, a refused one-frame file), and `readMono` bit for bit
against the reader before it (`attic/wav-before-readChannels-2026-11-23.hpp`) on the made files plus any real WAVs given;
then `readChannels` averaged must equal `readMono`. 2026-11-23: 8 ok on 464 files (Trap's kits, an FL Samples spread, 17
of the Upright Piano KW pack). Controls, each built with `-DKIT_HEADER='"<mutated copy>"'`: dropping the `0.0 + v` in
readMono fails on negz.wav; moving the -4 clamp fails two checks.

    /usr/bin/python3 wav_cases.py /tmp/wavcases
    clang++ -std=c++17 -O2 -arch arm64 -o /tmp/wav_test wav_test.cpp && /tmp/wav_test /tmp/wavcases [real .wav files...]

**wav_write_test** -- the one writer (`Writer`, `writeChannels`, `writeMono24` / `writeChannels24`, added 2026-11-24 for
Frost Sampler's cuts and Voice Booth's takes), 19 checks: 14 mono values back exactly as rounded (clamp at +-1, NaN/inf ->
0); a stereo file byte for byte Frost Voice Booth's old writer (its `writeHeader` and sample loop copied in as the
reference: finite samples, even size); stereo through `readChannels`; the pad byte on an odd size; refusals (no channels,
uneven, rate 0/NaN/0.6 Hz, 0 or 1 frame, 21846 channels, 2 GHz, a missing folder, a folder at the path) write nothing; a
disk that stops taking bytes (RLIMIT_FSIZE 1000) leaves the old file whole and no temp; two threads writing one path 100
times; the streaming Writer (1 frame then 3, from a stride-4 buffer) gives the same bytes, a stride under the channel count is refused, and cancel / dropping it leaves nothing;
16-bit and float 32 read back, float's fact chunk holds the frame count; the file is rw-r--r--; a 250-character
name is written; 1 s of stereo sine within 2e-7. `afinfo` reads every file it leaves.
Controls, each built with `-DKIT_HEADER='"<mutated copy>"'`, each fails the check named: no pad byte (pad); scale 8388608
(round trip, Voice Booth bytes, stereo); no NaN guard (round trip, 16/float); writing straight to the path (disk full,
two threads); no temp cleanup (folder, disk full, two threads, cancel, dropped, the long-name check); one shared `<path>.part` (two threads);
no 2-frame floor (0 or 1 frame); no block-align limit / no byte-rate limit (21846 channels / 2 GHz); stride ignored
(stride); fact count 0 (float); no chmod (mode); the temp named `<path>.XXXXXX.part` (250-character name); no stride guard (the narrow-stride check,
plus cancel and dropped, which then find its file).

    clang++ -std=c++17 -O2 -arch arm64 -o /tmp/wav_write_test wav_write_test.cpp && mkdir -p /tmp/ww && /tmp/wav_write_test /tmp/ww
    for f in /tmp/ww/*.wav; do afinfo "$f" | grep "Data format"; done

## kit/host_window.h (frostKeepWithFL)

**keep_with_fl_test** — opens a built effect's window as a host does, spins the run loop 0.6 s, and counts the
"opened" lines it appended to `~/Library/Logs/Frost Plugins/windows.log`: exactly 1 means the window called
`frostKeepWithFL` (through `frost::liveview::keepWithFLSoon`). The window checks close their windows before the 0.25 s
delay, so they never see it. 2026-11-23: 1 on all 18 pedal/amp/Booth FX builds after pedal_view.h and BoothView.mm
gained the call; the control (the installed DS-1 from before) gives 0.

    clang++ -std=c++17 -O1 -arch arm64 -x objective-c++ -fobjc-arc keep_with_fl_test.mm -framework AppKit \
      -framework AudioToolbox -framework AudioUnit -framework CoreAudio -o /tmp/keep_with_fl_test
    /tmp/keep_with_fl_test <bundle.component> <factoryFunction> <subtype>

## kit/saw.hpp

**saw_test** — the kit's sawtooth against a perfect band-limited sawtooth built from its harmonics, sample for sample: at
3520 Hz (44.1 kHz) it must be under half as far from it as a naive ramp (2026-11-25: 0.141 against 0.321), at 110 Hz within
3% and closer than a naive ramp (0.022 against 0.053), and `sawJump` must be 0 away from the jump. 3 ok.
Control: `-DSAW_NAIVE_CONTROL` tests a naive ramp in its place, and the first check fails.

    clang++ -std=c++17 -O2 saw_test.cpp -o /tmp/saw_test && /tmp/saw_test
    clang++ -std=c++17 -O2 -DSAW_NAIVE_CONTROL saw_test.cpp -o /tmp/saw_ctl && /tmp/saw_ctl    # must FAIL
