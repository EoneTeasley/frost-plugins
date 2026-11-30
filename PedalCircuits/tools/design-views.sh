#!/bin/bash
# Draw every pedal window that has a design file (au/*View.mm with a DESIGN line) at its defaults, at 2x, into
# renders/pictures/windows/<Name>.png. No plugin is built or installed. Usage: tools/design-views.sh [Name ...]
# A name with a slash is another project's window, from here: ../FrostAmps/au/Plexi draws ../FrostAmps/au/PlexiView.mm.
# The old picture is removed first, so a window that does not compile leaves no picture that looks current.
set -e
cd "$(dirname "$0")/.."
OUT=renders/pictures/windows; mkdir -p "$OUT" build-design
names=("$@"); [ ${#names[@]} -eq 0 ] && names=($(grep -l '^// DESIGN' au/*View.mm | sed 's#au/##; s#View.mm##'))
for path in "${names[@]}"; do
  n=$(basename "$path"); src="../au/${n}View.mm"; [[ "$path" == */* ]] && src="../${path}View.mm"
  rm -f "$OUT/$n.png"
  clang++ -std=c++17 -O1 -arch arm64 -mmacosx-version-min=12.0 -x objective-c++ -fobjc-arc -Wno-unused-variable \
    -DVIEW_FILE="\"$src\"" -Itools tools/design_view.mm \
    -framework AppKit -framework AudioToolbox -framework AudioUnit -framework CoreAudio -o "build-design/$n"
  "build-design/$n" "$OUT/$n.png"
done
