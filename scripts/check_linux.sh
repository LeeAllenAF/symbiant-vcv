#!/bin/sh
# Whether the sources also compile for Linux, without making a plugin of them.
cd "$(dirname "$0")/.."
result=0
for f in src/*.cpp src/dsp/*.cpp src/el13/*.cpp; do
    nice g++ -std=c++11 -Wall -Wextra -Wno-unused-parameter -fPIC -march=nehalem -DEL13 \
        -Itools/Rack-SDK/include -Itools/Rack-SDK/dep/include -fsyntax-only "$f" || result=1
done
[ $result = 0 ] && echo "Compiles for Linux."
exit $result
