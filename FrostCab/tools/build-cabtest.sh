#!/bin/bash
# Builds and runs Frost Cab's checks (silent: numbers only).
set -e
cd "$(dirname "$0")"
mkdir -p ../build
clang++ -std=c++20 -O2 -arch arm64 -o ../build/cabtest cabtest.cpp
../build/cabtest
