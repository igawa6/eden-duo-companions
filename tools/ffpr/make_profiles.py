# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate build gates, mapped fields and asset offsets from local Switch dumps.

    python tools/ffpr/make_profiles.py [--dumps <folder>]

Reads your own dump of FINAL FANTASY II-V, never shipped: <folder>/ff<N>-update/
with exefs/main (the NSO of the update), il2cpp/dump.cs and script.json
(Il2CppDumper output), romfs/ (the merged romfs) and gps.csv (the game's own
"gps" master table as CSV). <folder> is --dumps or FFPR_DUMPS. Writes
native/modules/ffpr/ff<N>/game_profile.h, world_profile.h and info.json: a
build ID, field offsets, and where the map texture lies inside the player's
own bundle (block ranges and a checksum, no pixels).

Needs UnityPy and lz4 (pip install UnityPy lz4).
"""

import argparse
import csv
import json
import os
import re
import struct
import sys
from pathlib import Path

import UnityPy
from lz4.block import decompress


# The folder that holds ff2-update ... ff5-update; set by the command line or FFPR_DUMPS.
WORK = None
ROOT = Path(__file__).resolve().parents[2] / "native" / "modules" / "ffpr"
GAMES = {
    2: ("II", "01006B7014156000", 196608, 4),
    3: ("III", "01002E2014158000", 196608, 4),
    4: ("IV", "01004B301415A000", 262144, 5),
    5: ("V", "0100AA201415C000", 327680, 4),
}
CLASSES = {
    "UserDataManager": {
        "OwnedCharacters": "<OwnedCharacterList>k__BackingField",
        "CorpsList": "<corpsList>k__BackingField",
        "AreaType": "<CurrentAreaType>k__BackingField",
        "AreaId": "<CurrentAreaId>k__BackingField",
        "MapId": "<CurrentMapId>k__BackingField",
    },
    "Corps": {"CorpsSave": "saveData"},
    "CorpsSaveData": {"CorpsId": "characterId"},
    "OwnedCharacterData": {"CharacterParameter": "parameter", "CharacterSave": "saveData"},
    "OwnedCharacterSaveData": {"CharacterId": "id", "CharacterName": "name"},
    "CharacterParameterBase": {
        "CurrentHp": "currentHP", "BaseMaxHp": "<BaseMaxHp>k__BackingField",
        "TempMaxHp": "<TemporaryMaxHp>k__BackingField",
    },
    "PlayerCharacterParameter": {"ParameterSave": "saveData", "ParameterTypes": "Parameters"},
    "PlayerCharacterParameterSaveData": {"ExtraMaxHp": "addtionalMaxHp"},
    "BattlePlugManager": {
        "BattleActive": "isBattle", "BattleStatus": "<BattleStatusControl>k__BackingField",
    },
    "BattleStatusControl": {"StatusInfo": "<BattleStatusControlInfo>k__BackingField"},
    "BattleStatusControlInfo": {"BattlePlayers": "battlePlayerDatas"},
    "BattlePlayerData": {"BattleOwned": "<ownedCharacterData>k__BackingField"},
    "BattleUnitData": {"UnitInfo": "<BattleUnitDataInfo>k__BackingField"},
    "BattleUnitDataInfo": {"UnitParameter": "<Parameter>k__BackingField"},
    "MapUIManager": {"PlayerMonitor": "playerMonitor", "GpsCommon": "gpsCommonData"},
    "GpsEntityMonitor": {"MonitorPosition": "uiPositoin"},
    "GpsCommonData": {"GpsId": "<GpsId>k__BackingField", "GpsMapId": "<MapId>k__BackingField"},
}
TYPE_SLOTS = {
    "UserDataSlot": "Last.Management.UserDataManager_TypeInfo",
    "BattleSlot": "Last.Battle.BattlePlugManager_TypeInfo",
    "MapUiSlot": "System.SingletonMonoBehaviour<MapUIManager>_TypeInfo",
}
FIELDS = re.compile(r"(?m)^\s*[^\r\n;]+? (\S+); // 0x([0-9A-Fa-f]+)\s*$")


def build_id(path):
    with path.open("rb") as stream:
        if stream.read(4) != b"NSO0":
            raise ValueError(f"{path.name} is not an NSO")
        stream.seek(0x40)
        return stream.read(32).hex().upper()


def field_profile(root):
    dump = (root / "il2cpp/dump.cs").read_text(encoding="utf-8-sig")
    data = json.loads((root / "il2cpp/script.json").read_bytes())
    slots = {entry["Name"]: entry["Address"] for entry in data["ScriptMetadata"]}
    offsets = {key: slots[name] for key, name in TYPE_SLOTS.items()}
    classes = dict(CLASSES)
    if root.name == "ff5-update":
        classes["GpsCommonData"] = dict(classes["GpsCommonData"], GpsAreaId="<CurrentAreaId>k__BackingField")
        classes["MapUIManager"] = dict(classes["MapUIManager"], MinimapRenderTexture="originalMinimapRenderTexture")
    for typ, mapping in classes.items():
        pattern = re.compile(
            r"(?m)^public (?:abstract )?class " + typ + r"\b[^\n]*\n"
            r"\{\n\s*// Fields\n(.*?)(?=\n\s*// (?:Properties|Methods)|\n\})",
            re.S,
        )
        hits = [dict(FIELDS.findall(block)) for block in pattern.findall(dump)]
        matches = [row for row in hits if all(name in row for name in mapping.values())]
        if len(matches) != 1:
            raise ValueError(f"{root.name}: ambiguous or missing fields in {typ}")
        offsets.update({key: int(matches[0][name], 16) for key, name in mapping.items()})
    return offsets


def bundle_table(path):
    raw = path.read_bytes()
    if not raw.startswith(b"UnityFS\0"):
        raise ValueError(f"{path.name} is not UnityFS")
    pos = raw.index(0) + 5
    for _ in range(2):
        pos = raw.index(0, pos) + 1
    length, compressed, uncompressed, flags = struct.unpack_from(">QIII", raw, pos)
    start = (pos + 20 + 15) & ~15
    table_at = length - compressed if flags & 128 else start
    if length != len(raw) or flags & 63 not in (2, 3):
        raise ValueError(f"Unexpected bundle format in {path.name}")
    table = decompress(raw[table_at:table_at + compressed], uncompressed_size=uncompressed)
    count, = struct.unpack_from(">I", table, 16)
    blocks = [struct.unpack_from(">IIH", table, 20 + i * 10) for i in range(count)]
    packed_at = start if flags & 128 else start + compressed
    if flags & 512:
        packed_at = (packed_at + 15) & ~15
    directory = {}
    node_at = 20 + 10 * count
    nodes, = struct.unpack_from(">I", table, node_at)
    node_at += 4
    for _ in range(nodes):
        offset, size, _ = struct.unpack_from(">qqI", table, node_at)
        end = table.index(0, node_at + 20)
        directory[table[node_at + 20:end].decode()] = (offset, size)
        node_at = end + 1
    return raw, packed_at, blocks, directory


def stream_recipe(screen, table, obj):
    raw, packed_at, blocks, directory = table
    name = obj.m_StreamData.path.rsplit("/", 1)[-1]
    offset, size = directory[name]
    start = offset + obj.m_StreamData.offset
    count = obj.m_StreamData.size
    if obj.m_StreamData.offset + count > size or count > 3413260:
        raise ValueError(f"Texture bounds for {screen}")
    block_at = 0
    slices, resolved = [], bytearray()
    for expanded, packed, flags in blocks:
        lo, hi = max(start, block_at), min(start + count, block_at + expanded)
        if lo < hi:
            codec = flags & 63
            if codec not in (0, 2, 3) or expanded > 131072 or packed > 131072:
                raise ValueError(f"Unsupported stream block for {screen}")
            packed_blob = raw[packed_at:packed_at + packed]
            decoded = decompress(packed_blob, uncompressed_size=expanded) if codec else packed_blob
            piece = decoded[lo - block_at:hi - block_at]
            slices.append((packed_at, packed, expanded, lo - block_at, hi - lo, codec))
            resolved.extend(piece)
        packed_at += packed
        block_at += expanded
    if resolved != obj.get_image_data():
        raise ValueError(f"Bundle recipe differs from texture {screen}")
    h = 2166136261
    for b in resolved:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return len(raw), count, h, slices


def texture_recipe(path, screen, table, obj):
    length, count, hash_, slices = stream_recipe(screen, table, obj)
    fmt = int(obj.m_TextureFormat)
    if fmt not in (4, 10, 12) or (obj.m_Width, obj.m_Height) != (800, 800):
        raise ValueError(f"Unsupported texture {screen} in {path.name}")
    gobs = 0 if fmt == 4 else 1 << obj.m_PlatformBlob[8]
    return length, count, hash_, fmt, gobs, slices


def world_profile(root):
    bundles = next((root / "romfs").rglob("master_assets_all.bundle")).parent
    assets, mappings, caches = {}, [], {}
    gps = csv.DictReader((root / "gps.csv").open(encoding="utf-8-sig"))
    for row in gps:
        bundle, screen = row["asset_name"], row["gps_screen"]
        if not bundle or not screen:
            continue
        if bundle not in caches:
            f = bundles / f"{bundle}_assets_all.bundle"
            objects = {}
            for obj in UnityPy.load(str(f)).objects:
                if obj.type.name == "Texture2D":
                    asset = obj.read()
                    if asset.m_Name.startswith("gps_screen"):
                        objects[asset.m_Name] = asset
            caches[bundle] = f, bundle_table(f), objects
        f, table, objects = caches[bundle]
        key = bundle, screen
        if key not in assets:
            recipe = texture_recipe(f, screen, table, objects[screen])
            assets[key] = len(assets), f.name, recipe
        mappings.append((int(row["map_id"]), int(row["id"]), assets[key][0]))
    if not mappings or len(assets) > 63:
        raise ValueError(f"Missing or oversized world profile for {root.name}")
    return assets, mappings


def create_profile(index):
    roman, title, version, size = GAMES[index]
    dump = WORK / f"ff{index}-update"
    gate = build_id(dump / "exefs/main")
    header = [
        "/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */",
        "/* SPDX-License-Identifier: GPL-3.0-or-later */",
        "/* Generated from local IL2CPP metadata and GPS texture structure. */",
        f'#define GAME_NAME "Final Fantasy {roman}"',
        f"#define GAME_TITLE_ID UINT64_C(0x{title})",
        f"#define PARTY_SIZE {size}",
        f'static const char build_hex[] = "{gate}";',
        "static const uint8_t build_id[32] = {"
        + ", ".join(f"0x{b:02x}" for b in bytes.fromhex(gate)) + "};",
    ]
    header.extend(f"#define {key} 0x{value:x}" for key, value in field_profile(dump).items())
    output = ROOT / f"ff{index}"
    output.mkdir(exist_ok=True)
    (output / "game_profile.h").write_bytes(("\n".join(header) + "\n").encode("utf8"))
    assets, mappings = world_profile(dump)
    rows = ["/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */",
            "/* SPDX-License-Identifier: GPL-3.0-or-later */"]
    report = []
    for (bundle, screen), (n, file, recipe) in assets.items():
        length, texture_size, digest, fmt, gobs, slices = recipe
        rows.append(f"static const WorldBlock world_blocks_{n}[] = {{")
        rows.extend("    {" + ", ".join(map(str, item)) + "}," for item in slices)
        rows.append("};")
        report.append(
            f'    {{"romfs:/Data/StreamingAssets/aa/Switch/{file}", "module:ffpr:world:{n}", '
            f"{length}, {texture_size}, 0x{digest:08x}u, {fmt}, {gobs}, "
            f"world_blocks_{n}, {len(slices)}}},"
        )
    rows += ["static const WorldTexture worlds[] = {", *report, "};",
             "static const WorldRoute routes[] = {"]
    rows.extend("    {" + ", ".join(map(str, route)) + "}," for route in mappings)
    rows.append("};")
    (output / "world_profile.h").write_bytes(("\n".join(rows) + "\n").encode("utf8"))
    info = {
        "title": title, "name": f"Final Fantasy {roman}", "roman": roman,
        "update": version, "build_id": gate, "party": size,
        "worlds": len(assets), "maps": len(mappings),
    }
    (output / "info.json").write_bytes((json.dumps(info, indent=2) + "\n").encode("utf8"))
    print(f"FF{roman}: {gate[:16]}, {len(assets)} map textures, {len(mappings)} GPS records")


if __name__ == "__main__":
    options = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    options.add_argument("--dumps", default=os.environ.get("FFPR_DUMPS"),
                         help="folder that holds ff2-update ... ff5-update (default: FFPR_DUMPS)")
    chosen = options.parse_args()
    if not chosen.dumps:
        sys.exit("Pass --dumps <folder> or set FFPR_DUMPS: the folder that holds your ff<N>-update dumps")
    WORK = Path(chosen.dumps)
    for game in GAMES:
        create_profile(game)
