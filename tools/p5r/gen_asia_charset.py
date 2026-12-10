#!/usr/bin/env python3
"""Generate a C++ glyph decoder from the user's P5R_CHS.tsv encoding table."""

import argparse
from hashlib import sha256
from pathlib import Path

TABLE_SIZE = 29_975
TABLE_SHA256 = "f29402d9813794ffa13cdbbcee07f044389a9fb6057554564eccd11ab6f2f83b"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("table", type=Path)
    parser.add_argument("header", type=Path)
    args = parser.parse_args()
    table = args.table.read_bytes().replace(b"\r\n", b"\n")
    if len(table) != TABLE_SIZE or sha256(table).hexdigest() != TABLE_SHA256:
        parser.error("P5R_CHS.tsv does not match the pinned size and SHA-256 (with LF line endings)")
    cells = [cell.strip().removesuffix("\ufe0e")
             for line in table.decode("utf-8-sig").splitlines()
             for cell in line.split("\t")]
    if not cells or any(len(cell) > 1 for cell in cells):
        raise ValueError("Expected one glyph per cell in P5R_CHS.tsv")

    glyphs = []
    for cell in cells:
        glyph = "" if cell in {"", "*"} else cell
        glyphs.append('"' + "".join(f"\\x{byte:02x}" for byte in glyph.encode()) + '"')
    rows = ["    " + ", ".join(glyphs[i:i + 8]) + "," for i in range(0, len(glyphs), 8)]
    args.header.write_text(
        "#pragma once\n#include <cstdint>\n#include <iterator>\n#include <string_view>\n\n"
        "namespace p5r_asia {\ninline constexpr std::string_view Glyphs[] = {\n"
        + "\n".join(rows) + "\n};\n"
        "inline std::string_view Glyph(uint32_t index) {\n"
        "    return index < std::size(Glyphs) ? Glyphs[index] : std::string_view{};\n"
        "}\n}\n",
        encoding="utf-8", newline="\n",
    )


if __name__ == "__main__":
    main()
