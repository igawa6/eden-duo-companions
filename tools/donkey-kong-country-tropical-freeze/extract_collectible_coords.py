#!/usr/bin/env python3
"""Offline RomFS Collectible Coordinate & Puzzle GUID Extractor for DKTF.

Parses Retro Studios .pak archives in tools/local/romfs_dump/romfs/Worlds/, matches the 63
Stage UUIDs and 343 Puzzle Piece UUIDs from tools/local/saves/base/200pct/save.bin, extracts
exact Start/Goal/K-O-N-G/Puzzle Piece world coordinates from CEntityGOC headers
(magic 0x749749F1 with pos/rot/scale transform at -60..-24), normalizes along the
dominant travel axis, and generates:
  - native/modules/dkctf_stage_coords.h  (StageTrackCoords with start/goal/kong_t/puzzle_t)
  - native/modules/dkctf_stage_guids.h   (kStageGuids[63] + kStagePuzzleGuids[63][9] in RUDE LE CGuid order)
"""

from __future__ import annotations

import math
import re
import struct
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
ROMFS_WORLDS = REPO_ROOT / "tools" / "local" / "romfs_dump" / "romfs" / "Worlds"
SAVE_200PCT = REPO_ROOT / "tools" / "local" / "saves" / "base" / "200pct" / "save.bin"
OUT_COORDS_HEADER = REPO_ROOT / "native" / "modules" / "dkctf_stage_coords.h"
OUT_GUIDS_HEADER = REPO_ROOT / "native" / "modules" / "dkctf_stage_guids.h"

ENTITY_MAGIC = b"\x74\x97\x49\xf1"
SCALE_ONE = b"\x3f\x80\x00\x00\x3f\x80\x00\x00\x3f\x80\x00\x00"


def be_to_le_cguid(be_guid: bytes) -> bytes:
    """Convert Big-Endian save.bin/pak CGuid to RUDE in-memory Little-Endian CGuid."""
    d1, d2, d3 = struct.unpack_from(">IHH", be_guid, 0)
    return struct.pack("<IHH", d1, d2, d3) + be_guid[8:16]


def load_save_stage_records(save_path: Path) -> list[dict]:
    data = save_path.read_bytes()
    records: list[dict] = []
    pos = 0x0B4C
    idx = 0
    while pos + 8 <= 0x2A32:
        v1, v2 = struct.unpack_from(">II", data, pos)
        if v2 > 9:
            break
        uid = data[pos - 16 : pos]
        puz_uids = [data[pos + 8 + i * 16 : pos + 8 + (i + 1) * 16] for i in range(v2)]
        records.append({"index": idx, "uuid": uid, "puz_uids": puz_uids})
        pos = pos + 8 + v2 * 16 + 30
        idx += 1
    return records


def index_romfs_rooms() -> dict[bytes, tuple[Path, bytes]]:
    """Map ROOM UUID -> (pak_path, room_bytes) across all level .pak files."""
    rooms: dict[bytes, tuple[Path, bytes]] = {}
    for pak in sorted(ROMFS_WORLDS.rglob("*.pak")):
        if pak.name.startswith("w0") or pak.name == "MapLevel.pak":
            continue
        with open(pak, "rb") as f:
            hdr = f.read(0x40000)
            adir_pos = hdr.find(b"ADIR")
            if adir_pos < 0:
                continue
            count = struct.unpack_from(">I", hdr, adir_pos + 24)[0]
            pos = adir_pos + 28
            for _ in range(count):
                if hdr[pos : pos + 4] == b"ROOM":
                    uid = hdr[pos + 4 : pos + 20]
                    off, sz = struct.unpack_from(">QQ", hdr, pos + 20)
                    f.seek(off)
                    rooms[uid] = (pak, f.read(sz))
                pos += 36
    return rooms


def is_sane_xyz(x: float, y: float, z: float) -> bool:
    if not (math.isfinite(x) and math.isfinite(y) and math.isfinite(z)):
        return False
    if abs(x) >= 5000.0 or abs(y) >= 5000.0 or abs(z) >= 5000.0:
        return False
    if abs(x) < 1.0 and abs(y) < 1.0 and abs(z) < 1.0:
        return False
    for v in (x, y, z):
        if 0.0 < abs(v) < 1e-4:
            return False
    return True


