#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds and runs the DRAGON QUEST XI S host tests with a plain g++ (no cmake). usage: host_test.sh <zstd lib folder> <out dir>
set -euo pipefail
zstd="${1:?zstd lib folder}"; out="${2:?out dir}"; mods="$(cd "$(dirname "$0")/../../native/modules" && pwd)"; mkdir -p "$out"; cd "$mods"
inc=(-I. -I"$zstd" -I"$zstd/common" -DZSTD_DISABLE_ASM=1 -DZSTD_MULTITHREAD=0 -O1); objs=()
one() { "$@" || touch "$out/failed"; }; rm -f "$out/failed"
for f in common/entropy_common common/error_private common/fse_decompress common/zstd_common common/xxhash decompress/huf_decompress; do
  one gcc "${inc[@]}" -w -c "$zstd/$f.c" -o "$out/$(basename $f).o" & objs+=("$out/$(basename $f).o")
done
one gcc "${inc[@]}" -Wall -Wextra -c dq11_lz5.c -o "$out/lz5.o" & objs+=("$out/lz5.o")
for f in battle bestiary browse font goal helper ink items live pak party pickups quests recipes sprite tex ui world; do one g++ -std=c++20 "${inc[@]}" -Wall -Wextra -c dq11_$f.cpp -o "$out/$f.o" & objs+=("$out/$f.o"); done
wait; [ ! -e "$out/failed" ]
test_one() { g++ -std=c++20 "${inc[@]}" -Wall -Wextra dq11_${1}_test.cpp "${objs[@]}" -static -o "$out/$1.exe" && "$out/$1.exe" && echo "$1 passed"; }
for t in battle bestiary browse goal helper items live lz5 tex pak party pickups quests recipes sprite ui world; do one test_one $t & done
wait; [ ! -e "$out/failed" ]
