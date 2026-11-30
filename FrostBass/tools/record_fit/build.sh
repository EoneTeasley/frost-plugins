#!/bin/bash
# The Record Match search (2026-11-24). fitrender needs the sound rows writable, so it builds against copies of the
# engine with kSounds non-const, made in a temp folder and deleted after (suite-check refuses kept copies); nothing in
# src/ changes. Then:  python fit.py base | search N SEED [BEST_JSON SPREAD]
set -e; H="$(cd "$(dirname "$0")" && pwd)"; R="$H/../.."; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
sed -e "s|#include \"../../FrostCompressor/src/frostcomp.hpp\"|#include \"$R/../FrostCompressor/src/frostcomp.hpp\"|" \
    -e "s|#include \"../../FrostSuite/kit/pluck_string.hpp\"|#include \"$R/../FrostSuite/kit/pluck_string.hpp\"|" "$R/src/bass.hpp" > "$T/bass.hpp"   # the string is the kit's since 2026-11-25
sed 's/inline constexpr Sound kSounds\[\]/inline Sound kSounds[]/' "$R/src/sounds.hpp" > "$T/sounds.hpp"
clang++ -std=c++17 -O3 -arch arm64 -I "$T" -framework Accelerate "$H/fitrender.cpp" -o "$H/fitrender" && echo "built $H/fitrender"
