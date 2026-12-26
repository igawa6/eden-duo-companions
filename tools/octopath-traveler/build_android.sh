#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the OCTOPATH TRAVELER module for Android arm64 and its .dsmod.zip.
# usage: build_android.sh <eden-duo checkout> <out dir> [version]
set -euo pipefail
sdk="${1:?eden-duo checkout}"; out="${2:?out dir}"; version="${3:-1.0.0}"
here="$(cd -- "$(dirname -- "$0")" && pwd)"; repo="$(cd "$here/../.." && pwd)"; mods="$repo/native/modules"
ndk="${ANDROID_NDK:-$(ls -d "$HOME"/Library/Android/sdk/ndk/* 2>/dev/null | sort -V | tail -1)}"
host_tag=$(ls "$ndk/toolchains/llvm/prebuilt" | head -1)
cxx="$ndk/toolchains/llvm/prebuilt/$host_tag/bin/aarch64-linux-android24-clang++"
strip="$ndk/toolchains/llvm/prebuilt/$host_tag/bin/llvm-strip"
mkdir -p "$out/obj"
common=(-std=c++20 -O2 -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections -I"$sdk/src" -I"$sdk/externals/bc_decoder" -I"$mods"
        -ffile-prefix-map="$repo"=companions -ffile-prefix-map="$sdk"=runtime)
objs=("$out/obj/bc.o"); jobs=()
"$cxx" "${common[@]}" -w -c "$sdk/externals/bc_decoder/bc_decoder.cpp" -o "$out/obj/bc.o" & jobs+=($!)
for f in 010057D006492000 ot1_area ot1_data ot1_files ot1_map ot1_pages ot1_reader ot1_tales ot1_touch ffr_draw; do
  "$cxx" "${common[@]}" -Wall -Wextra -c "$mods/$f.cpp" -o "$out/obj/$f.o" & jobs+=($!)
  objs+=("$out/obj/$f.o")
done
for j in "${jobs[@]}"; do wait "$j"; done
"$cxx" -shared -static-libstdc++ -Wl,--gc-sections -Wl,--no-undefined -o "$out/010057D006492000.so" "${objs[@]}" -llog
"$strip" --strip-all "$out/010057D006492000.so"
python3 "$repo/tools/build_dualscreen_package.py" --package "$repo/packages/OctopathTraveler" --output "$out" --version "$version" \
  --module android-arm64-v8a="$out/010057D006492000.so" --build-id 67DACC049CEEE8585B1583336C565B4300000000000000000000000000000000 --min-runtime 25
