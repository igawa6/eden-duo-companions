# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate battle, status and landmark offsets for FFI-V from local IL2CPP dumps.

    python tools/ffpr/make_extras.py [--dumps <folder>] [game number ...]

Reads your own dump of each game, never shipped: <folder>/ff<N>-update/ with
exefs/main (the NSO of the update) and il2cpp/dump.cs, script.json and
il2cpp.h (Il2CppDumper output). <folder> is --dumps or FFPR_DUMPS. Writes
native/modules/ffpr/ff<N>/extras_profile.h and extras_report.json.

Every value comes from the dump of one exact executable (its build ID is
written into the header), so a profile never borrows numbers from another
title. A class, field or enum that is missing or ambiguous becomes a
FEATURE_... 0 switch and is listed in extras_report.json instead of being
guessed. The output holds offsets and enum numbers only: no game data.
"""

import argparse
import json
import os
import re
import struct
import sys
from pathlib import Path

# The folder that holds ff1-update ... ff5-update; set by the command line or FFPR_DUMPS.
WORK = None
ROOT = Path(__file__).resolve().parents[2] / "native" / "modules" / "ffpr"
ROMAN = {1: "I", 2: "II", 3: "III", 4: "IV", 5: "V"}

CLASS = re.compile(
    r"(?m)^// Namespace: ([^\n]*)\n(?:\[[^\n]*\n)*"
    r"(?:public|internal|private) (?:abstract |sealed |static )*(class|enum|struct) ([^\n]+?) // TypeDefIndex: (\d+)\n\{\n(.*?)\n\}",
    re.S,
)
FIELD = re.compile(r"(?m)^\t(?:\[[^\n]*\] )?[^\n;(]*? ([^\s;]+); // 0x([0-9A-Fa-f]+)\s*$")
CONST = re.compile(r"(?m)^\t(?:public|private) const \S+ (\S+) = (-?\d+);")

KEY_TARGET = ("Last.UI.KeyInput", "BattleTargetSelectController : MonoBehaviour")
# The character record is declared with one or two interfaces, depending on the game.
OWNED_DATA = ["OwnedCharacterData : IReadOnlyOwnedCharacterData, IFieldReadOnlyOwnedCharacterData",
              "OwnedCharacterData : IReadOnlyOwnedCharacterData"]
FIELD_CONTROLLER = "FieldController : IMapAccessor, IFieldResource, IMapEncounter, IEntityAccessor, IFilterAccessor, IPlayerAccessor"
MAP_UI = "MapUIManager : SingletonMonoBehaviour<MapUIManager>"
USER_DATA = "UserDataManager : OwnedItemClient.IOwnedItemClient, CorpsClient.ICorpsClient, OwnedCharacterClient.IOwnedCharacterClient"
OWNED_ITEM = "OwnedItemData : IReadOnlyOwnedItemData"
OWNED_ITEM_SAVE = "OwnedItemSaveData : ISaveData"
VEHICLE_MONITOR = "GpsTransportationMonitor : GpsEntityMonitor"
# feature -> list of (macro, namespace, class head, field name)
FIELDS = {
    "ENEMIES": [
        ("BattleEnemies", "Last.Battle", "BattleStatusControlInfo", "battleEnemyDatas"),
        ("EnemyMaster", "Last.Battle", "BattleEnemyData : BattleUnitData", "<MonsterMaster>k__BackingField"),
        ("EnemyUniqueId", "Last.Battle", "BattleEnemyData : BattleUnitData", "<UniqueId>k__BackingField"),
        ("UnitRemoved", "Last.Battle", "BattleUnitData", "<IsRemove>k__BackingField"),
        ("MasterStrings", "Last.Data.Master", "MasterBase", "valueStringList"),
        ("MasterInts", "Last.Data.Master", "MasterBase", "valueIntList"),
        ("MessageDictionary", "Last.Management", "MessageManager : SingletonMonoBehaviour<MessageManager>", "messageDictionary"),
    ],
    "STATUS": [
        ("ConditionList", "Last.Data", "CharacterParameterBase", "<CurrentConditionList>k__BackingField"),
    ],
    "TARGET": [
        ("BattleUiController", "Last.UI", "BattleUIManager : SingletonMonoBehaviour<BattleUIManager>", "controller"),
        ("MenuInformation", "Last.UI.KeyInput", "BattleMenuController : MonoBehaviour", "infomationController"),
        ("InformationTarget", "Last.UI.KeyInput", "BattleInfomationController : MonoBehaviour", "targetSelectController"),
        ("TargetCursor", "Last.UI.KeyInput", "BattleTargetSelectController : MonoBehaviour", "selectCursor"),
        ("TargetMachine", "Last.UI.KeyInput", "BattleTargetSelectController : MonoBehaviour", "stateMachine"),
        ("TargetEnemies", "Last.UI.KeyInput", "BattleTargetSelectController : MonoBehaviour", "<TargetEnamyList>k__BackingField"),
        ("CursorIndex", "Last.UI", "Cursor : MonoBehaviour", "<Index>k__BackingField"),
    ],
    "LANDMARKS": [
        ("GpsOverlay", "Last.Map", "MapUIManager : SingletonMonoBehaviour<MapUIManager>", "gpsOverlay"),
        ("OverlayPoints", "Last.UI", "GpsOverlayController : MonoBehaviour", "gpsPointList"),
        ("PointIcon", "Last.UI", "GpsPoint", "<IconType>k__BackingField"),
        ("PointPosition", "Last.UI", "GpsPoint", "<Pos>k__BackingField"),
        ("PointEnabled", "Last.UI", "GpsPoint", "<IsEnable>k__BackingField"),
        ("PointIconOff", "Last.UI", "GpsPoint", "<IsIconOff>k__BackingField"),
        ("PointVisited", "Last.UI", "GpsPoint", "<IsTraverse>k__BackingField"),
        ("PointName", "Last.UI", "GpsPoint", "<AreaMesId>k__BackingField"),
        ("PointShops", "Last.UI", "GpsPoint", "<ShopSignList>k__BackingField"),
    ],
    "DETAILS": [
        ("ResistAttributes", "Last.Data", "CharacterParameterBase", "<BaseResistanceAttributeList>k__BackingField"),
    ],
    "PARTYINFO": [
        ("TempLevel", "Last.Data", "CharacterParameterBase", "<TemporaryLevel>k__BackingField"),
        ("AddLevel", "Last.Data.User", "PlayerCharacterParameterSaveData : ISaveData", "addtionalLevel"),
        ("CurrentMp", "Last.Data", "CharacterParameterBase", "currentMP"),
        ("BaseMaxMp", "Last.Data", "CharacterParameterBase", "<BaseMaxMp>k__BackingField"),
        ("TempMaxMp", "Last.Data", "CharacterParameterBase", "<TemporaryMaxMp>k__BackingField"),
        ("AddMaxMp", "Last.Data.User", "PlayerCharacterParameterSaveData : ISaveData", "addtionalMaxMp"),
        ("MpCounts", "Last.Data", "PlayerCharacterParameter : CharacterParameterBase", "<CurrentMpCountList>k__BackingField"),
        ("MpCountBase", "Last.Data", "PlayerCharacterParameter : CharacterParameterBase", "<BaseMaxMpCountList>k__BackingField"),
        ("MpCountAdd", "Last.Data", "PlayerCharacterParameter : CharacterParameterBase", "<AddtionalMaxMpCountList>k__BackingField"),
    ],
    "GAMEINFO": [
        ("UserSave", "Last.Management", "UserDataManager : OwnedItemClient.IOwnedItemClient, CorpsClient.ICorpsClient, OwnedCharacterClient.IOwnedCharacterClient", "saveData"),
        ("SaveGil", "Last.Data.User", "UserSaveData : ISaveData", "owendGil"),
        ("SavePlayTime", "Last.Data.User", "UserSaveData : ISaveData", "playTime"),
        ("SaveSteps", "Last.Data.User", "UserSaveData : ISaveData", "steps"),
    ],
    "OPENING": [
        ("BattlePop", "Last.Battle", "BattlePlugManager : IGetDebugView", "<BattlePopPlug>k__BackingField"),
        ("PopFixedState", "Last.Battle", "BattlePopPlug", "fixedPreeMptiveState"),
        ("BattleEscapeType", "Last.Battle", "BattlePlugManager : IGetDebugView", "escapeType"),
    ],
    "FOESTATS": [],
    "EXP": [
        ("SaveExp", "Last.Data.User", "OwnedCharacterSaveData : ISaveData", "currentExp"),
        ("OwnedStatus", "Last.Data.User", OWNED_DATA, "characterStatus"),
    ],
    # The experience still needed for the next level, as the game caches it
    # (OwnedCharacterData.GetNextExp), and the experience sum it was cached for.
    "NEXTEXP": [
        ("NextExpCache", "Last.Data.User", OWNED_DATA, "cacheNextExp"),
        ("NextExpCheck", "Last.Data.User", OWNED_DATA, "checkCurrentExp"),
    ],
    "AREAINFO": [
        ("PointAreaId", "Last.UI", "GpsPoint", "<AreaId>k__BackingField"),
    ],
    "STITCH": [
        ("StitchHandle", "Last.UI", "GpsEntityMonitor", "<Handle>k__BackingField"),
        ("StitchRenderer", "Last.Map", "FieldController : IMapAccessor, IFieldResource, IMapEncounter, IEntityAccessor, IFilterAccessor, IPlayerAccessor", "miniMapViewMapRenderer"),
        ("StitchMapWidth", None, "BaseMapRenderer : FieldEntity", "mapWidth"),
        ("StitchMapHeight", None, "BaseMapRenderer : FieldEntity", "mapHeight"),
        ("StitchLoop", None, "BaseMapRenderer : FieldEntity", "isLoopHorizontal"),
        ("StitchLoopVertical", None, "BaseMapRenderer : FieldEntity", "isLoopVertical"),
        ("StitchCamera", None, "BaseMapRenderer : FieldEntity", "preCameraPosition"),
    ],
    "ENCOUNTER": [
        ("MonitorHandle", "Last.UI", "GpsEntityMonitor", "<Handle>k__BackingField"),
        ("FieldEncounter", "Last.Map", "FieldController : IMapAccessor, IFieldResource, IMapEncounter, IEntityAccessor, IFilterAccessor, IPlayerAccessor", "encountLot"),
        ("LotEnable", "Last.Map", "EncounterLot : IFootMonitor", "<Enable>k__BackingField"),
        ("LotRange", "Last.Map", "EncounterLot : IFootMonitor", "stepsRange"),
        ("LotTarget", "Last.Map", "EncounterLot : IFootMonitor", "subtractSteps"),
        ("LotCounter", "Last.Map", "EncounterLot : IFootMonitor", "moveCounter"),
    ],
    "TREASURE": [
        ("PointTreasure", "Last.UI", "GpsPoint", "<TreasureBox>k__BackingField"),
        ("TreasureMax", "Last.UI.Gps", "Treasure", "<Max>k__BackingField"),
        ("TreasureValue", "Last.UI.Gps", "Treasure", "<Value>k__BackingField"),
    ],
    # The current map's own title (MapModel.GetTitleId): the field controller's
    # map manager, its current map model and that model's Map master row.
    "MAPINFO": [
        ("MapMonitorHandle", "Last.UI", "GpsEntityMonitor", "<Handle>k__BackingField"),
        ("MapFieldManager", "Last.Map", FIELD_CONTROLLER, "mapManager"),
        ("MapCurrentModel", "Last.Map", "MapManager : IFieldResource", "currentMapModel"),
        ("MapModelMaster", "Last.Map", "MapModel", "mapMasterEntity"),
        ("MapModelWorld", "Last.Map", "MapModel", "isAreaTypeWorld"),
    ],
    # Parked vehicles on the world map: the map UI's transportation monitors,
    # and what the party is riding (GpsPlayerMonitor.UseTrasnportationId).
    "VEHICLES": [
        ("VehicleList", "Last.Map", MAP_UI, "transportationMonitorList"),
        ("VehicleTransportId", "Last.UI", VEHICLE_MONITOR, "<TransportationId>k__BackingField"),
        ("VehicleMessageId", "Last.UI", VEHICLE_MONITOR, "<MessageId>k__BackingField"),
        ("VehicleMonitoring", "Last.UI", VEHICLE_MONITOR, "<IsMonitoring>k__BackingField"),
        ("EntityMonitorEntity", "Last.UI", "GpsEntityMonitor", "<Entity>k__BackingField"),
        ("UnityCachedPtr", "UnityEngine", "Object", "m_CachedPtr"),
        ("PlayerTransportHandle", "Last.UI", "GpsPlayerMonitor : GpsEntityMonitor", "transportationHandle"),
        ("TransportCurrent", "Last.Map", "TransportationController : ITransportation", "currentTransport"),
        ("TransportInfoId", "Last.Map", "TransportationInfo", "id"),
        ("TransportInfoType", "Last.Map", "TransportationInfo", "type"),
    ],
    # 3.0.0 inventory: the owned items keyed by content id (SearchOwnedItem), the
    # game's own item order (a list of content ids; the battle item list follows
    # it, see ItemUtility.GetSortedDataList), each item's count and name, and its
    # Item master row (null for weapons and armor). The dictionary layout comes
    # from il2cpp.h, see dictionary_layout.
    "ITEMS": [
        ("OwnedItems", "Last.Management", USER_DATA, "normalOwnedItems"),
        ("ItemSortIds", "Last.Management", USER_DATA, "<NormalOwnedItemSortIdList>k__BackingField"),
        ("ItemSave", "Last.Data.User", OWNED_ITEM, "saveData"),
        ("ItemContent", "Last.Data.User", OWNED_ITEM, "content"),
        ("ItemRow", "Last.Data.User", OWNED_ITEM, "<Item>k__BackingField"),
        ("ItemCount", "Last.Data.User", OWNED_ITEM_SAVE, "count"),
    ],
}
# feature -> list of (macro, namespace or None, class/enum head, constant)
CONSTS = {
    "ENEMIES": [("MonsterNameIndex", "Last.Data.Master", "Monster : MasterBase", "_index_mes_id_name"),
                ("MonsterExpIndex", "Last.Data.Master", "Monster : MasterBase", "_index_exp"),
                ("MonsterGilIndex", "Last.Data.Master", "Monster : MasterBase", "_index_gill"),
                ("MonsterLevelIndex", "Last.Data.Master", "Monster : MasterBase", "_index_lv")],
    "OPENING": [
        ("OpeningFirst", ("Last.Battle", "BattlePopPlug"), "BattlePopPlug.PreeMptiveState", "PreeMptive"),
        ("OpeningBack", ("Last.Battle", "BattlePopPlug"), "BattlePopPlug.PreeMptiveState", "BackAttack"),
        ("OpeningEnemyFirst", ("Last.Battle", "BattlePopPlug"), "BattlePopPlug.PreeMptiveState", "EnemyPreeMptive"),
        ("OpeningEnemySide", ("Last.Battle", "BattlePopPlug"), "BattlePopPlug.PreeMptiveState", "EnemySideAttack"),
        ("OpeningSide", ("Last.Battle", "BattlePopPlug"), "BattlePopPlug.PreeMptiveState", "SideAttack"),
        ("EscapeAll", None, "MonsterPartyNotEscapeType", "All"),
        ("EscapeAllRedraw", None, "MonsterPartyNotEscapeType", "AllRedrawing"),
        ("EscapePlayer", None, "MonsterPartyNotEscapeType", "Player"),
    ],
    "EXP": [("StatusExpIndex", "Last.Data.Master", "CharacterStatus : MasterBase", "_index_exp")],
    "FOESTATS": [
        ("MonsterAttackIndex", "Last.Data.Master", "Monster : MasterBase", "_index_attack"),
        ("MonsterDefenseIndex", "Last.Data.Master", "Monster : MasterBase", "_index_defense"),
        # Monster.IsBoss: this column == 1
        ("MonsterBossIndex", "Last.Data.Master", "Monster : MasterBase", "_index_boss"),
    ],
    "MAPINFO": [("MapTitleIndex", "Last.Data.Master", "Map : MasterBase", "_index_map_title")],
    "ITEMS": [("ContentNameIndex", "Last.Data.Master", "Content : MasterBase", "_index_mes_id_name")],
    "STATUS": [
        ("ConditionTypeIndex", "Last.Data.Master", "Condition : MasterBase", "_index_condition_type"),
        ("ConditionTargetIndex", "Last.Data.Master", "Condition : MasterBase", "_index_target_type"),
    ],
    "TARGET": [
        ("TargetStateEnemy", KEY_TARGET, "BattleTargetSelectController.State", "Enemys"),
        ("TargetStateEnemyAll", KEY_TARGET, "BattleTargetSelectController.State", "EnemyAll"),
        ("TargetStateAll", KEY_TARGET, "BattleTargetSelectController.State", "All"),
    ],
    "LANDMARKS": [
        ("ShopSignTypeIndex", "Last.Data.Master", "ShopSign : MasterBase", "_index_sign_type"),
    ],
    "DETAILS": [
        ("ResistWeak", "Last.Defaine", "ResistanceAttributeType", "Weak"),
        ("ResistHalf", "Last.Defaine", "ResistanceAttributeType", "Half"),
        ("ResistInvalid", "Last.Defaine", "ResistanceAttributeType", "Invalid"),
        ("ResistAbsorb", "Last.Defaine", "ResistanceAttributeType", "Absorption"),
    ],
}
SLOTS = {
    "ENEMIES": [("MessageSlot", "System.SingletonMonoBehaviour<MessageManager>_TypeInfo")],
    "TARGET": [("BattleUiSlot", "System.SingletonMonoBehaviour<BattleUIManager>_TypeInfo")],
}
# The dashboard labels. Names on the left are the game's own enum constants.
CONDITIONS = [
    ("UnableFight", "KO"), ("Mineralization", "Stone"), ("Poison", "Poison"),
    ("Sleep", "Sleep"), ("Paralysis", "Paralyze"), ("Silence", "Silence"),
    ("Blind", "Blind"), ("Confusion", "Confuse"), ("Frog", "Toad"),
    ("Child", "Mini"), ("Pig", "Pig"), ("Curse", "Curse"), ("Zombie", "Zombie"),
    ("Bersak", "Berserk"), ("Slow", "Slow"), ("Stop", "Stop"),
    ("SlowlyMineralization", "Petrifying"), ("Aging", "Old"), ("Dying", "Critical"),
]
# Helpful conditions, shown apart from the ailments. Brave and Saber are left out.
BUFFS = [
    ("Heist", "Haste"), ("Proteus", "Protect"), ("Shell", "Shell"), ("Reflex", "Reflect"),
    ("Regeneration", "Regen"), ("Leviteto", "Float"), ("Blink", "Image"), ("Transparent", "Invisible"),
]
ATTRIBUTES = [
    ("Flame", "Fire"), ("Cold", "Ice"), ("Ice", "Ice"), ("Thunder", "Lightning"),
    ("Earth", "Earth"), ("Ground", "Earth"), ("Poison", "Poison"), ("holy", "Holy"),
    ("Holy", "Holy"), ("Water", "Water"), ("Wind", "Wind"), ("Dark", "Dark"),
    ("Darkness", "Dark"),
]
ICONS = [("Point", 1), ("PointOff", 1), ("GotoArea", 2), ("GotoWorld", 2), ("Gate", 3)]
SHOPS = [("Weapon", "Weapons"), ("Armor", "Armor"), ("Item", "Items"),
         ("WhiteMagic", "White Magic"), ("BlackMagic", "Black Magic"), ("Inn", "Inn"),
         ("Accessory", "Accessories"), ("Bar", "Pub"), ("Chocobo", "Chocobo"),
         ("Magic", "Magic")]


def build_id(path):
    with path.open("rb") as stream:
        if stream.read(4) != b"NSO0":
            raise ValueError(f"{path} is not an NSO")
        stream.seek(0x40)
        return stream.read(32).hex().upper()


class Dump:
    def __init__(self, root):
        text = (root / "il2cpp/dump.cs").read_text(encoding="utf-8-sig")
        self.types = {}
        self.order = {}
        for namespace, _, head, index, body in CLASS.findall(text):
            self.types.setdefault(head.strip(), []).append((namespace.strip(), body))
            self.order[id(body)] = int(index)
        data = json.loads((root / "il2cpp/script.json").read_bytes())
        self.slots = {entry["Name"]: entry["Address"] for entry in data["ScriptMetadata"]}
        header = (root / "il2cpp/il2cpp.h").read_text(encoding="utf-8", errors="replace")
        match = re.search(r"struct Last_UI_BattleUIManager_Fields[^{]*\{(.*?)\n\};", header, re.S)
        self.key_input_ui = bool(match and re.search(
            r"struct Last_UI_KeyInput_BattleMenuController_o\* controller;", match.group(1)))
        self.header = header

    def layout(self, struct, base, wanted):
        """Offsets of the named members of one il2cpp.h struct, laid out with
        natural alignment from `base`, and the struct's end rounded to 8."""
        match = re.search(r"(?m)^struct " + re.escape(struct) + r" \{\n(.*?)\n\};", self.header, re.S)
        if not match:
            raise LookupError(f"{struct}: struct not found in il2cpp.h")
        offsets, at = {}, base
        for line in match.group(1).splitlines():
            member = re.fullmatch(r"\t(.+?)\s*(\**)\s*(\w+);", line)
            if not member:
                raise LookupError(f"{struct}: member line not understood: {line.strip()}")
            kind, stars, name = member.groups()
            size = 8 if stars or kind.endswith("*") else {"int32_t": 4, "uint32_t": 4, "bool": 1}.get(kind)
            if size is None:
                raise LookupError(f"{struct}.{name}: size of {kind} unknown")
            at = (at + size - 1) // size * size
            offsets[name] = at
            at += size
        missing = [name for name in wanted if name not in offsets]
        if missing:
            raise LookupError(f"{struct}: members {missing} not found")
        return {name: offsets[name] for name in wanted}, (at + 7) // 8 * 8

    def body(self, namespace, head):
        hits = [body for space, body in self.types.get(head, ())
                if namespace is None or space == namespace]
        if isinstance(namespace, tuple):
            # A nested type: take the definition closest before its owner.
            owner = self.order[id(self.body(*namespace))]
            before = [body for _, body in self.types.get(head, ()) if self.order[id(body)] < owner]
            hits = sorted(before, key=lambda body: self.order[id(body)])[-1:]
        if len(hits) != 1:
            raise LookupError(f"{namespace or '*'}.{head}: {len(hits)} definitions")
        return hits[0]

    def field(self, namespace, head, name):
        fields = dict(FIELD.findall(self.body(namespace, head).split("\n\t// Properties")[0]
                                    .split("\n\t// Methods")[0]))
        if name not in fields:
            raise LookupError(f"{head}.{name}: field not found")
        return int(fields[name], 16)

    def const(self, namespace, head, name):
        values = dict(CONST.findall(self.body(namespace, head)))
        if name not in values:
            raise LookupError(f"{head}.{name}: constant not found")
        return int(values[name])

    def enum(self, namespace, head):
        return {name: int(value) for name, value in CONST.findall(self.body(namespace, head))}


