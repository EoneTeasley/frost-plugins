#!/bin/bash
# The three renders the takes and the reel use, at the record's own time in each stretch. Nothing is played.
#   tools/render_takes.sh <dir>
# The note lists are on the record's grid (128.105 BPM, beat 1 at 0.014 s), but the record is played, not clicked: by the
# outro its beat is about 18 ms later than in the hook and the run (tools/drift.py on the drums stem: hook -14.3 ms, run
# -14.5, outro +1.2; on the whole mix -13.8, -15.7, +6.8; the reviewer's own reading of the strings' rises, +22 against
# the hook and run). The hook's and the run's lists sit with the record's strings there, so only the outro is moved:
# rendered as if it started 18 ms earlier, its notes land 18 ms later against the record.
set -e
cd "$(dirname "$0")/.."
T="$1"; mkdir -p "$T"
OUTRO_LATE=0.018
tools/render reference/hook-notes.csv "$T/hook-notes.wav" --from 48.0 --rate 44100 --tail 1
tools/render reference/run-and-held-chord-notes.csv "$T/run-and-held-chord-notes.wav" --from 137.0 --rate 44100 --tail 1
tools/render reference/outro-line-notes.csv "$T/outro-line-notes.wav" --from "$(echo "194.0 - $OUTRO_LATE" | bc)" --rate 44100 --tail 1
