"""Find save points and level transitions inside the charted Unity scenes."""

from collections import defaultdict
import gc
import json
from struct import unpack_from

from PIL import Image, ImageDraw

from make_charts import BASE, PATCH, OUTPUT, UnityPy, candidates, catalog


SCRIPT_BUNDLE = "7a651d2bf10555c71ace50431f0385db"
MARKERS = {"Savepoint": "save", "LevelLoadingZone": "exit", "WorldMapLevelLoadingZone": "exit"}


def make_atlas():
    atlas = Image.new("RGBA", (72, 24))
    draw = ImageDraw.Draw(atlas)
    draw.rounded_rectangle((1, 1, 22, 22), radius=4, fill="#142530", outline="#81E1C9", width=2)
    draw.rectangle((6, 6, 17, 17), fill="#81E1C9")
    draw.rectangle((8, 6, 14, 9), fill="#142530")
    draw.rectangle((9, 13, 14, 17), fill="#142530")
    draw.rounded_rectangle((25, 1, 46, 22), radius=4, fill="#142530", outline="#FFD681", width=2)
    draw.polygon(((30, 10), (36, 10), (36, 6), (42, 12), (36, 18), (36, 14), (30, 14)),
                 fill="#FFD681")
    draw.polygon(((60, 1), (71, 12), (60, 23), (49, 12)), fill="#142530", outline="#FFFFFF", width=2)
    draw.polygon(((60, 5), (67, 12), (60, 19), (53, 12)), fill="#C1A5FF")
    atlas.save(OUTPUT / "navigation-icons.png")


def world_position(transform):
    point = transform.m_LocalPosition
    x, y, z = point.x, point.y, point.z
    parent = transform.m_Father
    while parent.m_PathID:
        node = parent.deref().read()
        scale, q, p = node.m_LocalScale, node.m_LocalRotation, node.m_LocalPosition
        x, y, z = x * scale.x, y * scale.y, z * scale.z
        tx, ty, tz = 2 * (q.y * z - q.z * y), 2 * (q.z * x - q.x * z), 2 * (q.x * y - q.y * x)
        x, y, z = (p.x + x + q.w * tx + q.y * tz - q.z * ty,
                   p.y + y + q.w * ty + q.z * tx - q.x * tz,
                   p.z + z + q.w * tz + q.x * ty - q.y * tx)
        parent = node.m_Father
    return x, z


def scene_markers(env, scenes, areas, scripts):
    objects = env.objects
    header = next(o for o in objects if o.type.name == "AssetBundle").read_typetree()
    hashes = dict(header["m_SceneHashes"])
    levels = {hashes[path]: level for path, level in scenes.items() if path in hashes}
    markers = defaultdict(set)
    for obj in objects:
        level = levels.get(obj.assets_file.name)
        if not level or obj.type.name != "MonoBehaviour":
            continue
        raw = obj.get_raw_data()
        if len(raw) < 28:
            continue
        file_id, script_id = unpack_from("<iq", raw, 16)
        if not 0 < file_id <= len(obj.assets_file.externals):
            continue
        if SCRIPT_BUNDLE not in obj.assets_file.externals[file_id - 1].path.lower():
            continue
        kind = scripts.get(script_id)
        if not kind:
            continue
        file_id, game_object_id = unpack_from("<iq", raw)
        go = obj.assets_file.objects.get(game_object_id) if file_id == 0 else None
        if go is None or go.type.name != "GameObject":
            continue
        transform = next((ref.component.deref() for ref in go.read().m_Component
                          if ref.component.deref().type.name == "Transform"), None)
        if transform is None:
            continue
        x, z = world_position(transform.read())
        bounds = areas[level]
        if bounds["min"][0] <= x <= bounds["max"][0] and bounds["min"][1] <= z <= bounds["max"][1]:
            markers[level].add((kind, round(x, 2), round(z, 2)))
    return markers


def main():
    areas = json.loads((OUTPUT / "areas.json").read_bytes())
    env = UnityPy.load(str(BASE / "Switch" / (SCRIPT_BUNDLE + ".bundle")))
    scripts = {obj.path_id: MARKERS[name] for obj in env.objects if obj.type.name == "MonoScript"
               and (name := obj.read().m_ClassName) in MARKERS}
    if set(scripts.values()) != set(MARKERS.values()):
        raise ValueError("Could not identify the game's save and transition components")
    all_markers = defaultdict(set)
    for bundle, scenes in candidates(catalog(BASE), catalog(PATCH)).items():
        scenes = {path: level for path, level in scenes.items() if level in areas and not areas[level].get("no_pin")}
        if not scenes:
            continue
        for root in (BASE, PATCH):
            file = root / "Switch" / bundle
            if not file.is_file():
                continue
            try:
                env = UnityPy.load(str(file))
                for level, entries in scene_markers(env, scenes, areas, scripts).items():
                    all_markers[level].update(entries)
                break
            except (OSError, ValueError, KeyError, StopIteration) as error:
                print(f"Skipped {file}: {error}", flush=True)
            finally:
                env = None
        gc.collect()
    output = {level: sorted(entries) for level, entries in sorted(all_markers.items())}
    if not any(kind == "save" for kind, _, _ in output.get("TormentPeak", [])):
        raise ValueError("Torment Peak save points were not extracted")
    (OUTPUT / "markers.json").write_text(json.dumps(output, indent=2) + "\n", encoding="utf-8")
    make_atlas()
    print(f"{sum(map(len, output.values()))} points on {len(output)} charts")


if __name__ == "__main__":
    main()