def entity_pos_from_magic(room: bytes, magic_pos: int) -> tuple[float, float, float] | None:
    """Extract exact world position from a CEntityGOC record (magic 74 97 49 F1)."""
    # 1. Primary: entity's own trailing (pos, rot, scale) right before the next ENTITY_MAGIC or RFRM
    next_em = room.find(ENTITY_MAGIC, magic_pos + 24, min(len(room), magic_pos + 1600))
    next_rf = room.find(b"RFRM", magic_pos + 24, min(len(room), magic_pos + 1600))
    cands = [x for x in (next_em, next_rf) if x >= 0]
    if cands:
        end_pos = min(cands)
        if end_pos - magic_pos >= 60:
            sx, sy, sz = struct.unpack_from(">fff", room, end_pos - 12)
            if all(math.isfinite(s) and 0.05 <= s <= 20.0 for s in (sx, sy, sz)):
                x, y, z = struct.unpack_from(">fff", room, end_pos - 36)
                if is_sane_xyz(x, y, z):
                    return (x, y, z)

    if magic_pos < 64:
        return None
    # 2. Fallback: preceding transform at magic-60 (scale at magic-36)
    if room[magic_pos - 36 : magic_pos - 24] == SCALE_ONE:
        x, y, z = struct.unpack_from(">fff", room, magic_pos - 60)
        if is_sane_xyz(x, y, z):
            return (x, y, z)
    sx, sy, sz = struct.unpack_from(">fff", room, magic_pos - 36)
    if all(math.isfinite(s) and 0.05 <= s <= 20.0 for s in (sx, sy, sz)):
        x, y, z = struct.unpack_from(">fff", room, magic_pos - 60)
        if is_sane_xyz(x, y, z):
            return (x, y, z)
    return None


def find_be_xyz_strict(sub: bytes) -> tuple[float, float, float] | None:
    for i in range(0, len(sub) - 12):
        x, y, z = struct.unpack_from(">fff", sub, i)
        if is_sane_xyz(x, y, z) and (abs(x) > 5.0 or abs(y) > 5.0):
            return (x, y, z)
    return None


def find_entity_xyz_by_anchor(room: bytes, anchor_pos: int, allow_raw_scan: bool = True) -> tuple[float, float, float] | None:
    if anchor_pos < 0:
        return None
    # 1. Try owning CEntityGOC magic right before anchor_pos
    mpos = room.rfind(ENTITY_MAGIC, max(0, anchor_pos - 350), anchor_pos)
    if mpos >= 0:
        p = entity_pos_from_magic(room, mpos)
        if p is not None:
            return p
        # Check if entity's GUID is referenced by a parent/ObjectFollow entity
        eguid = room[mpos + 4 : mpos + 20]
        p2 = 0
        while True:
            p2 = room.find(eguid, p2)
            if p2 < 0:
                break
            if abs(p2 - mpos) > 300:
                pm = room.rfind(ENTITY_MAGIC, max(0, p2 - 350), p2)
                if pm >= 0:
                    pp = entity_pos_from_magic(room, pm)
                    if pp is not None:
                        return pp
                if allow_raw_scan:
                    c2 = find_be_xyz_strict(room[p2 : p2 + 300])
                    if c2 is not None:
                        return c2
            p2 += 1
    # 2. Fallback: ICTV link or strict BE float scan forward
    m = re.search(rb"ICTV(.)(.{16})", room[anchor_pos : anchor_pos + 160], re.DOTALL)
    if m:
        link_uid = m.group(2)
        lpos = 0
        while True:
            lpos = room.find(link_uid, lpos)
            if lpos < 0:
                break
            if abs(lpos - anchor_pos) > 350:
                lm = room.rfind(ENTITY_MAGIC, max(0, lpos - 350), lpos)
                if lm >= 0:
                    lp = entity_pos_from_magic(room, lm)
                    if lp is not None:
                        return lp
                if allow_raw_scan:
                    c2 = find_be_xyz_strict(room[lpos : lpos + 300])
                    if c2 is not None:
                        return c2
            lpos += 1
    return find_be_xyz_strict(room[anchor_pos : anchor_pos + 360]) if allow_raw_scan else None


