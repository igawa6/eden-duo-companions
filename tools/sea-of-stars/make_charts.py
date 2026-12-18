"""Extract private charts from the local Switch dump for the Thor companion."""
import base64
from collections import defaultdict
import gc
import json
import math
import os
from pathlib import Path
import re
from struct import iter_unpack, unpack_from

from PIL import Image, ImageDraw, ImageFilter
import UnityPy

ROOT = Path(__file__).resolve().parent
GAME_DIR = Path(os.environ.get("SEA_OF_STARS_DUMP", ROOT))
BASE = GAME_DIR / "base/romfs/Data/StreamingAssets/aa"
PATCH = GAME_DIR / "update/fake/Data/StreamingAssets/aa"
OUTPUT = ROOT / "charts"


def catalog(root):
    catalog = json.loads((root / "catalog.json").read_bytes())
    ids = catalog["m_InternalIds"]
    entries = list(iter_unpack("<7i", base64.b64decode(catalog["m_EntryDataString"])[4:]))
    buckets = base64.b64decode(catalog["m_BucketDataString"])
    offset, primary = 4, []
    while offset < len(buckets):
        _, size = unpack_from("<ii", buckets, offset)
        primary.append(unpack_from("<i", buckets, offset + 8)[0] if size else None)
        offset += 8 + 4 * size
    return {ids[row[0]]: ids[entries[primary[row[2]]][0]].split("/")[-1]
            for row in entries if row[2] >= 0 and primary[row[2]] is not None}


def section_world_charts(selected):
    bundle = next(v for k, v in selected.items() if k.endswith("/MapScreen/MapScreen.prefab"))
    env = UnityPy.load(str(BASE / "Switch" / bundle))
    prefab = next(ref.deref().read() for path, ref in env.container.items()
                  if path.endswith("/MapScreen/MapScreen.prefab"))

    def child(t, name):
        return next(x for v in t.m_Children if (x := v.deref().read()).m_GameObject.deref().read().m_Name == name)

    def sprite(node):
        for ref in node.m_GameObject.deref().read().m_Component:
            obj = ref.component.deref()
            if obj.type.name == "MonoBehaviour":
                raw = obj.get_raw_data()
                if len(raw) != 136:
                    continue
                file_id, path = unpack_from("<iq", raw, 88)
                s = obj.assets_file.objects.get(path) if file_id == 0 else None
                if s and s.type.name == "Sprite":
                    return s.read().image.convert("RGBA")
        raise ValueError("Expected map artwork in the MapScreen prefab")

    screen = child(prefab.m_Component[0].component.deref().read(), "Screen")
    charts = {}
    for name in ("WorldMap1", "WorldMap2", "SeaOfNightmare"):
        bg = child(child(screen, name), "Background")
        image = sprite(child(bg, "Guide"))
        path = f"{name}.png"
        image.save(OUTPUT / path, optimize=True)
        charts[name] = {"image": f"charts/{path}", "min": [0, 0], "max": list(image.size), "no_pin": True}
    return charts


def polygons(nav):
    pos = nav["m_Position"]
    q = nav["m_Rotation"]
    x, y, z, w = (q[c] for c in "xyzw")
    tx, ty, tz = (pos[c] for c in "xyz")

    def project(px, py, pz):
        # Rotate from navmesh-local to scene-world coordinates.
        u, v, s = 2 * (y * pz - z * py), 2 * (z * px - x * pz), 2 * (x * py - y * px)
        return (tx + px + w * u + y * s - z * v,
                ty + py + w * v + z * u - x * s,
                tz + pz + w * s + x * v - y * u)

    for tile in nav["m_NavMeshTiles"]:
        raw = bytes(tile["m_MeshData"])
        if len(raw) < 72 or raw[:8] != b"VAND\x10\x00\x00\x00":
            continue
        total, vertices = unpack_from("<II", raw, 20)
        end = 72 + vertices * 12
        if not vertices or end + total * 32 > len(raw):
            continue
        points = [project(*p) for p in iter_unpack("<3f", raw[72:end])]
        for offset in range(end, end + total * 32, 32):
            count = raw[offset + 28]
            indices = unpack_from("<6H", raw, offset)[:count]
            if 3 <= count <= 6 and max(indices) < vertices:
                polygon = [points[j] for j in indices]
                if all(math.isfinite(v) and abs(v) < 10000 for p in polygon for v in p):
                    yield polygon


