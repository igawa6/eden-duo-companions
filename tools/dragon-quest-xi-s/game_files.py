# SPDX-License-Identifier: GPL-3.0-or-later
"""Reads the player's own DRAGON QUEST XI S files for gen_tables.py: the archives, their packages, data tables and texts.

Everything stays in memory: nothing of the game is written anywhere. The archives' blocks and the map pictures are decoded by
the companion's own code (native/modules/dq11_lz5.c, dq11_tex.cpp, dq11_ink.cpp), built into a small library by build().
"""
from __future__ import annotations

import ctypes
import os
import re
import struct
import subprocess
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODULES = HERE.parents[1] / "native" / "modules"
ZSTD = ("common/entropy_common", "common/error_private", "common/fse_decompress", "common/zstd_common", "common/xxhash", "decompress/huf_decompress")


def build(zstd: str, out: str) -> str:
    """The companion's decoders as a library; `zstd` is the lib folder of a zstd source tree (as host_test.sh takes it)."""
    cc, cxx, objs, jobs = os.environ.get("CC", "gcc"), os.environ.get("CXX", "g++"), [], []
    inc = [f"-I{MODULES}", f"-I{zstd}", f"-I{zstd}/common", "-DZSTD_DISABLE_ASM=1", "-DZSTD_MULTITHREAD=0", "-O2", "-fPIC", "-w"]
    for src in [Path(zstd, f + ".c") for f in ZSTD] + [MODULES / "dq11_lz5.c", MODULES / "dq11_tex.cpp", MODULES / "dq11_ink.cpp", HERE / "game_files.cpp"]:
        objs.append(str(Path(out, src.stem + ".o")))
        jobs.append(subprocess.Popen([cc if src.suffix == ".c" else cxx, *(["-std=c++20"] if src.suffix == ".cpp" else []), *inc, "-c", str(src), "-o", objs[-1]]))
    if any([j.wait() for j in jobs]):
        raise SystemExit("the decoders did not compile")
    lib = str(Path(out, "game_files.dll" if os.name == "nt" else "game_files.so"))
    subprocess.run([cxx, "-shared", *(["-static"] if os.name == "nt" else []), *objs, "-o", lib], check=True)
    return lib


class Archive:
    """One .pak: its index, version 5 and older."""

    def __init__(self, path: Path):
        self.path, self.name, self.file = path, path.name, open(path, "rb")
        self.file.seek(-44, 2)
        magic, _, at, size = struct.unpack("<IIqq", self.file.read(24))
        if magic != 0x5A6F12E1:
            raise SystemExit(f"{path} is no archive of the game")
        self.file.seek(at)
        r = Reader(self.file.read(size))
        self.mount, self.entries = r.text().replace("../../../", ""), {}
        for _ in range(r.get("i")):
            name = r.text()
            offset, stored, raw, method = r.get("qqqI")
            r.at += 20
            blocks = [r.get("qq") for _ in range(r.get("i"))] if method else []
            r.at += 5  # whether it is encrypted (none is), how large a block is
            self.entries[self.mount + name] = (self, offset, stored, raw, method, blocks)


