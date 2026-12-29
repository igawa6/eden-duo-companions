#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the Breath of the Wild companion's own captions, one message file per language.

    tools/botw/build_text.py [--check]

Reads tools/botw/companion_text.json ({"<caption>": {"en": "...", "es": "..."}}) and writes
packages/BreathOfTheWild/dualscreen/assets/text/<language>.msbt, which the manifest reads as
"msbt:ui#<caption>". To add a language: add its texts here, then point its "msbt_lang" entries
in the manifest at the new file. --check only verifies that files and manifest are up to date.
"""
import json
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
PACKAGE = ROOT / "packages/BreathOfTheWild/dualscreen"


def section(magic, body):
    return magic + struct.pack("<I8x", len(body)) + body + b"\xab" * (-len(body) % 16)


def msbt(texts):
    labels, table, data = b"", b"", b""
    for index, (label, text) in enumerate(texts.items()):
        labels += bytes([len(label)]) + label.encode("ascii") + struct.pack("<I", index)
        table += struct.pack("<I", 4 + 4 * len(texts) + len(data))
        data += (text + "\0").encode("utf-16-le")
    body = section(b"LBL1", struct.pack("<III", 1, len(texts), 12) + labels)
    body += section(b"TXT2", struct.pack("<I", len(texts)) + table + data)
    header = b"MsgStdBn\xff\xfe" + struct.pack("<HBBHHI10x", 0, 1, 3, 2, 0, 0x20 + len(body))
    return header + body


def main():
    source = json.loads((pathlib.Path(__file__).parent / "companion_text.json").read_text("utf-8"))
    manifest = (PACKAGE / "manifest.json").read_text("utf-8")
    used = set(re.findall(r'"msbt:ui#([a-z0-9_]+)"', manifest))
    languages = {pair[0] for pair in json.loads(manifest)["msbt_lang"].values()}
    errors = [f"caption not in companion_text.json: {k}" for k in sorted(used - source.keys())]
    errors += [f"caption not used by the manifest: {k}" for k in sorted(source.keys() - used)]
    for language in sorted(languages):
        missing = [k for k, v in source.items() if not v.get(language)]
        errors += [f"{language}: no text for {k}" for k in missing]
        if missing:
            continue
        path = PACKAGE / "assets/text" / f"{language}.msbt"
        data = msbt({k: v[language] for k, v in source.items()})
        if "--check" in sys.argv[1:]:
            if not path.exists() or path.read_bytes() != data:
                errors.append(f"out of date: {path.relative_to(ROOT)}")
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    print("\n".join(errors) or f"{len(source)} captions, languages: {', '.join(sorted(languages))}")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
