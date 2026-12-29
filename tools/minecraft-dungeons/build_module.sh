#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the Minecraft Dungeons companion module for android-arm64-v8a (stripped) with the Android NDK, without CMake.
# The CMake target `dsmod-mcd` in native/modules/CMakeLists.txt builds the same sources.
#
#   ANDROID_NDK=<ndk root> EDEN_SOURCE_ROOT=<Eden Duo checkout> tools/minecraft-dungeons/build_module.sh [output dir]
#
# EDEN_SOURCE_ROOT is the Eden Duo checkout (or any tree with src/core/mods/dsmod_module_abi.h and
# src/core/mods/modules/dsmod_module_sdk.h). The output dir defaults to ./build/minecraft-dungeons; the module is
# <output dir>/01006C100EC08000.so.
set -euo pipefail
: "${ANDROID_NDK:?set ANDROID_NDK to the NDK root}"
: "${EDEN_SOURCE_ROOT:?set EDEN_SOURCE_ROOT to the Eden Duo checkout}"
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "$HERE/../../native/modules" && pwd)
OUT=${1:-build/minecraft-dungeons}
BIN=""
for h in linux-x86_64 windows-x86_64 darwin-x86_64; do
    [ -d "$ANDROID_NDK/toolchains/llvm/prebuilt/$h/bin" ] && BIN=$ANDROID_NDK/toolchains/llvm/prebuilt/$h/bin
done
[ -n "$BIN" ] || { echo "no NDK toolchain under $ANDROID_NDK" >&2; exit 1; }
EXE=""; [ -f "$BIN/llvm-strip.exe" ] && EXE=.exe
CXX="$BIN/aarch64-linux-android24-clang++"; [ -f "$CXX.cmd" ] && CXX="$CXX.cmd"
mkdir -p "$OUT"
cat > "$OUT/01006C100EC08000.exports" <<'X'
{ global: eden_dsmod_get_module; eden_dsmod_get_extensions; eden_dsmod_get_font_extensions; eden_dsmod_get_data_extensions; local: *; };
X
"$CXX" -std=c++20 -O2 -shared -fPIC -fvisibility=hidden -Wall -Wextra \
    "-Wl,--version-script=$OUT/01006C100EC08000.exports" "-I$EDEN_SOURCE_ROOT/src" "-I$SRC" \
    "$SRC/01006C100EC08000.cpp" "$SRC/mcd_ue.cpp" "$SRC/mcd_art.cpp" "$SRC/mcd_pak.cpp" "$SRC/mcd_tex.cpp" \
    "$SRC/mcd_font.cpp" "$SRC/mcd_hide.cpp" "$SRC/mcd_map.cpp" "$SRC/mcd_mapview.cpp" "$SRC/mcd_loading_art.cpp" \
    -o "$OUT/01006C100EC08000.so" -static-libstdc++ -Wl,-z,max-page-size=16384
"$BIN/llvm-strip$EXE" --strip-all "$OUT/01006C100EC08000.so"
ls -l "$OUT/01006C100EC08000.so"
