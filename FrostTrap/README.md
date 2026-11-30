# Frost Trap

A trap drum machine for FL Studio (AU instrument, `aumu FrTr FrML`, "Frost: Frost Trap"), started 2026-11-20 on the
owner's ask: *"a trap plugin that is themed like trap ... all the trap rhythms we have in drum midis, a full trap drum kit,
a full library of 808s"*.

## His design answers (2026-11-20)
- **Rhythms:** all of them: FL Studio's Drum MIDI (Hip Hop 117, Drum Machines/808 25), the trap hat parts written for
  Frost Chip (8 variations + 8 rolls), and new trap-family patterns (trap, drill, Memphis, plugg, rage, Detroit, jerk, fills).
  **Replaced 2026-11-22.** He found "many of the trap drum beats are off". The 24 trap-family patterns had been made up
  (no record behind them; kept in `attic/patterns_trap.invented-2026-11-20.mjs`). He chose to rebuild them from real
  songs, and named them. Folders now: SOUNDCLOUD (Look At Me!, YuNg BrAtZ, RIP Roach), TRAP (Lemonade), 2000s (Right Thurr,
  Crank That, A Milli, Ice Cream Paint Job), each TRANSCRIBED from its record. HATS (still the Frost Chip parts, written,
  not from a record), 808 MACHINE and HIP HOP (FL's own MIDI) are unchanged.

## Rhythms taken from records (2026-11-22)
- `tools/patterns_songs.json` holds them, with each song's link, the record's bars, how many repeats were averaged, and gate numbers.
  `tools/songs/<name>.report.txt` holds each one's full report (grid, per-drum lines, 808 notes).
- How: yt-dlp audio -> Demucs `htdemucs` stems -> `tools/grid_song.py` (exact tempo by folding the drum envelope over the
  whole song) -> `tools/from_song.py` (hits clustered by sound and named by band, the most-repeated 4-bar window, a hit
  kept if it plays in half the repeats, its own timing kept; 808 = the bass stem's pitch over the window, a note splits
  only where the bass re-attacks or moves a semitone). Gate: >= 3 repeats, >= 90 % of hits on a real stem hit,
  <= 20 % of drum onsets unplayed, |median offset| <= 10 ms, 15 points over the old invented beat (the control).
- That gate scores only the drum stem, so it could not see a missing 808 (it passed Crank That and Lemonade with
  the 808 missed). The check that caught it was a PICTURE: each loop drawn under its stems' spectrograms, and each 808
  note drawn on the bass stem at its own frequency. Draw it before trusting the numbers.
- Known: A Milli is its one hard clap/snare hit (no separate kick in the stem, no 808 in the looped bars); Crank That's
  looped section (snaps, 8th hats, 16th rolls) has no bass in the record; Lemonade has no hats; RIP Roach is a 2-bar loop
  at 157.5 BPM and the least certain tempo. Nobody has listened to any of them.
- The record's own loop bars (drums, and 808 + bass) are in FL: Packs > Samples > Drum Loops > Frost Trap Record Loops.
- **Playing:** both: the chosen rhythm plays with FL's song (PLAY WITH SONG), and drag chips drop it into FL as MIDI.
- **Kit sounds:** both: every drum made in code, and a slot per drum for his own sample (saved with the project by path).
- **808s:** played by the Frost 808 engine, `~/RiderProjects/LookAtMe/src/frost808.hpp` (the `frost-808-synth` session),
  included BY PATH from `src/trap_kit.hpp`, never copied: one 808 in the suite. The window picks any of its library
  808s (◀ name ▶), sets 808 LEVEL, and its 808 pad plays one note on the KEY. Pattern 808 notes let go at their length
  (the player sends a let-go cue), so the engine's OVERLAP slides happen where notes overlap. The 808 lets go when the
  song stops, PLAY WITH SONG goes off or FL jumps. Keys still play drums only.
- **Art:** a gritty photo collage behind the controls. Three made on Meshy (gpt-image-2): `art/option-A/B/C-*.png`;
  he picked **C, the poster wall** (2026-11-20). `art/background.jpg` = C, copied into the bundle by `au/build.sh`.

## Records, v2 (2026-11-23: "none of the trap songs came out right")
v1 above had the wrong loop sections, every 808 in C, RIP Roach at the wrong tempo and the made-in-code kit. He said rhythm,
808, timing and sounds were all wrong, and picked "cut the sounds from each record". v1's table: `attic/patterns_songs.v1-2026-11-22.json`.
- **Tools** (`tools/`, run from a folder holding `rec/songs/out/<key>/stems/{drums,bass}.wav` and a Python venv at `v2/`):
  `reps_song.py` finds the loop's repeats (bar fingerprints, cosine similarity, ONLY repeats in the same place of the
  song's cycle, i.e. same bar mod the loop length) -> `rx_song.py` (drum lanes by band with a tilt cut, a hit kept where it
  plays in half the repeats, bar 1 refitted; the 808 read off the bass stem: attack refined on a short 1024/64 window, pitch
  = pYIN over 0.05-0.35 s of the note, root MIDI note per rhythm) -> `kit_song.py` (cuts each drum and one 808 note from the
  stems into a kit, renders record-then-ours) -> `abview_song.py` (the picture) -> `export_songs.py` (writes
  `patterns_songs.json` v2 and `kits/<slug>/`) -> `listen_songs.py` (the A/B files and his FL sample folders).
  `songs_jobs.txt` holds each song's tempo, bar 1 and the repeats used (FORCE=...), `songs_runjobs.sh` runs them all at once.
  Each song's readings: `tools/songs/rx/<key>.json` and `<key>.kit/kit.json`. The stems themselves are not kept (1.1 GB): re-make them with Demucs.