def find_entity_by_name_pattern(
    room: bytes, pattern: bytes, exclude_sub: bytes = b" - ", allow_raw_scan: bool = True
) -> tuple[float, float, float] | None:
    """Find a CEntityGOC whose name matches pattern (skipping sub-components like 'KONG [O] - Render')."""
    for m in re.finditer(pattern, room):
        pos = m.start()
        end = room.find(b"\x00", pos)
        if end < 0 or end - pos > 120:
            continue
        # Ensure this is an Entity record (has ENTITY_MAGIC within 64 bytes before the string)
        mpos = room.rfind(ENTITY_MAGIC, max(0, pos - 80), pos)
        if mpos < 0:
            continue
        tail = room[m.end() : end]
        if exclude_sub and exclude_sub in tail:
            continue
        p = find_entity_xyz_by_anchor(room, pos, allow_raw_scan=allow_raw_scan)
        if p is not None:
            return p
    return None


def extract_stage_coords(pak_name: str, room: bytes, puz_uids: list[bytes]) -> dict:
    is_boss = pak_name.startswith("b0")
    is_k = "trophy" in pak_name

    # Find Spawn (start) and SlotMachine (goal) using exact CEntityGOC headers only
    start_xyz = find_entity_by_name_pattern(room, rb"1P - SpawnPoint", exclude_sub=b"")
    if start_xyz is None or abs(start_xyz[0]) > 2500.0:
        start_xyz = (0.0, 0.0, 0.0)

    goal_xyz = find_entity_by_name_pattern(room, rb"SlotMachine", exclude_sub=b" - ", allow_raw_scan=False)
    if goal_xyz is None and is_k:
        # K-Stages end with Trophy-TA Barrel / Trophy-TA - Prize / Relic
        goal_xyz = find_entity_by_name_pattern(room, rb"Trophy-TA Barrel|Trophy-TA - BarrelTAExploding|Trophy-TA - Prize", exclude_sub=b"", allow_raw_scan=False)
        if goal_xyz is None:
            # Fallback to max Puzzle Piece X + 40
            puz_xs = []
            for pu in puz_uids:
                cpos = room.find(b"COMP" + pu)
                if cpos >= 0:
                    mpos = room.rfind(ENTITY_MAGIC, max(0, cpos - 350), cpos)
                    pt = entity_pos_from_magic(room, mpos) if mpos >= 0 else None
                    if pt is not None and pt[0] > 50.0:
                        puz_xs.append(pt[0])
            if puz_xs:
                goal_xyz = (max(puz_xs) + 40.0, start_xyz[1], start_xyz[2])
    if goal_xyz is None or abs(goal_xyz[0]) > 3500.0:
        goal_xyz = None
    if goal_xyz is None or (abs(goal_xyz[0] - start_xyz[0]) < 50.0 and abs(goal_xyz[1] - start_xyz[1]) < 50.0):
        goal_xyz = (start_xyz[0] + 845.0, start_xyz[1], start_xyz[2])

    # Extract KONG letters (K, O, N, G) from Entity records (not '- Render' components!)
    kong_pts: list[tuple[float, float, float] | None] = [None, None, None, None]
    if not is_boss and not is_k:
        for idx, letter in enumerate((b"K", b"O", b"N", b"G")):
            pat = re.escape(b"KONG [" + letter + b"]")
            kong_pts[idx] = find_entity_by_name_pattern(room, pat, exclude_sub=b" - ", allow_raw_scan=False)
        # Fallback for any missing or near-zero (local-offset) letter: check ObjectFollow - KONG Letter
        for idx, letter in enumerate((b"K", b"O", b"N", b"G")):
            pt = kong_pts[idx]
            if pt is not None and abs(pt[0] - start_xyz[0]) >= 15.0:
                continue
            for m in re.finditer(re.escape(b"KONG [" + letter + b"]"), room):
                of_pos = room.rfind(b"ObjectFollow - KONG Letter", max(0, m.start() - 12000), m.start())
                if of_pos >= 0:
                    c = find_be_xyz_strict(room[of_pos : of_pos + 160])
                    if c is not None and abs(c[0] - start_xyz[0]) >= 15.0:
                        kong_pts[idx] = c
                        break
                c = find_entity_xyz_by_anchor(room, m.start(), allow_raw_scan=False)
                if c is not None and abs(c[0] - start_xyz[0]) >= 15.0:
                    kong_pts[idx] = c
                    break

    # Extract Puzzle Piece coordinates paired with their original BE UUID and bonus-room flag
    puz_entries: list[tuple[bytes, tuple[float, float, float] | None, bool]] = []
    for pu in puz_uids:
        cpos = room.find(b"COMP" + pu)
        pt = None
        ent_name = ""
        if cpos >= 0:
            mpos = room.rfind(ENTITY_MAGIC, max(0, cpos - 350), cpos)
            if mpos >= 0:
                pt = entity_pos_from_magic(room, mpos)
                nlen = struct.unpack_from(">I", room, mpos + 20)[0]
                if 0 < nlen < 120:
                    ent_name = room[mpos + 24 : mpos + 24 + nlen - 1].decode("ascii", errors="ignore")
        is_bonus_puz = ("Bonus" in ent_name) or (
            pt is not None and -130.0 <= pt[0] <= -70.0 and -220.0 <= pt[1] <= -90.0
        )
        if not is_bonus_puz and (pt is None or abs(pt[0] - start_xyz[0]) < 1.0):
            rpos = room.find(pu)
            pt2 = find_entity_xyz_by_anchor(room, rpos, allow_raw_scan=False) if rpos >= 0 else None
            if pt2 is not None and abs(pt2[0] - start_xyz[0]) >= 10.0:
                pt = pt2
        puz_entries.append((pu, pt, is_bonus_puz))

    # Extract Bonus Room entrance coordinates (BREnterExit - Enter / Bonus Room Barrel)
    bonus_pts: list[tuple[float, float, float]] = []
    if not is_boss and not is_k:
        for pat in (rb"BREnterExit - Enter", rb"Bonus Room Barrel"):
            for m in re.finditer(pat, room):
                mpos = room.rfind(ENTITY_MAGIC, max(0, m.start() - 120), m.start())
                if mpos >= 0:
                    pt = entity_pos_from_magic(room, mpos)
                    if pt is not None:
                        bonus_pts.append(pt)

    # Extract in-level Secret Exit portal (Portal_FX) and secondary SlotMachineOnly
    portal_pts: list[tuple[float, float, float]] = []
    for m in re.finditer(rb"Portal_FX", room):
        mpos = room.rfind(ENTITY_MAGIC, max(0, m.start() - 80), m.start())
        if mpos >= 0:
            pt = entity_pos_from_magic(room, mpos)
            if pt is not None:
                portal_pts.append(pt)

    slot_pts: list[tuple[float, float, float]] = []
    for m in re.finditer(rb"SlotMachineOnly", room):
        mpos = room.rfind(ENTITY_MAGIC, max(0, m.start() - 120), m.start())
        if mpos >= 0:
            pt = entity_pos_from_magic(room, mpos)
            if pt is not None:
                slot_pts.append(pt)

    dx = goal_xyz[0] - start_xyz[0]
    dy = goal_xyz[1] - start_xyz[1]
    use_y_axis = abs(dx) < 50.0 and abs(dy) >= 50.0

    def norm_coord(pt: tuple[float, float, float] | None, fallback_t: float, allow_behind_spawn: bool = False) -> float:
        if pt is None or is_boss:
            return fallback_t
        if use_y_axis:
            t = (pt[1] - start_xyz[1]) / dy
        elif abs(dx) >= 50.0:
            t = (pt[0] - start_xyz[0]) / dx
        else:
            return fallback_t
        # Real behind-spawn pieces (strictly negative -0.10 <= t < 0.0, e.g. 1-2 Piece #1 at -1.9%)
        # Exclude exact t == 0.0 (slaved minecart/rocket pickups with local X=0.0)
        if allow_behind_spawn and (-0.10 <= t < -1e-4):
            return 0.02
        if t < 0.01 or t > 1.55:
            return fallback_t
        return max(0.02, min(0.98, t))

    kong_raw: list[float | None] = [
        norm_coord(kong_pts[i], -1.0) if kong_pts[i] is not None else None for i in range(4)
    ]
    kong_raw = [t if (t is not None and 0.02 <= t <= 0.98) else None for t in kong_raw]

    # Keep the longest strictly increasing subset of real KONG letters (K < O < N < G),
    # then interpolate any missing/spline-attached letters between their valid neighbors.
    valid_idxs = [i for i, t in enumerate(kong_raw) if t is not None]
    best_chain: list[int] = []
    for mask in range(1, 16):
        chain = [i for i in valid_idxs if mask & (1 << i)]
        if len(chain) != bin(mask).count("1"):
            continue
        if all(kong_raw[chain[j]] + 0.04 <= kong_raw[chain[j + 1]] for j in range(len(chain) - 1)):
            if len(chain) > len(best_chain):
                best_chain = chain
    kong_norm = [0.18 + i * 0.21 for i in range(4)]
    if best_chain:
        for i in best_chain:
            kong_norm[i] = float(kong_raw[i])  # type: ignore[arg-type]
        # Interpolate gaps before first anchor, between anchors, and after last anchor
        first_i = best_chain[0]
        if first_i > 0:
            lo = 0.04
            hi = kong_norm[first_i]
            for j in range(first_i):
                kong_norm[j] = lo + (hi - lo) * ((j + 1) / (first_i + 1))
        for k in range(len(best_chain) - 1):
            a, b = best_chain[k], best_chain[k + 1]
            if b - a > 1:
                for j in range(a + 1, b):
                    kong_norm[j] = kong_norm[a] + (kong_norm[b] - kong_norm[a]) * ((j - a) / (b - a))
        last_i = best_chain[-1]
        if last_i < 3:
            lo = min(kong_norm[last_i], 0.98 - 0.02 * (3 - last_i))
            kong_norm[last_i] = lo
            hi = 0.98
            for j in range(last_i + 1, 4):
                kong_norm[j] = lo + (hi - lo) * ((j - last_i) / (3 - last_i))
            # Ensure earlier elements remain strictly smaller if last_i was clamped
            for j in range(last_i - 1, -1, -1):
                if kong_norm[j] >= kong_norm[j + 1] - 0.02:
                    kong_norm[j] = max(0.02, kong_norm[j + 1] - 0.02)

    # Normalize & deduplicate Bonus Room entrance t-values
    bonus_t_raw: list[float] = []
    for pt in bonus_pts:
        t = norm_coord(pt, -1.0)
        if 0.01 <= t <= 0.99:
            t_clamped = max(0.02, min(0.98, t))
            if not any(abs(t_clamped - ex) < 0.04 for ex in bonus_t_raw):
                bonus_t_raw.append(t_clamped)
    bonus_t_raw.sort()

    # Secret Exit portal coordinate: prefer in-level Portal_FX (0.05..1.25), else secondary SlotMachineOnly
    secret_t = 0.0
    goal_axis = goal_xyz[1] if use_y_axis else goal_xyz[0]
    for pt in portal_pts:
        ax = pt[1] if use_y_axis else pt[0]
        if abs(dx) >= 50.0 or use_y_axis:
            cand = ((ax - (start_xyz[1] if use_y_axis else start_xyz[0])) / (dy if use_y_axis else dx))
            if 0.05 <= cand <= 1.25:
                secret_t = min(0.98, cand)
                break
    if secret_t <= 0.01:
        for pt in slot_pts:
            ax = pt[1] if use_y_axis else pt[0]
            if abs(ax - goal_axis) > 10.0:
                cand = norm_coord(pt, -1.0)
                if 0.05 <= cand <= 1.25:
                    secret_t = min(0.98, cand)
                    break

    # Pair each puzzle piece's normalized t with its UUID, linking Bonus Room pieces to bonus_t_raw!
    n_puz = len(puz_entries)
    paired_puz: list[tuple[float, bytes]] = []
    bonus_puz_idx = 0
    for i, (pu, pt, is_bonus_puz) in enumerate(puz_entries):
        fallback_t = (i + 1) / float(n_puz + 1) if n_puz > 0 else 0.0
        if is_bonus_puz:
            if bonus_puz_idx < len(bonus_t_raw):
                t_val = bonus_t_raw[bonus_puz_idx]
            else:
                t_val = fallback_t
            bonus_puz_idx += 1
        else:
            t_val = norm_coord(pt, fallback_t, allow_behind_spawn=True)
        paired_puz.append((t_val, pu))
    paired_puz.sort(key=lambda item: item[0])

    return {
        "pak": pak_name,
        "start_axis": start_xyz[1] if use_y_axis else start_xyz[0],
        "goal_axis": goal_axis,
        "vertical": use_y_axis,
        "kong_t": kong_norm,
        "puz_t": [t for t, _ in paired_puz],
        "puz_guids_le": [be_to_le_cguid(pu) for _, pu in paired_puz],
        "bonus_t": bonus_t_raw[:3],
        "secret_t": secret_t,
    }


