> **Moved:** this repo now lives at https://github.com/teasleyw/frost-plugins. This copy is archived.

# Frost plugins

Audio Unit plugins by Frost Milano, for FL Studio (and any AU host) on Apple-silicon Macs.
Free builds of most of them are at https://frostmilano.com/shop.

| Folder | What it is |
|---|---|
| `FrostChip` | Old video-game console synth: chip waves, FM, Game Boy wave, drum kit, 3D window |
| `FrostTrap` | Trap drum machine with an 808 lane and pattern library |
| `LookAtMe` | Trap 808s and the trap / hip hop sounds around them |
| `FrostPiano` | A piano made of modelled strings |
| `FrostStrings` | String-section synth |
| `FrostBass` | Frost Funk Bass: plucked-string bass into an envelope filter |
| `FrostAcousticBass` | Acoustic bass guitar |
| `FrostSynthBass` | One-voice synth bass |
| `FrostAcoustic` | Acoustic-guitar sampler that plays your own recordings |
| `FrostWaterHarp` | Bowed waterphone |
| `FrostDistortion` | Distortion with 12 modes and a clip light |
| `FrostCompressor` | Compressor |
| `FrostEQ` | Vocal / mix EQ |
| `FrostRoom` | Plays your sound out of an old room (TV, vinyl, tape, phone, radio) |
| `FrostVocals` | Vocal effects rack (Tune, Vocal Double, Deep Voice) |
| `FrostVoiceBooth` | Voice booth effect |
| `FrostBoothFX` | DJ booth effects, including Booth Reverb |
| `FrostBoothSheet` | Recording-booth session sheet that listens to the mic |
| `FrostTuner` | Tuner for bajo sexto, bass, banjo, guitar |
| `PedalCircuits` | Guitar pedals modelled from their circuits |
| `FrostAmps` | Guitar amp heads |
| `FrostCab` | Cabinet and pedal wall that hosts the pedals and amps |
| `FrostSuite` | Shared kit code and the rules every plugin follows |
| `FrostSampler` | Record an instrument, cut it, play it from MIDI (in progress) |
| `FrostPedal` | A hardware pedal that runs the Frost plugins (in progress) |

Each folder has its own README with build steps. The plugins use Apple's AudioUnitSDK
(Apache-2.0); `FrostPedal` uses miniaudio (public domain / MIT-0).

## What is not here

Reference recordings, renders, stems and record clips used to tune the sounds are not
published, nor the drum kits Frost Trap cuts from records (its kit slots take your own
samples), nor FL Studio's own MIDI packs. Some build and test scripts expect paths on the
author's Mac (`~/Music/FL Samples`, FL Studio's folders); adjust them for yours.

## Licence

GPL-3.0: see `LICENSE`. Copyright (C) 2026 Frost Milano.
