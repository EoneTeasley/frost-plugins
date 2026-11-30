#!/bin/bash
# The copy of Frost Piano the plugin shop gives away (frostmilano.com/shop; owner, 2026-11-25: "Yes, pack them in").
# Builds the plugin (NOINSTALL), then packs the recorded upright INSIDE it, as AAC (.m4a, 256 kbps stereo at a constant
# rate: the pack is true stereo and stays so), at Contents/Resources/samples/<the sample library's own folder>/ with its
# .sfz map and its licence (cc0.txt, readme.txt: the licence travels with the notes). The plugin reads that copy when
# ~/Music/FL Samples does not have the pack (src/recorded.hpp bundledRoot, au/PianoAU.cpp readSides). The WAVs are 83 MB
# and the shop's host refuses any file over 25 MiB, without saying so: this stops if the zip is that big.
# Writes <out.zip> (default: build/FrostPiano.zip). Nothing is installed and nothing is played.
#   tools/ship.sh [out.zip]      BITRATE=256000 by default
set -e
cd "$(dirname "$0")/.."
OUTZIP="${1:-$PWD/build/FrostPiano.zip}"
BITRATE="${BITRATE:-256000}"
LIMIT=26214400   # 25 MiB
PACK="3 Sample Packs/Upright Piano KW (FreePats, CC0)"   # src/pianos.hpp: the recorded rows' folder
MAP="UprightPianoKW-20220221.sfz"                        # and their map
SRC="${FROST_PIANO_SAMPLES:-$HOME/Music/FL Samples}/$PACK"
[ -f "$SRC/$MAP" ] || { echo "no recordings at $SRC"; exit 2; }
grep -q "\"$PACK\"" src/pianos.hpp && grep -q "\"$MAP\"" src/pianos.hpp || { echo "src/pianos.hpp no longer names $PACK / $MAP: pack what it names"; exit 2; }
for f in cc0.txt readme.txt; do [ -f "$SRC/$f" ] || { echo "the pack's $f is missing: it does not ship without its licence"; exit 2; }; done
NOINSTALL=1 au/build.sh >/dev/null
SHIP=au/build/ship; rm -rf "$SHIP"; mkdir -p "$SHIP"; cp -R au/build/FrostPiano.component "$SHIP/"
DEST="$SHIP/FrostPiano.component/Contents/Resources/samples/$PACK"
mkdir -p "$DEST"
cp "$SRC/$MAP" "$SRC/cc0.txt" "$SRC/readme.txt" "$DEST/"
# a file's length in samples: afinfo's "valid frames" line for AAC (priming and padding left out), "audio packets" for a WAV
frames() { local i; i="$(afinfo "$1")"; if echo "$i" | grep -q 'valid frames'; then echo "$i" | sed -n 's/^audio \([0-9]*\) valid frames.*/\1/p'; else echo "$i" | sed -n 's/^audio packets: \([0-9]*\)$/\1/p'; fi; }
n=0
while IFS= read -r -d '' f; do
  rel="${f#"$SRC"/}"; out="$DEST/${rel%.wav}.m4a"; mkdir -p "$(dirname "$out")"
  # -s 0 is a CONSTANT bit rate: without it afconvert averages, and these dying notes came out at 105 to 123 kbps when
  # asked for 256 (measured 2026-11-25), so the number above would not be what is in the file
  afconvert -f m4af -d aac -s 0 -b "$BITRATE" -q 127 "$f" "$out"
  # a note must come back the WAV's own length: the map's loop points are counted in its samples
  a="$(frames "$f")"; b="$(frames "$out")"
  [ -n "$a" ] && [ "$a" = "$b" ] || { echo "$rel: $a frames as a WAV, $b as AAC"; exit 4; }
  n=$((n+1))
done < <(find -L "$SRC" -type f -name '*.wav' -print0)
# every recording the map names is inside (the map says .wav; the copy carries .m4a)
missing=0
while IFS= read -r s; do
  [ -f "$DEST/${s%.wav}.m4a" ] || { echo "the map names $s and it is not packed"; missing=$((missing+1)); }
done < <(sed -n 's/^.*sample=\(.*\.wav\).*$/\1/p' "$SRC/$MAP" | tr -d '\r')
[ "$missing" = 0 ] || exit 4
codesign --force --sign - "$SHIP/FrostPiano.component"
mkdir -p "$(dirname "$OUTZIP")"
rm -f "$OUTZIP"; (cd "$SHIP" && ditto -c -k --norsrc --noextattr --keepParent FrostPiano.component "$OUTZIP")
size=$(stat -f %z "$OUTZIP")
echo "packed $n recordings at $((BITRATE / 1000)) kbps stereo; $(du -sh "$DEST" | cut -f1) inside; zip $size bytes: $OUTZIP"
[ "$size" -lt "$LIMIT" ] || { echo "TOO BIG: the shop's host refuses a file over $LIMIT bytes (25 MiB). Run again with a lower BITRATE."; exit 5; }
