"""Check the generated touch and native-module contract offline."""
import json
from pathlib import Path
import subprocess
import unittest
import sys

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / "packages/FinalFantasyResonance/dualscreen/manifest.json"
TESTS = Path(sys.argv.pop(1))

# Tap areas that overlap in a state on purpose (both actions, the state, why); any other overlap fails
OVERLAPS = {
    ("mark_close", "scope_here", "map_world_from_town_card"):
        "Back and the place card share 2 px (x 470-472) in the world view from a town: tapping the foreground card takes precedence",
    **{("irow", "itap", state): "the Items' rows lie over itap, which keeps the cards, members and slots: the host gives the tap to the "
       "topmost widget (mod_input.cpp searches backwards), and itap's own hit-test finds nothing in the lists"
       for state in ("items", "items_eq", "items_list", "items_visions", "items_visions_all")},
}
# Touch targets for the list, drawer and view controls: at least 76 px (over 5 mm) on each side
MIN_SIDE, SIZED = 76, {"inside", "scope_world", "scope_here", "party_next", "party_previous", "cat0", "cat4", "reveal_places", "spoil", "search", "bview0", "bview1", "bview2", "vview0", "vview1", "drawer0", "drawer1", "mrow", "hide_quests", "hide_interactive", "dsort0", "dsort1", "dsort2", "dsort3", "draces", "dfilter0", "dfilter1", "drow", "drail", "irow", "dearlier", "dlatest"}


def gate_open(gate, values):
    """A need_bind as the host reads it: a name is open while its value is non-zero, "!name" while it is not."""

    on = values.get(gate.lstrip("!"), 0) != 0
    return not on if gate.startswith("!") else on


def tap_areas(manifest, values):
    """The tap areas open in one state: (action, rect); a template in a scroll region may sit anywhere in its region."""

    page = manifest["pages"][0]
    regions = {}
    for w in page["widgets"]:
        scroll = w.get("scroll")
        if isinstance(scroll, dict):
            regions[scroll["id"]] = scroll["rect"]
    regions.update({r["id"]: r["rect"] for r in page.get("scrolls", [])})
    areas = []
    for w in page["widgets"]:
        closed = "need_bind" in w and not gate_open(w["need_bind"], values)
        if "on_tap" not in w or closed:
            continue
        scroll = w.get("scroll")
        rect = regions[scroll if isinstance(scroll, str) else scroll["id"]] if scroll else w["rect"]
        areas.append((w["on_tap"], rect))
    return areas


def overlap(a, b):
    ax, ay, aw, ah = a
    bx, by, bw, bh = b
    return min(ax + aw, bx + bw) > max(ax, bx) and min(ay + ah, by + bh) > max(ay, by)


