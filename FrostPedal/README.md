# Frost Pedal

A physical guitar pedal he can hand to a friend, running his own Frost plugins. Started 2026-11-23.
This folder is the pedal's program and its phone page. The plan, its pictures and the parts list are in `plan/`.

## His decisions, in his words (2026-11-23)

- "make a pedal that connects to claude and can use my vst plugins i make in fl studio on it"
- "i can give a physical guitar pedal to one of my friends with my vst's on it for them to try out it can also have
  the cab simulators and whatever"
- Controls: a phone page plus footswitches. He asked that it let him "edit them whenever they are connected to wifi
  they can 'update pedals' cycle through old versions and such".
- The Claude part: "I send updates from home" (his paid key is never on a friend's box).
- "they should also to say hey claude build me a vst for wills pedal". Read as: the friend's OWN Claude writes one
  pedal file from a public kit page, and the box builds and checks it. He has not confirmed that reading.
- Start: the Mac build and the parts list at the same time.

## The six pieces

1. **On the Mac, no parts.** Built 2026-11-23: this folder. Not yet: guitar in and sound out (see "Not done").
2. Versions: UPDATE PEDALS, and going back to an older version.
3. The box: Raspberry Pi 5 + Blokas Pisound + a metal box and two footswitches (about $265, nothing bought).
4. The shelf: he sends a change from home, a box on another wifi asks for it.
5. Build your own: the pedal kit page, and the box building and checking a friend's file.
6. The first friend's box.

## What is here

- `src/rig.hpp` the one doorway to the rig. The rig is Frost Cab's own engine, included from
  `../FrostCab/src/frostcab.hpp` (FrostSuite/SUITE.md: never a copy). A control-side copy holds what every knob is set
  to; the audio side hears about a knob only through a lock-free queue.
- `src/http.hpp` a small web server (POSIX sockets, the same file on the box).
- `src/main.cpp` the program: the page's calls, saved sounds, the two footswitches as keys, the silent checks.
- `web/` the phone page. Every name, knob, unit and choice it shows comes from the engine's own table (`/api/rig`).
  `web/art/` is copied from `FrostCab/art/out` by the build, so the pictures follow Frost Cab.
- `sounds/` sounds saved from the page (`*.sound`: the pieces' own codes and knob names, tab separated).
- `tools/build.sh`, `tools/run.sh`, `tools/check.sh`, `tools/shoot.sh` (a photo of the page at a phone's size).

## Use it

    tools/build.sh          build it and bring in the pictures
    tools/run.sh                    the page only, no sound device opened: http://localhost:8090/
    tools/run.sh guitar             guitar in and sound out through the Scarlett (headphones or monitors on it)
    tools/run.sh guitar speakers    guitar in through the Scarlett, sound out of the MacBook's speakers
    (add the word phone and a phone on the same wifi can open http://<this Mac's name>.local:8090/)
    tools/check.sh          the silent checks

Keys in the terminal it runs in: SPACE = on / straight through, N = next sound, Q = quit.
On the page: tap a pedal's picture to see its knobs, tap ON / OFF under it to switch it, drag a knob up or down,
double-tap a knob for its starting value, arrows swap the amp head, the cabinet and the sound.

## Sound rule

A check never opens a sound device. Only `tools/run.sh guitar` does, and it starts turned down to -12 dB. The program
opens a sound device only when the guitar's input is named (`--in`): left to itself the Mac would pick its own
microphone, and a microphone into an amp model into the speakers howls. Nobody has listened to this program.

## Checked on 2026-11-23

- `frostpedal --selftest`: 19 ok, 0 failed. The program's own path gives the same samples as Frost Cab's engine driven
  directly for all 7 of its sounds (control: Output +0.5 dB differs), straight through gives back the guitar exactly
  (control: ON does not), stepping through sounds while playing stays finite, a saved sound loads back exactly.
- The page's calls through the running program: a knob set by a call is read back by a second call, out-of-range is
  held to the knob's own limit, a file outside `web/` is refused (403; control: `app.js` is 200).
- In the browser pane at 390x664: a pedal switched on, the amp head swapped, the next sound loaded, and a knob dragged
  from 45% to 98%, each read back from the program. Smallest lettering on the page: 13 px.
- `frostpedal --bench`: each sound takes 0.7 to 2.5% of one core on this Mac. A block over the 1.33 ms budget shows up
  about once a minute, on a different sound and a different block each run, so it is this Mac being busy, not a pedal.
- `suite-check.mjs --only FrostPedal`: GREEN. Not run with a planted copy, so this folder's own control is owed.

## Not done

- **The live audio has never been run.** It is built on miniaudio 0.11.26 (`third_party/miniaudio.h`, one header that
  also runs on the box; downloaded on his yes, 2026-11-23, see `third_party/VERSION.txt`). It compiles, `--list` shows
  his devices, and a start with no input named opens nothing (audio false, 0 blocks). Opening the Scarlett and playing
  is his to do: `tools/run.sh guitar`. The guitar is taken from whichever input jack it is in (`--in-channel 2` names
  one). It asks the Scarlett for 64-sample buffers, which a DAW sharing the Scarlett will feel.
- Not proven to build for the box: no ARM Linux compiler was found on this Mac's PATH.
- The row `FrostSuite/suite.json` should get (the FrostSuite session lands it):
  `{"subtype": "none", "name": "Frost Pedal", "folder": "FrostPedal", "engine": "src/rig.hpp", "kind": "host",
  "status": "built", "uses": ["FrostCab/src/frostcab.hpp", "FrostSuite/kit/wav.hpp"]}`
