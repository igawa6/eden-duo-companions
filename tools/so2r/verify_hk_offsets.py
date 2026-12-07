#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the SO2R HK offsets header against the HK script.json / il2cpp.h.

    python3 tools/so2r/verify_hk_offsets.py --group {core,party,map,missions,battle,hud,all}

Environment:
    SO2R_HK_SCRIPT  default /tmp/opencode/so2r-hk/il2cpp-update/script.json
    SO2R_HK_IL2CPP  default /tmp/opencode/so2r-hk/il2cpp-update/il2cpp.h
    SO2R_HK_HEADER  default native/modules/so2r/so2r_offsets_hk.h
"""
import argparse
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = Path(os.environ.get("SO2R_HK_SCRIPT", "/tmp/opencode/so2r-hk/il2cpp-update/script.json"))
IL2CPP = Path(os.environ.get("SO2R_HK_IL2CPP", "/tmp/opencode/so2r-hk/il2cpp-update/il2cpp.h"))
HEADER = Path(os.environ.get("SO2R_HK_HEADER", ROOT / "native/modules/so2r/so2r_offsets_hk.h"))

EXPECTED_TITLE = "0100C5601A2E2000"
EXPECTED_BUILD = "E133BB0DDC051598"

# Addresses that are not named in script.json. Each is the data reference used by the
# named function's singleton/static path; see the comments in so2r_offsets_hk.h.
CORE_REFS = {
    "kParamMgrRef": (0x4924790, "PartyManager.GetPartyMemberCount userParameter path"),
    "kSceneRef": (0x4927258, "GameManager.GetSceneType singleton path"),
    "kGameUiRef": (0x4924898, "EventManager.OpenCampWindow GameUIManager path"),
}

MAP_REFS = {
    "kGameDefineRef": (0x49208B0, "UIMinimapPresenterBase.GetBaseWorldToMinimapCoffiecient"),
    "kUiCommonRef": (0x4924A70, "UICommon.MapIconWorldToScreenPoint static_fields path"),
}

MISSION_REFS = {
    "kIcListRef": (0x493C168, "UICommon.IsItemCreation IC list"),
    "kQuestionKeyRef": (0x493B390, "UICommon.GetQuestionMesasage key literal"),
    "kMissionUtilityRef": (0x492B300, "MissionUtility singleton path"),
    "kMisTokenRef": (0x493B5B8, "UICommon.GetMissionMessage token literal"),
    "kMisTabKeys": (0x420DBD0, "UIMissionListSelector.ToMessageID tab keys"),
    "kElWordKeys": (0x420CB90, "UICommon.ToSystemMessageID element keys"),
    "kAchTable": (0x357E07C, "MissionUtility.GetAchievementCount halfword table"),
    "kAchBase": (0x1D955EC, "MissionUtility.GetAchievementCount case base"),
    "kAchVarTail": (0x2BFE5D0, "UserParameter.GetVariableIntValue"),
}

MISSION_METHODS = {
    "kFnPaGroupList": "Game.EventUtility$$GetEnablePrivateActionEventGroupList",
    "kFnBoxList": "Game.ParameterManager$$GetTreasureBoxParameterList",
    "kFnBoxFlag": "Game.UserParameter$$GetTreasureBoxFlag",
    "kFnMaxSpecLv": "Game.UserParameter$$GetMaxSpecialSkillLevel",
    "kFnSpecExec": "Game.UserParameter$$GetSpecialSkillExecutionCount",
    "kFnMaxCharLv": "Game.UserParameter$$GetMaxCharacterLevel",
}

BATTLE_REFS = {
    "kBmSlot": (0x49248A0, "BattleManager singleton usage slot"),
}


def read_header():
    text = HEADER.read_text(encoding="utf-8")
    values = {}
    for name, value in re.findall(r"constexpr uint64_t (\w+) = (0x[0-9A-Fa-f]+)(?:ull|ULL)?;", text):
        values[name] = int(value, 16)
    build = re.search(r'constexpr const char\* kBuild = "([0-9A-F]+)";', text)
    if build:
        values["kBuild"] = build.group(1)
    return values


def script_metadata():
    data = json.loads(SCRIPT.read_text(encoding="utf-8"))
    out = {}
    for item in data["ScriptMetadata"]:
        out[item["Name"]] = item["Address"]
    return out


def script_methods():
    data = json.loads(SCRIPT.read_text(encoding="utf-8"))
    out = {}
    for item in data["ScriptMethod"]:
        out[item["Name"]] = item["Address"]
    return out


def read_il2cpp_struct(name):
    text = IL2CPP.read_text(encoding="utf-8")
    m = re.search(r"struct " + re.escape(name) + r" \{(.*?)\n\};", text, re.S)
    if not m:
        raise SystemExit(f"missing il2cpp struct {name}")
    return m.group(1)


def type_size(ctype):
    ctype = ctype.strip()
    if "*" in ctype:
        return 8
    base = ctype.split()[-1]
    if base in ("bool", "uint8_t", "int8_t"):
        return 1
    if base in ("int16_t", "uint16_t"):
        return 2
    if base in ("int32_t", "uint32_t", "float"):
        return 4
    if base in ("int64_t", "uint64_t", "double"):
        return 8
    if base == "UnityEngine_Vector2_o":
        return 8
    if base == "UnityEngine_Vector3_o":
        return 12
    raise SystemExit(f"unknown field type {ctype!r}")


def struct_offsets(name, wanted=None):
    body = read_il2cpp_struct(name)
    offsets = {}
    off = 0x10          # Il2CppObject header: klass + monitor
    want = set(wanted or ())
    for line in body.splitlines():
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        m = re.match(r"(.+?)\s+(\w+)(?:\[(\d+)\])?;", line)
        if not m:
            raise SystemExit(f"cannot parse {name} field: {line}")
        ctype, field, count = m.groups()
        size = type_size(ctype) * (int(count) if count else 1)
        align = min(size, 8)
        off = (off + align - 1) // align * align
        offsets[field] = off
        off += size
        if want and want <= set(offsets):
            break
    return offsets


def check_metadata_refs(values, meta, names, group):
    ok = True
    for key, symbol in names.items():
        want = meta.get(symbol)
        got = values.get(key)
        if want is None:
            print(f"FAIL {group}: {symbol} not in script.json")
            ok = False
        elif got != want:
            print(f"FAIL {group}: {key} 0x{got:X} != 0x{want:X} ({symbol})")
            ok = False
    return ok


def check_core(values, meta):
    ok = True
    if values.get("kTitle") != int(EXPECTED_TITLE, 16):
        print(f"FAIL core: kTitle {values.get('kTitle'):#x} != 0x{int(EXPECTED_TITLE, 16):X}")
        ok = False
    if values.get("kBuild") != EXPECTED_BUILD:
        print(f"FAIL core: kBuild {values.get('kBuild')} != {EXPECTED_BUILD}")
        ok = False
    ok &= check_metadata_refs(values, meta, {
        "kParamMgrTypeInfo": "Common.SingletonBasicMonoBehaviour<ParameterManager>_TypeInfo",
        "kFieldMgrTypeInfo": "Common.SingletonBasicMonoBehaviour<FieldManager>_TypeInfo",
        "kGameUiTypeInfo": "Common.SingletonBasicMonoBehaviour<GameUIManager>_TypeInfo",
    }, "core")
    for key, (want, why) in CORE_REFS.items():
        got = values.get(key)
        if got != want:
            print(f"FAIL core: {key} 0x{got:X} != 0x{want:X} ({why})")
            ok = False
    return ok


def check_party(_values, _meta):
    ok = True
    checks = {
        "Game_UserParameter_Fields": {
            "heroID": 0x10, "money": 0x14, "characterParameters": 0x28, "partyParameter": 0x38,
        },
        "Game_PartyParameter_Fields": {
            "playerIDs": 0x10, "leaderID": 0x18, "partyMemberStates": 0x80,
            "overridePlayerIDs": 0xA0, "isOverrideBattleMember": 0xA8,
        },
        "Game_CharacterParameter_Fields": {
            "_CharacterID_k__BackingField": 0x10, "_CharacterName_k__BackingField": 0x18,
            "_Level_k__BackingField": 0x24, "_HitPointMax_k__BackingField": 0x50,
            "_HitPoint_k__BackingField": 0x54, "_MentalPointMax_k__BackingField": 0x5C,
            "_MentalPoint_k__BackingField": 0x60,
        },
    }
    for struct, fields in checks.items():
        got = struct_offsets(struct, fields)
        for field, want in fields.items():
            if got.get(field) != want:
                print(f"FAIL party: {struct}.{field} 0x{got.get(field, -1):X} != 0x{want:X}")
                ok = False
    return ok


def check_map(values, meta):
    ok = check_metadata_refs(values, meta, {
        "kFieldMgrTypeInfo": "Common.SingletonBasicMonoBehaviour<FieldManager>_TypeInfo",
        "kGameUiTypeInfo": "Common.SingletonBasicMonoBehaviour<GameUIManager>_TypeInfo",
    }, "map")
    for key, (want, why) in MAP_REFS.items():
        got = values.get(key)
        if got != want:
            print(f"FAIL map: {key} 0x{got:X} != 0x{want:X} ({why})")
            ok = False
    return ok


def check_missions(values, _meta):
    ok = True
    methods = script_methods()
    for key, (want, why) in MISSION_REFS.items():
        got = values.get(key)
        if got != want:
            print(f"FAIL missions: {key} 0x{got:X} != 0x{want:X} ({why})")
            ok = False
    for key, symbol in MISSION_METHODS.items():
        want = methods.get(symbol)
        got = values.get(key)
        if want is None:
            print(f"FAIL missions: {symbol} not in script.json")
            ok = False
        elif got != want:
            print(f"FAIL missions: {key} 0x{got:X} != 0x{want:X} ({symbol})")
            ok = False
    return ok


def check_battle(values, _meta):
    ok = True
    for key, (want, why) in BATTLE_REFS.items():
        got = values.get(key)
        if got != want:
            print(f"FAIL battle: {key} 0x{got:X} != 0x{want:X} ({why})")
            ok = False
    return ok


GROUPS = {
    "core": check_core,
    "party": check_party,
    "map": check_map,
    "missions": check_missions,
    "battle": check_battle,
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--group", default="all", help="core,party,map,missions,battle,hud,all (comma-separated)")
    a = ap.parse_args()
    if not SCRIPT.is_file():
        raise SystemExit(f"missing HK script.json: {SCRIPT}")
    values = read_header()
    meta = script_metadata()
    if a.group == "all":
        groups = sorted(GROUPS)
    else:
        groups = [g.strip() for g in a.group.split(",") if g.strip()]
    unknown = [g for g in groups if g not in GROUPS]
    if unknown:
        raise SystemExit(f"unknown group(s): {', '.join(unknown)}")
    ok = True
    for group in groups:
        if group == "core":
            ok &= check_core(values, meta)
        elif group == "party":
            ok &= check_party(values, meta)
        elif group == "map":
            ok &= check_map(values, meta)
        elif group == "missions":
            ok &= check_missions(values, meta)
        elif group == "battle":
            ok &= check_battle(values, meta)
        else:
            print(f"FAIL: group {group} has no checks yet")
            ok = False
    if not ok:
        return 1
    print(f"ok: HK offsets ({', '.join(groups)})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
