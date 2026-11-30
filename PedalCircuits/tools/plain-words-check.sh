#!/bin/bash
# Every pedal and amp window draws plain words (owner, 2026-11-27: "Plain words on them too"; the list is
# FrostSuite/kit/plain_words.hpp). Draws each window at its defaults with every drawn word logged (FROST_TEXT_LOG),
# and again for each choice of its pickers where DESIGN_SET reaches them, and fails on any spec-sheet word left:
# a kPlainWords "from", a name ending " circuit", "cm", "°C". CONTROL=1 builds with the mapping off (FROST_PLAIN_CONTROL)
# and must go RED. No plugin is built or installed; nothing is played.
cd "$(dirname "$0")/.."
OUT=build-design/plain${CONTROL:+-control}; mkdir -p "$OUT"   # the control writes apart, so both can run at once
FLAGS=-DFROST_TEXT_LOG; [ -n "$CONTROL" ] && FLAGS="$FLAGS -DFROST_PLAIN_CONTROL"
sed -n 's/^ *{"\([^"]*\)", "[^"]*"},$/\1/p' ../FrostSuite/kit/plain_words.hpp > "$OUT/spec-words.txt"
[ "$(grep -c . "$OUT/spec-words.txt")" -gt 20 ] || { echo "RED: read $(grep -c . "$OUT/spec-words.txt") words from plain_words.hpp"; exit 1; }
fails=0; all=""
views=$(ls au/*View.mm; ls ../FrostAmps/au/*View.mm)
for src in $views; do
  n=$(basename "$src" View.mm)
  clang++ -std=c++17 -O0 -arch arm64 -mmacosx-version-min=12.0 -x objective-c++ -fobjc-arc -Wno-unused-variable $FLAGS \
    -DVIEW_FILE="\"../$src\"" -Itools tools/design_view.mm -framework AppKit -framework AudioToolbox -framework AudioUnit \
    -framework CoreAudio -o "$OUT/$n" 2>"$OUT/$n.cc.log" || { echo "COMPILE FAIL $n (see $OUT/$n.cc.log)"; fails=$((fails+1)); continue; }
  crashed=0
  "$OUT/$n" "$OUT/$n.png" 2>"$OUT/$n.words" >/dev/null || crashed=$((crashed+1))
  for i in ${SETS:-0 1 2 3 4 5 6 7}; do for v in 0 1 2 3 4 5; do DESIGN_SET="$i=$v" "$OUT/$n" "$OUT/tmp.png" 2>>"$OUT/$n.words" >/dev/null || crashed=$((crashed+1)); done; done
  [ $crashed -gt 0 ] && { echo "RED  $n: $crashed of its drawings crashed (a window that did not draw was not read)"; fails=$((fails+1)); }
  words=$(grep '^TEXT' "$OUT/$n.words" | cut -f2- | sort -u)
  # macOS awk has no empty alternative ("($| )" is an error that printed nothing and passed): plain patterns only, and an awk
  # that fails is RED, never an empty list
  bad=$(printf '%s\n' "$words" | awk 'NR==FNR { B[toupper($0)]=1; next }
        { u=toupper($0); lead=0; for (k in B) if (index(u, k ":") == 1) lead=1;   # a heading that opens with a spec word
          if (lead || u in B || u ~ / CIRCUIT$/ || u ~ / CIRCUIT / || u ~ /[0-9] ?CM$/ || u ~ /°C$/ || u ~ /[0-9] V$/) print }' "$OUT/spec-words.txt" - 2>"$OUT/$n.awk.log") \
    || { echo "RED  $n: the word test itself failed ($(head -1 "$OUT/$n.awk.log"))"; fails=$((fails+1)); }
  [ -s "$OUT/$n.awk.log" ] && { echo "RED  $n: the word test complained: $(head -1 "$OUT/$n.awk.log")"; fails=$((fails+1)); }
  cnt=$(printf '%s\n' "$words" | grep -c .)
  if [ -n "$bad" ]; then echo "RED  $n ($cnt words): $(printf '%s' "$bad" | tr '\n' '|')"; fails=$((fails+1)); else echo "ok   $n ($cnt words)"; fi
  all="$all"$'\n'"$words"
done
printf '%s\n' "$all" | sort -u > "$OUT/all-words.txt"
echo "words drawn: $(grep -c . "$OUT/all-words.txt") -> $OUT/all-words.txt"
[ $fails -eq 0 ] && echo GREEN || { echo "RED ($fails windows)"; exit 1; }