- **In the plugin:** `TrapPattern` has `root` (the 808's MIDI note), `kit` (folder under `kits/`, bundled into
  Resources/kits by `au/build.sh`) and `kitRoot` (the cut 808's own pitch). Picking a record rhythm sets KEY to the record's
  key (base808 + KEY + pattern semitones) and loads its kit (`src/record_kits.hpp`); a drum he dropped his own sample on
  keeps his sample. The record 808 plays as a sampled mono voice that loops whole periods while a note is held longer than the cut.
- **Switching (2026-11-23, "the plugin does not auto switch to those sounds"):** each drum and the 808 has a
  "from record" switch (`tpRecordBase + lane`, `tpRecord808`, appended params, default on). Picking a record rhythm turns them
  all on, so its sounds replace whatever the slots held; the SOUND box then says RECORD over the song's name, the 808 box
  THE RECORD'S 808. Choosing a sound (◀ ▶, the menu, a dropped or chosen file) or a library 808 turns that one off; the
  record's sound is the first place in each list, so ◀ ▶ and the menu's "From the record" bring it back. A written rhythm
  ignores the switches. The window reads which drums the record has from `kTrapProperty_Record`.
- **Judge by ear-shaped pictures, not by the drum-stem score:** `kit_song.py` renders the record's loop then ours with the
  record's own kit; the spectrogram of both, stacked, is what found every v2 fault (late/early 808, wrong loop, held notes cut short).
- **Known (2026-11-23):** Look At Me! holds the 808 four bars as most of its choruses do; 2 of 5 choruses (including the
  one in the A/B file) stop it for the last beat of bars 1 and 3. Right Thurr's drums match; its bass line is approximate.
  A Milli's low ticks come out as hats. Nobody has listened. A/B files: `~/Music/Frost Trap/Listen/2026-11-23 record, then Frost Trap/`;
  kits in FL: Packs > Samples > Frost Trap Record Kits.

## Sounds and tempo (owner, 2026-11-20: "add the recommended bpm and ability to change kicks and other things")
- Each drum's SOUND box (bottom of its strip): ◀ ▶ step through its made-in-code sounds (`trap::kDrumTypes`: kick BOOM /
  PUNCH / HARD / SUB, snare TRAP / TIGHT / FAT / LO-FI, clap CLASSIC / TIGHT / BIG, rim KNOCK / WOOD, hats and crash 808 /
  BRIGHT / DARK / NOISE) and then FL Studio's own samples of that drum; clicking the name opens a menu of all of them plus
  "Your own file…"; a file dropped on the strip still works. A sample shows a dashed frame, a made sound a solid one.
- FL's drum samples are mostly Ogg-in-wav or WavPack, which macOS cannot open, so `node tools/convert_fl_drums.mjs` copies
  both FL drum packs into `~/Music/Frost Trap/FL Drums` as plain WAVs (2118 files, 335 MB, run 2026-11-20). The plugin lists
  that folder; re-run the script after an FL update.
- Above the grid: the rhythm's BEST AT … BPM beside ✓ / ✕ YOUR SONG IS … (a tick or a cross, never colour alone). A plugin
  cannot set FL's tempo; the dragged MIDI carries the best tempo.

