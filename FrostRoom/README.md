# Frost Room

An FL Studio effect (Audio Unit, `Frost: Frost Room`, aufx FRom FrML) that plays your sound out of an old room: the TV
it comes out of, the game console it was made on, and the record, tape or CD it was played from.

## What he asked for (2026-11-20)

> make an fl plugin made to make modern sounds sound like they are from old games or vinyl or different eras ... the
> way to change should be an arrow it changes what tv your playing it out of crtv tube flat screen etc, another arrow
> changes what game console game cube n64 xbox then the new console ... the plugin is like a point and click adventure
> and you click the vinyl on and off and you can change vinyl mixtape cd should look basically like these pictures but
> the vinyl will be to the right of the tv game console to the left

From his photos of his room: the walnut stand with cane drawers, the black curtain, the painted records, the orange
poster, the checkered rug and cloth, the lava lamp, the white duck, the turquoise boombox, the GameCube.

His picks: a 3D render (Blender); the new console is the Xbox Series X; add NES, SNES, PS1 and Game Boy; add an old
black-and-white TV, a wood console TV, an arcade cabinet and a laptop.

## How it works

- **Click a thing** to switch it on or off. **The arrows under it** change it. The line at the bottom says what a click
  will do. Off things are darker and say OFF (never told by colour alone).
- **TV** (middle): Black & White, Wood, Arcade Cabinet, CRT Tube, Flat Screen, Laptop, Old Telephone, Radio. Its speaker:
  size, box, buzz. The Old Telephone and the Radio (2026-11-23) are FL Studio's own "Old Telephone" and "Radio" EQ
  presets, played by Frost EQ's filter code and its starting points of those names (`../FrostEQ/src/eq_params.h`), after
  a small speaker's crunch; neither has a screen (the radio's dial lights up and shows its needle while it is on).
- **Console** (left): NES, Game Boy, SNES, PS1, N64, GameCube, Xbox, Xbox Series X. Its sound chip: sample rate, bit
  depth and the block coding each one used, plus the SNES echo and the PS1/N64 reverb. The Series X is clean.
- **Player** (right): Vinyl (crackle, wow, mono bass), Mixtape (hiss, flutter, dropouts), CD (16-bit, skips).
- **Sliders**: TV SPEAKER, CONSOLE CHIP, WEAR, MIX, OUTPUT. Double-click one to put it back.
- **Starting points** in FL's preset menu: whole rooms (Saturday Morning 96, Arcade 1987, Old Record, Skipping CD, ...).
- Latency 165 samples at 48 kHz, told to FL so it lines up. About 2 % of one core.

## Files

- `src/frost_room.hpp` the sound; `src/frost_room_gains.h` made by `./frtest --calibrate`
- `au/` the plugin: `RoomAU.cpp`, `RoomView.mm` (the window), `fr_params.h`, `build.sh`
- `art/room/build_room.py` the Blender room; `tools/make_art.sh` turns its render into `au/Resources` + `au/RoomLayout.h`

## Checks

    clang++ -std=c++17 -O2 -I src tools/frtest.cpp -o frtest && ./frtest          # the sound: 24 checks
    NOINSTALL=1 au/build.sh
    tools/hosttest au/build/FrostRoom.component renders/window                      # as a host: 39 checks + window shots
    tools/close_check au/build/FrostRoom.component                                  # closing a song with the window open
    ./frtest --renders renders/examples                                             # 12 example WAVs

Install: `au/build.sh` with FL Studio closed (it refuses while FL runs). Then `auval -v aufx FRom FrML`.

## Old Telephone and Radio (2026-11-23)

TVs 6 and 7, appended (saved projects keep their TV numbers). Sound: `TVSpec.eq` names a Frost EQ starting point; its
bands are designed by `frosteq::designBand` and run with `frosteq::tick` (Room includes Frost EQ's header, so the curve has
one home: change it in Frost EQ and Room follows on its next build). Loudness: `kTVGain` 6 and 7 measured by
`./frtest --calibrate` (+2.9 dB, +8.0 dB); the six TVs' gains were kept as they were. Art: `tv_phone()` (black rotary
desk phone) and `tv_radio()` (1950s wood table radio) in `art/room/build_room.py`, rendered alone with `--only tv-6` /
`--only tv-7` at 96 samples; the other 64 pictures came out byte-identical and the layout of every old thing is unchanged.
Window class bumped to `_2`. Starting points OLD TELEPHONE and RADIO added at the end of the preset list.
Checks: `./frtest` 24 ok (new: both follow Frost EQ's curve within 0.1 dB at 150 Hz - 9 kHz; control: the CRT is 38 dB
off); `tools/hosttest` 39 ok (all 64 TV x console rooms; the phone's floor for "sounding" is 0.004 because the test beat
is mostly under 400 Hz, which the phone curve cuts 22 - 41 dB); `tools/close_check` 4 ok; FrostSuite suite-check GREEN.
Photos: `renders/window/window-old-telephone.png`, `window-radio-playing.png`, `window-radio-off.png`.
Installed 2026-11-23 17:47 when FL closed (auval succeeded); nobody has listened.