def dictionary_layout(dump):
    """The Dictionary<int, OwnedItemData> the inventory is kept in: its buckets,
    entries and count, and the entry record (hashCode, next, key, value). The
    entry type is shared by every Dictionary<int, reference type>."""
    head, _ = dump.layout("System_Collections_Generic_Dictionary_int__OwnedItemData__Fields", 0x10,
                          ("buckets", "entries", "count"))
    entry, size = dump.layout("System_Collections_Generic_Dictionary_Entry_int__object__Fields", 0,
                              ("hashCode", "next", "key", "value"))
    return [("ItemDictBuckets", head["buckets"]), ("ItemDictEntries", head["entries"]),
            ("ItemDictCount", head["count"]), ("ItemEntryHash", entry["hashCode"]),
            ("ItemEntryNext", entry["next"]), ("ItemEntryKey", entry["key"]),
            ("ItemEntryValue", entry["value"]), ("ItemEntrySize", size)]


def profile(game):
    root = WORK / f"ff{game}-update"
    gate = build_id(root / "exefs/main")
    dump = Dump(root)
    lines = [
        "/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */",
        "/* SPDX-License-Identifier: GPL-3.0-or-later */",
        "/* Generated by make_extras.py from the local IL2CPP dump of build",
        f" * {gate[:32]}. Offsets and enum numbers only. */",
        f'#define EXTRAS_BUILD "{gate}"',
        "/* Magic is counted in charges per spell level in I and III, in MP in II, IV and V. */",
        f"#define SpellCharges {int(game in (1, 3))}",
        "/* II has no character levels and its enemies give no experience. */",
        f"#define HasLevels {int(game != 2)}",
    ]
    report = {"build_id": gate, "features": {}, "missing": []}
    for feature in ("ENEMIES", "STATUS", "TARGET", "LANDMARKS", "DETAILS", "PARTYINFO", "GAMEINFO", "TREASURE",
                    "OPENING", "FOESTATS", "EXP", "AREAINFO", "ENCOUNTER", "STITCH", "NEXTEXP",
                    "MAPINFO", "VEHICLES", "ITEMS"):
        values, problems = [], []
        for macro, namespace, head, name in FIELDS.get(feature, ()):
            # a list of heads: the class is declared differently between the games
            found = None
            for one in head if isinstance(head, list) else [head]:
                try:
                    found = dump.field(namespace, one, name)
                    break
                except LookupError as error:
                    failure = str(error)
            if found is None:
                problems.append(failure)
            else:
                values.append((macro, found))
        for macro, namespace, head, name in CONSTS.get(feature, ()):
            try:
                values.append((macro, dump.const(namespace, head, name)))
            except LookupError as error:
                problems.append(str(error))
        for macro, name in SLOTS.get(feature, ()):
            if name in dump.slots:
                values.append((macro, dump.slots[name]))
            else:
                problems.append(f"{name}: type slot not found")
        if feature == "ITEMS":
            try:
                values += dictionary_layout(dump)
            except LookupError as error:
                problems.append(str(error))
        if feature == "TARGET" and not dump.key_input_ui:
            problems.append("BattleUIManager.controller is not the key-input menu controller")
        ok = not problems
        report["features"][feature] = ok
        report["missing"] += [f"{feature}: {problem}" for problem in problems]
        lines.append(f"#define FEATURE_{feature} {int(ok)}")
        if ok:
            lines += [f"#define {macro} 0x{value:x}" for macro, value in values]

    def table(name, namespace, head, wanted, feature, text=True):
        rows, seen = [], set()
        try:
            values = dump.enum(namespace, head)
        except LookupError as error:
            report["missing"].append(f"{feature}: {error}")
            values = {}
        for constant, label in wanted:
            if constant in values and values[constant] not in seen:
                seen.add(values[constant])
                rows.append((values[constant], label))
        kind = "IdLabel" if text else "IdKind"
        lines.append(f"static const {kind} {name}[] = {{")
        lines.extend(f'    {{{value}, "{label}"}},' if text else f"    {{{value}, {label}}},"
                     for value, label in rows)
        if not rows:
            lines.append('    {-1, ""},' if text else "    {-1, 0},")
        lines.append("};")
        report[name] = [label for _, label in rows]

    table("condition_labels", "Last.Defaine", "ConditionType", CONDITIONS, "STATUS")
    table("buff_labels", "Last.Defaine", "ConditionType", BUFFS, "STATUS")
    table("attribute_labels", "Last.Defaine", "AttributeType", ATTRIBUTES, "DETAILS")
    table("icon_kinds", "Last.UI.Gps", "IconType", ICONS, "LANDMARKS", text=False)
    table("shop_labels", None, "ShopSign.ShopSignType", SHOPS, "LANDMARKS")
    output = ROOT / f"ff{game}"
    output.mkdir(exist_ok=True)
    (output / "extras_profile.h").write_bytes(("\n".join(lines) + "\n").encode("utf8"))
    (output / "extras_report.json").write_bytes((json.dumps(report, indent=2) + "\n").encode("utf8"))
    state = ", ".join(f"{key}={'ok' if value else 'MISSING'}" for key, value in report["features"].items())
    print(f"FF{ROMAN[game]} {gate[:16]}: {state}")
    for problem in report["missing"]:
        print("   ", problem)


if __name__ == "__main__":
    options = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    options.add_argument("--dumps", default=os.environ.get("FFPR_DUMPS"),
                         help="folder that holds ff1-update ... ff5-update (default: FFPR_DUMPS)")
    options.add_argument("games", nargs="*", type=int, help="game numbers 1-5 (default: all)")
    chosen = options.parse_args()
    if not chosen.dumps:
        sys.exit("Pass --dumps <folder> or set FFPR_DUMPS: the folder that holds your ff<N>-update dumps")
    WORK = Path(chosen.dumps)
    for number in (chosen.games or ROMAN):
        profile(number)
