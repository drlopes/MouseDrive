#!/bin/bash
# Runs the real plugin code against a simulated car and camera, then rehearses its startup.
# Needs what build.sh needs, plus 64-bit Wine (set WINE if it is not on the PATH).
set -euo pipefail
cd "$(dirname "$0")"
./build.sh
WINE=${WINE:-$(command -v wine64 || command -v wine || echo /usr/lib/wine/wine64)}
run() { env -i HOME="$HOME" PATH=/usr/bin:/bin WINEDEBUG=-all WINEPREFIX="$prefix" "$WINE" "$@"; }
prefix=${WINEPREFIX:-$PWD/build/wine}
CXX=${CXX:-x86_64-w64-mingw32-g++}
flags="-std=c++23 -O2 -mms-bitfields -fno-strict-aliasing -include shim.hpp -Ibuild/sdk -DRED4EXT_STATIC_LIB -ffunction-sections -Wl,--gc-sections -w -static"
mkdir -p build/test build/start

echo "== driving"
$CXX $flags -o build/test/test.exe sim/test.cpp build/sdk.o
run build/test/test.exe

echo "== startup"
$CXX $flags -shared -o build/start/RED4ext.dll sim/red4ext.cpp
x86_64-w64-mingw32-gcc -O2 -w -o build/start/host.exe sim/host.c
cp build/MouseDrive.dll build/start/
(cd build/start && run host.exe)
