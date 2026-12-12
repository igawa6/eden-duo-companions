# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check, per title, that the executable's own getters read the fields and
table columns of the party, game and enemy values the companion publishes.

Usage: python verify_new_features.py   (FFPR_DUMPS as for disasm.py; reads
ff<N>-update/il2cpp/dump.cs and runs disasm.py). Local check only.
"""
import os, re, subprocess, sys, json
from pathlib import Path
if not os.environ.get("FFPR_DUMPS"):
    sys.exit("Set FFPR_DUMPS to the folder that holds your ff<N>-update dumps")
WORK = Path(os.environ["FFPR_DUMPS"])
TOOLS = Path(__file__).resolve().parent
PROFILES = TOOLS.parents[2] / "native" / "modules" / "ffpr"
def rva(lines, cls_pat, method):
    inside = False
    for i, line in enumerate(lines):
        if re.match(cls_pat, line): inside = True
        elif inside and line == "}": inside = False
        elif inside and method in line and "RVA:" in lines[i-1]:
            return re.search(r"RVA: 0x([0-9A-F]+)", lines[i-1]).group(1)
def dis(n, addr, count):
    return subprocess.run([sys.executable, str(TOOLS / "disasm.py"), str(n), addr, str(count)],
                          capture_output=True, text=True).stdout
ok_all = True
for n in range(1, 6):
    lines = (WORK / f"ff{n}-update/il2cpp/dump.cs").read_text(encoding="utf8", errors="replace").splitlines()
    prof = dict(re.findall(r"#define (\w+) (0x[0-9a-f]+|\d+)", (PROFILES / f"ff{n}/extras_profile.h").read_text()))
    h = lambda k: "#" + hex(int(prof[k], 0))
    mgr = r"^public class UserDataManager "
    par = r"^public class PlayerCharacterParameter "
    checks = []
    for name, method, key in (("gil", "public int get_OwendGil()", "SaveGil"),
                              ("play time", "public double get_PlayTime()", "SavePlayTime"),
                              ("steps", "public int get_Steps()", "SaveSteps")):
        text = dis(n, rva(lines, mgr, method), 6)
        checks.append((name, h("UserSave") + "]" in text and h(key) + "]" in text))
    text = dis(n, rva(lines, par, "public override int ConfirmedLevel()"), 30)
    checks.append(("level", h("AddLevel") + "]" in text and h("TempLevel") + "]" in text))
    text = dis(n, rva(lines, par, "public override int ConfirmedMaxMp()"), 80)
    checks.append(("max MP temp part", h("TempMaxMp") + "]" in text))
    text = dis(n, rva(lines, par, "public Dictionary<int, int> get_CurrentMpCountList()"), 2)
    checks.append(("spell charges left", h("MpCounts") + "]" in text))
    text = dis(n, rva(lines, r"^public class GpsPoint", "get_TreasureBox()"), 4)
    checks.append(("chest counter", h("PointTreasure") in text))
    # The game marks every point enabled and stores "visited" from its own progress flag.
    text = dis(n, rva(lines, r"^public class GpsPoint // ", "public void Initialize("), 215)
    stores = [l for l in text.splitlines() if "strb" in l]
    checks.append(("visited flag", any(h("PointVisited") + "]" in l for l in stores)
                   and any(h("PointEnabled") + "]" in l for l in stores)))
    # Enemy reward columns: the game's own getters read the same integer columns.
    mon = r"^public class Monster : MasterBase"
    for name, method, key in (("enemy EXP column", "public int get_Exp()", "MonsterExpIndex"),
                              ("enemy gil column", "public int get_Gill()", "MonsterGilIndex"),
                              ("enemy level column", "public int get_Lv()", "MonsterLevelIndex"),
                              ("enemy attack column", "public int get_Attack()", "MonsterAttackIndex"),
                              ("enemy defence column", "public int get_Defense()", "MonsterDefenseIndex")):
        text = dis(n, rva(lines, mon, method), 14)
        want = "#" + hex(0x20 + 4 * int(prof[key], 0)) + "]"
        checks.append((name, h("MasterInts") + "]" in text and want in text))
    bad = [c for c, good in checks if not good]
    ok_all &= not bad
    print(f"FF{n}: {len(checks) - len(bad)} of {len(checks)} code checks agree" + (f"; DISAGREE: {bad}" if bad else ""))
sys.exit(0 if ok_all else 1)