class Reader:
    """Little-endian values and Unreal's strings; with a package's names also its FNames."""

    def __init__(self, data: bytes, names: list[str] | None = None, at: int = 0, imports=()):
        self.data, self.names, self.at, self.imports = data, names, at, imports

    def get(self, form: str):
        v = struct.unpack_from("<" + form, self.data, self.at)
        self.at += struct.calcsize("<" + form)
        return v if len(v) > 1 else v[0]

    def text(self) -> str:
        n = self.get("i")
        size = -2 * n if n < 0 else n
        raw = self.data[self.at:self.at + size]
        self.at += size
        return raw.decode("utf-16le" if n < 0 else "latin1", "replace").rstrip("\0")

    def name(self) -> str:
        i, n = self.get("ii")
        if not 0 <= i < len(self.names):
            raise ValueError(f"no name at {self.at - 8:#x}")
        return self.names[i] + (f"_{n - 1}" if n else "")

    STRUCTS = {"Vector": "fff", "Rotator": "fff", "Vector2D": "ff", "LinearColor": "ffff", "Color": "BBBB", "IntPoint": "ii", "Guid": "IIII", "Quat": "ffff", "Vector4": "ffff", "Box2D": "ffffB"}

    def value(self, kind: str, size: int, info, in_array: bool = False):
        plain = {"IntProperty": "i", "UInt32Property": "I", "FloatProperty": "f", "Int64Property": "q", "UInt16Property": "H"}
        if kind in plain:
            return round(self.get("f"), 5) if kind == "FloatProperty" else self.get(plain[kind])
        if kind in ("NameProperty", "EnumProperty"):
            return self.name()
        if kind == "ByteProperty":
            return self.get("B") if (in_array and size == 1) or info == "None" else self.name()
        if kind == "BoolProperty":
            return bool(self.get("B"))
        if kind in ("ObjectProperty", "ClassProperty"):
            i = self.get("i")
            return self.imports[-i - 1][2] if i < 0 else i
        if kind == "StrProperty":
            return self.text()
        if kind in ("SoftObjectProperty", "AssetObjectProperty", "AssetClassProperty", "SoftClassProperty"):
            name, sub = self.name(), self.text()
            return name + (":" + sub if sub else "")
        if kind == "StructProperty":
            if info in self.STRUCTS:
                return self.get(self.STRUCTS[info])
            return self.name() + self.text() if info in ("StringAssetReference", "SoftObjectPath") else self.properties()
        raise ValueError(kind)

    def properties(self) -> dict:
        """The tagged properties here, up to "None". Kinds that are not needed read as None."""
        out = {}
        while (name := self.name()) != "None":
            kind = self.name()
            size, index = self.get("ii")
            info = flag = None
            if kind == "StructProperty":
                info = self.name()
                self.at += 16
            elif kind in ("ByteProperty", "EnumProperty", "ArrayProperty", "SetProperty"):
                info = self.name()
            elif kind == "BoolProperty":
                flag = bool(self.get("B"))
            elif kind == "MapProperty":
                info = (self.name(), self.name())
            if self.get("B"):
                self.at += 16
            end = self.at + size
            try:
                if kind == "BoolProperty":
                    v = flag
                elif kind == "ArrayProperty":
                    count = self.get("i")
                    inner = None
                    if info == "StructProperty":
                        self.name(), self.name(), self.get("ii")
                        inner = self.name()
                        self.at += 16
                        if self.get("B"):
                            self.at += 16
                    v = [self.value(info, (size - 4) // max(count, 1), inner, True) for _ in range(count)]
                else:
                    v = self.value(kind, size, info)
            except (ValueError, IndexError, struct.error):
                v = None
            self.at = end
            out[name + (f"[{index}]" if index else "")] = v
        return out


class Package:
    """A cooked Unreal 4.18 package: names, imports, exports and the exports' properties."""

    def __init__(self, head: bytes, body: bytes):
        r = Reader(head)
        if r.get("I") != 0x9E2A83C1:
            raise ValueError("no package")
        r.at += 16
        r.at += 4 + 20 * struct.unpack_from("<i", head, r.at)[0]
        self.head = r.get("i")
        r.text()
        _, count, at = r.get("Iii")
        r.at += 8
        exports, exports_at, imports, imports_at = r.get("iiii")
        self.names, self.body = [], body
        r.at = at
        for _ in range(count):
            self.names.append(r.text())
            r.at += 4
        q = Reader(head, self.names, imports_at)
        self.imports = []
        for _ in range(imports):
            q.name()
            self.imports.append((q.name(), q.get("i"), q.name()))
        #: class, outer, name, size, where it starts in the body
        self.exports = []
        for i in range(exports):
            q.at = exports_at + 104 * i
            kind, self_super, _, outer = q.get("iiii")
            name, _ = q.name(), q.get("I")
            size, at = q.get("qq")
            self.exports.append((kind, outer, name, size, at - self.head, self_super))

    def kind(self, i: int) -> str:
        """The name an index points at: the class of an export, given its first value."""
        return self.imports[-i - 1][2] if i < 0 else self.exports[i - 1][2] if i > 0 else "Class"

    def reader(self, at: int) -> Reader:
        return Reader(self.body, self.names, at, self.imports)

    def properties(self, i: int) -> dict:
        return self.reader(self.exports[i][4]).properties()

    def name_at(self, data: bytes, at: int) -> str:
        i, n = struct.unpack_from("<ii", data, at)
        return self.names[i] + (f"_{n - 1}" if n else "") if 0 <= i < len(self.names) else f"?{i}"

    def table(self) -> tuple[int, int, int]:
        """A data table: how many rows, where the first starts in the body, where the last ends."""
        i = next(i for i, e in enumerate(self.exports) if "DataTable" in self.kind(e[0]))
        r = self.reader(self.exports[i][4])
        r.properties()
        r.get("i")
        return r.get("i"), r.at, self.exports[i][4] + self.exports[i][3]


class Table:
    """A data table by row name. `starts`: where each row begins in the .uexp file. Rows are all as wide, or give their size."""

    def __init__(self, package: Package, sized: bool = False):
        self.package, self.rows, self.starts = package, {}, {}
        count, at, end = package.table()
        width = 0 if sized else (end - at) // count
        if not sized and at + width * count != end:
            raise ValueError("rows of several widths")
        for _ in range(count):
            n = 12 + struct.unpack_from("<i", package.body, at + 8)[0] if sized else width
            row = package.body[at:at + n]
            key = package.name_at(row, 0)
            self.rows[key], self.starts[key] = row, at
            at += n
        if at != end:
            raise ValueError("the rows do not end with the table")

    def name(self, key: str, at: int) -> str:
        return self.package.name_at(self.rows[key], at)

    def number(self, key: str, at: int) -> int:
        return struct.unpack_from("<i", self.rows[key], at)[0]


class Game:
    """The files of an extracted RomFS (base and update together), later archives over earlier ones."""

    def __init__(self, romfs: str, library: str):
        folder = Path(romfs, "JackGame", "Content", "Paks")
        paths = sorted(folder.glob("*.pak"), key=lambda p: ("_P." in p.name, p.name))
        if not paths:
            raise SystemExit(f"no archives in {folder}")
        self.files = {}
        for p in paths:
            self.files.update(Archive(p).entries)
        self.lib = ctypes.CDLL(library)
        self.lib.dq_blocks.restype = ctypes.c_long
        self.lib.dq_blocks.argtypes = [ctypes.c_char_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_size_t]
        self.lib.dq_paper.argtypes = [ctypes.c_uint32, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p]
        self.lib.dq_ground.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_void_p]

    def stored(self, name: str) -> tuple[bytes, list[int], int]:
        """The bytes a pin covers, from the start of the entry; the blocks' lengths (none: stored as it is); the size of its head."""
        archive, offset, _, raw, method, blocks = self.files[name]
        head = 57 + 16 * len(blocks) if method else 53
        if blocks and (blocks[0][0] != offset + head or any(a[1] != b[0] for a, b in zip(blocks, blocks[1:]))):
            raise ValueError(f"{name}: its blocks are not side by side")
        archive.file.seek(offset)
        return archive.file.read(blocks[-1][1] - offset if blocks else head + raw), [b - a for a, b in blocks], head

    def read(self, name: str) -> bytes:
        data, blocks, head = self.stored(name)
        raw = self.files[name][3]
        if not blocks:
            return data[head:]
        starts, at = [], 0
        for n in blocks:
            starts.append(at)
            at += n
        out, form = ctypes.create_string_buffer(raw), ctypes.c_uint32 * len(blocks)
        if self.lib.dq_blocks(data[head:], form(*starts), form(*blocks), len(blocks), out, raw) != raw:
            raise ValueError(f"{name} does not unpack")
        return out.raw

    def package(self, name: str) -> Package:
        """`name` without its ending."""
        kind = ".umap" if name + ".umap" in self.files else ".uasset"
        return Package(self.read(name + kind), self.read(name + ".uexp"))

    def table(self, name: str, sized: bool = False) -> Table:
        return Table(self.package("JackGame/Content/DataTables/" + name), sized)

    def texts(self, name: str, wanted: str) -> dict[str, tuple[int, str]]:
        """A text table's entries whose key matches: where each FString starts in the .uexp file, and its text."""
        t, out = Table(self.package("JackGame/Content/" + name), sized=True), {}
        for key, row in t.rows.items():
            if re.match(wanted, key):
                n = t.number(key, 12)
                text = row[16:16 + n - 1].decode("latin1") if n > 0 else row[16:14 - 2 * n].decode("utf-16le", "replace") if n else ""
                out[key] = t.starts[key] + 12, text
        if not out:
            raise ValueError(f"no such text in {name}")
        return out

    def paper(self, pages: list[tuple[bytes, tuple]]) -> None:
        """The bare parchment, from the pages the companion takes it from."""
        for i, (data, pin) in enumerate(pages):
            if not self.lib.dq_paper(i, data, len(data), (ctypes.c_uint32 * 5)(*pin)):
                raise ValueError("a page of the parchment does not decode")

    def ground(self, data: bytes, pin: tuple, side: int) -> tuple[bytes, bytes]:
        """A map picture side x side: how bright each point is, and whether the map is drawn there (not bare parchment)."""
        light, drawn = ctypes.create_string_buffer(side * side), ctypes.create_string_buffer(side * side)
        if not self.lib.dq_ground(data, len(data), (ctypes.c_uint32 * 5)(*pin), side, light, drawn):
            raise ValueError("a map picture does not decode")
        return light.raw, drawn.raw


def unpack_2d(data: bytes) -> bytes:
    """A `.pack` of the 2D mode: "PACA", its size, then an LZ stream."""
    size, s, i, out = struct.unpack_from("<I", data, 4)[0], data, 8, bytearray()
    while len(out) < size and i < len(s):
        flags = s[i]
        i += 1
        for k in range(7, -1, -1):
            if len(out) >= size or i >= len(s):
                break
            if flags >> k & 1:
                a, b = s[i], s[i + 1]
                i += 2
                back = ((a & 15) << 8 | b) + 1
                for _ in range((a >> 4) + 3):
                    out.append(out[-back])
            else:
                out.append(s[i])
                i += 1
    return bytes(out[:size])


def temporary_library(zstd: str):
    """(folder to keep until the end, library)"""
    folder = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
    return folder, build(zstd, folder.name)
