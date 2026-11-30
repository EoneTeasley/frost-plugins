#!/bin/bash
# Rewrites src/bbtrim-table.hpp from the Bassbreaker 15's own engine (tools/bbtrim-gen.cpp). Run it after the
# Bassbreaker's circuit changes; read the header's diff before keeping it, then run tools/build-cabtest.sh.
set -e
cd "$(dirname "$0")"
mkdir -p ../build
clang++ -std=c++20 -O2 -arch arm64 -o ../build/bbtrim-gen bbtrim-gen.cpp
../build/bbtrim-gen
