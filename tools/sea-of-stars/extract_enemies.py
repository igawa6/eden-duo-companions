"""Build battle portraits from the original idle frames and enemy palettes."""

from collections import defaultdict
from hashlib import sha256
import json
import re

from lz4.block import LZ4BlockError
from PIL import Image

from make_charts import BASE, PATCH, ROOT, UnityPy, catalog


def pose_rank(name):
    lower = name.lower()
    for i, word in enumerate(("idlecombat", "combatidle", "battleidle", "idle", "guard", "stand", "walk")):
        if word in lower:
            break
    else:
        i = 7
    facing = re.search(r"_d(\d+)", lower)
    frame = re.search(r"_f(\d+)", lower)
    return i, facing is not None and facing[1] != "4", int(frame[1]) if frame else 0, lower


def portrait(image, palette):
    image = image.convert("RGBA")
    if palette is not None:
        table = [palette.getpixel((i, 0)) for i in range(256)]
        colored = Image.new("RGBA", image.size)
        colored.putdata([(*table[index][:3], alpha) if index and table[index][:3] != (255, 0, 255)
                         else (0, 0, 0, 0) for index, _, _, alpha in image.get_flattened_data()])
        image = colored
    bounds = image.getbbox()
    if not bounds or image.getextrema()[:3] == ((204, 204),) * 3:
        return None
    image = image.crop(bounds)
    scale = 88 / max(image.size)
    image = image.resize((max(1, round(image.width * scale)), max(1, round(image.height * scale))),
                         Image.Resampling.NEAREST)
    pad = Image.new("RGBA", (96, 96))
    pad.alpha_composite(image, ((96 - image.width) // 2, (96 - image.height) // 2))
    return pad


def draw_bundle(file, targets, collected, output):
    env = UnityPy.load(str(file))
    textures, sprites = {}, defaultdict(list)
    for obj in env.objects:
        if obj.type.name == "Texture2D":
            textures[obj.peek_name()] = obj
        elif obj.type.name == "Sprite":
            sprite = obj.read()
            try:
                atlas = sprite.m_RD.texture.deref().peek_name()
            except (KeyError, OSError, ValueError):
                continue
            if atlas in targets:
                sprites[atlas].append(sprite)
    for atlas, frames in sprites.items():
        if atlas in collected:
            continue
        prefix = atlas.removesuffix("_atlas-i") + "_"
        palettes = {}
        for name, obj in textures.items():
            if name.startswith(prefix) and "_palette" in name.lower():
                rgb = obj.read().image.convert("RGBA")
                if rgb.width == 256 and rgb.height >= 1 and rgb.getextrema()[:3] != ((204, 204),) * 3:
                    palettes[name] = rgb
        default = next((k for k in palettes if "originalcolor" in k.lower()), None)
        if default is None and palettes:
            default = min(palettes)
        for frame in sorted(frames, key=lambda item: pose_rank(item.m_Name)):
            try:
                image = frame.image.convert("RGBA")
            except (IndexError, KeyError, OSError, ValueError):
                continue
            # Indexed atlases store the palette index in the red channel.
            indexed = image.getextrema()[1:3] == ((0, 0), (0, 0))
            if indexed and not default:
                continue
            picks = {"": palettes[default], **palettes} if indexed else {"": None}
            variants = {}
            for palette_name, table in picks.items():
                icon = portrait(image, table)
                if icon is None:
                    continue
                name = sha256(icon.tobytes()).hexdigest()[:20] + ".png"
                icon.save(output / name, optimize=True)
                variants[palette_name] = name
            if "" in variants:
                collected[atlas] = variants
                break


def main():
    output = ROOT / "enemies"
    output.mkdir(exist_ok=True)
    collected = {}
    for root in (BASE, PATCH):
        bundles = defaultdict(set)
        for path, bundle in catalog(root).items():
            if ("/Enemies/" in path or "/Bosses/" in path) and path.endswith("_atlas-i.png"):
                name = path.rsplit("/", 1)[-1].removesuffix(".png")
                if "placeholder" not in name.lower():
                    bundles[bundle].add(name)
        for bundle, targets in sorted(bundles.items()):
            if targets <= collected.keys():
                continue
            file = root / "Switch" / bundle
            if file.is_file():
                try:
                    draw_bundle(file, targets, collected, output)
                except (IndexError, KeyError, OSError, ValueError, LZ4BlockError) as error:
                    print(f"Skipped {bundle}: {error}", flush=True)
    if "BilePile_atlas-i" not in collected:
        raise ValueError("Could not restore BilePile's indexed art")
    (output / "enemies.json").write_text(json.dumps(collected, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(f"{len(collected)} enemy sprite sets, {sum(len(v) for v in collected.values())} palette entries")


if __name__ == "__main__":
    main()
