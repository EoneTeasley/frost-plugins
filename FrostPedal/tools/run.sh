#!/bin/bash
# Starts the pedal on this Mac.
#   tools/run.sh                    the page only, no sound device opened        http://localhost:8090/
#   tools/run.sh guitar             guitar in AND sound out through the Scarlett (headphones or monitors on it)
#   tools/run.sh guitar speakers    guitar in through the Scarlett, sound out of the MacBook's speakers
# Add the word "phone" to let a phone on the same wifi open http://<this Mac's name>.local:8090/
# It starts turned down to -12 dB. Keys: SPACE = on / straight through, N = next sound, Q = quit.
cd "$(dirname "$0")/.."
[ -x build/frostpedal ] || ./tools/build.sh
ARGS=(--port 8090); AUDIO=0
for w in "$@"; do
  case "$w" in
    guitar)   AUDIO=1; ARGS+=(--in "Scarlett") ;;
    speakers) OUT="MacBook Pro Speakers" ;;
    phone)    ARGS+=(--phone) ;;
    *)        ARGS+=("$w") ;;
  esac
done
if [ $AUDIO = 1 ]; then ARGS+=(--out "${OUT:-Scarlett}"); else ARGS+=(--no-audio); fi
exec ./build/frostpedal "${ARGS[@]}"
