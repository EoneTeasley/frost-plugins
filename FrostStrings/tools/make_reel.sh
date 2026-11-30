#!/bin/bash
# The listening reel, exactly as it was made. Nothing is played aloud. The work is done by FrostSynthBass/tools/reel.py,
# used from its own folder (one owner): spoken labels at the clips' loudness, every clip LUFS-matched to the first unless
# it is a mix. The first clip is turned down 9 dB so the target (about -20 LUFS) leaves the split-out stem and the spoken
# labels room under -1 dBFS (at -11 LUFS the labels hit their peak limit and came out 5 dB under the clips).
#   tools/make_reel.sh [scratch folder]
# It reads the song and its Demucs stems from his sample library (7 Songs/Jamiroquai - Canned Heat (strings)). Where the
# synth goes over the record or in place of its "other" stem, it is set to that stem's own loudness over the stretch
# (hook -5.1 dB, run +1.1 dB, outro's first four bars +11.2 dB: pyloudnorm on the stem and on the render. Measure again if
# the sound changes). The outro clip is its first four bars (194.0-202.0 s); the song folder's takes hold all eight.
# Loudness: reel.py (as it stood at 12:58 on 2026-11-25) sets every clip and label to the same loudness, then the whole
# reel to -19.0 LUFS on a stereo meter, true peak -3.1 dBTP. The reel is MONO: the same signal sits in both channels, so
# one channel alone reads 3 LU lower (-22.0). The stereo side by side is takes 1-6 in the song folder.
set -e
cd "$(dirname "$0")/.."
D="$HOME/Music/FL Samples/7 Songs/Jamiroquai - Canned Heat (strings)"; SONG="$D/Full song/1 Canned Heat (Remastered 2006).wav"
ST="$D/Stems"; T="${1:-$(mktemp -d)}"; H="48.0-52.3"; R="137.0-141.8"; O="194.0-202.0"
[ -f "$SONG" ] || { echo "no song at $SONG"; exit 2; }
mkdir -p "$T"
tools/render_takes.sh "$T" >/dev/null   # the three renders, the outro at the record's own (later) time there
OTHER="$ST/1 Other - the strings are here, with the horns and keys (Demucs stem).wav"
REST_H="$ST/2 Bass (Demucs stem).wav@$H+$ST/3 Drums (Demucs stem).wav@$H+$ST/4 Guitar (Demucs stem).wav@$H+$ST/5 Piano and keys (Demucs stem).wav@$H+$ST/6 Vocals (Demucs stem).wav@$H"
REST_R="$ST/2 Bass (Demucs stem).wav@$R+$ST/3 Drums (Demucs stem).wav@$R+$ST/4 Guitar (Demucs stem).wav@$R+$ST/5 Piano and keys (Demucs stem).wav@$R+$ST/6 Vocals (Demucs stem).wav@$R"
REST_O="$ST/2 Bass (Demucs stem).wav@$O+$ST/3 Drums (Demucs stem).wav@$O+$ST/4 Guitar (Demucs stem).wav@$O+$ST/5 Piano and keys (Demucs stem).wav@$O+$ST/6 Vocals (Demucs stem).wav@$O"
uv run -q --python 3.11 --with "numpy<2" --with scipy --with soundfile --with pyloudnorm python "$HOME/RiderProjects/FrostSynthBass/tools/reel.py" "$T/reel.wav" \
 "One. The record. The hook, at forty eight seconds.|$SONG@$H*-9" \
 "Two. The hook's strings, split out by a computer. The horns and keys are in it too.|$OTHER@$H" \
 "Three. Frost Strings alone, playing the same notes.|$T/hook-notes.wav@0-4.3" \
 "Four. The record, with Frost Strings played over it.|$SONG@$H+$T/hook-notes.wav@0-4.3*-5.1" \
 "Five. The record with its strings, horns and keys taken out, and Frost Strings in their place.|$REST_H+$T/hook-notes.wav@0-4.3*-5.1" \
 "Six. The record. The strings' run up, and the long chord, at two minutes seventeen.|$SONG@$R" \
 "Seven. The run and the chord, split out.|$OTHER@$R" \
 "Eight. Frost Strings alone, playing the same notes.|$T/run-and-held-chord-notes.wav@0-4.8" \
 "Nine. The record, with Frost Strings played over it.|$SONG@$R+$T/run-and-held-chord-notes.wav@0-4.8*1.1" \
 "Ten. The record with its strings, horns and keys taken out, and Frost Strings in their place.|$REST_R+$T/run-and-held-chord-notes.wav@0-4.8*1.1" \
 "Eleven. The record. The strings' line at the end of the song, at three minutes fourteen.|$SONG@$O" \
 "Twelve. The end line, split out.|$OTHER@$O" \
 "Thirteen. Frost Strings alone, playing the same notes.|$T/outro-line-notes.wav@0-8.0" \
 "Fourteen. The record, with Frost Strings played over it.|$SONG@$O+$T/outro-line-notes.wav@0-8.0*11.2" \
 "Fifteen. The record with its strings, horns and keys taken out, and Frost Strings in their place.|$REST_O+$T/outro-line-notes.wav@0-8.0*11.2"
OUT="$D/8 Record vs plugin - listening reel, hook, run and outro (spoken labels).m4a"
afconvert -f m4af -d aac -b 192000 "$T/reel.wav" "$OUT" && echo "wrote $OUT (from $T/reel.wav)"