def render_dungeon(name, shapes):
    lo_x = min(p[0] for poly in shapes for p in poly)
    hi_x = max(p[0] for poly in shapes for p in poly)
    lo_z = min(p[2] for poly in shapes for p in poly)
    hi_z = max(p[2] for poly in shapes for p in poly)
    span = max(hi_x - lo_x, hi_z - lo_z)
    if span < 1:
        return None
    pad = max(1.5, span * .04)
    lo_x, hi_x, lo_z, hi_z = lo_x - pad, hi_x + pad, lo_z - pad, hi_z + pad
    scale = 640 / (span + 2 * pad)
    width, height = round((hi_x - lo_x) * scale), round((hi_z - lo_z) * scale)
    scale_x, scale_z = (width - 1) / (hi_x - lo_x), (height - 1) / (hi_z - lo_z)
    mask = Image.new("L", (width, height))
    ink = Image.new("RGB", (width, height), "#e7d6ad")
    mask_draw, ink_draw = ImageDraw.Draw(mask), ImageDraw.Draw(ink)

    def avg_y(poly):
        return sum(p[1] for p in poly) / len(poly)

    shapes.sort(key=avg_y)
    bottom, top = avg_y(shapes[0]), avg_y(shapes[-1])
    for poly in shapes:
        xy = [((x - lo_x) * scale_x, (hi_z - z) * scale_z) for x, _, z in poly]
        shade = round(42 * (avg_y(poly) - bottom) / max(3, top - bottom))
        mask_draw.polygon(xy, fill=255)
        ink_draw.polygon(xy, fill=(169 + shade, 137 + shade, 88 + shade))
    image = Image.new("RGB", (width, height), "#e7d6ad")
    image.paste("#715538", mask=mask.filter(ImageFilter.MaxFilter(5)))
    image.paste(ink, mask=mask)
    path = f"{name}.png"
    image.save(OUTPUT / path, optimize=True)
    return {"image": f"charts/{path}", "min": [lo_x, lo_z], "max": [hi_x, hi_z]}


def candidates(base, patch):
    definitions = defaultdict(list)
    for path, bundle in patch.items():
        if "/Scenes/Levels/" in path and path.endswith("Definition.asset"):
            definitions[bundle].append(path)
    by_scene = defaultdict(set)
    for bundle, paths in definitions.items():
        for root in (PATCH, BASE):
            local = root / "Switch" / bundle
            if not local.is_file():
                continue
            try:
                env = UnityPy.load(str(local))
                entries = dict(env.container.items())
                for path in paths:
                    ref = entries.get(path)
                    if not ref:
                        continue
                    raw = ref.deref().get_raw_data()
                    # LevelDefinition's serialized ID and list of additive scene names.
                    offset = 28
                    fields = []
                    for _ in range(6):
                        size = unpack_from("<I", raw, offset)[0]
                        offset += 4
                        if size > len(raw) - offset:
                            raise ValueError("invalid LevelDefinition")
                        fields.append(raw[offset:offset+size].decode("utf-8"))
                        offset += (size + 3) & ~3
                    level_id = fields[1]
                    if not re.fullmatch(r"[A-Za-z0-9_-]{1,110}", level_id):
                        continue
                    count = unpack_from("<I", raw, offset)[0]
                    offset += 4
                    for _ in range(min(count, 30)):
                        size = unpack_from("<I", raw, offset)[0]
                        offset += 4
                        if size > len(raw) - offset:
                            break
                        name = raw[offset:offset + size].decode("utf-8", errors="replace")
                        offset += (size + 3) & ~3
                        if "Gameplay" in name:
                            by_scene[name].add(level_id)
                break
            except (KeyError, OSError, ValueError, UnicodeError):
                continue
    bundles = defaultdict(dict)
    for path, bundle in (base | patch).items():
        if not path.endswith(".unity"):
            continue
        name = Path(path).stem
        for level_id in by_scene.get(name, ()):
            if (BASE / "Switch" / bundle).is_file() or (PATCH / "Switch" / bundle).is_file():
                bundles[bundle][path] = level_id
    return bundles


def generate():
    OUTPUT.mkdir(exist_ok=True)
    base, patch = catalog(BASE), catalog(PATCH)
    charts = section_world_charts(base)
    bundles = candidates(base, patch)
    print(f"{len(bundles)} candidate scene bundles", flush=True)
    for bundle, scenes in bundles.items():
        try:
            env = None
            for root in (BASE, PATCH):
                local = root / "Switch" / bundle
                if local.is_file():
                    try:
                        env = UnityPy.load(str(local))
                        break
                    except Exception:
                        continue
            if env is None:
                continue
            objects = env.objects
            bundle_header = next(o for o in objects if o.type.name == "AssetBundle").read_typetree()
            hashes = dict(bundle_header["m_SceneHashes"])
            for path, level_id in scenes.items():
                scene = hashes.get(path)
                if not scene or level_id in charts:
                    continue
                shapes = [shape for o in objects
                          if o.type.name == "NavMeshData" and o.assets_file.name == scene + ".sharedAssets"
                          for shape in polygons(o.read_typetree())]
                if shapes and (chart := render_dungeon(level_id, shapes)):
                    print(f"{level_id}: {len(shapes)} polygons", flush=True)
                    charts[level_id] = chart
        except (OSError, ValueError, KeyError, StopIteration) as error:
            print(f"Skipped {bundle}: {error}", flush=True)
        finally:
            env = objects = None
            gc.collect()
        (OUTPUT / "areas.json").write_text(json.dumps(charts, indent=2), encoding="utf-8")
    print(f"{len(charts)} charts", flush=True)


if __name__ == "__main__":
    generate()
