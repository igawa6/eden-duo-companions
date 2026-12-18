#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 igawa6
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the package metadata bound shared by the builder and compact_zip.py."""
import json
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))

import build_dualscreen_package as b

MIB = 1024 * 1024
TITLE = "0100000000000001"

assert b.effective_min_runtime(None, None) == 0
assert b.effective_min_runtime({"min_runtime": 11}, {"min_runtime": 13}) == 13
assert b.effective_min_runtime({"min_runtime": "27"}, {"format": 1}) == 27
assert b.effective_min_runtime({"min_runtime": None}, None) == 0
for bad in (-1, 11.5, "11a", "", [11], {"v": 11}, True, 99999999999):
    assert b.effective_min_runtime({"min_runtime": bad}, None) == b.UNKNOWN_RUNTIME, bad

assert b.is_metadata_member("package.json")
assert b.is_metadata_member("dualscreen/manifest.json")
assert b.is_metadata_member("dualscreen/data.json")
assert b.is_metadata_member("dualscreen/0123456789ABCDEF.json")
assert not b.is_metadata_member("dualscreen/ASSETS.provenance.json")
assert not b.is_metadata_member("dualscreen/sub/data.json")


def refused(sizes, manifest, package):
    try:
        b.check_metadata_sizes(sizes, manifest, package)
    except b.PackageError:
        return True
    return False


assert not refused({"dualscreen/manifest.json": 4 * MIB}, {}, {})
assert refused({"dualscreen/manifest.json": 4 * MIB + 1}, {}, {"min_runtime": 26})
assert not refused({"dualscreen/manifest.json": 8 * MIB}, {}, {"min_runtime": 27})
assert refused({"dualscreen/manifest.json": 8 * MIB + 1}, {}, {"min_runtime": 27})
assert refused({"dualscreen/0123456789ABCDEF.json": 5 * MIB}, {}, {"min_runtime": 26})
assert refused({"dualscreen/manifest.json": 5 * MIB}, {"min_runtime": 27}, {"min_runtime": 26})
assert not refused({"dualscreen/manifest.json": 5 * MIB}, {"min_runtime": 26}, {"min_runtime": 27})


def manifest(pad, min_runtime=None):
    value = {"format": 1, "title_id": TITLE, "name": "Cap", "pages": [{"id": "p", "widgets": []}]}
    if min_runtime is not None:
        value["min_runtime"] = min_runtime
    value["_pad"] = [[1, 2, 3, 4]] * pad
    return value


def build(work, value, min_runtime):
    package = work / "pkg"
    (package / "dualscreen").mkdir(parents=True, exist_ok=True)
    (package / "dualscreen" / "manifest.json").write_text(json.dumps(value), encoding="utf-8")
    try:
        return b.build_package(package, work / "out", "1.0.0", min_runtime=min_runtime)
    except b.PackageError:
        return None


def compact_zip(archive):
    return subprocess.run(
        [sys.executable, str(TOOLS / "compact_zip.py"), str(archive)],
        capture_output=True,
        text=True,
        check=False,
    ).returncode


with tempfile.TemporaryDirectory() as temporary:
    work = Path(temporary)
    grown = manifest(5 * MIB // 10)
    assert len(b.compact_json(grown)) > 4 * MIB
    assert len(json.dumps(grown, indent=1).encode()) > len(b.compact_json(grown))

    small = manifest(3 * MIB // 10, 11)
    assert len(json.dumps(small, indent=1).encode()) > 4 * MIB
    archive = build(work, small, None)
    assert archive is not None, "an indented manifest over 4 MiB that ships under 4 MiB is refused"
    with zipfile.ZipFile(archive) as z:
        assert json.loads(z.read("package.json"))["min_runtime"] == 11
    assert compact_zip(archive) == 0

    assert build(work, grown, 26) is None
    archive = build(work, grown, 27)
    assert archive is not None
    assert compact_zip(archive) == 0

    archive = build(work, manifest(5 * MIB // 10, 27), None)
    assert archive is not None
    with zipfile.ZipFile(archive) as z:
        assert json.loads(z.read("package.json"))["min_runtime"] == 27
        items = [(info, z.read(info.filename)) for info in z.infolist()]
    stale = work / "stale.dsmod.zip"
    with zipfile.ZipFile(stale, "w") as z:
        for info, data in items:
            if info.filename == "package.json":
                z.writestr(info, json.dumps({**json.loads(data), "min_runtime": 26}).encode())
            else:
                z.writestr(info, data)
    assert compact_zip(stale) != 0, "package.json must declare 27 when a file is over 4 MiB"

    assert build(work, manifest(9 * MIB // 10, 27), None) is None

print("metadata cap: ok")
