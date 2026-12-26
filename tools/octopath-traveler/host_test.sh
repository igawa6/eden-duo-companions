#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds and runs the OCTOPATH TRAVELER module's tests on a PC with g++ (no cmake). With a dumped romfs it also draws the pages.
# usage: host_test.sh <eden-duo checkout> <out dir> [romfs folder]
# (Windows: run from Git Bash with MSYS2's ucrt64 g++ on PATH, e.g. PATH=/c/msys64/ucrt64/bin:$PATH.)
set -euo pipefail
sdk="${1:?eden-duo checkout}"; out="${2:?out dir}"; romfs="${3:-}"
here="$(cd -- "$(dirname -- "$0")" && pwd)"; mods="$(cd "$here/../../native/modules" && pwd)"
mkdir -p "$out"; cd "$mods"
flags=(-std=c++20 -O2 -g -I"$sdk/src" -I"$sdk/externals/bc_decoder" -I.)
pids=()
for f in ot1_files ot1_reader ot1_data ot1_area ot1_tales ot1_touch ot1_map ot1_pages ffr_draw 010057D006492000 010057D006492000_test; do
  g++ "${flags[@]}" -Wall -Wextra -c $f.cpp -o "$out/$f.o" & pids+=($!)
done
[ -f "$out/bc.o" ] || { g++ "${flags[@]}" -w -c "$sdk/externals/bc_decoder/bc_decoder.cpp" -o "$out/bc.o" & pids+=($!); }
for p in "${pids[@]}"; do wait "$p"; done
g++ -static -o "$out/ot1_test" "$out"/*.o
# Without the game's files and with them (which also draws $out/*.pam), at the same time.
"$out/ot1_test" > "$out/plain.log" 2>&1 & plain=$!
bad=0
if [ -n "$romfs" ]; then OT1_ROMFS="$romfs" OT1_OUT="$out" "$out/ot1_test" || bad=1; fi
wait "$plain" || bad=1
cat "$out/plain.log"; exit "$bad"
