"""Check the generated touch and native-module contract offline."""
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / "packages/FinalFantasyResonance/dualscreen/manifest.json"
TESTS = ROOT / "build-ffr/dsmod-ffr-test"  # (make test builds it first)

# Tap areas that overlap in a state on purpose (both actions, the state, why); any other overlap fails
OVERLAPS = {
    ("mark_close", "scope_here", "map_world_from_town_card"):
        "Back and the place card share 2 px (x 470-472) in the world view from a town: layout kept from the recette",
}
# Actions whose tap areas are new or moved since loop 9: at least 64 px on each side
MIN_SIDE, SIZED = 64, {"bview0", "bview1", "vview0", "vview1", "drawer0", "drawer1", "mtap", "markers", "dsort0", "dsort1", "dsort2", "dsort3", "dfilter0", "dfilter1", "dfilter2", "drow", "drail"}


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
        swipe = next(w for w in widgets if "dscroll_back" == w.get("on_swipe_down"))
        self.assertLessEqual(swipe["rect"][1] + swipe["rect"][3], tabs[0][1])

    def test_bestiary_sort(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        # a tab per sort above the list (ffr_pages.h kDexX + i * kDexTabW, kDexTabY, kDexTabW, kDexTabH), no cycling selector
        self.assertNotIn("dsort", manifest["actions"])
        rows = next(w for w in widgets if w.get("on_tap") == "drow")["scroll"]
        for i in range(4):
            self.assertEqual(manifest["actions"][f"dsort{i}"], {"kind": "module", "action": "dsort", "argument": i})
            tab = next(w for w in widgets if w.get("on_tap") == f"dsort{i}")
            self.assertEqual((tab["need_bind"], tab["rect"]), ("ffr.bestiary", [30 + i * 125, 132, 125, 64]))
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

    def test_new_tap_areas_size(self):
        widgets = json.loads(MANIFEST.read_text())["pages"][0]["widgets"]
        for w in widgets:
            if w.get("on_tap") in SIZED:
                self.assertGreaterEqual(min(w["rect"][2], w["rect"][3]), MIN_SIDE, w["on_tap"])

    def test_map_drawers(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        panel = next(w for w in widgets if w.get("on_tap") == "mtap")
        self.assertEqual(panel["rect"], [108, 236, 440, 564])  # ffr_pages.h kDrawerLeftX, kDrawerY, kDrawerW, kDrawerH
        panels = [w for w in widgets if w.get("src_bind") in ("ffr.map.dm_src", "ffr.map.dl_src")]
        self.assertEqual([p["rect"][0] for p in panels], [108, 652])  # kDrawerLeftX, kDrawerRightX
        self.assertTrue(all(p["input_block"] for p in panels))
        # the panels and handles come after the map widgets: the host draws them over the map
        maps = [i for i, w in enumerate(widgets) if w["type"] == "map"]
        self.assertTrue(all(widgets.index(p) > max(maps) for p in panels))
        self.assertEqual(manifest["actions"]["mtap"], {"kind": "module", "action": "mtap", "argument": "$payload"})

    def test_markers_box(self):
        manifest = json.loads(MANIFEST.read_text())
        self.assertEqual(manifest["actions"]["markers"], {"kind": "flag", "flag": "ffr.markers"})  # (no value: a toggle)
        self.assertEqual(manifest["flags"]["ffr.markers"], 1)  # ticked at first
        self.assertIn("ffr.markers", manifest["persist_flags"])  # kept from one session to the next
        box = next(w for w in manifest["pages"][0]["widgets"] if w.get("on_tap") == "markers")
        self.assertEqual(box["need_bind"], "ffr.map.markers")

    def test_bestiary_list(self):
        manifest = json.loads(MANIFEST.read_text())
        row = next(w for w in manifest["pages"][0]["widgets"] if w.get("on_tap") == "drow")
        region = row["scroll"]
        # the host scrolls it: 1 px rows (its height as the count), the module's jump (reset, then follow), fling and a bar
        self.assertEqual({k: region[k] for k in ("row_h", "count_bind", "follow_bind", "reset_bind", "show_bind", "fling")},
                         {"row_h": 1, "count_bind": "ffr.dex.h", "follow_bind": "ffr.dex.follow", "reset_bind": "ffr.dex.reset",
                          "show_bind": "ffr.bestiary", "fling": True})
        self.assertEqual(region["rect"], [126, 276, 404, 676])  # ffr_pages.h kDexListX, kDexListY, kDexListW, kDexListH
        self.assertGreater(region.get("bar", 0), "")
        # one picture per row (kDexRowH), as many as kDexMaxRows, each tap naming its row; no swipe left on the list
        self.assertEqual((row["repeat"], row["repeat_bind"], row["repeat_dy"], row["payload"]), (640, "ffr.dex.n", 84, "{i}"))
        self.assertEqual((row["rect"][3], row["src_bind"], row["src_hold"]), (84, "ffr.dex.row{i}", False))
        self.assertEqual(manifest["actions"]["drow"], {"kind": "module", "action": "drow", "argument": "$payload"})
        self.assertNotIn("dtap", manifest["actions"])
        on_list = [w for w in manifest["pages"][0]["widgets"] if w.get("need_bind") == "ffr.bestiary"]
        self.assertFalse(any("on_swipe_up" in w or "on_swipe_down" in w for w in on_list))

    def test_bestiary_filters(self):
        manifest = json.loads(MANIFEST.read_text())
        widgets = manifest["pages"][0]["widgets"]
        rects = []
        for i, (x, w) in enumerate(((30, 120), (154, 120), (278, 160))):  # ffr_pages.h kDexFilterX, kDexFilterW, kDexInfoY
            self.assertEqual(manifest["actions"][f"dfilter{i}"], {"kind": "module", "action": "dfilter", "argument": i})
            area = next(w for w in widgets if w.get("on_tap") == f"dfilter{i}")
            self.assertEqual((area["need_bind"], area["rect"]), ("ffr.bestiary", [x, 204, w, 64]))

    def test_bestiary_rail(self):
        manifest = json.loads(MANIFEST.read_text())
        cell = next(w for w in manifest["pages"][0]["widgets"] if w.get("on_tap") == "drail")
        region = cell["scroll"]
        # a cell per group, in a column of its own that scrolls when the groups outgrow it (ffr_pages.h kDexRailW, kDexRailH)
        self.assertEqual(region["rect"], [30, 276, 88, 676])
        self.assertEqual((region["row_h"], region["count_bind"], region["show_bind"]), (68, "ffr.dex.rails", "ffr.bestiary"))
        self.assertEqual((cell["rect"], cell["repeat_dy"], cell["payload"], cell["src_bind"]), ([30, 276, 88, 68], 68, "{i}", "ffr.dex.rail{i}"))
        self.assertGreaterEqual(cell["repeat"], 16)
        self.assertEqual(manifest["actions"]["drail"], {"kind": "module", "action": "drail", "argument": "$payload"})
