"""Prepare the monochrome title watermark as a four-bit opacity mask."""
from pathlib import Path
import sys
from PIL import Image, ImageOps

source = ImageOps.invert(Image.open(sys.argv[1]).convert("L"))
bounds = source.point(lambda p: 255 if p > 16 else 0).getbbox()
mask = source.crop(bounds)
mask = mask.resize((256, round(mask.height * 256 / mask.width)), Image.Resampling.LANCZOS)
pixels = mask.tobytes()
packed = bytes((a & 240) | (b >> 4) for a, b in zip(pixels[::2], pixels[1::2]))
lines = [f"constexpr int kLogoW = {mask.width}, kLogoH = {mask.height};",
         "constexpr unsigned char kLogoMask[] = {"]
for i in range(0, len(packed), 32):
    lines.append("    " + ",".join(str(p) for p in packed[i:i+32]) + ",")
lines.append("};")
Path(sys.argv[2]).write_text("\n".join(lines) + "\n")
