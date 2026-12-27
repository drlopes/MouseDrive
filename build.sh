#!/bin/bash
# Builds the plugin and dist/MouseDrive-<version>.zip, ready for Vortex.
# Needs: mingw-w64 with C++23 (GCC 13+), patch, zip.
set -euo pipefail
cd "$(dirname "$0")"
version=$(sed -n 's/.*Log("MouseDrive \([0-9.]*\)").*/\1/p' src/plugin.cpp)
[ -d deps/RED4ext.SDK/include ] || git submodule update --init

# The SDK targets MSVC, so mingw gets a patched copy. The submodule itself stays untouched.
rm -rf build; mkdir -p build/sdk dist
cp -r deps/RED4ext.SDK/include/RED4ext build/sdk/
cp -r deps/compat/. build/sdk/
patch -s -p1 -d build/sdk < deps/mingw.patch

CXX=${CXX:-x86_64-w64-mingw32-g++}
flags="-std=c++23 -O2 -mms-bitfields -fno-strict-aliasing -include shim.hpp -Ibuild/sdk -DRED4EXT_STATIC_LIB -ffunction-sections -fdata-sections -w"
$CXX $flags -c src/plugin.cpp -o build/plugin.o
$CXX $flags -c src/sdk.cpp -o build/sdk.o
$CXX -shared -static -s -Wl,--gc-sections -o build/MouseDrive.dll build/plugin.o build/sdk.o -luser32

cp -r mod build/package
cp build/MouseDrive.dll build/package/red4ext/plugins/MouseDrive/
cp LICENSE build/package/red4ext/plugins/MouseDrive/LICENSE.txt
rm -f "dist/MouseDrive-$version.zip"
(cd build/package && zip -qr "../../dist/MouseDrive-$version.zip" r6 red4ext)
echo "dist/MouseDrive-$version.zip"
