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
_methods = {}
def method_at(n, name):
    """A method's address by its full script.json name, as hex for disasm.py."""
    if n not in _methods:
        data = json.loads((WORK / f"ff{n}-update/il2cpp/script.json").read_bytes())
        _methods[n] = {m["Name"]: m["Address"] for m in data["ScriptMethod"]}
    return "%X" % _methods[n][name]
def item_checks(n, lines, prof, h):
    """3.0.0 inventory (ITEMS): the owned items dictionary is keyed by content
    id, the sort list holds content ids in the order the battle item list
    uses, and count, name and Item row are read where the profile says. The
    dictionary layout (buckets, entries, entry size, hash, key, next, value)
    is the one the game's own Dictionary<int, object>.FindEntry and
    TryGetValue use, and a bucket holds the entry index itself (-1 empty)."""
    if prof.get("FEATURE_ITEMS") != "1":
        return [("item list (ITEMS group missing)", False)]
    item = r"^public class OwnedItemData : IReadOnlyOwnedItemData"
    mgr = r"^public class UserDataManager "
    checks = []
    text = dis(n, rva(lines, item, "public int get_Count()"), 6)
    checks.append(("item count", re.search(r"ldr\s+(x\d+), \[x0, " + h("ItemSave") + r"\][^\n]*\n(.*\n){0,2}.*ldr\s+w0, \[\1, "
                                           + h("ItemCount") + r"\]", text) is not None))
    text = dis(n, rva(lines, item, "public string get_Name()"), 60)
    checks.append(("item name", re.search(r"ldr\s+x0, \[x\d+, " + h("ItemContent") + r"\](\n.*){1,6}"
                                          r"Content\$\$get_MesIdName", text) is not None))
    text = dis(n, rva(lines, item, "public int get_ContentId()"), 4)
    checks.append(("item content id", h("ItemContent") + "]" in text and "Content$$get_Id" in text))
    text = dis(n, rva(lines, r"^public class Content : MasterBase", "public string get_MesIdName()"), 8)
    want = "#" + hex(0x20 + 8 * int(prof["ContentNameIndex"], 0)) + "]"
    checks.append(("item name column", h("MasterStrings") + "]" in text and want in text))
    text = dis(n, rva(lines, mgr, "public List<int> get_NormalOwnedItemSortIdList()"), 2)
    checks.append(("item order list", re.search(r"ldr\s+x0, \[x0, " + h("ItemSortIds") + r"\]", text) is not None))
    # SearchOwnedItem(int contentId) is normalOwnedItems.TryGetValue(contentId)
    text = dis(n, rva(lines, mgr, "public OwnedItemData SearchOwnedItem(int contentId)"), 40)
    checks.append(("items by content id", re.search(r"ldr\s+x0, \[x\d+, " + h("OwnedItems") + r"\]", text) is not None
                   and "$$TryGetValue" in text))
    # the battle item list: the usable items put in the order of the sort list
    text = dis(n, method_at(n, "Last.UI.KeyInput.BattleInfomationController$$UseItemSelectInit"), 400)
    checks.append(("battle list in item order", re.search(
        r"UserDataManager\$\$Instance\n(.*cbz.*\n)?.*ldr\s+x1, \[x0, " + h("ItemSortIds") + r"\][^\n]*\n(.*\n){0,3}.*"
        r"ItemUtility\$\$GetSortedDataList", text) is not None))
    text = dis(n, method_at(n, "Last.Systems.ItemUtility.<>c__DisplayClass0_0$$<GetSortedDataList>b__0"), 12)
    checks.append(("item order by content id", "OwnedItemData$$get_ContentId" in text and "cset" in text))
    # AddOwnedItem: the Item row decides between the important and the normal items
    adds = [a for name, a in _methods[n].items() if name == "Last.Management.OwnedItemClient$$AddOwnedItem"]
    rows = any(re.search(r"ldr\s+x0, \[x0, " + h("ItemRow") + r"\][^\n]*\n(.*\n){0,2}.*Item\$\$IsImportant",
                         dis(n, "%X" % a, 200)) for a in adds)
    checks.append(("item row", rows))
    # Dictionary<int, reference>: the layout make_extras took from il2cpp.h, as the
    # game's own FindEntry reads it: the bucket array (its length for the modulo
    # of the masked hash), a bucket holding the entry index itself (negative:
    # none), the entry array and its stride, and in each entry the hash, the key
    # and the next index, in that order of use
    text = dis(n, method_at(n, "System.Collections.Generic.Dictionary<int, object>$$FindEntry"), 140)
    size = int(prof["ItemEntrySize"], 0)
    entry = lambda k: hex(0x20 + int(prof[k], 0))
    uses = [offset for _, offset in re.findall(r"madd\s+(x\d+),[^\n]*\n[^\n]*ldr\s+w\d+, \[\1, #(0x[0-9a-f]+)\]", text)]
    checks.append(("item dictionary", re.search(
        r"ldr\s+(x\d+), \[x\d+, " + h("ItemDictBuckets") + r"\][^\n]*\n(?:.*\n){0,2}.*ldr\s+w\d+, \[\1, #0x18\]"
        r"[^\n]*\n(?:.*\n){0,1}.*sdiv", text) is not None
        and re.search(r"and\s+w\d+, w0, #0x7fffffff", text) is not None
        and re.search(r"ldr\s+(w\d+), \[x\d+, #0x20\][^\n]*\n\s*\S+\s+tbnz\s+\1, #0x1f", text) is not None
        and re.search(r"ldr\s+(x\d+), \[x\d+, " + h("ItemDictEntries") + r"\][^\n]*\n(?:.*\n){0,2}.*"
                      r"ldr\s+[wx]\d+, \[\1, #0x18\]", text) is not None
        and re.search(r"mov\s+w\d+, #" + hex(size) + r"\b", text) is not None
        and uses[:3] == [entry("ItemEntryHash"), entry("ItemEntryKey"), entry("ItemEntryNext")]))
    # TryGetValue: the entry FindEntry found, at index * stride in the entry array, hands out its value
    search = dis(n, rva(lines, mgr, "public OwnedItemData SearchOwnedItem(int contentId)"), 40)
    target = re.search(r"bl\s+#0x([0-9a-f]+)\s+; [^\n]*\$\$TryGetValue", search)
    text = dis(n, target.group(1), 24) if target else ""
    checks.append(("item dictionary value", re.search(
        r"ldr\s+(x\d+), \[x\d+, " + h("ItemDictEntries") + r"\][^\n]*\n(?:.*\n){0,1}.*ldr\s+w\d+, \[\1, #0x18\]",
        text) is not None and re.search(
        r"mov\s+w(\d+), #" + hex(size) + r"\n(?:.*\n){0,1}.*u?maddl?\s+(x\d+), w\d+, w\1, x\d+\n(?:.*\n){0,2}"
        r".*ldr\s+x\d+, \[\2, #" + entry("ItemEntryValue") + r"\]", text) is not None))
    return checks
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
    # 2.2.0 boss tag: Monster.IsBoss is "int column _index_boss == 1", not "non-zero".
    text = dis(n, rva(lines, mon, "public bool IsBoss()"), 16)
    want = "#" + hex(0x20 + 4 * int(prof["MonsterBossIndex"], 0)) + "]"
    checks.append(("boss column == 1", h("MasterInts") + "]" in text and want in text
                   and re.search(r"cmp\s+w\d+, #1\n.*cset\s+w0, eq", text) is not None))
    # 2.2.0 experience to next level: GetNextExp stores the experience sum in
    # checkCurrentExp and ExpUtility.GetNextExp (the experience still needed) in
    # cacheNextExp, and returns the cache while the sum is unchanged.
    own = r"^public class OwnedCharacterData "
    text = dis(n, rva(lines, own, "public int GetNextExp()"), 200)
    # V computes the sum in get_CurrentExp instead of inline: the same two reads
    total = dis(n, rva(lines, own, "public int get_CurrentExp()"), 40) if "get_CurrentExp" in text else text
    checks.append(("next level cache", "ExpUtility$$GetNextExp" in text
                   and re.search(r"str\s+w0, \[x\d+, " + h("NextExpCache") + r"\]", text) is not None
                   and re.search(r"str\s+w\d+, \[x\d+, " + h("NextExpCheck") + r"\]", text) is not None
                   and re.search(r"ldr\s+w0, \[x\d+, " + h("NextExpCache") + r"\]", text) is not None
                   and h("OwnedStatus") + "]" in total and h("SaveExp") + "]" in total))
    # 2.2.0 location title: MapModel.GetTitleId reads its Map row and calls
    # Map.get_MapTitle, which reads string column _index_map_title; MapManager
    # hands out currentMapModel.
    text = dis(n, rva(lines, r"^public class MapModel ", "public string GetTitleId()"), 40)
    checks.append(("map title id", h("MapModelMaster") + "]" in text and "Map$$get_MapTitle" in text))
    text = dis(n, rva(lines, r"^public class Map : MasterBase", "public string get_MapTitle()"), 16)
    want = "#" + hex(0x20 + 8 * int(prof["MapTitleIndex"], 0)) + "]"
    checks.append(("map title column", h("MasterStrings") + "]" in text and want in text))
    text = dis(n, rva(lines, r"^public class MapManager : IFieldResource", "public MapModel get_CurrentMapModel()"), 3)
    checks.append(("current map model", h("MapCurrentModel") + "]" in text))
    # 2.2.0 vehicle markers: the transportation monitor's own getters, the
    # entity behind every monitor, and what the player rides
    # (GpsPlayerMonitor.UseTrasnportationId: current transport id, 0 when its type is 1).
    veh = r"^public class GpsTransportationMonitor : GpsEntityMonitor"
    for name, method, key in (("vehicle id", "public int get_TransportationId()", "VehicleTransportId"),
                              ("vehicle name", "public string get_MessageId()", "VehicleMessageId"),
                              ("vehicle monitoring", "public bool get_IsMonitoring()", "VehicleMonitoring")):
        text = dis(n, rva(lines, veh, method), 3)
        checks.append((name, h(key) + "]" in text))
    text = dis(n, rva(lines, r"^public class GpsEntityMonitor ", "public FieldEntity get_Entity()"), 3)
    checks.append(("monitor entity", h("EntityMonitorEntity") + "]" in text))
    text = dis(n, rva(lines, r"^public class GpsPlayerMonitor : GpsEntityMonitor", "public int UseTrasnportationId()"), 80)
    checks.append(("riding id", h("PlayerTransportHandle") + "]" in text
                   and re.search(r"ldr\s+w\d+, \[x0, " + h("TransportInfoType") + r"\][^\n]*\n\s*\S+\s+cmp\s+w\d+, #1", text) is not None))
    text = dis(n, rva(lines, r"^public class TransportationController : ITransportation",
                      "ITransportation.GetCurrentTransportationId()"), 6)
    checks.append(("current transport id", h("TransportCurrent") + "]" in text and h("TransportInfoId") + "]" in text))
    checks += item_checks(n, lines, prof, h)
    bad = [c for c, good in checks if not good]
    ok_all &= not bad
    print(f"FF{n}: {len(checks) - len(bad)} of {len(checks)} code checks agree" + (f"; DISAGREE: {bad}" if bad else ""))
sys.exit(0 if ok_all else 1)
