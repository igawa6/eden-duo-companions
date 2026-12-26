#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the DRAGON QUEST XI S module for Android arm64 and its .dsmod.zip.
# usage: build_android.sh <eden-duo checkout> <zstd lib folder> <out dir> [version]     (ANDROID_NDK: the NDK)
set -euo pipefail
sdk="${1:?eden-duo checkout}"; zstd="${2:?zstd lib folder}"; out="${3:?out dir}"; version="${4:-1.0.1}"
here="$(cd -- "$(dirname -- "$0")" && pwd)"; repo="$(cd "$here/../.." && pwd)"; mods="$repo/native/modules"
bin="$(ls -d "${ANDROID_NDK:?}"/toolchains/llvm/prebuilt/*/bin | head -1)"; triple=--target=aarch64-linux-android24
mkdir -p "$out/obj"; objs=()
common=(-O2 -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections -I"$sdk/src" -I"$mods" -I"$zstd" -I"$zstd/common"
        -DZSTD_DISABLE_ASM=1 -DZSTD_MULTITHREAD=0 -ffile-prefix-map="$repo"=companions -ffile-prefix-map="$sdk"=runtime -ffile-prefix-map="$zstd"=zstd)
for f in common/entropy_common common/error_private common/fse_decompress common/zstd_common common/xxhash decompress/huf_decompress; do
  o="$out/obj/$(basename $f).o"; "$bin/clang" $triple "${common[@]}" -w -c "$zstd/$f.c" -o "$o"; objs+=("$o")
done
"$bin/clang" $triple "${common[@]}" -Wall -Wextra -Werror -c "$mods/dq11_lz5.c" -o "$out/obj/dq11_lz5.o"; objs+=("$out/obj/dq11_lz5.o")
for f in 01006C300E9F0000 dq11_battle dq11_bestiary dq11_browse dq11_font dq11_goal dq11_helper dq11_ink dq11_items dq11_live dq11_pak dq11_party dq11_pickups dq11_quests dq11_recipes dq11_sprite dq11_tex dq11_ui dq11_world; do
  "$bin/clang++" $triple -std=c++20 "${common[@]}" -Wall -Wextra -Werror -c "$mods/$f.cpp" -o "$out/obj/$f.o"; objs+=("$out/obj/$f.o")
done
"$bin/clang++" $triple -shared -static-libstdc++ -Wl,--gc-sections -Wl,--no-undefined -o "$out/01006C300E9F0000.so" "${objs[@]}" -llog
"$bin/llvm-strip" --strip-all "$out/01006C300E9F0000.so"
python3 "$repo/tools/build_dualscreen_package.py" --package "$repo/packages/DragonQuestXIS" --output "$out" --version "$version" \
  --module android-arm64-v8a="$out/01006C300E9F0000.so" --build-id 1719AABFA5EAE42B --min-runtime 22
