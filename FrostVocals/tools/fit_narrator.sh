#!/bin/bash
# fit_narrator.sh <label> [id=value ...]   (2026-11-26, how the "Gauntlet narrator" starting point was fitted)
# Renders his 58 announcer takes through "Gauntlet narrator" (plus any id=value overrides, ids from `build/racktest list`),
# measures them the way the narrator's 145 disc lines were measured, and prints the two side by side.
#   WORK    work folder (default /tmp/frostvocals-fit): $WORK/will holds the takes as wav, $WORK/fit/<label> the renders,
#           $WORK/m the readings (narrator.json is measured once, from the disc files)
#   FFMPEG  an arm64 ffmpeg (the x86 /usr/local/bin/ffmpeg will not run on this Mac; npm's ffmpeg-static works)
# Run from the FrostVocals folder after building build/racktest. Nothing is played.
set -e
cd "$(dirname "$0")/.."
W=${WORK:-/tmp/frostvocals-fit}; L=$1; shift; O=$W/fit/$L
TAKES="$HOME/Music/Voice booth takes/will"; DISC="$HOME/RiderProjects/GAUNTLET_DARK_LEGACY_RESEARCH/PS2/audio-extract/wav"
mkdir -p "$W/will" "$W/m"; rm -rf "$O"; mkdir -p "$O"
if [ "$(ls "$W/will" | wc -l)" -lt 58 ]; then
  : "${FFMPEG:?set FFMPEG to an arm64 ffmpeg}"
  for f in "$TAKES"/tdm.*.webm; do "$FFMPEG" -v error -y -i "$f" -ac 1 -ar 48000 -c:a pcm_f32le "$W/will/$(basename "${f%.webm}").wav"; done
fi
[ -f "$W/m/narrator.json" ] || tools/py.sh tools/measure_voice.py "$W/m/narrator.json" "$DISC"/voice1-bank/*.wav "$DISC"/voice2-bank/*.wav >/dev/null 2>&1
for f in "$W"/will/*.wav; do ./build/racktest render "$f" "$O/$(basename "$f")" "Gauntlet narrator" 120 1.5 "$@" || echo "FAIL $f"; done
tools/py.sh tools/measure_voice.py "$W/m/fit-$L.json" "$O"/*.wav >/dev/null 2>&1
tools/py.sh - "$W/m/narrator.json" "$W/m/fit-$L.json" <<'PY' 2>&1 | grep -v -i warn
import json,sys
a,b=(json.load(open(p)) for p in sys.argv[1:3])
for k in ["centroid_hz","tilt_db_per_oct","low_vs_mid_db","mud_vs_mid_db","presence_vs_mid_db"]:
    print(f"  {k:32s} narrator {a[k]:7.2f}   ours {b[k]:7.2f}")
PY
tools/py.sh tools/fit_tone.py "$W/m/narrator.json" "$W/m/fit-$L.json" 2>&1 | grep -E '^gap|before'
tools/py.sh tools/voice_plr.py "$O"/*.wav 2>&1 | grep 'peak over'
tools/py.sh tools/voice_squeeze.py "$O"/*.wav 2>&1 | grep 'short crest'
tools/py.sh tools/voice_detail.py "$O"/*.wav 2>&1 | grep -E 'late tail|room after'
