#!/bin/sh
# From Git Bash on Windows, after scripts/build.sh. Needs Rack, but does not start it.
set -e
cd "$(dirname "$0")/.."
RACK="${RACK:-/c/Program Files/VCV/Rack2Free}"
mkdir -p build
MSYS_NO_PATHCONV=1 wsl -d Debian --cd "$(pwd -W)" -- x86_64-w64-mingw32-g++-posix -std=c++11 -O2 -march=nehalem -D_USE_MATH_DEFINES -Wno-unused-parameter \
    -Itools/Rack-SDK/include -Itools/Rack-SDK/dep/include tests/test_module.cpp -o build/test_module.exe -Ltools/Rack-SDK -lRack -static-libstdc++
cp dist/Symbiant/plugin.dll build/plugin.dll
cd build
PATH="$RACK:$PATH"
./test_module.exe > sockets.txt & sockets=$!
./test_module.exe ../dist/Symbiant/presets/Vagary/*.vcvm > presets.txt & presets=$!
result=0
wait $sockets || result=1
wait $presets || result=1
cat sockets.txt presets.txt
exit $result
