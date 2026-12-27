#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Rebuilds the DRAGON QUEST XI S companion's tables (native/modules/dq11_*.inc) from the player's own game files.

    python3 tools/dragon-quest-xi-s/gen_tables.py --romfs <folder> --zstd <zstd lib folder> [--check]

--romfs is an extracted RomFS of game version 1.0.3, base and update together (it holds JackGame/Content/Paks/*.pak). --zstd is
the lib folder of a zstd source tree, as for host_test.sh. Needs numpy and a C and C++ compiler (CC, CXX). --check writes
nothing and says which tables differ from what the files give. Neither the game's files nor anything decoded from them is part of
this repository, and nothing of them is written to disk.

The tables hold numbers and the game's internal ids only: where things are, which item, which save flag, and where in the
player's own files a picture or a text starts, with the checksums that the companion checks before it uses them. No text, no picture.

What each table comes from:
  dq11_maps.inc      the map pictures' pins are read anew, and so are the cameras marked "recovered" (from the BP_MiniMapCamera
                     actors and the volumes that switch to them). Which picture and camera the other rows use is taken from the file.
  dq11_pickups.inc   actors of the levels (chests, sparkles, gathering spots, pots, bookshelves), the DT_ItemGettable_* and
                     DT_ScheduledKira tables, map symbols (shops, inns, camps...), quest givers
  dq11_browse.inc    DT_UIMapInfo, DT_Rura, the world map's widget, the levels' names and their story conditions
  dq11_goal.inc      the hints' ids and the areas they name, the levels' exits
  dq11_quests.inc    DT_TextPackUI, DT_ItemTable_EventGet
  dq11_ui.inc, dq11_items.inc, dq11_party.inc, dq11_battle.inc, dq11_bestiary.inc, dq11_sprites.inc
                     pins of interface pictures, texts and tables, and ids out of the item, status and monster tables

dq11_sizes.inc is written by gen_manifest.py.
"""
from __future__ import annotations

import argparse
import collections
import math
import re
import struct
import sys
import unicodedata
import zlib
from concurrent.futures import ProcessPoolExecutor

import numpy as np

import game_files

NUMBERS = "// Numbers read from the player's own game files (build 1719AABF, update v196608): no pictures, no text. See packages/DragonQuestXIS/README.md."
IDS = NUMBERS.replace("Numbers read", "Numbers and ids read")
TEXTS = "L10N/en/DataTables/Text/"
GAME: game_files.Game = None  # one for each process


# ---------------------------------------------------------------- the levels, each read once, in several processes

PICKUP_IDS = {"TreasureID": "chest", "TuboID": "pot", "ClosetID": "pot", "GmmickDropItemId": "gather", "KiraScheduleID": "sparkle", "BookShelfID": "book"}
PICKUP_CLASS = re.compile(r"BP_(TreasureBox|ScheduledKira|Tubo|Taru|Closet|Bookshelf|S10[123])")
STORY_CLASS = re.compile(r"Treasure|Kira|Tubo|Taru|Closet|Bookshelf|S10[123]|HealSpot")
EXIT_CLASS = re.compile(r"MapJump(Volume|Point|Door)")
ACT_A, ACT_B, ACT_C, RUINS = 1, 2, 4, 8


def start(romfs: str, library: str) -> None:
    global GAME
    GAME = game_files.Game(romfs, library)


def scan(path: str) -> dict:
    """What one level holds that the tables need. Places are as the level has them: see World.place()."""
    out = collections.defaultdict(list)
    head = GAME.read(path)
    if not any(w in head for w in (b"LevelStreaming", b"InVolumeID", b"MiniMapCamera", b"JackMiniMapTarget", b"Requester", b"MapJump", *(k.encode() for k in PICKUP_IDS))):
        return out
    p, level, product = game_files.Package(head, GAME.read(path[:-5] + ".uexp")), path.split("/")[-1][:-5], "/Maps/Product/" in path
    known: dict[int, dict] = {}

    def props(i: int) -> dict:
        if i not in known:
            try:
                known[i] = p.properties(i)
            except (ValueError, IndexError, struct.error):
                known[i] = {}
        return known[i]

    def root(i: int) -> dict:
        r = props(i).get("RootComponent")
        return props(r - 1) if isinstance(r, int) and r > 0 else {}

    kinds = [p.kind(e[0]) for e in p.exports]
    parts = collections.defaultdict(list)
    for i, e in enumerate(p.exports):
        parts[e[1]].append(i)
    for i, (_, outer, name, *_rest) in enumerate(p.exports):
        kind = kinds[i]
        in_level = outer > 0 and p.exports[outer - 1][2] == "PersistentLevel"
        if kind.startswith("LevelStreaming") and "Volume" not in kind and not name.startswith("Default__"):
            to = re.search(r"/([A-Za-z0-9_]+)\.\1", str(props(i).get("WorldAsset"))) or re.search(r"/([A-Za-z0-9_]+)(?:[^A-Za-z0-9_/]|$)", str(props(i).get("WorldAsset")))
            if to:
                out["streams"].append((to[1], level, props(i).get("LevelTransform")))
        if in_level and "InVolumeID" in props(i):
            row, r = props(i)["InVolumeID"], root(i)
            body = r.get("BrushBodySetup")
            geometry = (props(body - 1).get("AggGeom") or {}).get("ConvexElems") if isinstance(body, int) and body > 0 else None
            out["volumes"].append((row.get("RowName") if isinstance(row, dict) else row, level, r.get("RelativeLocation"), r.get("RelativeRotation"), r.get("RelativeScale3D"),
                                   [g["VertexData"] for g in geometry or [] if g.get("VertexData")], props(i).get("MiniMapCamera")))
        if in_level and "MiniMapCamera" in kind:
            lens = [v - 1 for v in props(i).values() if isinstance(v, int) and 0 < v <= len(kinds) and "Camera" in kinds[v - 1]]
            out["cameras"].append((level, name, i + 1, root(i).get("RelativeLocation"), props(lens[-1]).get("OrthoWidth") if lens else None))
        if not product:
            continue
        if in_level and PICKUP_CLASS.match(kind):
            key = next((k for k in PICKUP_IDS if k in props(i)), None)
            if key:
                out["pickups"].append((PICKUP_IDS[key], level, props(i)[key], root(i).get("RelativeLocation")))
        if outer <= 0 or name.startswith("Default__"):
            continue
        owner, owner_kind = p.exports[outer - 1], kinds[outer - 1]
        if kind == "JackMiniMapTargetComponent" and not owner[2].startswith("Default__") and not name.endswith("_GEN_VARIABLE"):
            goes = any("ScenarioProgressDestroy" in kinds[k] for k in parts[outer])
            out["symbols"].append((level, owner_kind, owner[2], root(outer - 1).get("RelativeLocation"), props(i), goes))
        elif "Requester" in kind and isinstance(props(i).get("QuestID"), dict):
            out["givers"].append((props(i)["QuestID"]["RowName"], owner[2], level, root(outer - 1).get("RelativeLocation")))
        elif kind in ("BP_COMP_CheckScenarioProgress_C", "BP_COMP_ScenarioProgressDestroy_C") and "_Gmk" in path and STORY_CLASS.search(owner_kind):
            q = props(i)
            if "Check" in kind:
                acts = sum(bit for key, bit in (("InitialState", ACT_A), ("WorldBrokenState", ACT_B), ("RevivalState", ACT_C), ("BurnedDownState", RUINS)) if q.get(key))
            else:
                acts = (ACT_A | RUINS if q.get("AScenarioVisible", True) else 0) | (ACT_B if q.get("BScenarioVisible", True) else 0)
                acts |= ACT_C if q.get("CScenarioVisible", True) or q.get("CJasinScenarioVisible", True) else 0
            out["story"].append((level, owner_kind, root(outer - 1).get("RelativeLocation"), acts))
        if (kind in ("JackMapJumpVolume", "BP_InteractMapJump_C") or EXIT_CLASS.search(kind)) and "PreLoad" not in kind and "_CS_" not in path:
            q = props(i)
            out["exits"].append((level, name, root(i).get("RelativeLocation"), (q.get("MapStart") or q.get("PlayerStartTag") or {}).get("RowName")))
        if name.startswith("BP_GoalMarker"):
            out["markers"].append((level, name, root(i).get("RelativeLocation")))
    return out


# ---------------------------------------------------------------- the map pictures and which one shows a spot

def section(text: str, name: str) -> str:
    return text[re.search(r"\b" + name + r"\[\] = \{", text).end():].split("\n};")[0]


def hull(points) -> list:
    """The outline of points seen from above."""
    points = sorted({(round(x, 2), round(y, 2)) for x, y in points})

    def half(q):
        r = []
        for p in q:
            while len(r) > 1 and (r[-1][0] - r[-2][0]) * (p[1] - r[-2][1]) - (r[-1][1] - r[-2][1]) * (p[0] - r[-2][0]) <= 0:
                r.pop()
            r.append(p)
        return r[:-1]
    return half(points) + half(points[::-1])


Volume = collections.namedtuple("Volume", "row level at turn scale outline low high")


def area_of(level: str) -> str:
    return level.split("_Gmk")[0]


def own(area: str, row: str) -> bool:
    return re.fullmatch(re.escape(area) + r"_B?\dF?_\d\d", row) is not None


class World:
    SIDE = 540  # the map pictures are looked at this large

    def __init__(self, found: dict, maps: str):
        self.found = found
        #: level -> [(the world that loads it, how it moves it)]
        self.streams = collections.defaultdict(list)
        for level, world, moved in found["streams"]:
            self.streams[level].append((world, moved))
        self.pictures = re.findall(r'\{"(T_Hud\w+)",[^{]*\{(\d+)u, (\d+)u, (\d+)u, (\d+)u, (\d+)u\}\}', section(maps, "kPictures"))
        self.read_rows(maps)
        self.volumes = []
        for row, level, at, turn, scale, shapes, _ in found["volumes"]:
            if not row or row == "None":
                continue
            at, yaw = self.place(level, at) or (0, 0, 0), (turn or (0, 0, 0))[1]
            if self.moved(level):
                yaw += math.degrees(self.moved(level)[1])
            for s in shapes:
                if len(s) >= 4:
                    self.volumes.append(Volume(row, level, np.array(at, float), math.radians(yaw), scale or (1, 1, 1), hull([v[:2] for v in s]), min(v[2] for v in s), max(v[2] for v in s)))
        self.named, self.light, self.drawn = collections.defaultdict(list), {}, {}

    def read_rows(self, maps: str) -> None:
        self.cameras = [tuple(map(float, m)) for m in re.findall(r"\{\d+, (-?[\d.e+-]+)f, (-?[\d.e+-]+)f, (-?[\d.e+-]+)f\}", section(maps, "kCameras"))]
        #: row -> (picture, camera or -1)
        self.rows = {r: (int(p), int(c)) for r, p, c in re.findall(r'\{"(\w+)", (\d+), (-?\d+)\}', section(maps, "kRows"))}

    def look(self, game: game_files.Game) -> None:
        """How bright each picture is and where it has ground."""
        names = {n.split("/")[-1][:-5]: n for n in game.files if n.endswith("_Open.uexp")}
        pages = [int(i) for i in re.search(r"kPaperPages\{([\d, ]+)\}", (game_files.MODULES / "dq11_ink.h").read_text(encoding="utf8"))[1].split(",")]
        read = lambda i: (game.read(names[self.pictures[i][0]]), tuple(map(int, self.pictures[i][1:])))
        game.paper([read(i) for i in pages])
        for i in {p for p, _ in self.rows.values()}:
            if self.pictures[i][0] in names:
                light, drawn = game.ground(*read(i), self.SIDE)
                self.light[i], self.drawn[i] = (np.frombuffer(b, np.uint8).reshape(self.SIDE, self.SIDE) for b in (light, drawn))

    def moved(self, level: str):
        """Where the area's own world puts a level, and turned how far; most stay where they are."""
        for world, t in self.streams.get(level, []):
            if t and world[3:].split("_")[0] == level.split("_")[0]:
                q = t.get("Rotation") or (0, 0, 0, 1)
                return t.get("Translation") or (0, 0, 0), 2 * math.atan2(q[2], q[3])
        return None

    def place(self, level: str, at):
        m = self.moved(level)
        if not m or not at:
            return at
        (x, y, z), a = m
        return at[0] * math.cos(a) - at[1] * math.sin(a) + x, at[0] * math.sin(a) + at[1] * math.cos(a) + y, at[2] + z

    def camera(self, row: str):
        return self.cameras[self.rows[row][1]]

    def covers(self, row: str, at) -> bool:
        """Whether the row's picture shows the spot."""
        return self.rows[row][1] >= 0 and all(abs(at[i] - self.camera(row)[i]) <= self.camera(row)[2] / 2 for i in (0, 1))

    @staticmethod
    def above(v: Volume, at):
        """How far above or below the volume a spot is; None if it is beside it."""
        dx, dy, dz = np.array(at) - v.at
        c, s = math.cos(-v.turn), math.sin(-v.turn)
        x, y, z, h = (dx * c - dy * s) / v.scale[0], (dx * s + dy * c) / v.scale[1], dz / v.scale[2], v.outline
        for a, b in zip(h, h[1:] + h[:1]):
            if (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]) < -1e-6:
                return None
        return max(v.low - z, z - v.high, 0) * abs(v.scale[2])

    def lit(self, area: str, at, reach: int = 7, keep: float = .7) -> set[int]:
        """Each picture draws its own floor lit, the others dark, and nothing where there is no ground: the pictures lit at the spot."""
        here, bright = {}, {}
        for r in self.rows:
            if own(area, r) and self.covers(r, at):
                here.setdefault(self.rows[r][0], r)
        for p, r in here.items():
            if p not in self.light:
                continue
            cx, cy, w = self.camera(r)
            x, y = int((at[0] - cx) / w * self.SIDE + self.SIDE / 2), int((at[1] - cy) / w * self.SIDE + self.SIDE / 2)
            box = np.s_[max(0, y - reach):y + reach + 1, max(0, x - reach):x + reach + 1]
            ground = self.drawn[p][box].astype(bool)
            if ground.size and ground.mean() > .03:
                bright[p] = float(np.percentile(self.light[p][box][ground], 85))
        return {p for p, b in bright.items() if b >= keep * max(bright.values())} or set(here)

    def nearest(self, area: str, at, key) -> list[str]:
        """The volumes are often thin gates in doorways, which change the map as he walks through: beside them, the floor is that of
        the nearest gate or pickup of a named floor, height counting three times."""
        far = lambda q: math.hypot(at[0] - q[0], at[1] - q[1]) + 3 * abs(at[2] - q[2])
        found = [(far(q), [r for r in rows if self.covers(r, at)]) for q, rows, k in self.named[area] if k != key]
        found += [(far(v.at), [v.row]) for v in self.volumes if v.row in self.rows and own(area, v.row) and self.covers(v.row, at)]
        found = sorted((f for f in found if f[1]), key=lambda f: f[0])
        lit, picture = self.lit(area, at), lambda r: self.rows[r][0]
        for _, rows in found:
            if any(picture(r) in lit for r in rows):
                return [r for r in rows if picture(r) in lit]
        if len(lit) == 1:
            return [r for r in self.rows if own(area, r) and picture(r) in lit and self.covers(r, at)][:1]
        return found[0][1] if found else []

    def floors(self, area: str, at, key=None) -> list[str]:
        """The map rows that show a spot no row is named for."""
        near = [v for v in self.volumes if v.level.lower().startswith(area.lower() + "_sys")]
        high = lambda v: 9e9 if (h := self.above(v, at)) is None else h
        wells = sorted({v.row for v in near if v.row.startswith("IDO") and v.row in self.rows and high(v) <= 60})
        if wells:
            return wells
        found = sorted(f for f in ((high(v), v.row) for v in near if not v.row.startswith("IDO")) if f[0] <= 800)
        if found and found[0][0] <= 100:
            return [r for h, r in found if h <= max(60, found[0][0])]
        if rows := self.nearest(area, at, key):
            return rows
        if found:
            return [found[0][1]]
        return next(([area + d] for d in ("_1F_01", "_B1_01", "_2F_01") if area + d in self.rows), [])

    def other_copies(self, level: str, area: str, rows: list[str], ends) -> list[str]:
        """A level shared by the area's copies for the other acts: their rows too."""
        return [area + e + r[len(area):] for r in rows for e in ends if area + e + r[len(area):] in self.rows] if "_Common" in level else []

    def other_floors(self, area: str, at) -> list[str]:
        return [r for r in self.rows if r.startswith(area + "_") and own(area, r) and self.covers(r, at)]

    def lowest(self, rows: list[str], at):
        """Of the rows, that of the volume the spot is nearest above or below."""
        near = [(self.above(v, at), v.row) for v in self.volumes if v.row in rows]
        return min((n for n in near if n[0] is not None), default=(0, None))[1]


# ---------------------------------------------------------------- writing

def wrap(values, n: int) -> list[str]:
    values = list(map(str, values))
    return ["    " + ", ".join(values[i:i + n]) + "," for i in range(0, len(values), n)]


def side_by_side(entries: list[str], n: int) -> list[str]:
    return ["    " + " ".join(e + "," for e in entries[i:i + n]) for i in range(0, len(entries), n)]


class Pins:
    """Where files are in the player's archives, as dq11_pak.h reads them; `blocks` are the lengths they share."""

    def __init__(self, game: game_files.Game):
        self.game, self.blocks = game, []

    def pin(self, name: str, path: str, picture: str = "", blocks: list[int] | None = None) -> str:
        """`picture`: the pixel format, if it is a cooked Texture2D."""
        blocks = self.blocks if blocks is None else blocks
        archive, offset, _, raw_size, *_ = self.game.files[path]
        pak = ("pakchunk0-Switch.pak", "pakchunk1-Switch.pak").index(archive.name)
        stored, sizes, _ = self.game.stored(path)
        raw, first, layout = self.game.read(path), len(blocks), ""
        if not sizes:
            raise ValueError(f"{path} is not packed")
        blocks.extend(sizes)
        if picture:
            at = raw.index(b"PF_" + picture.encode() + b"\0")
            w, h, data = *struct.unpack_from("<ii", raw, at - 16), at + len(picture) + 4 + 36
            size = struct.unpack_from("<I", raw, data - 16)[0]
            if struct.unpack_from("<ii", raw, data + size) != (w, h):
                raise ValueError(f"{path}: not the picture's layout")
            layout = f"{w}, {h}, {at}, {data}, {size}"
        return f'{{"{name}", {pak}, {offset}ULL, {len(stored)}u, {raw_size}u, {first}u, {len(sizes)}u, 0x{zlib.crc32(stored):08x}u, 0x{zlib.crc32(raw):08x}u, {{{layout}}}}}'


# ---------------------------------------------------------------- the tables

class Tables:
    def __init__(self, game: game_files.Game, found: dict, old: dict[str, str]):
        self.game, self.found, self.old, self.new = game, found, old, {}
        self.items = {k.split("ID_", 1)[1]: v for k, v in game.texts(TEXTS + "DT_TextPackItem", r"\+Item\+ItemNameID_").items()}
        self.abouts = {k.split("ID_", 1)[1]: v[0] for k, v in game.texts(TEXTS + "DT_TextPackItem", r"\+Item\+DescriptionID_").items() if v[1] != "-"}
        self.titles = game.texts(TEXTS + "DT_TextDataGame", "Game_LN")
        self.info = game.table("UI/DT_UIMapInfo")
        self.quest_texts = game.texts(TEXTS + "DT_TextPackUI", r"\+Quest\+")

    def write(self, name: str, lines: list[str]) -> None:
        self.new[f"dq11_{name}.inc"] = "\n".join(lines)

    def title_key(self, row: str) -> str:
        """The name the game writes on screen for that part (+74), or the map's shared title (+42) where it has none."""
        t = self.titles.get(self.info.name(row, 74), (0, ""))[1]
        return self.info.name(row, 74 if t and "???" not in t and "<" not in t else 42)

    def title(self, row: str) -> str:
        return self.titles.get(self.title_key(row), (0, ""))[1]

    # ------------------------------------------------ maps

    def maps(self) -> None:
        text = self.old["dq11_maps.inc"]
        pins, names = Pins(self.game), {n.split("/")[-1][:-5]: n for n in self.game.files if "/T_Hud_Map_" in n and n.endswith(".uexp") and "L10N" not in n}
        pictures = re.findall(r'^    \{"(\w+)", [01], \d+ULL', section(text, "kPictures"), re.M)
        pinned = ["    " + re.sub(r"\{(\d+), (\d+), (\d+), (\d+), (\d+)\}", r"{\1u, \2u, \3u, \4u, \5u}", pins.pin(n, names[n], "DXT1")) + "," for n in pictures]
        put = lambda t, name, lines: t.replace(section(t, name), "\n" + "\n".join(lines), 1)
        text = put(put(text, "kBlocks", wrap(pins.blocks, 12)), "kPictures", pinned)

        # the rows the first version had no camera for
        lines = section(text, "kCameras").strip("\n").split("\n")
        given = [l for l in lines if "// recovered" not in l]
        cameras = [tuple(map(float, m)) for l in given for m in re.findall(r"\{\d+, (-?[\d.e+-]+)f, (-?[\d.e+-]+)f, (-?[\d.e+-]+)f\}", l)]
        rows = {r: (int(p), int(c) if int(c) < len(given) else -1) for r, p, c in re.findall(r'\{"(\w+)", (\d+), (-?\d+)\}', section(text, "kRows"))}
        seen, link = {}, {}
        for level, name, i, at, wide in self.found["cameras"]:
            seen[level, i] = seen[level, name] = (*(at or (0, 0, 0))[:2], wide or 20000.0)  # (the class's own width)
        for row, level, *_, camera in self.found["volumes"]:
            if row and (level, camera) in seen:
                link.setdefault(row, set()).add(seen[level, camera])
        lost, new = [r for r, (_, c) in rows.items() if c < 0], {}
        for r in lost:
            same = {cameras[c] for p, c in rows.values() if p == rows[r][0] and c >= 0}
            if r in link:
                new[r] = next(iter(link[r]))
            elif len(same) == 1:
                new[r] = next(iter(same))
        for r in lost:  # the same picture as a row that now has one
            if r not in new:
                same = [new[q] for q in lost if q in new and rows[q][0] == rows[r][0]]
                if same:
                    new[r] = same[0]
                elif r.startswith("C02_01_2F"):
                    new[r] = seen["C02_01_Sys_MiniMap", "2F"]
                elif r == "C01_01_H_2F_01":
                    new[r] = next(v for (l, n), v in seen.items() if l.startswith("C01_01_H") and "2F" in str(n))
                elif r == "S19_B1_01":
                    new[r] = new["S19_B1_02"]
        at, numbers = {}, dict(rows)
        for r, c in new.items():
            key = (rows[r][0], *c)
            if key not in at:
                at[key] = len(given)
                given.append(f"    {{{key[0]}, {float(c[0])!r}f, {float(c[1])!r}f, {float(c[2])!r}f}}, // recovered: {r}")
            numbers[r] = (rows[r][0], at[key])
        text = put(text, "kCameras", given)
        text = put(text, "kRows", [f'    {{"{r}", {p}, {c}}},' for r, (p, c) in numbers.items()])
        self.new["dq11_maps.inc"] = re.sub(r"\d+ cameras", f"{len(given)} cameras", text, count=1)

    # ------------------------------------------------ pickups, places and quest givers

    #: the symbols the game marks its map with that the companion shows too, in the order of kPlaces in dq11_pickups.h
    PLACES = ["Buki", "Bougu", "Dougu", "Yadoya", "bed", "Kyoukai", "statue", "Ginkou", "CasinoCoin", "CasinoKeihin", "Medal", "Camp", "HorseCall", "LandingPoint1", "LandingPoint2", "Pier", "Gondola", "Ido"]
    KINDS = {"chest": 0, "sparkle": 1, "gather": 2, "pot": 3, "book": 4}

    def place_marks(self, world: World) -> list[dict]:
        """The marks of the game's own map: one entry per real place, with its map rows."""
        paths, templates, out = {}, {}, []
        for n in self.game.files:
            if n.endswith(".uasset") and "/Blueprints/" in n:
                paths.setdefault(n.split("/")[-1][:-7] + "_C", n[:-7])

        def template(kind: str) -> dict:
            if kind not in templates:
                templates[kind] = {}
                if kind in paths:
                    p = self.game.package(paths[kind])
                    for i, e in enumerate(p.exports):
                        if e[2].startswith("JackMiniMapTarget") and e[2].endswith("_GEN_VARIABLE"):
                            templates[kind] = p.properties(i)
            return templates[kind]
        for level, kind, actor, at, own_values, goes in sorted(self.found["symbols"], key=lambda s: ("Common" not in s[0], s[0])):
            v = {**template(kind), **own_values}
            t = "Ido" if kind in ("BP_IntoIdo_C", "BP_IntoIdo2_C") else str(v.get("MapSymbol", "none")).split("::")[-1]  # (the game marks only one of its wells)
            if t not in self.PLACES and t != "CurePoint" or "_CS_" in level or level.startswith("Renkei") or not v.get("bMapSymbolVisible", True) or not at:
                continue
            at = world.place(level, at)
            area = re.split(r"_(?:Npc|Gmk|Sys|Shp|Cmp|Eve|Map|Que)(?:_|$)", level + "_")[0]
            rows = [r for r in world.floors(area, at) if r in world.rows]
            rows += world.other_copies(level, area, rows, ("_H", "_S1", "_Z"))
            rows = [r for r in dict.fromkeys(rows) if world.covers(r, at)]
            if not rows:
                others = world.other_floors(area, at)
                rows = [q] if (q := world.lowest(others, at)) else ([r for r in others if r.endswith(("_1F_01", "_1F_02"))][:1] or others[:1])
            floor = re.fullmatch(r"EJackFloorLevel::([BF]\d)", str(v.get("FloorLevel")))  # the game labels some with their floor: that wins
            floor_of = lambda r: (m := re.search(r"_(B?)(\d)F?_\d\d$", r)) and (m[1] or "F") + m[2]
            if floor and rows and floor[1] not in map(floor_of, rows):
                others = [r for r in world.rows if own(area, r) and floor_of(r) == floor[1] and world.covers(r, at)]
                rows = sorted(others, key=lambda r: min((math.dist(at, w.at) for w in world.volumes if w.row == r), default=9e9))[:1] or rows
            if not rows:
                continue
            same = next((p for p in out if p["symbol"] == t and all(abs(p["at"][i] - at[i]) < 600 for i in range(3)) and p["area"].split("_")[0] == area.split("_")[0]), None)
            if same:  # another part of the story's copy
                same["rows"] += [r for r in rows if r not in same["rows"]]
                same["levels"] += [level] * (level not in same["levels"])
                same["goes"] |= goes and same["actor"] == actor and same["kind"] == kind
                continue
            out.append(dict(symbol=t, area=area, at=at, rows=rows, levels=[level], kind=kind, actor=actor, goes=goes, nudge=v.get("WorldMapDrawOffset") or (0, 0)))
        return out

    def quest_givers(self, world: World) -> list[dict]:
        markers = {(l, n): at for l, n, at in self.found["markers"] if at}
        out = []
        for quest, actor, level, at in sorted(self.found["givers"], key=lambda g: g[:2]):
            at = at or markers[level, "BP_GoalMarker_" + actor.split("_")[1]]  # (one hangs on its marker)
            at = world.place(level, at)
            area = re.split(r"_(?:Npc|Gmk|Sys)(?:_|$)", level + "_")[0]
            rows = [r for r in world.floors(area, at) if r in world.rows]
            rows += world.other_copies(level, area, rows, ("_H", "_S1", "_S", "_Z"))
            rows = [r for r in dict.fromkeys(rows) if world.covers(r, at)]
            if not rows:
                others = world.other_floors(area, at)
                rows = [q] if (q := world.lowest(others, at)) else others[:1]
            if not rows or any(p["quest"] == quest and level in p["levels"] and all(abs(p["at"][i] - at[i]) < 600 for i in (0, 1)) for p in out):
                continue
            out.append(dict(quest=quest, area=area, at=at, rows=rows, levels=[level]))
        return out

    def pickups(self, world: World) -> None:
        tables = {"chest": self.game.table("World/DT_ItemGettable_TreasureBox"), "pot": self.game.table("World/DT_ItemGettable_Common"),
                  "gather": self.game.table("World/DT_ItemGettable_GmmickDrop"), "sparkle": self.game.table("World/DT_ScheduledKira")}
        rows_at, items_at = {"chest": (20, 28, 36), "pot": (21, 29, 37)}, {"chest": (57,), "pot": (49,), "gather": (36, 48, 60), "sparkle": (113,)}
        gold_at, flag_at = {"chest": 53, "pot": 45}, {"chest": 12, "pot": 12, "gather": 12, "sparkle": 101}
        picks = []
        for kind, level, key, at in self.found["pickups"]:
            named = [r for o in rows_at.get(kind, ()) if key in tables[kind].rows and (r := tables[kind].name(key, o)) in world.rows]
            picks.append((kind, level, key, world.place(level, at), named))
        for kind, level, key, at, named in picks:
            for area in {area_of(level)} | {re.sub(r"_B?\dF?_\d\d$", "", r) for r in named}:
                rows = [r for r in named if own(area, r)]
                if at and rows:
                    world.named[area].append((at, rows, key))

        order, number = [], {}  # the items, as they come up
        pages, out, also = collections.defaultdict(list), [], {}
        for kind, level, key, at, named in picks:
            table = tables.get(kind)
            if not at or table and key not in table.rows:
                continue
            things, gold = {}, 0
            for o in items_at.get(kind, ()):
                n = table.name(key, o)
                if n != "None" and n in self.items:
                    i = number.setdefault(n, len(order))
                    order += [n] * (i == len(order))
                    things[i] = max(things.get(i, 0), table.number(key, o + 8))
            if kind in gold_at:
                gold = max(0, table.number(key, gold_at[kind]))
            area, rows = area_of(level), named
            if not rows:
                rows = [r for r in world.floors(area, at, key) if r in world.rows]
                rows = rows + world.other_copies(level, area, rows, ("_H", "_S1", "_Z")) + [r + e for r in rows if "_Common" in level and r[:3] == "IDO" for e in ("_H", "_Z") if r + e in world.rows]
            spot = (key, *(round(v) for v in at))
            if spot in also:
                if also[spot] is not None:
                    also[spot].append(level)
                continue
            also[spot] = None
            shown = []
            for p in dict.fromkeys(world.rows[r][0] for r in rows if world.rows[r][1] >= 0):
                if any(world.covers(r, at) for r, (q, _) in world.rows.items() if q == p):
                    shown.append(p)
            if not shown and not named:  # no volume to go by: another floor of the area whose camera covers it
                shown = sorted({world.rows[r][0] for r in world.other_floors(area, at)})[:1]
            if not shown:
                continue
            also[spot] = [level]
            flag = table.name(key, flag_at[kind]) if table else None
            out.append(dict(kind=self.KINDS[kind], at=at, gold=gold, things=list(things.items()), monster="Mimic" in key, key=key, levels=also[spot], flag=flag, place=-1, goes=False))
            for p in shown:
                pages[p].append(len(out) - 1)
        count = [0, 0]
        for q in self.place_marks(world):
            t = "bed" if "HealSpotBed" in q["kind"] else "statue" if q["symbol"] == "Kyoukai" and not re.match("BP_UN|BP_OtherMini", q["kind"]) else q["symbol"]
            i, shown = self.PLACES.index(t), [world.rows[r] for r in q["rows"]]
            wide = world.cameras[shown[0][1]][2]
            at = (q["at"][0] + q["nudge"][0] * wide / 1080, q["at"][1] + q["nudge"][1] * wide / 1080, 0)
            out.append(dict(kind=5 if i < 11 else 6, at=at, gold=0, things=[], monster=False, key=t, levels=q["levels"], flag=None, place=i, goes=q["goes"]))
            count[0] += 1
            for p in {p for p, _ in shown}:
                pages[p].append(len(out) - 1)
        self.givers = self.quest_givers(world)
        self.quests = sorted(m[1] for k in self.quest_texts if (m := re.fullmatch(r"\+Quest\+Title_(Q_\d\d0)", k)))
        for q in self.givers:
            out.append(dict(kind=7, at=(*q["at"][:2], 0), gold=0, things=[], monster=False, key=q["quest"], levels=q["levels"], flag=None, place=self.quests.index(q["quest"]), goes=False))
            count[1] += 1
            for p in {world.rows[r][0] for r in q["rows"]}:
                pages[p].append(len(out) - 1)
        self.pins, self.used = out, order

        read = {l for p in out if p["place"] < 0 or p["goes"] for l in p["levels"]}
        self.levels = sorted({l for p in out for l in p["levels"]})
        number, blocks = {l: i for i, l in enumerate(self.levels)}, []
        text = Pins(self.game).pin("DT_TextPackItem", f"JackGame/Content/{TEXTS}DT_TextPackItem.uexp", blocks=blocks)
        lines = [NUMBERS, f"// {count[0]} places, {count[1]} quest givers and {len(out) - sum(count)} pickups on {len(pages)} pictures, {len(order)} items.", "",
                 "/// Where each item's name (an FString) starts in the decoded English item text.", "inline constexpr u32 kItemNameAt[] = {", *wrap((self.items[n][0] for n in order), 12), "};", "",
                 "inline constexpr u32 kItemTextBlocks[] = {", *wrap(blocks, 12), "};", f"inline constexpr PicturePin kItemText = {text};", "",
                 "/// The side quests: id, and where its name (an FString) starts in the decoded kQuestText.", "inline constexpr QuestPin kQuests[] = {",
                 *[f'    {{"{q}", {self.quest_texts["+Quest+Title_" + q][0]}u}},' for q in self.quests], "};", "",
                 "/// The levels that hold the pickups and places, the worlds (persistent levels) that load each, and whether its actors are to be read.", "inline constexpr LevelPin kLevels[] = {",
                 *['    {"%s", {%s}, %s},' % (l, ", ".join(f'"{w}"' for w in sorted({w for w, _ in world.streams[l]})), "true" if l in read else "false") for l in self.levels], "};", "",
                 "/// kind, world x, y and z, gold, up to three {item, amount}, monster, place, the levels that hold it, its save flag, whether the story takes it away",
                 "inline constexpr PickupPin kPickups[] = {"]
        for p in out:
            x, y, z = (f"{v:.0f}" for v in p["at"])
            things = ", ".join("{%d, %d}" % t for t in p["things"] + [(-1, 0)] * (3 - len(p["things"])))
            levels = ", ".join(map(str, [number[l] for l in dict.fromkeys(p["levels"])] + [-1] * (5 - len(dict.fromkeys(p["levels"])))))
            p["spot"] = tuple(map(int, (x, y, z)))
            end = f', "{p["flag"]}"' if p["flag"] else ", nullptr, true" if p["goes"] else ""
            lines.append(f'    {{{p["kind"]}, {x}, {y}, {z}, {p["gold"]}, {{{things}}}, {"true" if p["monster"] else "false"}, {p["place"]}, {{{levels}}}{end}}}, // {p["key"]}')
        lines += ["};", "", "/// The pickups on each picture: indexes into kPagePickups.", "inline constexpr PagePin kPages[] = {"]
        every = []
        for p in sorted(pages):
            lines.append(f"    {{{p}, {len(every)}, {len(pages[p])}}},")
            every += pages[p]
        self.write("pickups", [*lines, "};", "", "inline constexpr std::uint16_t kPagePickups[] = {", *wrap(every, 16), "};", ""])

    # ------------------------------------------------ areas, Zoom points and the parts of the story

    def browse(self, world: World) -> None:
        index = {r: i for i, r in enumerate(world.rows)}
        areas = collections.OrderedDict()
        for r, (p, _) in world.rows.items():
            if not (r[:2] == "F9" and p in (235, 236) or r.startswith(("IDO", "Z02", "Z91"))):
                areas.setdefault(re.sub(r"_B?\d+F?_\d\d$", "", r), []).append(r)
        for r in world.rows:
            if re.fullmatch(r"IDO_[A-Z]\d\d(_[HZ])?", r):
                areas[r[4:]].append(r)
        named = lambda r: bool(self.title(r)) and "???" not in self.title(r)
        areas = {a: rows for a, rows in areas.items() if any(map(named, rows))}
        base = lambda a: m[1] if (m := re.fullmatch(r"(\w+?)_(H|S1|S|Z)", a)) and m[1] in areas and a != "D90_S1" else None
        first = {a: next(filter(named, rows)) for a, rows in areas.items()}
        short = lambda a: self.title(first[a]).split(" - ")[0]
        same = collections.Counter(short(a) for a in areas if not base(a))
        parts = {a: 1 if same[short(a)] == 1 or base(a) and same[short(base(a))] == 1 else 2 for a in areas}

        def look(a: str) -> tuple[int, str]:
            special = {"S11": "academy", "S28": "race", "S31": "casino"}
            if a[0] == "Z" or a in special:
                return (0, "world") if a[0] == "Z" else (1, special[a])
            if a[0] in "MC":
                return 1, "castle" if a[0] == "C" else "village"
            if a[0] == "F":
                return 2, "whale" if re.match("F5|F60|F93", a) else "pier" if a == "F91" else "camp"
            return 3, "dungeon" if a[0] == "D" or a in ("S01", "S01_H") else "temple"
        self.areas, lines, every = list(areas), [], []
        for a, rows in areas.items():
            group, icon = look(a)
            lines.append(f'    {{"{a}", {group}, "{icon}", {self.areas.index(base(a)) if base(a) else -1}, {index[first[a]]}, {parts[a]}, {len(every)}, {len(rows)}}},')
            every += [index[r] for r in rows]

        # Zoom points: one per place on the world map
        rura = self.game.table("World/DT_Rura")
        p = self.game.package(next(n for n in self.game.files if "MapText/" in n and "Z01_1F_01" in n and n.endswith(".uasset") and "L10N" not in n)[:-7])
        spots, points = {}, collections.defaultdict(lambda: ([], []))
        for i, e in enumerate(p.exports):
            if p.kind(e[0]) == "CanvasPanelSlot" and isinstance((q := p.properties(i)).get("Content"), int) and q["Content"] > 0:
                spots[p.exports[q["Content"] - 1][2]] = (p.kind(p.exports[q["Content"] - 1][0]), q.get("LayoutData") or {})
        for key in rura.rows:
            if (spot := rura.name(key, 60)) in spots:
                a = re.match(r"Rura_([A-Z]\d\d(?:_01)?(?:_(?:H|S1|S|Z|N))?)_", rura.name(key, 20) + "_")[1]
                a = a if a in areas else re.sub(r"_[A-Z]\d?$", "", a)
                points[spot][0].append(rura.name(key, 52))
                points[spot][1].append(base(a) or a)
        zooms = []
        for spot, (flags, where) in sorted(points.items()):
            kind, layout = spots[spot]
            middle = 32 * ("Alignment" not in layout)
            x, y = layout["Offsets"].get("Left", 0) + middle, layout["Offsets"].get("Top", 0) + middle
            sea = "RuraPoint_00" in kind and "001" not in kind
            zooms.append(f'    {{{x / 1.08:.1f}, {1000 - (y + 108) / 1.08:.1f}, {self.areas.index(where[0])}, {"true" if sea else "false"}, {{{", ".join(chr(34) + f + chr(34) for f in flags)}}}}},')

        # when in the story each level is loaded, from its name (M03_Npc_A060_010t070_090t100: scenario A060, steps 10-70 and 90-100)
        key_of, end = lambda s, n: "ASBC".index(s[0]) * 1000000 + int(s[1:]) * 1000 + n, 9999999
        loaded = collections.defaultdict(set)
        for level, worlds in world.streams.items():
            for w, _ in worlds:
                loaded[w].add(level)

        def steps(level: str) -> list:
            m = re.search(r"_Npc_(.*)", level)
            if not m or "Common" in m[1]:
                return []
            out, scenario, done = [], None, True
            for k in m[1].split("_"):
                if re.fullmatch(r"[ABCS]\d{3}", k):
                    if scenario and not done:
                        out.append((scenario, None, None))
                    scenario, done = k, False
                elif scenario and (q := re.fullmatch(r"(\d{3})(?:t(\d{3}))?", k)):
                    out.append((scenario, int(q[1]), int(q[2] or q[1])))
                    done = True
                elif k == "Base" and scenario:
                    out.append((scenario, None, None))
                    done = True
            return out + [(scenario, None, None)] * bool(scenario and not done)
        when = []
        for level in self.levels:
            near = {l for w, _ in world.streams[level] for l in loaded[w]}
            begins = sorted({key_of(s, b or 0) for l in near for s, b, _ in steps(l)})
            spans = []
            for s, b, e in sorted((key_of(s, b or 0), key_of(s, 999 if b is None else e), 0) for s, b, e in steps(level)):
                until = next((q for q in begins if q > b), end)
                if spans and s <= spans[-1][1]:
                    spans[-1] = (spans[-1][0], max(until, spans[-1][1]))
                else:
                    spans.append((s, until))
            when.append("    {" + ("{" + ", ".join("{%d, %d}" % s for s in spans) + "}" if spans else "") + "}, // " + level)

        # what the story shows or hides by itself
        kind_of = lambda c: 1 if "Kira" in c else 0 if "TreasureBox" in c else 3 if re.search("Tubo|Taru|Closet", c) else 4 if "Bookshelf" in c else 5 if "HealSpot" in c else 2
        acts = {}
        for level, kind, at, bits in self.found["story"]:
            at, k = world.place(level, at), kind_of(kind)
            near = [(abs(p["spot"][0] - at[0]) + abs(p["spot"][1] - at[1]) + (abs(p["spot"][2] - at[2]) if k < 5 else 0), i) for i, p in enumerate(self.pins) if p["kind"] == k and level in p["levels"]] if at else []
            far, i = min(near, default=(9e9, 0))
            if far < (8 if k < 5 else 9e8):
                acts[i] = acts.get(i, 0) | bits
        for i, p in enumerate(self.pins):  # a copy named after the chapter it comes with ("_C030") takes the place of the plain one from then on
            if m := re.fullmatch(r"(.*)_([ABCS])\d{3}", p["flag"] or ""):
                later = {"A": 7, "S": 6, "B": 6, "C": 4}[m[2]]
                acts[i] = acts.get(i, 15) & later
                for j, o in enumerate(self.pins):
                    if o["flag"] == m[1]:
                        acts[j] = acts.get(j, 15) & ~later
        self.base = base
        self.write("browse", [IDS, "", "/// id, group, icon, the area this is another act's copy of, row whose title names it, how much of that title, its rows in kAreaRows", "inline constexpr AreaPin kAreas[] = {", *lines, "};", "",
                              "/// Indexes into kRows.", "inline constexpr std::uint16_t kAreaRows[] = {", *wrap(every, 16), "};", "",
                              "/// Zoom points on the world map: x, y (0..1000, y up), area, at sea, the save flags that unlock it", "inline constexpr ZoomPin kZooms[] = {", *zooms, "};", "",
                              "/// For each of kLevels, when in the story it is loaded (StoryKey); none: always.", "inline constexpr LevelWhen kLevelWhen[] = {", *when, "};", "",
                              "/// Pickups only some acts have: index into kPickups, acts (kActA...).", "inline constexpr StoryPin kStoryPins[] = {", *wrap(("{%d, %d}" % a for a in sorted(acts.items())), 12), "};", ""])

    # ------------------------------------------------ the story's hints and the ways between areas

    #: hints that do not name the place they send the hero to, or name another one first; None: no single place
    SENT_TO = {"A060_00350": "D04", "A060_01000": "M03", "A070_00900": "F06", "A110_01100": "M07", "A150_02030": "F18", "A150_02080": "F18", "A170_00100": "D11", "A170_01200": "F18", "A170_01400": "F18",
               "A170_01470": "F18", "B010_00700": "M01", "B020_00600": "C01_01", "B020_00700": "C01_01", "B030_01100": "S17", "B030_01200": "S17", "B030_01300": "S17", "B040_00300": "F13", "B070_00900": None,
               "B070_01000": None, "B080_01900": "M06", "B080_01950": "M06", "B080_02000": "M06", "B100_01400": None, "B150_00600": None, "C020_00900": "S26"}

    #: The game's own exceptions (BP_TextManager, DetermineBoukenGuideIDinBP), in the order it asks: a hint that stands until the
    #: player has looked at it once, if its own flag is up; or a flag after which none of the rest is asked for ("B150 020": that
    #: chapter's step).
    ASKED_FIRST = ["B150 020", "B120_01200", "/CS_B090/B_090_CS_050", "B080_02100", "/CS_B090/B_090_CS_010", "B080_02000", "B070 020", "B040_02000", "B060 030", "B060_00200", "B060 020",
                   "B100 020", "B040_01800", "B040 020", "B030_02300", "/CS_B040/B_040_CS_020", "B030_02200", "B030 020", "B020_02100", "A180 020", "A170_01700", "A180 030", "A170_01200",
                   "/CS_A130/A_130_CS_020", "A150_02100", "/CS_A050/A_050_CS_040", "A050_01000"]

    def standing(self, ids: list[str]) -> tuple[dict[str, str], list[str], list[str], list[str]]:
        """When each hint stands: the end of its line in kGoals; the lines of kGoalSteps, kGoalNeeds and kGoalsFirst."""
        def key(name: str) -> str:  # (FNV-1a over the characters: the flags' names are Japanese, and stay out of the repository)
            h = 0x811C9DC5
            for c in "".join(c.lower() if c.isascii() else c for c in name):
                h = (h ^ ord(c)) * 0x01000193 & 0xFFFFFFFF
            return f"0x{h:08x}"
        flags = {kind: game_files.Table(self.game.package("JackGame/Content/DataTables/Flag/DT_GameFlagData" + n), sized=True) for kind, n in ((3, "GameProgress"), (5, "Scenario"), (7, "CutScene"))}
        for t in flags.values():
            if len({key(n) for n in t.rows}) != len(t.rows):
                raise ValueError("two flags with one key")
        steps = sorted(((row[-5], struct.unpack("<i", row[-4:])[0], n) for n, row in flags[5].rows.items() if struct.unpack("<i", row[-4:])[0] > 0), key=lambda s: s[:2])
        place = {n: i for i, (_, _, n) in enumerate(steps)}
        table = game_files.Table(self.game.package("JackGame/Content/Scenario/DT_BoukenGuide"), sized=True)
        ends, needs, own, order = {}, [], {}, {}
        for k in ids:
            row, name = table.rows[k], lambda at, k=k: table.name(k, at)
            step, at, lists = name(17), 25, []
            for width in (1, 8, 8, 1, 8):  # kinds of flags, flags; items; kinds of places, places
                n, at = struct.unpack_from("<i", row, at)[0], at + 4
                lists.append([row[at + i] if width == 1 else name(at + 8 * i) for i in range(n)])
                at += width * n
            any_of, once = row[at], row[at + 1]
            if at + 10 != len(row) or len(lists[0]) != len(lists[1]) or len(lists[3]) != len(lists[4]) or bool(lists[4]) != (any_of == 1) or not set(lists[3]) <= {1, 2}:
                raise ValueError(f"{k}: a condition of a new kind")
            own[k] = (lists[0][0], lists[1][0]) if lists[1] else (5, step)
            needs_here = [f"{{{kind}, {key(n)}, nullptr}}" for kind, n in zip(*lists[:2])] + [f'{{9, 0, "{n}"}}' for n in lists[2]] + [f'{{{kind}, 0, "{n}"}}' for kind, n in zip(*lists[3:])]
            for kind, n in zip(*lists[:2]):
                flags[kind].rows[n]
            ends[k] = f"{-1 if once else place[step]}, {0 if once else len(needs)}, {0 if once else len(needs_here)}"
            if not once:
                needs += needs_here
                if order.get(step, 0) >= (number := struct.unpack_from('<i', row, 13)[0]):
                    raise ValueError(f"{k}: not in the order of its number")
                order[step] = number
            elif k not in self.ASKED_FIRST:
                raise ValueError(f"{k}: an exception that is not in the list")
        first = []
        for k in self.ASKED_FIRST:
            if k in own:
                kind, n = own[k]
            elif " " in k:
                kind, (n,) = 5, [n for n in flags[5].rows if n.startswith(f"/{k[:4]}/\u226a{k[5:]}") and n[10] != "_"]
            else:
                kind, n = 7, k
            flags[kind].rows[n]
            first.append(f"    {{{ids.index(k) if k in own else -1}, {kind}, {key(n)}}},")
        return ends, [f"    {{{key(n)}, {chapter}}}," for chapter, _, n in steps], [f"    {n}," for n in needs], [f"inline constexpr u32 kGoalStep = {key(next(iter(flags[3].rows)))}; ///< the flag of kind 3 whose text is the step the story is at", *first]

    def goal(self, world: World) -> None:
        hints = {}
        for k, v in self.game.texts("L10N/en/Scenario/DT_TextPackScenario", r".*BoukenGuide\+").items():
            hints.setdefault(k.split("+")[1].replace("_GuideText", ""), v)
        names = collections.defaultdict(set)
        for row in self.info.rows:
            area = re.sub(r"_(H|S1|S|Z|N)$", "", re.sub(r"_B?\d+F?_\d\d$", "", row))
            for o in (74, 42):
                s = re.sub(r"<\w+\(([^,)]*).*?\)>", r"\1", self.titles.get(self.info.name(row, o), (0, ""))[1]).split(" - ")[0]
                if s and "???" not in s and not area.startswith(("IDO", "Z")):
                    names[re.sub(r"^[Tt]he ", "", s)].add(area)

        def target(key: str):
            if key in self.SENT_TO:
                return self.SENT_TO[key]
            text = hints[key][1]
            found = sorted((m.start(), m.end(), n) for n in names if len(n) > 3 for m in re.finditer(r"\b" + re.escape(n) + r"\b", text, re.I))
            found = [f for f in found if not any(o[0] <= f[0] and o[1] >= f[1] and o[1] - o[0] > f[1] - f[0] for o in found)]
            if not found:
                return None
            pick = found[0]
            for f in found[1:]:  # a later place counts when the hero is sent there, not when it only says where the first one is
                if re.search(r"\b(to|towards|for|into|enter|reach)( the)?( [\w\']+){0,3} ?$", text[pick[1]:f[0]]):
                    pick = f
            area = sorted(names[pick[2]])[0]
            area = {"S07": "F10"}.get(area, area)  # (the ruins lie in the region)
            return area if area in number else None
        number = {a: i for i, a in enumerate(self.areas)}
        lines, ids = [], sorted((k for k in hints if k[0] in "ASBC"), key=lambda k: ("ASBC".index(k[0]), k[1:]))
        ends, steps, needs, (story, *first) = self.standing(ids)
        for k in ids:
            a = target(k)
            lines.append(f'    {{"{k}", {hints[k][0]}u, {number[a] if a else -1}, {"true" if "A020_01100" <= k <= "A030_01700" else "false"}, {ends[k]}}},')

        area_in = lambda s: m[1] if (m := re.match(r"([A-Z]\d+(?:_0\d)?)(?=_|$)", s or "")) else None
        ways = []
        for level, name, at, to in self.found["exits"]:
            a, t = area_in(level), area_in(to or name)
            if not a or not t or not at or a == t or a not in number or t not in number:
                continue
            at, area = world.place(level, at), re.split(r"_(?:Npc|Gmk|Sys|Shp|Cmp|Eve|Map|Que)(?:_|$)", level + "_")[0]
            rows = [r for r in dict.fromkeys(world.floors(area, at)) if r in world.rows and world.covers(r, at)]
            if not rows:
                others = [r for r in world.rows if own(area, r) and world.covers(r, at)]
                rows = [q] if (q := world.lowest(others, at)) else others[:1]
            if not rows:
                continue
            x, y, z = map(round, at)
            same = next((w for w in ways if w[0] == number[a] and w[1] == number[t] and max(abs(w[2] - x), abs(w[3] - y), abs(w[4] - z)) < 600), None)
            if same:
                same[5].update(world.rows[r][0] for r in rows)
            else:
                ways.append([number[a], number[t], x, y, z, {world.rows[r][0] for r in rows}])
        self.write("goal", [IDS, "", "/// The story's hints in its order: the id, where its text (an FString) starts in the decoded kGuideText, the area it sends",
                            "/// the hero to (index into kAreas, -1: none named), whether Heliodor's front gate is closed to him then, the step of the story",
                            "/// it belongs to (index into kGoalSteps, -1: only in kGoalsFirst), what else it needs (first and count in kGoalNeeds).", "inline constexpr GoalPin kGoals[] = {", *lines, "};", "",
                            "/// The steps of the story in each chapter's order: the save flag (kind 5; the key of its name, see FlagKey) and the chapter.", "inline constexpr GoalStep kGoalSteps[] = {", *steps, "};", story, "",
                            "/// What a hint needs besides its step: see GoalNeed.", "inline constexpr GoalNeed kGoalNeeds[] = {", *needs, "};", "",
                            "/// The exceptions, asked first and in this order: see GoalFirst.", "inline constexpr GoalFirst kGoalsFirst[] = {", *first, "};", "",
                            "/// Ways from one area to another: from and to (indexes into kAreas), x, y, z, the pictures it is on.", "inline constexpr WayPin kWays[] = {",
                            *[f"    {{{f}, {t}, {x}, {y}, {z}, {{{', '.join(map(str, sorted(p) + [-1] * (3 - len(p))))}}}}}," for f, t, x, y, z, p in sorted(ways, key=lambda w: w[:3])],
                            "};", f"inline constexpr int kGate[2] = {{{number['C01']}, {number['F01']}}}; ///< Heliodor and the region outside its front gate", ""])

    # ------------------------------------------------ the quests' texts and rewards

    def quest_page(self) -> None:
        p, pays = self.game.package("JackGame/Content/DataTables/Item/DT_ItemTable_EventGet"), {}
        number = {n: i for i, n in enumerate(self.gear)}
        at = {}
        for o in range(len(p.body) - 8):
            if struct.unpack_from("<i", p.body, o + 4)[0] < 5000 and re.fullmatch(r"Quest_ItemGet_Q\d{3}", n := p.name_at(p.body, o)):
                at[n] = o
        for n, o in at.items():  # a row: its name, then per thing its name and how many
            until, things = min([q for q in at.values() if q > o] + [o + 80]), []
            for q in range(o + 16, until - 8):
                if (i := number.get(p.name_at(p.body, q))) is not None:
                    things.append((i, struct.unpack_from("<i", p.body, q + 8)[0]))
            pays[n[-3:]] = things
        given, lines = {}, []
        for g in self.givers:
            given.setdefault(g["quest"], g["area"])
        for q in self.quests:
            at = []
            for part in ("Start", "Progress", "Complete", "End"):
                key = f"+Quest+{part}Description_{q}"
                if key not in self.quest_texts or "\u203b" in self.quest_texts[key][1]:  # (eight have none of their own for "ready to hand in")
                    key = key.replace("Complete", "Progress")
                at.append(f"{self.quest_texts[key][0]}u")
            words, things = self.quest_texts.get(f"+Quest+Reward[0].PowerUpText_{q}", (0,))[0], pays.get(q[-3:], [])
            things = ", ".join("{%d, %d}" % t for t in things + [(-1, 0)] * (2 - len(things)))
            lines.append(f"    {{{{{', '.join(at)}}}, {{{things}}}, {words}u, {self.areas.index(given[q])}}}, // {q}")
        self.write("quests", [NUMBERS.replace("no pictures, no text", "no text"), "", "/// Per kQuests: where its texts (FStrings) start in the decoded kQuestText: open, accepted, ready to hand in, finished; what it",
                              "/// pays: up to two {item, amount}, or where the words for it start; the area of the one who gives it, into kAreas.", "inline constexpr QuestInfo kQuestInfo[] = {", *lines, "};", ""])

    # ------------------------------------------------ pictures of the interface, font, items

    def interface(self, world: World) -> None:
        common, modern = "JackGame/Content/UIs_common/Texture/", "JackGame/Content/UIs_modern/Texture/"
        map_icon, category, face = common + "Icon/MapIcon/T_Hud_Icon_Map", common + "Icon/Category/T_Hud_Icon_Item_Category_", common + "Face/T_Hud_Icon_Chara_"
        fixed = [("window", modern + "T_Hud_Main_Window_007"), ("line", modern + "T_Hud_Main_Window_010"), ("check", common + "Icon/T_Hud_Icon_CheckMark_000"), ("pointer", common + "Icon/T_Hud_Icon_ActionCursor_Arrow_1"),
                 ("hero", map_icon + "_Pc_000"), ("chest", map_icon + "_Casinokeihin"), ("sparkle", map_icon + "_Saisyu_000"), ("gather", category + "Kouseki"), ("pot", "T_Hud_Icon_Item_I_OTH_017"),
                 ("book", category + "Recipe"), ("gold", "T_Hud_Icon_Gold_Jp")]
        fixed += [(n, map_icon + "_" + f) for n, f in (("weapon", "Bukiya"), ("armour", "Bouguya"), ("items", "Douguya"), ("inn", "Yadoya"), ("church", "Kyoukai"), ("bank", "Ginkou"), ("tokens", "Casinocoin"),
                  ("medal", "Medalstamp"), ("camp", "Camp"), ("bell", "HorseCall"), ("landing", "LandingPoint_000"), ("whale", "LandingPoint_001"), ("pier", "Sanbashi"), ("gondola", "Gondola"), ("well", "Ido"))]
        fixed += [(n, map_icon + "Kyoten_" + f) for n, f in (("world", "Inotinotaiju"), ("village", "Mura"), ("castle", "Siro"), ("dungeon", "Dungeon"), ("temple", "Sinden"), ("academy", "Medarujogakuen"),
                  ("race", "Umarace"), ("casino", "Casino_S"))]
        fixed += [("zoom", map_icon + "_RuraPoint_001"), ("anchor", map_icon + "_RuraPoint_003"), ("arrow", common + "T_Hud_Arrow_000"),
                  ("quest", "JackGame/Content/L10N/en/UIs_common/Texture/Icon/T_Hud_Icon_Npc_Quest_000_Jp"), ("scroll", common + "Icon/T_Hud_Icon_Quest_000"), ("goal", map_icon + "_Destination2"),
                  ("bag", category + "Dougu"), ("clothes", category + "Karada")]
        fixed += [(f"{n}{i}", f"{face}{f}_P00{i}{'_1' if i == 4 else ''}_000") for n, f in (("face", "Face"), ("bust", "Bust")) for i in range(1, 9)]
        fixed += [("key", category + "Daizinamono"), ("frame", modern + "T_Hud_Main_Window_008"), ("cursor", common + "T_Hud_Cursor_000"), ("hp", common + "T_Hud_Chara_Status_Bar_000"),
                  ("mp", common + "T_Hud_Chara_Status_Bar_001"), ("no-hand", category + "Buki_Soubinasi"), ("no-off", category + "Sude_Hidari_Soubinasi"), ("no-head", category + "Atama_Soubinasi"),
                  ("no-body", category + "Karada_Soubinasi"), ("no-extra", category + "Accessories_Soubinasi")]
        files = {n.split("/")[-1][:-5]: n for n in self.game.files if n.endswith(".uexp") and "/T_Hud_" in n and "L10N" not in n and "UIs_" in n}
        pins, pictures, at = Pins(self.game), [], {}

        def add(name: str, path: str) -> int:
            pictures.append(pins.pin(name, path if path.endswith(".uexp") else files[path] if path in files else path + ".uexp", "BC7"))
            at[name] = len(pictures) - 1
            return at[name]
        for n, path in fixed:
            add(n, path)
        icon = lambda i: files.get("T_Hud_Icon_Item_" + i)
        stand_in = lambda i: at["weapon" if i[0] == "W" else "clothes" if "_CLO_" in i and i[0] == "E" else "book" if i[:4] == "I_R_" else "key" if i[:4] == "I_S_" else "bag"]
        shown = [at[i] if i in at else add(i, icon(i)) if icon(i) else at["book" if i.startswith("I_R_") else "clothes" if "_CLO_" in i else "bag"] for i in self.used]
        items = []
        for i, (name, _) in self.items.items():
            if re.match("[WEAI]_", i):
                q = i if icon(i) else re.sub(r"_[123](\d{3})$", r"_0\1", i)  # a forged one (+1 to +3: 1045 for 0045) has the plain one's picture
                items.append((i, name, self.abouts.get(i, 0), (at[q] if q in at else add(q, icon(q))) if icon(q) else stand_in(i)))
        items.sort()
        self.gear = [i[0] for i in items]

        # the signs of what ails or helps a fighter
        effects, status = self.game.table("OddEffect/DT_OddEffect", sized=True), self.game.table("OddEffect/DT_OddEffectStatus")
        signs = {}
        for k in effects.rows:
            s = effects.name(k, 47 + 8 * effects.number(k, 28))  # (after a list of names, mostly empty)
            if s in status.rows and "Icon_OES" in (path := status.name(s, 229)):
                signs[k] = path.split(".")[-1].split("T_Hud_Icon_OES_")[-1]
        for n in sorted(set(signs.values())):
            add("oes-" + n, common + "Icon/Joutai/T_Hud_Icon_OES_" + n)
        add("pep", common + "T_Hud_Chara_Status_Bar_003"), add("pepped", common + "Icon/T_Hud_Icon_Zone")
        for n in ("GN00002_002", "GN00003_012", "GN00009_002", "GN00010_002", "GN00016_002", "GN00018_013", "GN00021_002", "GN00038_012"):  # who fights along for a while
            add("guest-" + n[:7], f"{face}Battle_{n}")
        levels = [pins.pin(f"DT_LevelUp_P00{n}", f"JackGame/Content/DataTables/Player/DT_LevelUp_P00{n}.uexp") for n in range(1, 9)]
        font = pins.pin("Garrick", "JackGame/Content/Fonts/FONTF_Garrick.ufont")
        quests = pins.pin("DT_TextPackUI", f"JackGame/Content/{TEXTS}DT_TextPackUI.uexp")
        guide = pins.pin("DT_TextPackScenario", "JackGame/Content/L10N/en/Scenario/DT_TextPackScenario.uexp")
        titles = pins.pin("DT_TextDataGame", f"JackGame/Content/{TEXTS}DT_TextDataGame.uexp")
        self.write("ui", [NUMBERS, f"// {len(pictures)} pictures of the game's interface, its English font and the {len(world.rows)} map titles.", "", "inline constexpr u32 kUiBlocks[] = {", *wrap(pins.blocks, 12), "};", "",
                          "inline constexpr PicturePin kUi[] = {", *["    " + p + "," for p in pictures], "};", "", "/// Each item's picture: item (as in kItemNameAt) -> index into kUi.",
                          "inline constexpr std::uint16_t kItemIcon[] = {", *wrap(shown, 16), "};", "", f"inline constexpr PicturePin kFont = {font};", f"inline constexpr PicturePin kTitleText = {titles};",
                          f"inline constexpr PicturePin kQuestText = {quests};", f"inline constexpr PicturePin kGuideText = {guide};", "",
                          "/// Where each map row's title (an FString) starts in the decoded kTitleText: same order as kRows.", "inline constexpr u32 kRowTitleAt[] = {",
                          *wrap((self.titles[self.title_key(r)][0] for r in world.rows), 12), "};", ""])
        self.write("items", [IDS, f"// {len(items)} items.", "", "/// Sorted by id.", "inline constexpr ItemEntry kItems[] = {", *side_by_side([f'{{"{i}", {a}u, {t}u, {x}}}' for i, a, t, x in items], 4), "};", ""])
        self.write("party", [IDS, "// The tables of what each level takes.", "", "/// Per member, blocks in kUiBlocks.", "inline constexpr PicturePin kLevelTables[] = {", *["    " + l + "," for l in levels], "};", ""])
        self.signs = sorted((k, at["oes-" + v]) for k, v in signs.items())

    # ------------------------------------------------ monsters

    def monsters(self) -> None:
        number = {n: i for i, n in enumerate(self.gear)}
        drops, book, stats = self.game.table("Monster/DT_MonsterDrop"), self.game.table("Monster/DT_Zukan"), self.game.table("Monster/DT_Monster", sized=True)
        item = lambda k, o: number.get(drops.name(k, o), -1)
        left = sorted((k, item(k, 24), item(k, 36)) for k in drops.rows if re.fullmatch(r"M\d{3}_E\d{3}\w*", k))
        left = [m for m in left if m[1] >= 0 or m[2] >= 0]
        self.write("battle", [IDS, f"// {len(self.signs)} statuses, {len(left)} monsters.", "", "/// The statuses that have a sign, sorted by id: the sign is an index into kUi.", "inline constexpr StatusSign kSigns[] = {",
                              *side_by_side(['{"%s", %d}' % s for s in self.signs], 4), "};", "", "/// What a monster may leave behind, sorted by id: indexes into kItems, -1: nothing.",
                              "inline constexpr MonsterDrop kDrops[] = {", *side_by_side(['{"%s", %d, %d}' % m for m in left], 5), "};", ""])

        words = r"\+(ZukanDisplayName\+Name|ZukanMemo\+)"
        texts = self.game.texts(TEXTS + "DT_TextPackCommon", words)
        places, lives, entries = [], [], []
        for k in sorted(book.rows, key=lambda k: book.number(k, 24)):
            kin = [n for n in [k] + [book.name(k, o) for o in (*range(472, 560, 8), *range(32, 152, 8))] if n != "None"]  # itself, its variants
            memo = next((m for n in kin if (m := f"+ZukanMemo+{n}_Memo") in texts), None)
            has, gives = next((n for n in kin if n in stats.rows), None), next((n for n in kin if n in drops.rows), None)
            if not (has and gives and memo and f"+ZukanDisplayName+Name_{k}" in texts):
                continue
            first, counts = len(lives), []
            for o, most in ((152, 20), (312, 10), (392, 10)):  # where it lives, act by act (Y: the altars of the 2D mode)
                here = dict.fromkeys(self.titles["Game_LN_" + n][0] for i in range(most) if (n := book.name(k, o + 8 * i)) != "None" and n[0] != "Y")
                places += [t for t in here if t not in places]
                lives += [places.index(t) for t in here]
                counts.append(len(here))
            entries.append((k, texts[f"+ZukanDisplayName+Name_{k}"][0], texts[memo][0], stats.starts[has], drops.starts[gives], item(gives, 24), item(gives, 36), first, counts))
        rank = {k: i for i, k in enumerate(sorted((e[0] for e in entries), key=lambda k: book.number(k, 28)))}
        pins = Pins(self.game)
        text = pins.pin("DT_TextPackCommon", f"JackGame/Content/{TEXTS}DT_TextPackCommon.uexp")
        table = [pins.pin(n, f"JackGame/Content/DataTables/Monster/{n}.uexp") for n in ("DT_Monster", "DT_MonsterDrop")]
        self.write("bestiary", [IDS, f"// {len(entries)} monsters of the game's own book, {len(places)} places.", "", "inline constexpr u32 kBookBlocks[] = {", *wrap(pins.blocks, 12), "};",
                                f"inline constexpr PicturePin kBookText = {text};", f"inline constexpr PicturePin kMonsterTable = {table[0]};", f"inline constexpr PicturePin kDropTable = {table[1]};", "",
                                "/// Where each place's name (an FString) starts in the decoded kTitleText.", "inline constexpr u32 kPlaceTitleAt[] = {", *wrap((f"{p}u" for p in places), 12), "};",
                                "/// Into kPlaceTitleAt, per monster and act.", "inline constexpr u8 kLivesIn[] = {", *wrap(lives, 32), "};", "", "/// In the book's order, which is about the story's.",
                                "inline constexpr BookEntry kMonsters[] = {",
                                *[f'    {{"{k}", {a}u, {m}u, {s}u, {d}u, {rank[k]}, {c}, {r}, {f}, {{{", ".join(map(str, n))}}}}},' for k, a, m, s, d, c, r, f, n in entries], "};", ""])
        self.sprites([e[0] for e in entries])

    #: monsters whose picture in the 2D mode goes by another name
    SPRITES = {"M216_E006": "m052d", "M216_E007": "m052e", "M601_E001": "m208a", "M602_E001": "m209h", "M602_E002": "m223h", "M607_E002": "m137b", "M616_E001": "m209d", "M616_E002": "m223d", "M620_E001": "m040d",
               "M701_E001": "m201b", "M704_E001": "m203b", "M714_E001": "m069d", "M716_E001": "m203a", "M717_E001": "m201a", "M722_E001": "m222a"}

    def sprites(self, monsters: list[str]) -> None:
        """The 2D mode's picture of each monster: its tables only name them in Japanese, as does the book."""
        folder = "JackGame/Content/TripleData_Multi/"
        data, found = game_files.unpack_2d(self.game.read(folder + "common/common_game.pack")), collections.defaultdict(collections.Counter)
        plain = lambda t: re.sub(r"[\s・･=＝\-‐－]", "", unicodedata.normalize("NFKC", re.sub("\x02[^\x03]*\x03", "", re.sub(r"<[^>]*>", "", t)).replace("\x01", "")))
        for m in re.finditer(rb"(m\d{3}[a-z])\0", data):
            s = data[max(0, m.start() - 90):m.start()]
            s = s[:-4] if s.endswith(b"&&&&") else s
            s = s.rstrip(b"@") if s.endswith(b"@@") else s
            s = s[s.rfind(b"&&&&") + 4 if b"&&&&" in s else 0:]
            if s.endswith(b"\0\0") and len(s) % 2 == 0:
                found[plain(s.decode("utf-16le", "replace").rstrip("\0").replace("\n", ""))][m[1].decode()] += 1
        names = self.game.texts("DataTables/Text/DT_TextPackCommon", r"\+ZukanDisplayName\+Name")
        got = {}
        for k in monsters:
            name = names.get("+ZukanDisplayName+Name_" + k, (0, ""))[1]
            for n in (plain(name), plain(re.sub(r"（.*?）|\(.*?\)", "", name))):
                if n in found and k not in got:
                    got[k] = found[n].most_common(1)[0][0]
        got.update(self.SPRITES)
        if lost := [k for k in monsters if k not in got]:
            raise SystemExit(f"no 2D picture for {lost}")
        use, blocks, rows = sorted({got[k] for k in monsters}), [], []
        for s in use:
            path = f"{folder}battle/{s}.bin"
            archive, offset, _, raw, *_ = self.game.files[path]
            stored, sizes, _ = self.game.stored(path)
            pak = ("pakchunk0-Switch.pak", "pakchunk1-Switch.pak").index(archive.name)
            rows.append(f"    {{{pak}, {offset}ULL, {len(stored)}u, {raw}u, {len(blocks)}u, {len(sizes)}u, 0x{zlib.crc32(stored):08x}u, 0x{zlib.crc32(self.game.read(path)):08x}u}},")
            blocks += sizes
        self.write("sprites", [NUMBERS.replace("no pictures, no text", "no pictures"), f"// {len(use)} pictures of the 2D mode's fights.", "", "inline constexpr u32 kSpriteBlocks[] = {", *wrap(blocks, 14), "};",
                               "inline constexpr SpritePin kSprites[] = {", *rows, "};", "/// Per dq11::kMonsters: its picture, into kSprites.", "inline constexpr std::uint16_t kSpriteOf[] = {",
                               *wrap((use.index(got[k]) for k in monsters), 20), "};", ""])


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--romfs", required=True)
    ap.add_argument("--zstd", required=True)
    ap.add_argument("--check", action="store_true", help="write nothing, say what differs")
    ap.add_argument("--jobs", type=int, default=4)
    args = ap.parse_args()
    keep, library = game_files.temporary_library(args.zstd)
    start(args.romfs, library)
    folder = game_files.MODULES
    old = {p.name: p.read_text(encoding="utf8") for p in folder.glob("dq11_*.inc")}

    levels, found = [n for n in GAME.files if "/Maps/" in n and n.endswith(".umap")], collections.defaultdict(list)
    with ProcessPoolExecutor(args.jobs, initializer=start, initargs=(args.romfs, library)) as pool:
        for part in pool.map(scan, levels, chunksize=16):
            for k, v in part.items():
                found[k] += v
    print(len(levels), "levels:", ", ".join(f"{len(v)} {k}" for k, v in found.items()), flush=True)
    t = Tables(GAME, found, old)
    t.maps()
    world = World(found, t.new["dq11_maps.inc"])
    world.look(GAME)
    t.pickups(world)
    t.browse(world)
    t.goal(world)
    t.interface(world)
    t.quest_page()
    t.monsters()

    wrong = 0
    for name, text in t.new.items():
        if text == old.get(name):
            print(name, "is the same")
            continue
        wrong += 1
        a, b = old.get(name, "").split("\n"), text.split("\n")
        print(f"{name} {'differs' if args.check else 'written'}: {len(set(b) - set(a))} new lines, {len(set(a) - set(b))} gone")
        if not args.check:
            (folder / name).write_text(text, encoding="utf8", newline="\n")
    return 1 if args.check and wrong else 0


if __name__ == "__main__":
    sys.exit(main())
