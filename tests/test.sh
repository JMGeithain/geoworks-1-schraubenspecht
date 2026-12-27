#!/bin/sh
# Emulator-Tests: sh tests/test.sh [langsame Tests: alles]
# (wie build.sh, dazu die Python-Pakete unicorn und pillow)
set -eu
cd "$(dirname "$0")/.."
CDEFS=-dTEST sh build.sh
mkdir -p out/test; cp out/specht.com out/specht.map out/test/
sh build.sh                             # wieder das richtige Programm
python3 -u tests/run_tests.py out/test/specht.com out/test/specht.map app/daten.bin out/test "$@"
