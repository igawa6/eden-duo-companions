# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""List the addresses of the FINAL FANTASY I methods and type slots the companion relies on.

Usage: python find.py   (FFPR_DUMPS as for disasm.py; reads ff1-update/il2cpp/script.json)
"""
import json, sys
sys.dont_write_bytecode = True  # keep re_tools free of __pycache__
from disasm import WORK
d = json.loads((WORK / "ff1-update/il2cpp/script.json").read_bytes())
want = ["System.String$$GetHashCode", "System.String$$GetLegacyNonRandomizedHashCode", "System.Collections.Generic.NonRandomizedStringEqualityComparer$$GetHashCode",
        "Last.Management.MessageManager$$GetMessage", "Last.Data.Master.Monster$$get_MesIdName", "Last.Data.CharacterParameterBase$$ConfirmedMaxHp", "Last.Data.EnemyCharacterParameter$$ConfirmedMaxHp"]
for m in d["ScriptMethod"]:
    if m["Name"] in want or m["Name"].startswith("Last.Management.MessageManager$$GetMessage"):
        print(hex(m["Address"]), m["Name"], m.get("Signature", "")[:120])
for m in d["ScriptMetadata"]:
    n = m["Name"]
    if n.endswith("_TypeInfo") and any(k in n for k in ("MessageManager", "BattleUIManager", "MapUIManager", "UserDataManager", "BattlePlugManager")) and "." not in n.split("Manager", 1)[1][:2] and "<>" not in n and "d__" not in n:
        print(hex(m["Address"]), n)
