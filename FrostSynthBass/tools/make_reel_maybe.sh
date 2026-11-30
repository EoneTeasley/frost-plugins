#!/bin/bash
# The Maybe Your Baby listening reel, exactly as it was made (tools/reel.py does the work; nothing is played aloud).
#   tools/make_reel_maybe.sh <the record as a WAV> [scratch folder]
# The record: ~/Music/FL Samples/7 Songs/Stevie Wonder - Maybe Your Baby.wav (the official audio, 44.1 kHz).
# The stretch is the record's opening, 0 to 21.6 s: the riff four times round before the voice comes in. The synth plays
# reference/maybe-your-baby/intro-notes.csv (tools/slide_notes.py read it from the split-out bass) with Tune at +30,
# where the record's bass sits. Where the synth stands in for the record's bass it is set to the split-out bass's own
# loudness over the stretch (measured here, every run).
set -e
cd "$(dirname "$0")/.."
SONG="$1"; T="${2:-$(mktemp -d)}"; REF=reference/maybe-your-baby; R="0.0-21.6"
[ -f "$SONG" ] || { echo "make_reel_maybe.sh <the record as a WAV> [scratch folder]"; exit 2; }
mkdir -p "$T"
RUN="uv run --python 3.11 --with numpy<2 --with scipy --with soundfile --with pyloudnorm python"
tools/render $REF/intro-notes.csv "$T/bass.wav" --sound maybeyourbaby --set tune=30 --tail 1.0
tools/render $REF/intro-notes.csv "$T/bass-full.wav" --sound maybeyourbaby --set tune=30 --set weight=1 --tail 1.0
cat > "$T/gain.py" <<'PY'
import sys, soundfile as sf, pyloudnorm as pyln
from scipy.signal import resample_poly
def loud(p, a, b):
    r = sf.info(p).samplerate; x, _ = sf.read(p, start=int(a * r), stop=int(b * r)); x = x.mean(axis=1) if x.ndim > 1 else x
    x = resample_poly(x, 48000, r) if r != 48000 else x; return pyln.Meter(48000).integrated_loudness(x)
print(f'{loud(sys.argv[1], 0, 21.6) - loud(sys.argv[2], 0, 21.6):+.1f}')
PY
G=$($RUN "$T/gain.py" $REF/record-bass-stem.flac "$T/bass.wav"); GF=$($RUN "$T/gain.py" $REF/record-bass-stem.flac "$T/bass-full.wav")
echo "the synth is brought $G dB (with Weight up: $GF dB) to the split-out bass's loudness"
REST="$REF/record-drums-stem.flac@$R+$REF/record-other-stem.flac@$R+$REF/record-vocals-stem.flac@$R"
$RUN tools/reel.py "$T/reel.wav" \
 "One. The record. The opening of Maybe Your Baby, before the voice comes in.|$SONG@$R" \
 "Two. The record's bass by itself, split out by a computer.|$REF/record-bass-stem.flac@$R" \
 "Three. Frost Synth Bass alone, on the Maybe Your Baby sound, playing the same notes.|$T/bass.wav@$R" \
 "Four. The record with its bass taken out, and Frost Synth Bass put in.|$REST+$T/bass.wav@$R*$G" \
 "Five. The record again.|$SONG@$R" \
 "Six. The same as four, with the low end put back. The Weight knob all the way up.|$REST+$T/bass-full.wav@$R*$GF"
OUT="renders/2 Maybe Your Baby - the record's opening, then Frost Synth Bass on the same notes (spoken labels).m4a"
afconvert -f m4af -d aac -b 192000 "$T/reel.wav" "$OUT" && echo "wrote $OUT (from $T/reel.wav)"
