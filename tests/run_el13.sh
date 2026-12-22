#!/bin/sh
# From Git Bash on Windows: sh tests/run_el13.sh <temporary folder>
# Makes a trial build in build/trial, and puts EL13 through its paces in a Rack of its own. Then builds it again without the
# trial's buttons: dist/Symbiant is then the plugin with EL13. The published plugin, without EL13, is what scripts/build.sh makes.
set -e
cd "$(dirname "$0")/.."
debian() { MSYS_NO_PATHCONV=1 wsl -d Debian --cd "$(pwd -W)" -- "$@"; }
touch src/El13Module.cpp
debian sh scripts/build_el13.sh EXTRA_CXXFLAGS=-DEL13_TRIAL > build/trial.txt 2>&1 || { tail -30 build/trial.txt; exit 1; }
rm -rf build/trial
mkdir -p build/trial
cp -r dist/Symbiant build/trial/
touch src/El13Module.cpp
debian sh scripts/build_el13.sh > build/real.txt 2>&1 || { tail -30 build/real.txt; exit 1; }
grep -q "player turns" dist/Symbiant/plugin.dll && { echo "the trial's buttons are in the real plugin"; exit 1; }
python tests/el13_trial.py "$1"