class Manifest(unittest.TestCase):
    def test_compatibility(self):
        manifest = json.loads(MANIFEST.read_text())
        self.assertEqual(manifest["title_id"], "0100606026F12000")
        self.assertEqual(manifest["min_runtime"], 25)
        self.assertTrue(manifest["requires_module"])
        self.assertEqual(manifest["load_plan"], "guest/<build>/load-plan.json")

    def test_journal_navigation(self):
        widgets = json.loads(MANIFEST.read_text())["pages"][0]["widgets"]
        tabs = [w["rect"] for w in widgets if w.get("on_tap", "").startswith("tab")]
        self.assertEqual(len(tabs), 6)
        self.assertEqual(tabs[0][0], 0)
        for left, right in zip(tabs, tabs[1:]):
            self.assertEqual(left[0] + left[2], right[0])
        self.assertEqual(tabs[-1][0] + tabs[-1][2], 1240)
        latest = next(w for w in widgets if w.get("on_tap") == "dlatest")
        self.assertLessEqual(latest["rect"][1] + latest["rect"][3], tabs[0][1])

    def test_dialog_log(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        self.assertFalse({"dscroll_back", "dscroll_fwd"} & set(manifest["actions"]))  # (the host scrolls the log)
        self.assertEqual(manifest["actions"]["dearlier"], {"kind": "module", "action": "dearlier", "argument": "$payload"})
        strips = next(w for w in widgets if w.get("on_tap") == "dearlier")
        region = strips["scroll"]
        # rows of 1 px over the picture's height: the module's follow (its last pixel) and reset place it exactly (ffr_pages.h kDialog*)
        self.assertEqual({k: region[k] for k in ("id", "row_h", "count_bind", "follow_bind", "reset_bind", "show_bind", "fling")},
                         {"id": "ffr.dlog", "row_h": 1, "count_bind": "ffr.dlog.h", "follow_bind": "ffr.dlog.follow",
                          "reset_bind": "ffr.dlog.reset", "show_bind": "ffr.dialog", "fling": True})
        self.assertEqual((strips["src_bind"], strips["payload"], strips["repeat_bind"], strips["repeat_dy"], strips["rect"][3]),
                         ("ffr.dlog.{i}", "{i}", "ffr.dlog.n", 128, 128))
        self.assertEqual((strips["repeat"], region["rect"]), (512, [0, 118, 1240, 844]))
        self.assertIn("bar", region)
        # Latest over the region's foot (drawn and hit-tested on top of it), the only other tap on the log
        latest = next(w for w in widgets if w.get("on_tap") == "dlatest")
        self.assertLess(widgets.index(strips), widgets.index(latest))
        self.assertLessEqual(latest["rect"][1] + latest["rect"][3], region["rect"][1] + region["rect"][3])
        self.assertEqual((latest["rect"][0], latest["rect"][2]), ((1240 - 360) // 2, 360))
        # beneath it, on the same place while the log shows, a block: the touch is the button's, not the list's (no follow held off)
        block = widgets[widgets.index(latest) - 1]
        self.assertEqual((block.get("input_block"), block["rect"], block["need_bind"], "on_tap" in block), (True, latest["rect"], "ffr.dialog", False))
        # Latest (its picture and its tap) only while the log is scrolled up: the host's offset more than 24 px above its foot
        self.assertEqual(latest["need_bind"], "ffr.dlog.latest")
        self.assertEqual([w.get("on_tap") for w in widgets if w.get("need_bind") == "ffr.dialog"], ["dearlier", None])
        picture = next(w for w in widgets if w.get("src_bind") == "ffr.dlog.latest_src")
        self.assertEqual(picture["need_bind"], "ffr.dlog.latest")
        derived = {d["name"]: d for d in manifest["derived"]}
        self.assertEqual(derived["ffr.dlog.left"]["terms"], [["@scroll_max:ffr.dlog", 1], ["@scroll:ffr.dlog", -1]])
        self.assertEqual((derived["ffr.dlog.up"]["cmp"], derived["ffr.dlog.up"]["a"], derived["ffr.dlog.up"]["b"]), ("gt", "ffr.dlog.left", 24))
        self.assertEqual(derived["ffr.dlog.latest"]["all_nonzero"], ["ffr.dialog", "ffr.dlog.up"])

    def test_bestiary_sort(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        # a tab per sort above the list (ffr_pages.h kDexX + i * kDexTabW, kDexTabY, kDexTabW, kDexTabH), no cycling selector
        self.assertNotIn("dsort", manifest["actions"])
        rows = next(w for w in widgets if w.get("on_tap") == "drow")["scroll"]
        for i in range(4):
            self.assertEqual(manifest["actions"][f"dsort{i}"], {"kind": "module", "action": "dsort", "argument": i})
            tab = next(w for w in widgets if w.get("on_tap") == f"dsort{i}")
            self.assertEqual((tab["need_bind"], tab["rect"]), ("ffr.bestiary", [30 + i * 125, 132, 125, 76]))
            self.assertLessEqual(tab["rect"][1] + tab["rect"][3], rows["rect"][1])  # the list's region starts below them
        self.assertLessEqual(rows["rect"][1] + rows["rect"][3], 968)  # above the tab bar

    def test_static_background(self):
        manifest = json.loads(MANIFEST.read_text())
        self.assertNotIn("texture_readback", manifest.get("module", {}))
        sources = [w.get("src", "") for w in manifest["pages"][0]["widgets"]]
        self.assertFalse(any(s.startswith("module:ffr:bg:") for s in sources))
        self.assertTrue(any(s.startswith("module:ffr:sea:") for s in sources))

    def test_tap_areas_per_state(self):
        manifest = json.loads(MANIFEST.read_text())
        states = json.loads(subprocess.run([TESTS, "gates"], capture_output=True, text=True, check=True).stdout)
        self.assertGreaterEqual(len(states), 12)
        seen = set()
        for state, values in states.items():
            areas = tap_areas(manifest, values)
            for i, (a, ra) in enumerate(areas):
                for b, rb in areas[i + 1:]:
                    if overlap(ra, rb) and a != b:
                        key = tuple(sorted((a, b))) + (state,)
                        self.assertIn(key, OVERLAPS, f"{state}: {a} {ra} over {b} {rb}")
                        seen.add(key)
        self.assertEqual(seen, set(OVERLAPS))  # (an exception no state shows any more goes)
        # the battle's view switch is off over the victory (ffr.in_battle is published without the results), the victory's is on
        for state in ("victory_rewards", "victory_report"):
            actions = {a for a, _ in tap_areas(manifest, states[state])}
            self.assertFalse(any(a.startswith("bview") for a in actions), state)
            self.assertTrue({"vview0", "vview1"} <= actions, state)
        self.assertFalse(any(a.startswith("vview") for a, _ in tap_areas(manifest, states["commands"])))

    def test_items_lists(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        self.assertEqual(manifest["actions"]["irow"], {"kind": "module", "action": "irow", "argument": "$payload"})
        rows = [w for w in widgets if w.get("on_tap") == "irow"]
        self.assertEqual({w["need_bind"] for w in rows}, {"ffr.items.use", "ffr.items.eq", "ffr.items.list", "ffr.items.vis", "ffr.items.visall"})
        itap = next(i for i, w in enumerate(widgets) if w.get("on_tap") == "itap")
        self.assertFalse({"on_swipe_up", "on_swipe_down"} & set(widgets[itap]))  # (the host scrolls the lists)
        for w in rows:
            region = w["scroll"]
            self.assertGreater(widgets.index(w), itap)  # over itap: the topmost widget takes the tap
            self.assertEqual({k: region[k] for k in ("row_h", "count_bind", "reset_bind", "show_bind", "fling")},
                             {"row_h": w["rect"][3], "count_bind": "ffr.items.n", "reset_bind": "ffr.items.reset",
                              "show_bind": w["need_bind"], "fling": True})
            self.assertEqual((w["src_bind"], w["payload"], w["repeat_bind"], w["repeat_dy"]), ("ffr.items.row{i}", "{i}", "ffr.items.n", w["rect"][3]))
            self.assertGreaterEqual(w["repeat"], 600)
            self.assertIn("bar", region)
        # the five categories in the bar's order, and the chosen vision's abilities in their own region, clear of the visions' list
        self.assertEqual([manifest["actions"][f"cat{i}"]["argument"] for i in range(5)], [0, 1, 4, 2, 3])
        doc = next(w for w in widgets if w.get("src_bind") == "ffr.vtext.{i}")
        left = next(w for w in rows if w["need_bind"] == "ffr.items.vis")["scroll"]["rect"]
        x, y, w, h = doc["scroll"]["rect"]
        self.assertEqual((doc["need_bind"], doc["scroll"]["show_bind"], doc["scroll"]["reset_bind"]), ("ffr.items.vis", "ffr.items.vis", "ffr.vtext_id"))
        self.assertTrue(x >= left[0] + left[2] and x + w <= 1210 and y + h <= 968 and left[1] + left[3] <= 968)
        # the Quests' list scrolls with a swipe the module makes out itself (StepTouch): its area has a touch pad, no swipe of the host's
        self.assertNotIn("on_swipe_up", next(w for w in widgets if w.get("on_tap") == "qtap"))
        self.assertTrue(any(w.get("id") == "ffr_touch_qtap" and w["pan_zoom"] for w in widgets))

    def test_quest_icon_size(self):
        manifest = json.loads(MANIFEST.read_text())
        groups = {g["group"]: g for area in manifest["map"]["areas"].values() for g in area.get("dynamic_markers", [])}
        self.assertEqual(groups["goal"]["size"], 54)
        self.assertEqual(groups["arrow"]["size"], 76)

    def test_npc_dots(self):
        manifest = json.loads(MANIFEST.read_text())
        town = [a for a in manifest["map"]["areas"].values() if any(g["group"] == "icon" for g in a.get("dynamic_markers", []))]
        self.assertTrue(town)
        for area in town:
            order = [g["group"] for g in area["dynamic_markers"]]
            dots = area["dynamic_markers"][order.index("dot")]
            self.assertLess(order.index("dot"), order.index("icon"))  # (drawn first: under the other icons)
            self.assertEqual(dots["icon_src_bind"], "ffr.map.dot{i}.src")
            self.assertTrue(100 <= dots["count"] <= 4096)  # (the host draws at most 4096 slots of a group)

    def test_encounter_pulse(self):
        manifest = json.loads(MANIFEST.read_text())
        for area in ("ffr_town", "ffr_world"):
            markers = manifest["map"]["areas"][area]["dynamic_markers"]
            groups = {g["group"]: g for g in markers}
            for colour, period in zip("gyr", (2000, 1000, 500)):
                group = groups[f"pulse_{colour}"]
                binding = f"ffr.map.pulse_{colour}"
                self.assertEqual(group["show_bind"], binding)
                self.assertEqual(group["icon_src_bind"], binding + "{i}.src")
                self.assertEqual(group["pulse"]["period_ms"], period)
                self.assertEqual(group["pulse"]["mode"], "grow")

    def test_new_tap_areas_size(self):
        widgets = json.loads(MANIFEST.read_text())["pages"][0]["widgets"]
        for w in widgets:
            if w.get("on_tap") in SIZED:
                self.assertGreaterEqual(min(w["rect"][2], w["rect"][3]), MIN_SIDE, w["on_tap"])

    def test_rolled_finger(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets, derived = manifest["pages"][0]["widgets"], {d["name"]: d for d in manifest["derived"]}
        source = (ROOT / "native/modules/0100606026F12000.cpp").read_text()
        plain, pads = 0, 0
        for i, w in enumerate(widgets):
            if w["type"] != "rect" or "on_tap" not in w or w["on_tap"] in ("back", "dlatest") or "on_swipe_up" in w:
                continue  # (the whole page's Back, the log's Latest over its list, the party's cards that turn a page)
            below = widgets[i - 1]
            self.assertEqual((below["rect"], below.get("need_bind")), (w["rect"], w.get("need_bind")), w["on_tap"])
            self.assertEqual(below["color"], "#00000000")
            if w.get("payload") == "$tap":  # its live finger, which the module follows by this name
                pads += 1
                self.assertTrue(below["pan_zoom"])
                self.assertIn('{"%s", "%s"' % (below["id"].removeprefix("ffr_touch_"), w["on_tap"]), source)
                continue
            plain += 1  # dragged from the button and let go on the same one: its own action, no other's
            drop = widgets[i - 2]
            self.assertTrue(below["draggable"])
            self.assertEqual((drop["rect"], drop.get("need_bind")), (w["rect"], w.get("need_bind")))
            lift = manifest["actions"][drop["drop_action"]]
            self.assertEqual({k: v for k, v in lift.items() if k != "enabled_bind"}, manifest["actions"][w["on_tap"]])
            self.assertEqual((derived[lift["enabled_bind"]]["a"], str(derived[lift["enabled_bind"]]["b"])), ("@drag_payload", below["payload"]))
        self.assertGreater(plain, 40)
        self.assertGreaterEqual(pads, 12)

    def test_map_drawers(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        panels = [w for w in widgets if w.get("src_bind") in ("ffr.map.dm_src", "ffr.map.dl_src")]
        self.assertEqual([p["rect"] for p in panels], [[108, 236, 440, 564], [652, 236, 440, 564]])  # ffr_pages.h kDrawer*
        # the rows over them, in the host's scroll region under the header (kDrawerListY, kDrawerRowW, kDrawerListH): every row in
        # reach; a monster's row tapped names its row
        rows = [w for w in widgets if w.get("src_bind") in ("ffr.map.dm.row{i}", "ffr.map.dl.row{i}")]
        self.assertEqual([r["scroll"]["rect"] for r in rows], [[110, 292, 436, 506], [654, 292, 436, 506]])
        self.assertEqual([r["scroll"]["row_h"] for r in rows], [92, 92])
        self.assertEqual([r.get("on_tap") for r in rows], ["mrow", None])
        self.assertEqual(manifest["actions"]["mrow"], {"kind": "module", "action": "mrow", "argument": "$payload"})
        self.assertNotIn("mtap", manifest["actions"])
        # the map's drags held by the whole panel while its list fits, by its header alone while the list scrolls (a region that
        # fits takes no drag, and an input_block above it would take every drag from it)
        blocks = {w["need_bind"]: w["rect"] for w in widgets if w.get("input_block") and w.get("need_bind", "").startswith("ffr.map.d")}
        self.assertEqual(blocks, {"ffr.map.dm_fit": [108, 236, 440, 564], "ffr.map.dm_more": [108, 236, 440, 56],
                                  "ffr.map.dl_fit": [652, 236, 440, 564], "ffr.map.dl_more": [652, 236, 440, 56]})
        self.assertFalse(any(p.get("input_block") for p in panels))
        # the panels and handles come after the map widgets: the host draws them over the map, the rows over the panels
        maps = [i for i, w in enumerate(widgets) if w["type"] == "map"]
        self.assertTrue(all(widgets.index(p) > max(maps) for p in panels))
        self.assertTrue(all(widgets.index(r) > widgets.index(p) for r, p in zip(rows, panels)))

    def test_map_switches(self):
        manifest = json.loads(MANIFEST.read_text())
        self.assertNotIn("ffr.markers", manifest["flags"])
        self.assertNotIn("markers", manifest["actions"])
        for name in ("hide_quests", "hide_interactive"):
            flag = "ffr." + name
            self.assertEqual(manifest["actions"][name], {"kind": "flag", "flag": flag})  # (no value: a toggle)
            self.assertEqual(manifest["flags"][flag], 0)  # nothing hidden at first
            self.assertIn(flag, manifest["persist_flags"])  # kept from one session to the next
            box = next(w for w in manifest["pages"][0]["widgets"] if w.get("on_tap") == name)
            self.assertEqual(box["need_bind"], "ffr.map.toggles")
            picture = next(w for w in manifest["pages"][0]["widgets"] if w.get("src_bind") == f"ffr.map.{name}_src")
            self.assertEqual(picture["need_bind"], "ffr.map.toggles")

    def test_map_pickup_filters(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        panel = next(w for w in widgets if w.get("src_bind") == "ffr.map.spoil_panel_src")
        x, y, width, height = panel["rect"]
        for i, kind in enumerate(("places", "treasure", "shards", "crystals", "collected")):
            action = "reveal_" + kind
            flag = "ffr." + action
            self.assertEqual(manifest["flags"][flag], 0)
            self.assertIn(flag, manifest["persist_flags"])
            self.assertEqual(manifest["actions"][action], {"kind": "flag", "flag": flag})
            row = next(w for w in widgets if w.get("on_tap") == action)
            self.assertEqual(row["need_bind"], "ffr.map.spoil_open")
            self.assertEqual(row["rect"], [x, y + 88 + i * 96, width, 96])
            self.assertLessEqual(row["rect"][1] + 96, y + height)

    def test_minimap_choice_is_kept(self):
        manifest = json.loads(MANIFEST.read_text())
        self.assertEqual(manifest["flags"]["ffr.hide_minimap"], 0)
        self.assertIn("ffr.hide_minimap", manifest["persist_flags"])
        for value, key in enumerate(("shown", "hidden")):
            name = f"hud_keep_{key}"
            self.assertEqual(manifest["actions"][name], {"kind": "flag", "flag": "ffr.hide_minimap", "value": value,
                                                         "enabled_bind": f"ffr.map.{name}"})
            self.assertIn({"action": name, "every_ms": 1}, manifest["enforce"])

    def test_bestiary_list(self):
        manifest = json.loads(MANIFEST.read_text())
        rows = [w for w in manifest["pages"][0]["widgets"] if w.get("on_tap") == "drow"]
        # two regions, one per mode (Races on: right of the rail; off: the list alone, over the rail's place too: kDexX, kDexW)
        self.assertEqual([(w["need_bind"], w["scroll"]["id"], w["scroll"]["rect"]) for w in rows],
                         [("ffr.dex.races", "ffr.dex", [126, 300, 404, 652]), ("ffr.dex.flat", "ffr.dex.flat", [30, 300, 500, 652])])
        for row in rows:
            region = row["scroll"]
            # the host scrolls it: 1 px rows (its height as the count), the module's jump (reset, then follow), fling and a bar
            self.assertEqual({k: region[k] for k in ("row_h", "count_bind", "follow_bind", "reset_bind", "show_bind", "fling")},
                             {"row_h": 1, "count_bind": "ffr.dex.h", "follow_bind": "ffr.dex.follow", "reset_bind": "ffr.dex.reset",
                              "show_bind": row["need_bind"], "fling": True})
            self.assertGreater(region.get("bar", 0), "")
            # one picture per row (kDexRowH), as many as kDexMaxRows, each tap naming its row
            self.assertEqual((row["repeat"], row["repeat_bind"], row["repeat_dy"], row["payload"]), (640, "ffr.dex.n", 84, "{i}"))
            self.assertEqual((row["rect"][2:], row["src_bind"], row["src_hold"]), (region["rect"][2:3] + [84], "ffr.dex.row{i}", False))
        self.assertEqual(manifest["actions"]["drow"], {"kind": "module", "action": "drow", "argument": "$payload"})
        self.assertNotIn("dtap", manifest["actions"])
        on_list = [w for w in manifest["pages"][0]["widgets"] if w.get("need_bind") in ("ffr.bestiary", "ffr.dex.races", "ffr.dex.flat")]
        self.assertFalse(any("on_swipe_up" in w or "on_swipe_down" in w for w in on_list))

    def test_bestiary_toggles(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        # after "Toggles :", Races, Boss and Here (ffr_pages.h kDexToggleX, kDexToggleW, kDexInfoY); no Undefeated
        self.assertEqual(manifest["actions"]["draces"], {"kind": "module", "action": "draces", "argument": 0})
        self.assertNotIn("dfilter2", manifest["actions"])
        for name, x, argument in (("draces", 142, None), ("dfilter0", 266, 0), ("dfilter1", 390, 1)):
            if argument is not None:
                self.assertEqual(manifest["actions"][name], {"kind": "module", "action": "dfilter", "argument": argument})
            area = next(w for w in widgets if w.get("on_tap") == name)
            self.assertEqual((area["need_bind"], area["rect"]), ("ffr.bestiary", [x, 216, 120, 76]))

    def test_bestiary_rail(self):
        manifest = json.loads(MANIFEST.read_text())
        cell = next(w for w in manifest["pages"][0]["widgets"] if w.get("on_tap") == "drail")
        region = cell["scroll"]
        # a cell per group, in a column of its own that scrolls when the groups outgrow it (ffr_pages.h kDexRailW, kDexRailH)
        self.assertEqual(region["rect"], [30, 300, 88, 652])
        self.assertEqual((region["row_h"], region["count_bind"], region["show_bind"]), (80, "ffr.dex.rails", "ffr.dex.races"))
        self.assertEqual(cell["need_bind"], "ffr.dex.races")  # (no rail while Races is off)
        self.assertEqual((cell["rect"], cell["repeat_dy"], cell["payload"], cell["src_bind"]), ([30, 300, 88, 80], 80, "{i}", "ffr.dex.rail{i}"))
        self.assertGreaterEqual(cell["repeat"], 16)
        self.assertEqual(manifest["actions"]["drail"], {"kind": "module", "action": "drail", "argument": "$payload"})


if __name__ == "__main__":
    unittest.main()
