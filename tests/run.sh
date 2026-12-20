#!/bin/sh
# Builds and runs the tests of the sound. With the folder of Junk Synth as an argument,
# also compares with the original: sh tests/run.sh ../junk-synth
set -e
cd "$(dirname "$0")/.."
mkdir -p build
CXX="${CXX:-g++}"
FLAGS="-O2 -Wall -Wextra"
$CXX $FLAGS -std=c++11 -c src/dsp/vagary.cpp -o build/port.o
if [ -n "$1" ]; then
    $CXX $FLAGS -std=c++20 -DORIGINAL -I"$1/src" tests/test_vagary.cpp build/port.o "$1/src/dsp/wander.cpp" "$1/src/dsp/filter.cpp" -o build/test_vagary
else
    $CXX $FLAGS -std=c++11 tests/test_vagary.cpp build/port.o -o build/test_vagary
fi
./build/test_vagary

$CXX $FLAGS -std=c++11 -pthread tests/test_ears.cpp src/el13/Ears.cpp -o build/test_ears
./build/test_ears
