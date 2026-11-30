# Frost Voice Booth (AU, aufx FVBo FrML)

The ONE voice booth (FrostMilano `elgin-astra/scripts/voice-booth`) as an FL Studio effect. Put it on the mixer track you
record on: the sound passes through untouched; the window shows the booth's page; RECORD/STOP record that track and the take
is sent to the booth at STOP, landing in `~/Music/Voice booth takes/<who>/` at once.

- `src/take_recorder.hpp` — lock-free ring -> writer thread -> 24-bit WAV (mono when the input is), written through the
  suite's one WAV writer, `FrostSuite/kit/wav.hpp` `frost::wav::Writer` (2026-11-24; the old copy is in `attic/`).
- `au/VoiceBoothAU.cpp` — the effect; properties 70240 (command) and 70241 (status), `au/vb_params.h`.
- `au/VoiceBoothView.mm` — the window: starts `node server.mjs` on :5201 (env FROST_BOOTH_*), relays the page's calls.
- `au/build.sh` — copies server.mjs / index.html / situations.json from FrostMilano **origin/main** (or BOOTH_SRC) into the
  bundle, builds, installs. Change the page on main, then rebuild here.
- Sets: `~/Library/Application Support/Frost Voice Booth/sets/<id>/set.json`. Log: `~/Library/Logs/Frost Voice Booth.log`.
  A take the booth could not receive goes to `~/Music/Voice booth takes/unsent/`.

Checks: `tools/rectest.cpp` 16/16, `tools/hosttest.mm` 20/20 (exact signal round trip, controls), `auval -v aufx FVBo FrML` PASS
(2026-11-23). Scanned into FL (Effects > Frost) 2026-11-23. Registered in FrostSuite suite.json; `node tools/suite-check.mjs --only FrostVoiceBooth` GREEN (2026-11-23).
2026-11-24, after the move to the kit writer: rectest 16/16, hosttest 20/20 on the built bundle; built with NOINSTALL=1, to be
installed at the next agreed FL close (then auval). INSTALLED 2026-11-24 ~21:40 with FL closed (auval passes). Nobody has recorded a real guitar through it yet.