PAK_TO_STAGE_CODE: dict[str, str] = {
    "l01_mangrove_diddy.pak": "1-1", "l02_mangrove_dixie.pak": "1-2",
    "l03_mangrove_cranky.pak": "1-3", "l0a_mangrove_zips.pak": "1-A",
    "l04_mangrove_minecart.pak": "1-4", "l0b_mangrove_silhouette.pak": "1-B",
    "l06_trophy_vines.pak": "1-K", "b00_mangrove_seaLion.pak": "1-Boss",
    "l01_alps_windmills.pak": "2-1", "l02_alps_rambi.pak": "2-2",
    "l03_alps_horns.pak": "2-3", "l04_alps_minecart.pak": "2-4",
    "l0a_alps_cave.pak": "2-A", "l05_alps_bridge.pak": "2-5",
    "l06_alps_ziplines.pak": "2-6", "l0b_alps_rocketBarrel.pak": "2-B",
    "l07_trophy_bopopolis.pak": "2-K", "b00_alps_owl.pak": "2-Boss",
    "l01_savannah_parade.pak": "3-1", "l02_savannah_baobobs.pak": "3-2",
    "l03_savannah_rambi.pak": "3-3", "l04_savannah_fireWater.pak": "3-4",
    "l0a_savannah_switches.pak": "3-A", "l05_savannah_rocketBarrel.pak": "3-5",
    "l0b_savannah_brambles.pak": "3-B", "l06_savannah_cannonCanyon.pak": "3-6",
    "l05_trophy_swingingarms.pak": "3-K", "b00_savannah_baboons.pak": "3-Boss",
    "l01_ocean_temple.pak": "4-1", "l02_ocean_minecart.pak": "4-2",
    "l03_ocean_silhouette.pak": "4-3", "l0a_ocean_poppers.pak": "4-A",
    "l04_ocean_octopus.pak": "4-4", "l0b_ocean_maze.pak": "4-B",
    "l05_ocean_seaStacks.pak": "4-5", "l06_ocean_tentacles.pak": "4-6",
    "l04_trophy_grinders.pak": "4-K", "b00_ocean_fugu.pak": "4-Boss",
    "l01_juice_picking.pak": "5-1", "l02_juice_rocketBarrel.pak": "5-2",
    "l03_juice_slices.pak": "5-3", "l0a_juice_clingSwing.pak": "5-A",
    "l04_juice_flippers.pak": "5-4", "l05_juice_bounce.pak": "5-5",
    "l0b_juice_JamminJams.pak": "5-B", "l06_juice_slippery.pak": "5-6",
    "l01_trophy_platformbeads.pak": "5-K", "b00_grapeJuiceIsland_polarBash.pak": "5-Boss",
    "l01_frozen_jungleHomecoming.pak": "6-1", "l02_frozen_beach.pak": "6-2",
    "l03_frozen_ruins.pak": "6-3", "l04_frozen_caveRocketBarrel.pak": "6-4",
    "l05_frozen_forest.pak": "6-5", "l06_frozen_cliff.pak": "6-6",
    "l0a_frozen_plungers.pak": "6-A", "l07_frozen_factory.pak": "6-7",
    "l08_frozen_volcanoRambi.pak": "6-8", "l0b_frozen_stalactites.pak": "6-B",
    "l02_trophy_spikefesta.pak": "6-K", "b00_frozen_warusKing.pak": "6-Boss",
    "l01_secret_jumpingBlocks.pak": "7-1", "l02_secret_rocketRails.pak": "7-2",
    "l03_secret_propellers.pak": "7-3",
}

