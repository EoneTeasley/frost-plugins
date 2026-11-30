#!/bin/bash
# The silent checks: nothing here opens a sound device.
set -e
cd "$(dirname "$0")/.."
./tools/build.sh
./build/frostpedal --selftest
node ../FrostSuite/tools/suite-check.mjs --only FrostPedal | tail -1