## Send to FL (owner, 2026-11-20: "each track to its own instrument ... ask if you want midi or waveform ... the wave form of each instrument by itself ... automatically send it all to the playlist")
- Why: his first drag of the rhythm landed on FL's KICK sampler channel (FL gives a dropped MIDI file to the SELECTED channel), its 808 notes played as kicks, and the file's tempo set his Left 4 Dead loop from 65 to 70 BPM (put back to 65 with the stray hat note removed, 13:43; backups in its Backup folder). Dragged MIDI now carries NO tempo, and channel-2 notes play the 808 on Frost Trap (FL keeps a note's channel on import), so a drop on a Frost Trap channel sounds like the window.
- The SEND TO FL button opens a panel: MIDI or WAVEFORM (the chosen one lit, with a tick and a heavy frame), a chip per instrument to drag out by itself (the hats travel together: a closed hat cuts off an open one), DRAG ALL, and SEND ALL TO THE PLAYLIST.
- SEND ALL: writes a marker into Frost Trap's state, turns PLAY WITH SONG off (the playlist plays it now), presses FL's own File > Save (Frost Trap runs inside FL), finds the .flp holding the marker, rewrites it with `src/flp_send.hpp`, keeps the old one in the song's Backup folder, and has FL reopen it. MIDI: a copy of this Frost Trap channel and a pattern per instrument. WAVEFORM: each instrument bounced as one clean loop (`trap::bounceLoop`, the second pass so tails wrap) into `~/Music/Frost Trap/Sent/<rhythm> <time>/`, an audio clip channel per instrument (copied from an audio clip channel already in the song). Each on its own new, named playlist track, repeated from bar 1 to the arrangement's end.
- Checked offline on a copy of Frost Chip.flp (read back by the FL MCP's parser): 4 channels, 4 patterns, 4 named tracks, 17 clips each. NOT yet loaded into FL; nobody has listened.

## Files
- `src/trap_kit.hpp` the kit (header-only, no SDK): kick, snare, clap, rim, closed/open hat (choke), cowbell, crash, ride,
  toms, snap, shaker; TUNE / DECAY / LEVEL / PAN / DRIVE each; samples.
- `src/flp_send.hpp` the .flp writer behind SEND ALL (header-only, tested by `FT_SONG=<copy.flp> ./traptool test`).
- `src/trap_player.hpp` the pattern player (song-synced, sample-exact, swing) and the MIDI writer.
- `src/trap_library.h` GENERATED by `node tools/build_library.mjs` from `tools/kit.mjs` + `tools/patterns_trap.mjs` + FL's MIDI.
- `au/TrapAU.cpp`, `au/TrapView.mm`, `au/trap_params.h` (new controls at the END), `au/build.sh` (refuses to install while FL runs).

## Keys
General MIDI drum keys (36 kick, 38 snare, 39 clap, 37 rim, 42 closed hat, 46 open hat, 49 crash, 51 ride, 45/48 toms,
40 snap, 56 cowbell, 70 shaker), and 60..84 = the tuned hat strip (84 the normal hat, a semitone down a key) like Frost Chip.
Dragged 808 MIDI: MIDI 36 + KEY + the pattern's semitones, on MIDI channel 2; channel-2 keys play the 808 (held while the key is down).

## Checks
- `./traptool test` (61, each with a control) - `node tools/check_library.mjs` (every hit read back from the .mid files)
- `./au_check au/build/FrostTrap.component renders/check` (the built bundle in-process: same output as the offline engine,
  song stop/jump, keys, samples, state, window photos + real clicks) - `auval -v aumu FrTr FrML`
  - REBUILD `au_check` after the library changes: it compiles the pattern table in, and a stale one compares the plugin
    against the OLD rhythms (2026-11-22: 2 false FAILs, diff 0 once rebuilt).
- Defaults leave headroom: MASTER 65, 808 LEVEL 60 (kit + 808 peaks about -2 dBFS).
- Reels: `./traptool kitreel out.wav`, `./traptool render "<rhythm>" out.wav [bars] [bpm] [swing]`. Nobody has listened.

## Owed
- FL's scan listed it (13:03) and `Generators/Frost/Frost Trap.fst` is copied in (13:30). Installed 13:34 2026-11-20 with FL
  closed by me on his ask (Frost Chip.flp saved first, reopened after): the 808 + SOUND box + BPM build, auval passes.
- the 808 library's MOON BOUNCE, GROWLER and REESE peak ~2x full scale on their own (reported to the 808 session).
- the 808 lane sounding through the Frost 808 engine; FL's plugin scan + the Frost category entry;
  seeing it inside FL (drag chips into the channel rack especially: proven only as files, not as a drop into FL).

## Window close safety (2026-11-20)
FL crashed (EBusError, main thread) switching songs with Frost Trap's window open. `tools/close_check.mm` reproduces
it: a host that KEEPS the window but disposes the plugin left the window's timer calling the freed plugin. The fix: the plugin
keeps a list of its live copies (`trapWithLiveAU`), and its destructor tells the windows to stop (`trapViewsAUGone`). It
also pins its own binary, and the timer runs only while the view is in a window. `./close_check au/build/FrostTrap.component`
gives 4 ok (the kept-window case failed on the build before). The off-screen frame he saw (FL's bar with the ✕ at x = -909)
is NOT explained; it happened once.

## Windows stuck with no ✕ in FL full screen (2026-11-20)
With FL in macOS full screen, FL put the frame around a plugin (its bar with the ✕, a CustomWindow, collectionBehavior 0x0)
on another desktop from FL's own full-screen one, so the plugin picture floated with no bar. `au/host_window.h` marks both
windows as full-screen helpers (FullScreenAuxiliary|MoveToActiveSpace) and brings them to FL's desktop. It logs every
open to ~/Library/Logs/Frost Plugins/windows.log. Proved in FL at 14:50: frame onActiveSpace 0 before, both on FL's
Space 708 after. Off switch: `defaults write com.frostmilano.plugins keepWindowsWithFL -bool NO`. The fix was passed to
the LOOK AT ME/Frost Chip, Distortion, Compressor and EQ sessions.
