#!/bin/bash
# The listening reel, exactly as it was made (tools/reel.py does the work; nothing is played aloud).
#   tools/make_reel.sh <the record as a WAV> [scratch folder]
# The record: afconvert -f WAVE -d LEI16@44100 "$HOME/Music/FL Samples/7 Songs/Holy Ghost.mp3" song.wav
# Parts 1-6 are the main riff (20.395-24.5 s), parts 7-12 the breakdown (198.1-205.05 s). Where the synth stands in for the
# record's bass it is set to the split-out bass's own loudness over that stretch (the *-3.6 and so on: measured with
# pyloudnorm on the stem and on the render; measure again if the sound changes).
set -e
cd "$(dirname "$0")/.."
SONG="$1"; T="${2:-$(mktemp -d)}"; REF=reference; R="20.395-24.5"; W="198.1-205.05"
[ -f "$SONG" ] || { echo "make_reel.sh <the record as a WAV> [scratch folder]"; exit 2; }
mkdir -p "$T"
tools/render $REF/riff-two-bars-notes.csv "$T/riff.wav" --set tune=31 >/dev/null
tools/render $REF/riff-two-bars-notes.csv "$T/riff-full.wav" --set tune=31 --set weight=1 >/dev/null
tools/render $REF/break-12-bars-notes.csv "$T/break.wav" --set tune=31 >/dev/null
tools/render $REF/break-12-bars-notes.csv "$T/break-full.wav" --set tune=31 --set weight=1 >/dev/null
REST="$REF/record-drums-stem.flac@$R+$REF/record-other-and-vocals-stem.flac@$R"
uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with pyloudnorm python tools/reel.py "$T/reel.wav" \
 "One. The record. The main riff.|$SONG@$R" \
 "Two. The riff's bass by itself, split out by a computer. A bass guitar, with the synth under its long note.|$REF/record-bass-stem.flac@$R" \
 "Three. Frost Synth Bass alone, playing the riff's notes. Not a match. It is a synth, not a bass guitar.|$T/riff.wav@$R" \
 "Four. The record with its bass taken out, and Frost Synth Bass put in.|$REST+$T/riff.wav@$R*-3.6" \
 "Five. The same as four, with the low end put back. The Weight knob all the way up.|$REST+$T/riff-full.wav@$R*-3.9" \
 "Six. The record's riff again.|$SONG@$R" \
 "Seven. The record's breakdown. Drums and bass only. Here the bass is the synth alone.|$SONG@$W" \
 "Eight. The breakdown's bass by itself, split out.|$REF/record-bass-stem.flac@$W" \
 "Nine. Frost Synth Bass alone, playing the same notes.|$T/break.wav@$W" \
 "Ten. The record's drums, with Frost Synth Bass in place of the record's bass.|$REF/record-drums-stem.flac@$W+$T/break.wav@$W*-6.1" \
 "Eleven. The record's breakdown again.|$SONG@$W" \
 "Twelve. The same as ten, with the low end put back. The Weight knob all the way up.|$REF/record-drums-stem.flac@$W+$T/break-full.wav@$W*-6.4"
OUT="renders/1 the record's riff and breakdown, then Frost Synth Bass on the same notes (spoken labels).m4a"
afconvert -f m4af -d aac -b 192000 "$T/reel.wav" "$OUT" && echo "wrote $OUT (from $T/reel.wav)"