STAGE_ORDER = list(PAK_TO_STAGE_CODE.values())


def main() -> int:
    if not SAVE_200PCT.is_file() or not ROMFS_WORLDS.is_dir():
        print(f"[extract] Missing {SAVE_200PCT} or {ROMFS_WORLDS}")
        return 1

    records = load_save_stage_records(SAVE_200PCT)
    rooms = index_romfs_rooms()
    print(f"[extract] Loaded {len(records)} save records, indexed {len(rooms)} ROOM assets")

    matched = 0
    by_code: dict[str, dict] = {}
    stage_guids_le: dict[str, bytes] = {}
    save_rec_to_stage_idx: list[int] = []

    for rec in records:
        uid = rec["uuid"]
        if uid in rooms:
            pak_path, room_bytes = rooms[uid]
            matched += 1
            info = extract_stage_coords(pak_path.name, room_bytes, rec["puz_uids"])
            code = PAK_TO_STAGE_CODE[pak_path.name]
            stage_idx = STAGE_ORDER.index(code)
        else:
            n_puz = len(rec["puz_uids"])
            info = {
                "pak": "unmatched",
                "start_axis": 0.0,
                "goal_axis": 1000.0,
                "vertical": False,
                "kong_t": [0.18, 0.39, 0.60, 0.81],
                "puz_t": [(i + 1) / float(n_puz + 1) for i in range(n_puz)],
                "puz_guids_le": [be_to_le_cguid(pu) for pu in rec["puz_uids"]],
                "bonus_t": [],
                "secret_t": 0.0,
            }
            code = STAGE_ORDER[rec["index"]]
            stage_idx = rec["index"]
        by_code[code] = info
        stage_guids_le[code] = be_to_le_cguid(uid)
        save_rec_to_stage_idx.append(stage_idx)

    print(f"[extract] Matched {matched}/{len(records)} stages")
    if "1-1" in by_code:
        c11 = by_code["1-1"]
        print(
            f"[extract] 1-1: start={c11['start_axis']:.2f} goal={c11['goal_axis']:.2f} "
            f"KONG={[round(t*100,1) for t in c11['kong_t']]} "
            f"PUZ={[round(t*100,1) for t in c11['puz_t']]}"
        )

    # 1. Write native/modules/dkctf_stage_coords.h
    lines = [
        "// SPDX-License-Identifier: GPL-3.0-or-later",
        "// Auto-generated by tools/donkey-kong-country-tropical-freeze/extract_collectible_coords.py from RomFS .pak level data.",
        "#pragma once",
        "",
        "#include <array>",
        "#include <cstdint>",
        "",
        "namespace dktf {",
        "",
        "struct StageTrackCoords {",
        "    float start_coord;",
        "    float goal_coord;",
        "    bool vertical_axis;",
        "    std::array<float, 4> kong_t;",
        "    uint8_t puzzle_count;",
        "    std::array<float, 9> puzzle_t;",
        "    uint8_t bonus_count;",
        "    std::array<float, 3> bonus_t;",
        "    float secret_exit_t;",
        "};",
        "",
        f"inline constexpr std::array<uint8_t, {len(save_rec_to_stage_idx)}> kSaveRecToStageIdx{{{{",
        "    " + ", ".join(str(x) for x in save_rec_to_stage_idx),
        "}};",
        "",
        f"inline constexpr std::array<StageTrackCoords, {len(STAGE_ORDER)}> kStageCoords{{{{",
    ]
    # Verified DKTF secret-exit stages (1-2, 1-3, 2-4, 3-5, 4-1, 4-A, 5-3, 5-4, 6-7)
    BRANCHING_STAGES = {"1-2", "1-3", "2-4", "3-5", "4-1", "4-A", "5-3", "5-4", "6-7"}
    for code in STAGE_ORDER:
        info = by_code[code]
        kt = ", ".join(f"{t:.4f}f" for t in info["kong_t"])
        pt_list = list(info["puz_t"])
        n_puz = len(pt_list)
        while len(pt_list) < 9:
            pt_list.append(0.0)
        pt = ", ".join(f"{t:.4f}f" for t in pt_list[:9])
        bt_list = list(info.get("bonus_t", []))
        n_bonus = len(bt_list)
        while len(bt_list) < 3:
            bt_list.append(0.0)
        bt = ", ".join(f"{t:.4f}f" for t in bt_list[:3])
        sec_t = info.get("secret_t", 0.0) if code in BRANCHING_STAGES else 0.0
        if code in BRANCHING_STAGES and sec_t <= 0.01:
            sec_t = 0.82
        vert = "true" if info["vertical"] else "false"
        lines.append(
            f"    {{{info['start_axis']:.2f}f, {info['goal_axis']:.2f}f, {vert}, "
            f"{{{kt}}}, {n_puz}, {{{pt}}}, {n_bonus}, {{{bt}}}, {sec_t:.4f}f}}, // {code} ({info['pak']})"
        )
    lines += ["}};", "", "} // namespace dktf", ""]
    OUT_COORDS_HEADER.write_text("\n".join(lines), encoding="utf-8")
    print(f"[extract] Wrote {OUT_COORDS_HEADER}")

    # 2. Write native/modules/dkctf_stage_guids.h (kStageGuids + kStagePuzzleGuids ordered by spatial slot #1..#N)
    glines = [
        "// SPDX-License-Identifier: GPL-3.0-or-later",
        "// Auto-generated by tools/donkey-kong-country-tropical-freeze/extract_collectible_coords.py.",
        "// RUDE in-memory little-endian CGuid tables for all 63 stages and their spatially ordered Puzzle Pieces.",
        "#pragma once",
        "",
        "#include <array>",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <cstring>",
        "",
        "namespace dktf {",
        "",
        f"inline constexpr std::array<std::array<uint8_t, 16>, {len(STAGE_ORDER)}> kStageGuids{{{{",
    ]
    for idx, code in enumerate(STAGE_ORDER):
        g = stage_guids_le[code]
        hx = ", ".join(f"0x{b:02X}" for b in g)
        glines.append(f"    {{{{{hx}}}}}, // [{idx:2d}] {code}")
    glines += [
        "}};",
        "",
        f"inline constexpr std::array<std::array<std::array<uint8_t, 16>, 9>, {len(STAGE_ORDER)}> kStagePuzzleGuids{{{{",
    ]
    zero_guid = ", ".join(["0x00"] * 16)
    for idx, code in enumerate(STAGE_ORDER):
        pguids = by_code[code]["puz_guids_le"]
        glines.append(f"    {{{{ // [{idx:2d}] {code} ({len(pguids)} pieces)")
        for pi in range(9):
            if pi < len(pguids):
                hx = ", ".join(f"0x{b:02X}" for b in pguids[pi])
                glines.append(f"        {{{{{hx}}}}}, // #{pi+1}")
            else:
                glines.append(f"        {{{{{zero_guid}}}}},")
        glines.append("    }},")
    glines += [
        "}};",
        "",
        "inline int find_stage_by_guid(const uint8_t guid[16]) {",
        "    if (!guid)",
        "        return -1;",
        "    for (size_t i = 0; i < kStageGuids.size(); ++i) {",
        "        if (std::memcmp(guid, kStageGuids[i].data(), 16) == 0)",
        "            return static_cast<int>(i);",
        "    }",
        "    return -1;",
        "}",
        "",
        "inline int find_puzzle_piece_index(int stage_idx, uint8_t puzzle_count, const uint8_t guid[16]) {",
        "    if (!guid || stage_idx < 0 || stage_idx >= static_cast<int>(kStagePuzzleGuids.size()))",
        "        return -1;",
        "    const uint8_t n = puzzle_count > 9 ? 9 : puzzle_count;",
        "    for (uint8_t i = 0; i < n; ++i) {",
        "        if (std::memcmp(guid, kStagePuzzleGuids[stage_idx][i].data(), 16) == 0)",
        "            return static_cast<int>(i);",
        "    }",
        "    return -1;",
        "}",
        "",
        "} // namespace dktf",
        "",
    ]
    OUT_GUIDS_HEADER.write_text("\n".join(glines), encoding="utf-8")
    print(f"[extract] Wrote {OUT_GUIDS_HEADER}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
