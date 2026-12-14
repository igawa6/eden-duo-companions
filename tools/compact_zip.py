#!/usr/bin/env python3
"""Rewrite dualscreen/manifest.json compactly inside a .dsmod.zip, in place.

build_dualscreen_package.py writes the manifest indented (readable, stable diffs). Eden Duo reads
package metadata up to 4 MiB, or 8 MiB when the package declares min_runtime 27, so release
archives carry the manifest without whitespace. This is the final gate: package.json, the
manifest and the per-build data files are checked against that bound, with min_runtime read as
the runtime reads it, and a file over 4 MiB also needs package.json to declare min_runtime 27.
The JSON value is unchanged (checked), and every other member is copied byte for byte with its
original name, order, timestamp and attributes.

    compact_zip.py <archive.dsmod.zip> [<archive.dsmod.zip> ...]
"""
import io
import json
import sys
import zipfile

from build_dualscreen_package import (
    PackageError,
    check_metadata_sizes,
    compact_json,
    is_metadata_member,
)

MANIFEST = "dualscreen/manifest.json"


def compact(path: str) -> int:
    with zipfile.ZipFile(path) as zin:
        items = [(info, zin.read(info.filename)) for info in zin.infolist()]
    out = io.BytesIO()
    size = -1
    manifest = None
    package = None
    sizes = {}
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as zout:
        for info, data in items:
            if info.filename == MANIFEST:
                manifest = json.loads(data)
                data = compact_json(manifest)
                assert json.loads(data) == manifest
                size = len(data)
            elif info.filename == "package.json":
                package = json.loads(data)
            if is_metadata_member(info.filename):
                sizes[info.filename] = len(data)
            zi = zipfile.ZipInfo(info.filename, date_time=info.date_time)
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = info.external_attr
            zout.writestr(zi, data)
    if size < 0:
        raise SystemExit(f"{path}: no {MANIFEST}")
    try:
        check_metadata_sizes(sizes, manifest, package)
    except PackageError as exc:
        raise SystemExit(f"{path}: {exc}") from exc
    with open(path, "wb") as f:
        f.write(out.getvalue())
    return size


def main(argv):
    if not argv:
        raise SystemExit(__doc__)
    for path in argv:
        print(f"{path}: {MANIFEST} {compact(path)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
