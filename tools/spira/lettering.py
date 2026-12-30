"""Bake grayscale glyph coverage for the two open fonts, without system font fallback."""
import sys
from pathlib import Path
from PIL import ImageFont

from fetch_fonts import FONT_DIR

faces = [
    ("body", "barlowsemicondensed/BarlowSemiCondensed-Medium.ttf", [24, 28, 31, 34, 38]),
    ("strong", "barlowsemicondensed/BarlowSemiCondensed-SemiBold.ttf", [23, 26, 29, 32, 36, 40, 46, 54]),
    ("display", "spectral/Spectral-MediumItalic.ttf", [39, 47, 55, 71, 80]),
    ("title", "spectral/Spectral-MediumItalic.ttf", [174]),
]

def bake(path):
    path.mkdir(parents=True, exist_ok=True)
    with (path / "glyphs.h").open("w") as h, (path / "glyphs.cpp").open("w") as c:
        h.write('#pragma once\n#include <cstdint>\nnamespace spira::ui {\n'
                'struct Glyph { int x, y, w, h, advance; unsigned offset; };\n'
                'struct Face { int size; const Glyph *glyphs; };\n'
                'extern const uint8_t coverage[];\n')
        c.write('#include "glyphs.h"\nnamespace spira::ui {\n')
        data = bytearray()
        for role, name, sizes in faces:
            for size in sizes:
                font = ImageFont.truetype(str(FONT_DIR / name), size)
                key = f"{role}{size}"
                h.write(f"extern const Face {key};\n")
                c.write("static constexpr Glyph chars_"+key+"[] = {\n")
                for i in range(32, 127):
                    if role == "title" and chr(i) not in "X-2":
                        c.write("{0,0,0,0,0,0},\n")
                        continue
                    mask, (x,y) = font.getmask2(chr(i), mode="L", anchor="ls")
                    w, r = mask.size
                    values = [x, y, w, r, round(font.getlength(chr(i))*64), len(data)]
                    c.write("{" + ",".join(map(str, values)) + "},\n")
                    data.extend(bytes(mask))
                c.write("};\nconst Face "+key+"{"+str(size)+", chars_"+key+"};\n")
        c.write("const uint8_t coverage[] = {\n")
        for i in range(0,len(data),80):
            c.write(",".join(map(str, data[i:i+80]))+",\n")
        c.write('};\n}\n')
        h.write('}\n')

if __name__ == '__main__':
    bake(Path(sys.argv[1]))
