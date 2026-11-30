#!/bin/bash
# The PANIC!!! listening reel, exactly as it was made (tools/reel.py does the work; nothing is played aloud).
#   tools/make_reel_panic.sh [scratch folder]
# The record: reference/panic/record-intro-first-10s.flac (YouTube's official audio, "Paris Texas - Topic", its first 10 s). Its first three bars
# (0.152-6.152 s) are the synth alone. The notes the synth plays are written at the record's own times
# (reference/panic/intro-3-bars-notes.csv: tools/panic_lib.py's riff, the F before the early G held 60 ms into it).
set -e
cd "$(dirname "$0")/.."
T="${1:-$(mktemp -d)}"; REF=reference/panic; S="0.152-6.152"; REC="$REF/record-intro-first-10s.flac"
mkdir -p "$T"
RUN="uv run -q --python 3.11 --with numpy<2 --with scipy --with soundfile --with pyloudnorm python"
(cd tools && $RUN -c "
import panic_lib as P
rows = P.riff(P.T0, 3)
with open('../$REF/intro-3-bars-notes.csv', 'w') as f:
    f.write('start_s,end_s,key,velocity\n')
    for n, (s, e, k) in enumerate(rows): f.write(f'{s:.4f},{e + (0.060 if n % 8 == 5 else 0):.4f},{k},100\n')")
tools/render $REF/intro-3-bars-notes.csv "$T/panic.wav" --sound panic >/dev/null
tools/render $REF/intro-3-bars-notes.csv "$T/holyghost.wav" --sound holyghost >/dev/null
$RUN tools/reel.py "$T/reel.wav" \
 "One. The record. PANIC, by Paris Texas. The first three bars, the synth alone.|$REC@$S" \
 "Two. Frost Synth Bass, the PANIC sound, playing the same notes.|$T/panic.wav@$S" \
 "Three. The record again.|$REC@$S" \
 "Four. Frost Synth Bass again.|$T/panic.wav@$S" \
 "Five. For comparison, a wrong sound. The Holy Ghost sound on the same notes.|$T/holyghost.wav@$S"
OUT="renders/3 PANIC intro - the record, then Frost Synth Bass on the same notes (spoken labels).m4a"
afconvert -f m4af -d aac -b 192000 "$T/reel.wav" "$OUT" && echo "wrote $OUT (from $T/reel.wav)"
