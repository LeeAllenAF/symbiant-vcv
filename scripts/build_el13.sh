#!/bin/sh
# Like build.sh, but with EL13, which the published plugin does not have yet. The plugin comes to the folder dist/Symbiant:
# copy that into Rack's plugins folder. There is no .vcvplugin of it, so that none is published by mistake.
set -e
cd "$(dirname "$0")/.."
sh scripts/build.sh dist EL13=1 "$@"
rm -f dist/*.vcvplugin
jq --slurpfile el13 src/el13/manifest.json '.modules += $el13' plugin.json > dist/Symbiant/plugin.json
