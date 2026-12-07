#!/bin/bash
# SPDX-FileCopyrightText: Copyright 2026 jadesigns.
# SPDX-License-Identifier: GPL-3.0-or-later
# One command for the whole Star Ocean: The Second Story R package:
#   tools/so2r/make_package.sh [/path/to/eden-duo] [--region us|hk] [--diag]
#   GAMES output: dist/<TITLE>-<Name>-<version>[-diag].dsmod.zip
# 1. regenerate the pages, 2. build the native module (clang + lld, no NDK),
# 3. pack everything with the repository's package builder.
# The code patch (dualscreen/plans/) is not rebuilt here: see tools/so2r/hidehud/build_plan.py.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"

REGION=us
KIND=release
ARGS=()
while [ "$#" -gt 0 ]; do
  case "$1" in
    --region=*) REGION=${1#*=} ;;
    --region) shift; REGION=${1:-} ;;
    --hk) REGION=hk ;;
    --diag) KIND=diag ;;
    *) ARGS+=("$1") ;;
  esac
  shift
done
set -- "${ARGS[@]}"

case "$REGION" in
  us)
    TITLE=010065301A2E0000
    BUILD=D214BA64D902AEDA
    PKG=packages/StarOceanTheSecondStoryR
    NAME=StarOceanTheSecondStoryR
    ;;
  hk)
    TITLE=0100C5601A2E2000
    BUILD=E133BB0DDC051598
    PKG=packages/StarOceanTheSecondStoryRHK
    NAME=StarOceanTheSecondStoryRHK
    ;;
  *) echo "region must be us or hk" >&2; exit 1 ;;
esac

EDEN=${1:-${EDEN_SOURCE_ROOT:-$HOME/eden-duo}}
VERSION=$(python3 -c "import json;print(json.load(open('$PKG/package.json'))['version'])")
MINRT=$(python3 -c "import json;print(json.load(open('$PKG/package.json'))['min_runtime'])")
# no pictures are generated or shipped: every picture comes from the player's game files
[ -f "$PKG/dualscreen/pictures.idx" ] || { echo "missing $PKG/dualscreen/pictures.idx" >&2; exit 1; }
if [ "$KIND" = diag ]; then
  python3 tools/so2r/gen_manifest.py --region "$REGION" --diag
  OUTZIP="dist/$TITLE-$NAME-$VERSION-diag.dsmod.zip"
else
  python3 tools/so2r/gen_manifest.py --region "$REGION"
  OUTZIP="dist/$TITLE-$NAME-$VERSION.dsmod.zip"
fi
tools/so2r/build_module.sh "$EDEN" "$KIND" --region "$REGION"
mkdir -p dist
STAGE=$(mktemp -d)
python3 tools/build_dualscreen_package.py --package "$PKG" --output "$STAGE" \
  --version "$VERSION" --min-runtime "$MINRT" --abi 1 --build-id "$BUILD" \
  --module android-arm64-v8a="build-so2r/$KIND/android-arm64-v8a/$TITLE.so" \
  --module linux-x86_64="build-so2r/$KIND/linux-x86_64/$TITLE.so"
rm -f "$OUTZIP"; mv "$STAGE/$TITLE.dsmod.zip" "$OUTZIP"; rm -rf "$STAGE"
# the generated pages left in the tree are the release ones
[ "$KIND" = diag ] && python3 tools/so2r/gen_manifest.py --region "$REGION"
echo "$OUTZIP"
