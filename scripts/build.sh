#!/bin/sh
# Builds the Windows plugin from Debian or Ubuntu (WSL is fine) into dist/.
#   sudo apt install make jq zstd g++-mingw-w64-x86-64-posix
set -e
cd "$(dirname "$0")/.."
T=x86_64-w64-mingw32
exec nice make -j4 CC=$T-gcc-posix CXX=$T-g++-posix STRIP=$T-strip "${@:-dist}"
