# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check, per title, that the executable's own code reads the fields the
companion relies on, the way the companion assumes. Local check only.

Usage: python verify_semantics.py   (FFPR_DUMPS as for disasm.py)
"""
import json, re, sys
from pathlib import Path
sys.dont_write_bytecode = True  # keep re_tools free of __pycache__
from disasm import PROFILES, WORK, disasm

def macros(game):
    text = (PROFILES / f"ff{game}/extras_profile.h").read_text()
    return {k: int(v, 16) for k, v in re.findall(r"#define (\w+) (0x[0-9a-f]+)", text)}

def methods(game):
    data = json.loads((WORK / f"ff{game}-update/il2cpp/script.json").read_bytes())
    return {m["Name"]: m["Address"] for m in data["ScriptMethod"]}

def body(game, address, limit=120):
    return "\n".join(disasm(game, address, limit))

ok_all = True
for game in range(1, 6):
    m, table = macros(game), methods(game)
    checks = []
    code = body(game, table["Last.UI.KeyInput.BattleTargetSelectController$$GetEnemyTarget"], 110)
    code = code.split("\n")
    end = next(i for i, l in enumerate(code) if l.split()[1] == "ret") + 1
    text = "\n".join(code[:end])
    checks.append(("target list field", f"[x19, #0x{m['TargetEnemies']:x}]" in text))
    checks.append(("state machine field", f"[x19, #0x{m['TargetMachine']:x}]" in text))
    checks.append(("single-enemy state number", f"cmp     w0, #{m['TargetStateEnemy']}" in text))
    whole = "\n".join(code)   # FFV returns early for the single-target case
    checks.append(("all-enemy state numbers", f"cmp     w0, #{m['TargetStateEnemyAll']}" in whole and f"cmp     w0, #{m['TargetStateAll']}" in whole))
    checks.append(("cursor field", f"[x19, #0x{m['TargetCursor']:x}]" in text))
    checks.append(("cursor index field + ElementAtOrDefault", re.search(rf"ldr     w1, \[x\d+, #0x{m['CursorIndex']:x}\]", text) is not None and "ElementAtOrDefault" in text))
    code = body(game, table["Last.Data.EnemyCharacterParameter$$ConfirmedMaxHp"], 4)
    checks.append(("enemy max HP = base + temporary", "[x0, #0x1c]" in code and "[x0, #0xbc]" in code and "add     w0" in code))
    code = body(game, table["Last.Data.Master.Condition$$get_TargetType"], 8)
    checks.append(("condition target_type column", f"[x0, #0x{m['MasterInts']:x}]" in code and f"[x8, #0x{0x20 + 4 * m['ConditionTargetIndex']:x}]" in code))
    code = body(game, table["Last.Data.Master.Condition$$get_ConditionType"], 8)
    checks.append(("condition type column", f"[x8, #0x{0x20 + 4 * m['ConditionTypeIndex']:x}]" in code))
    code = body(game, table["System.String$$GetHashCode"], 30)
    checks.append(("string hash constants", "#0x1505" in code and "#0x8b65" in code and "#0x5d58" in code and "lsl #5" in code))
    code = body(game, table["Last.Data.Master.Monster$$get_MesIdName"], 10)
    checks.append(("monster name column", f"[x0, #0x{m['MasterStrings']:x}]" in code and f"[x8, #0x{0x20 + 8 * m['MonsterNameIndex']:x}]" in code))
    get_current = [a for n, a in table.items() if n.startswith("Last.Systems.StateMachine<") and n.endswith("$$get_Current")]
    code = body(game, get_current[0], 3)
    checks.append(("state machine current field", "ldr     x0, [x0, #0x10]" in code))
    code = body(game, table["Last.UI.GpsOverlayController$$SetupPoint"], 90)
    checks.append(("map point shown only when enabled / icon on", f"ldrb    w1, [x8, #0x{m['PointEnabled']:x}]" in code and f"#0x{m['PointIconOff']:x}]" in code and "SetPosition" in code))
    bad = [name for name, ok in checks if not ok]
    ok_all &= not bad
    print(f"FF{game}: {len(checks) - len(bad)}/{len(checks)} code checks agree" + (f"  FAILED: {bad}" if bad else ""))
sys.exit(0 if ok_all else 1)
