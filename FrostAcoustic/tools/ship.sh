#!/bin/bash
# The copy of Frost Acoustic the plugin shop gives away (frostmilano.com/shop; owner, 2026-11-23: "make it work in the shop").
# Builds the plugin (NOINSTALL), then packs HIS recordings INSIDE it, as AAC (.m4a, 256 kbps mono), at
# Contents/Resources/samples/<body folder>/ -- the plugin reads those when ~/Music/FL Samples does not have the body
# (src/acoustic.hpp bundledRoot, au/AcousticAU.cpp readAny). The WAVs are 241 MB and the shop's host refuses any file over
# 25 MiB; only the folders the plugin plays are packed (1-6, never "0 Full takes").
# Writes <out.zip> (default: build/FrostAcoustic.zip). Nothing is installed and nothing is played.
set -e
cd "$(dirname "$0")/.."
OUTZIP="${1:-$PWD/build/FrostAcoustic.zip}"
SRC="${FROST_ACOUSTIC_SAMPLES:-$HOME/Music/FL Samples}/My Acoustic Guitar"
[ -d "$SRC/1 Notes" ] || { echo "no recordings at $SRC"; exit 2; }
NOINSTALL=1 au/build.sh >/dev/null
SHIP=au/build/ship; rm -rf "$SHIP"; mkdir -p "$SHIP"; cp -R au/build/FrostAcoustic.component "$SHIP/"
DEST="$SHIP/FrostAcoustic.component/Contents/Resources/samples/My Acoustic Guitar"
n=0
while IFS= read -r -d '' f; do
  rel="${f#"$SRC"/}"; out="$DEST/${rel%.wav}.m4a"; mkdir -p "$(dirname "$out")"
  afconvert -f m4af -d aac -b 256000 "$f" "$out"; n=$((n+1))
done < <(find -L "$SRC" -type f -name '*.wav' -not -path "*/0 Full takes/*" -print0)
codesign --force --sign - "$SHIP/FrostAcoustic.component"
rm -f "$OUTZIP"; (cd "$SHIP" && ditto -c -k --sequesterRsrc --keepParent FrostAcoustic.component "$OUTZIP")
echo "packed $n recordings; $(du -sh "$DEST" | cut -f1) inside; zip $(stat -f %z "$OUTZIP") bytes: $OUTZIP"
