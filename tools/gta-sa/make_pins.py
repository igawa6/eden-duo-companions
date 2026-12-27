#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes native/modules/gta_sa_pins.inc: where the companion finds the radar map, the icons, the lettering and the district names in the
player's own pakchunk0-Switch.pak (Grand Theft Auto: San Andreas - The Definitive Edition 1.0.8).

The output holds positions, sizes and CRC-32 values only, no game data. Two things come from Peanuts Native: the pak reader
(packer/uepak.py) and the open-source Oodle worker (third_party/ooz, unoodle).

    make_pins.py --pak pakchunk0-Switch.pak --uepak <folder of uepak.py> --unoodle <unoodle> --out native/modules/gta_sa_pins.inc
"""
import argparse, struct, subprocess, sys, zlib

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
for a in ("pak", "uepak", "unoodle", "out"):
    ap.add_argument("--" + a, required=True)
args = ap.parse_args()
sys.path.insert(0, args.uepak)
import uepak  # noqa: E402

PAK = uepak.Pak(args.pak)
WORKER = subprocess.Popen([args.unoodle], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
SA = "Gameface/Content/SanAndreas/"
TXD = SA + "Textures/txd/"
RADAR = SA + "Radar/"
LOC = "Gameface/Content/Localization/GTASA/"
MATERIALS = ["Blue1", "Blue_01", "Brown_01", "Brown_02", "Brown_04", "Brown_03", "Yellow_01", "Green_01", "Green_02", "Grey_01",
             "Grey_02", "Black_01", "Green_03", "Grey_03", "Maroon_01", "White_01", "Grey_04"]  # the module's colour numbers
LANGUAGES = ["en", "fr", "de", "es", "es-MX", "it", "pt-BR"]  # the ones the game's Latin lettering covers
WEAPONS = {0: "FIST", 1: "BRASS_KNUCKLES", 2: "GOLFCLUB", 3: "NIGHTSTICK", 4: "KNIFE", 5: "BASEBALL_BAT", 6: "SHOVEL", 7: "POOLCUE",
           8: "KATANA", 9: "CHAINSAW", 10: "DILDO1", 11: "DILDO3", 12: "DILDO4", 13: "DILDO3", 14: "FLOWERS", 15: "CANE", 16: "HAND_GRENADE",
           17: "TEARGAS", 18: "MOLOTOV", 22: "SEMI_AUTO_COLT_45", 23: "SILENCED_PISTOL", 24: "DESERT_EAGLE", 25: "CHROMEGUN",
           26: "SAWN_OFF_SHOTGUN", 27: "PUMPSHOTGUN", 28: "UZI", 29: "MP5", 30: "AK47", 31: "COLT_M4_SCOPE", 32: "TEC9",
           33: "COUNTRYSIDE_RIFLE", 34: "SNIPER_RIFLE", 35: "RPG", 36: "HEATSEEKER", 37: "FLAMETHROWER", 38: "MINIGUN", 39: "SATCHEL",
           40: "REMOTE_BOMB", 41: "SPRAYCAN", 42: "FIRE_EXTINGUISHER", 43: "CAMERA", 44: "NIGHTVISION", 45: "IRVISION", 46: "PARACHUTE"}
BLIPS = {5: "airYard", 6: "ammugun", 7: "barbers", 8: "BIGSMOKE", 9: "boatyard", 10: "burgerShot", 11: "bulldozer", 12: "CATALINAPINK",
         13: "CESARVIAPANDO", 14: "chicken", 15: "CJ", 16: "CRASH1", 17: "diner", 18: "emmetGun", 19: "enemyAttack", 20: "fire",
         21: "girlfriend", 22: "hostpital", 23: "LocoSyndicate", 24: "MADDOG", 25: "mafiaCasino", 26: "MCSTRAP", 27: "modGarage",
         28: "OGLOC", 29: "pizza", 30: "police", 31: "propertyG", 32: "propertyR", 33: "race", 34: "RYDER", 35: "saveGame", 36: "school",
         37: "qmark", 38: "SWEET", 39: "tattoo", 40: "THETRUTH", 41: "waypoint", 42: "TorenoRanch", 43: "triads", 44: "triadsCasino",
         45: "tshirt", 46: "WOOZIE", 47: "ZERO", 48: "dateDisco", 49: "dateDrink", 50: "dateFood", 51: "truck", 52: "cash", 53: "Flag",
         54: "gym", 55: "impound", 56: "light", 57: "runway", 58: "gangB", 59: "gangP", 60: "gangY", 61: "gangN", 62: "gangG", 63: "spray",
         64: "waypoint", 65: "waypoint"}


def decode(c, raw):
    WORKER.stdin.write(struct.pack("<QQ", len(c), raw) + c)
    WORKER.stdin.flush()
    n, = struct.unpack("<Q", WORKER.stdout.read(8))
    if n != raw:
        sys.exit("an Oodle block does not decode")
    return WORKER.stdout.read(raw)


# ---- pak members
members, blocks, index = [], [], {}


def member(path):
    """The number of a member in the table; the member is added the first time."""
    if path in index:
        return index[path]
    e = PAK.entry(path)
    if e["method"] != "Oodle" or e["encrypted"] or (len(e["blocks"]) > 1 and e["block_size"] != 0x10000):
        sys.exit(f"{path}: not stored as expected")
    head = e["blocks"][0][0]
    at = head
    for s, n in e["blocks"]:
        if s != at:
            sys.exit(f"{path}: its blocks are not back to back")
        at += n
    stored = PAK.read_at(e["off"] + head, at - head, 0)
    raw = PAK.read(path, decode)
    members.append((e["off"] + head, at - head, e["raw"], len(blocks), len(e["blocks"]), zlib.crc32(stored), zlib.crc32(raw), path.rsplit("/", 1)[1]))
    blocks.extend(n for _, n in e["blocks"])
    index[path] = len(members) - 1
    return index[path]


# ---- cooked Unreal 4.26 packages: names, imports, exports and tagged properties
def fstr(b, p):
    n, = struct.unpack_from("<i", b, p)
    p += 4
    if n >= 0:
        return b[p:p + n - 1].decode("utf-8", "replace") if n else "", p + n
    return b[p:p - 2 * n - 2].decode("utf-16le", "replace"), p - 2 * n


class Package:
    def __init__(self, path):
        a = PAK.read(path + ".uasset", decode)
        self.head = len(a)
        self.b = a + PAK.read(path + ".uexp", decode)
        legacy, = struct.unpack_from("<i", a, 4)
        n, = struct.unpack_from("<i", a, 20)
        p = 24 + 20 * n + 4
        _, p = fstr(a, p)
        _, nc, no = struct.unpack_from("<Iii", a, p)
        _, _, ec, eo, ic, io = struct.unpack_from("<6i", a, p + 12)
        self.names = []
        for _ in range(nc):
            t, no = fstr(a, no)
            no += 4
            self.names.append(t)
        self.imports = [self.name(a, io + 28 * i + 20) for i in range(ic)]
        self.exports = []
        for i in range(ec):
            o = eo + 104 * i
            self.exports.append((struct.unpack_from("<i", a, o)[0], self.name(a, o + 16), struct.unpack_from("<q", a, o + 36)[0]))

    def name(self, b, p):
        i, k = struct.unpack_from("<ii", b, p)
        return (self.names[i] if 0 <= i < len(self.names) else "?") + (f"_{k - 1}" if k > 0 else "")

    def object(self, i):
        return None if i == 0 else self.exports[i - 1][1] if i > 0 else self.imports[-i - 1]

    def properties(self, p):
        r, b = {}, self.b
        while True:
            n = self.name(b, p)
            p += 8
            if n == "None":
                return r, p
            t = self.name(b, p)
            size, _ = struct.unpack_from("<ii", b, p + 8)
            p += 16
            if t == "StructProperty":
                p += 24
            elif t == "BoolProperty":
                p += 1
            elif t in ("ByteProperty", "EnumProperty", "ArrayProperty", "SetProperty"):
                p += 8
            elif t == "MapProperty":
                p += 16
            p += 1 + (16 if b[p] else 0)
            r[n] = struct.unpack_from("<i", b, p)[0] if t == "ObjectProperty" else (p, size)
            p += size

    def array(self, value):
        n, = struct.unpack_from("<i", self.b, value[0])
        p, r = value[0] + 4 + 8 + 8 + 8 + 8 + 16 + 1, []
        for _ in range(n):
            d, p = self.properties(p)
            r.append(d)
        return r


# ---- the radar map: one static mesh per piece, all in the same place
meshes, sections = [], []
blueprint = Package(RADAR + "BP_Radar_SA")
for cls, _, off in blueprint.exports:
    if blueprint.object(cls) != "StaticMeshComponent":
        continue
    d, _ = blueprint.properties(off)
    if "StaticMesh" not in d:
        continue
    name = blueprint.object(d["StaticMesh"])
    if name == "SM_Water_Plane":  # the sea is the background colour
        continue
    if any(k in d for k in ("RelativeLocation", "RelativeRotation", "RelativeScale3D")):
        sys.exit(f"{name}: placed on its own")
    m = Package(RADAR + name)
    b = m.b
    start = next(o for c, _, o in m.exports if m.object(c) == "StaticMesh")
    props, p = m.properties(start)
    mats = [m.object(x["MaterialInterface"]) for x in m.array(props["StaticMaterials"])]
    i = p
    while True:  # the position buffer: stride 12, count, element size 12, count
        i = b.index(struct.pack("<I", 12), i + 1)
        n, size, count = struct.unpack_from("<III", b, i + 4)
        if size == 12 and count == n and n > 2:
            break
    for q in range(p, i):  # the sections: nine integers each
        ns, = struct.unpack_from("<i", b, q)
        if not 1 <= ns <= len(mats) + 4 or q + 4 + 36 * ns > i:
            continue
        s = [struct.unpack_from("<9i", b, q + 4 + 36 * k) for k in range(ns)]
        if s[0][1] == 0 and all(0 <= x[0] < len(mats) and x[2] > 0 and 0 <= x[4] < n and all(v in (0, 1) for v in x[5:]) for x in s) and \
                all(y[1] == x[1] + 3 * x[2] for x, y in zip(s, s[1:])):
            break
    else:
        sys.exit(f"{name}: no sections")
    total = s[-1][1] + 3 * s[-1][2]
    j = i + 16 + 12 * n
    while True:  # the index buffer: element size 1, byte count
        j += 1
        size, count = struct.unpack_from("<II", b, j)
        if size == 1 and count in (2 * total, 4 * total):
            break
    meshes.append((member(RADAR + name + ".uexp"), i + 16 - m.head, n, j + 8 - m.head, int(count == 4 * total), total, len(sections), len(s)))
    for x in s:
        number = [k for k, y in enumerate(MATERIALS) if mats[x[0]].endswith(y)]
        if len(number) != 1:
            sys.exit(f"{name}: material {mats[x[0]]}")
        sections.append((number[0], x[1], x[2]))


# ---- pictures: one mip, rows in order
FORMATS = {"PF_B8G8R8A8": 0, "PF_DXT1": 1, "PF_DXT5": 2}


def picture(path):
    k = member(path + ".uexp")
    b = PAK.read(path + ".uexp", decode)
    i = b.index(b"PF_")
    f = b[i:b.index(b"\0", i)].decode()
    p = i + len(f) + 1 + 8
    _, flags, n, _ = struct.unpack_from("<iIii", b, p)
    if not flags & 0x40:
        sys.exit(f"{path}: not inline")
    w, h, _ = struct.unpack_from("<iii", b, p + 24 + n)
    return k, p + 24, w, h, FORMATS[f]


out = ["// Generated by tools/gta-sa/make_pins.py. Positions, sizes and CRC-32 values of members of the player's own pakchunk0-Switch.pak (game 1.0.8); no game data.", ""]


def table(kind, name, rows, comment):
    out.append(f"// {comment}")
    out.append(f"inline constexpr {kind} {name}[] = {{")
    out.extend("    " + r for r in rows)
    out.extend(["};", ""])


def fields(t):
    return "{" + ", ".join(map(str, t)) + "},"


fonts = [picture(TXD + "T_font1_BC"), picture(TXD + "T_font2_BC")]
marks = [picture(TXD + "T_radar_waypoint_BC"), picture(SA + "Textures/mobile/T_steering_wheel_icon_BC")]
weapons = [(k, "{" + ", ".join(map(str, picture(SA + f"UI/Textures/Weapons/T_{n}_BC"))) + "}") for k, n in WEAPONS.items()]
blips = [(k, "{" + ", ".join(map(str, picture(TXD + f"T_radar_{n}_BC"))) + "}") for k, n in BLIPS.items()]
zones = member("Gameface/Content/OriginalData/GTASA/data/info.zon")
texts = [(f'"{n}"', member(f"{LOC}{n}/GTASA.locres")) for n in LANGUAGES]

table("Member", "kMembers", [f"{{{m[0]}ull, {m[1]}, {m[2]}, {m[3]}, {m[4]}, 0x{m[5]:08x}, 0x{m[6]:08x}}}, // {m[7]}" for m in members],
      "offset of the stored blocks, stored size, decoded size, first block, block count, CRC-32 stored, CRC-32 decoded")
table("u32", "kBlocks", [", ".join(map(str, blocks[i:i + 16])) + "," for i in range(0, len(blocks), 16)], "stored size of each 64 KiB block")
table("Mesh", "kMeshes", map(fields, meshes), "member, vertices at, vertex count, indices at, 32-bit indices, index count, first section, section count")
table("Section", "kSections", map(fields, sections), "colour number, first index, triangle count")
table("Picture", "kFonts", map(fields, fonts), "member, pixels at, width, height, format")
table("Picture", "kMarks", map(fields, marks), "the waypoint, the steering wheel")
table("Numbered", "kWeapons", map(fields, weapons), "weapon number, picture")
table("Numbered", "kBlips", map(fields, blips), "blip number, picture")
table("Language", "kLanguages", map(fields, texts), "locale, member")
out.append(f"inline constexpr u32 kZones = {zones};")
open(args.out, "w").write("\n".join(out) + "\n")
print(len(members), "members,", len(meshes), "meshes,", len(sections), "sections,", sum(m[2] for m in members) // 1000000, "MB decoded,", sum(m[1] for m in members) // 1000, "kB stored")
