"""Export inventory and move sprites from the user's local Sea of Stars assets."""

from collections import defaultdict
from hashlib import sha256
import json
from struct import error as StructError, unpack_from

from PIL import Image
from UnityPy.classes.PPtr import PPtr
from UnityPy.helpers.CompressionHelper import DECOMPRESSION_MAP
from UnityPy.streams import EndianBinaryReader

from make_charts import BASE, PATCH, ROOT, UnityPy, catalog


def bundle_cabs(path):
    with path.open("rb") as stream:
        reader = EndianBinaryReader(stream)
        if reader.read_string_to_null() != "UnityFS":
            return []
        version = reader.read_u_int()
        reader.read_string_to_null()
        reader.read_string_to_null()
        reader.read_long()
        packed, size, flags = reader.read_u_int(), reader.read_u_int(), reader.read_u_int()
        if version >= 7:
            reader.align_stream(16)
        if flags & 0x80:
            reader.Position = reader.Length - packed
        header = reader.read_bytes(packed)
    info = EndianBinaryReader(DECOMPRESSION_MAP[flags & 63](header, size))
    info.Position = 16
    block_count = info.read_int()
    info.Position += block_count * 10
    cabs = []
    for _ in range(info.read_int()):
        info.Position += 20
        name = info.read_string_to_null().lower()
        if name.startswith("cab-") and "." not in name:
            cabs.append(name)
    return cabs


def field(raw, offset):
    length = unpack_from("<I", raw, offset)[0]
    offset += 4
    if length > len(raw) - offset:
        raise ValueError("Malformed serialized string")
    return raw[offset:offset + length].decode("utf-8"), offset + ((length + 3) & ~3)


def sprite_refs(data, is_move):
    raw = data.get_raw_data()
    _, offset = field(raw, 28)
    key, offset = field(raw, offset)
    if is_move:
        offset += 4  # Combo cost
    else:
        for _ in range(4):  # Name and description localization IDs
            _, offset = field(raw, offset)
    pointers = [offset] if is_move else [offset + 12, offset]
    refs = [PPtr(m_FileID=file_id, m_PathID=path_id, assetsfile=data.assets_file)
            for pos in pointers for file_id, path_id in [unpack_from("<iq", raw, pos)] if path_id]
    return key, refs


def load_reference(ref, env, cabs, loaded):
    if ref.m_FileID:
        name = ref.assetsfile.externals[ref.m_FileID - 1].path.rsplit("/", 1)[-1].lower()
        if name not in loaded:
            for file in cabs.get(name, []):
                try:
                    env.load_file(str(file))
                    env.find_file(name)
                    loaded.add(name)
                    break
                except (KeyError, OSError, ValueError):
                    continue
    return ref.deref()


def sprite_image(ref, env, cabs, loaded):
    obj = load_reference(ref, env, cabs, loaded)
    if obj.type.name != "Sprite":
        return None
    sprite = obj.read()
    render_data = sprite.m_RD
    if sprite.m_SpriteAtlas:
        atlas = load_reference(sprite.m_SpriteAtlas, env, cabs, loaded).read()
        render_data = next(data for key, data in atlas.m_RenderDataMap if key == sprite.m_RenderDataKey)
    for texture in (render_data.texture, render_data.alphaTexture):
        if texture and texture.m_FileID:
            load_reference(texture, env, cabs, loaded)
    image = sprite.image.convert("RGBA")
    if not image.getbbox() or image.getextrema()[:3] == ((204, 204),) * 3:
        return None
    cropped = image.crop(image.getbbox())
    scale = 50 / max(cropped.size)
    cropped = cropped.resize((max(1, round(cropped.width * scale)), max(1, round(cropped.height * scale))),
                             Image.Resampling.NEAREST)
    icon = Image.new("RGBA", (56, 56))
    icon.alpha_composite(cropped, ((56 - cropped.width) // 2, (56 - cropped.height) // 2))
    return icon


def main():
    directory = ROOT / "icons"
    directory.mkdir(exist_ok=True)
    cabs = defaultdict(list)
    for root in (BASE, PATCH):
        for file in sorted((root / "Switch").glob("*.bundle")):
            try:
                for name in bundle_cabs(file):
                    cabs[name].append(file)
            except (KeyError, OSError, ValueError, OverflowError):
                continue
    sources = (BASE, PATCH)
    icons = {"items": {}, "moves": {}}
    for root in sources:
        bundles = defaultdict(dict)
        for path, bundle in catalog(root).items():
            if path.endswith(".asset") and ("/InventoryItems/" in path or "/SpecialMoves/" in path):
                bundles[bundle][path] = "moves" if "/SpecialMoves/" in path else "items"
        for bundle, paths in bundles.items():
            file = root / "Switch" / bundle
            if not file.is_file():
                continue
            try:
                env = UnityPy.load(str(file))
                loaded = set()
                for path, ref in env.container.items():
                    category = paths.get(path)
                    if category is None or ref.deref().type.name != "MonoBehaviour":
                        continue
                    try:
                        key, refs = sprite_refs(ref.deref(), category == "moves")
                        if not key or key in icons[category]:
                            continue
                        for icon_ref in refs:
                            try:
                                image = sprite_image(icon_ref, env, cabs, loaded)
                            except (IndexError, KeyError, OSError, ValueError, StopIteration):
                                continue
                            if image is None:
                                continue
                            name = sha256(image.tobytes()).hexdigest()[:20] + ".png"
                            image.save(directory / name, optimize=True)
                            icons[category][key] = name
                            break
                    except (IndexError, KeyError, OSError, ValueError, StopIteration, StructError):
                        continue
            except (OSError, ValueError) as error:
                print(f"Skipped {file.name}: {error}", flush=True)
    if not icons["items"] or "CrescentArc" not in icons["moves"]:
        raise ValueError("Could not resolve the expected inventory and move sprites")
    (directory / "icons.json").write_text(json.dumps(icons, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(f"{len(icons['items'])} inventory IDs and {len(icons['moves'])} move IDs", flush=True)


if __name__ == "__main__":
    main()
