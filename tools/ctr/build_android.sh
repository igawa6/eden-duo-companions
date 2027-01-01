#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the Crash Team Racing Nitro-Fueled module for Android arm64 and its .dsmod.zip.
# usage: build_android.sh <eden-duo checkout> <out dir> [version]
set -euo pipefail
sdk="${1:?eden-duo checkout}"; out="${2:?out dir}"; version="${3:-1.1.0}"
here="$(cd -- "$(dirname -- "$0")" && pwd)"; repo="$(cd "$here/../.." && pwd)"; mods="$repo/native/modules"
ndk="${ANDROID_NDK:-$(ls -d "$HOME"/Library/Android/sdk/ndk/* 2>/dev/null | sort -V | tail -1)}"
host_tag=$(ls "$ndk/toolchains/llvm/prebuilt" | head -1)
cxx="$ndk/toolchains/llvm/prebuilt/$host_tag/bin/aarch64-linux-android24-clang++"
strip="$ndk/toolchains/llvm/prebuilt/$host_tag/bin/llvm-strip"
mkdir -p "$out/obj"
common=(-std=c++20 -O2 -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections -I"$sdk/src" -I"$sdk/externals/bc_decoder" -I"$mods"
        -ffile-prefix-map="$repo"=companions -ffile-prefix-map="$sdk"=runtime)
"$cxx" "${common[@]}" -w -c "$sdk/externals/bc_decoder/bc_decoder.cpp" -o "$out/obj/bc.o"
objs=("$out/obj/bc.o"); pids=()
for f in 0100F9F00C696000 ctr_reader ctr_hub ctr_hub_art ctr_art ctr_alchemy ctr_lzma; do
  "$cxx" "${common[@]}" -Wall -Wextra -Wno-range-loop-construct -c "$mods/$f.cpp" -o "$out/obj/$f.o" & pids+=($!)
  objs+=("$out/obj/$f.o")
done
for p in "${pids[@]}"; do wait "$p"; done
so="$out/0100F9F00C696000.so"
"$cxx" -shared -static-libstdc++ -Wl,--gc-sections -Wl,--no-undefined -o "$so" "${objs[@]}" -llog
"$strip" --strip-all "$so"
# 1.0.15, then the older releases that get the "update required" page (build ids as the release build lists them)
ids=(); while read -r id; do ids+=(--build-id "$id"); done \
  < <(sed -n '/^if want ctr; then/,/^fi/p' "$repo/tools/build_release.sh" | grep -oE -- '--build-id [0-9A-F]{16}' | cut -d' ' -f2)
[ "${#ids[@]}" -gt 0 ] || { echo "no build ids in build_release.sh" >&2; exit 1; }
python3 "$repo/tools/build_dualscreen_package.py" --package "$repo/packages/CrashTeamRacingNitroFueled" --output "$out" --version "$version" \
  --module android-arm64-v8a="$so" "${ids[@]}" --min-runtime 18
