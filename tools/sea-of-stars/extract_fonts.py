"""Convert the local v983040 TextMesh Pro bitmap fonts to the MFNT metrics the companion runtime reads."""
from struct import pack, pack_into, unpack_from

from PIL import Image
from make_charts import PATCH, UnityPy, catalog

# TMP 1.1.0 glyph table offsets for the two default Latin bitmap faces.
FACES = {"copy1056": ("Copy1056/copy1056-webfontBitmap", 244),
         "kroeger": ("Kroeger/kroegerBitmap", 240)}


def export_fonts(destination):
    destination.mkdir(parents=True, exist_ok=True)
    index = catalog(PATCH)
    for face, (asset, offset) in FACES.items():
        key = "Assets/TextMesh Pro/Fonts & Materials/Game/Default/" + asset + ".asset"
        bundle = UnityPy.load(str(PATCH / "Switch" / index[key]))
        name = asset.split("/")[-1]
        objects = {obj.read().m_Name: obj for obj in bundle.objects
                   if obj.type.name in ("MonoBehaviour", "Texture2D")}
        raw = objects[name].get_raw_data()
        mask = objects[name + " Atlas"].read().image.getchannel("A")
        # UnityPy flips the texture, while TMP rectangles start at the bottom.
        atlas = Image.new("RGBA", mask.size, "white")
        # TMP stores a soft edge. Restore solid pixels for the bitmap renderer.
        atlas.putalpha(mask.point(lambda a: 255 if a >= 128 else 0))
        count, = unpack_from("<I", raw, offset)
        if not 95 <= count <= 512:
            raise ValueError(f"Unexpected {face} glyph table")
        glyphs = {}
        for i in range(count):
            gid, _, _, bx, by, advance, x, y, w, h, scale, page, _ = unpack_from(
                "<I5f4ifii", raw, offset + 4 + 52 * i)
            if page or scale != 1 or min(x, y, w, h) < 0 or x+w > mask.width or y+h > mask.height:
                raise ValueError(f"Invalid {face} glyph {gid}")
            glyphs[gid] = (x, mask.height-y-h, w, h, round(bx), round(by), round(advance))
        offset += 4 + 52 * count
        chars, = unpack_from("<I", raw, offset)
        table = {}
        for i in range(chars):
            _, cp, gid, _ = unpack_from("<IIIf", raw, offset + 4 + i * 16)
            table[cp] = glyphs[gid]
        for cp in map(ord, 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789?!:/+-%.'):
            if cp not in table or not table[cp][2]:
                raise ValueError(f"{face} missing {chr(cp)}")
        cap = table[ord("H")][3]
        header = bytearray(0x60)
        header[:4] = b"MFNT"
        pack_into("<II4xI", header, 0x1c, cap, 257-32, len(header))
        records = [bytes(14)]
        for cp in range(32, 256):
            records.append(pack("<4H2hH", *table.get(cp, table[63])))
        (destination / (face + ".mfnt")).write_bytes(header + b"".join(records))
        atlas.save(destination / (face + ".png"))
