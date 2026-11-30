"""Check the generated touch and native-module contract offline."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / "packages/FinalFantasyResonance/dualscreen/manifest.json"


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
        self.assertEqual(manifest["actions"]["dsort"], {"kind": "module", "action": "dsort", "argument": 0})
        sort = next(w for w in widgets if w.get("on_tap") == "dsort")
        rows = next(w for w in widgets if w.get("on_tap") == "dtap")
        self.assertEqual(sort["need_bind"], "ffr.bestiary")
        self.assertEqual(sort["rect"], [30, 912, 500, 48])  # ffr_pages.h kDexX, kDexSortY, kDexW, kDexSortH
        self.assertLessEqual(rows["rect"][1] + rows["rect"][3], sort["rect"][1])  # the list's area stops above it
        self.assertLessEqual(sort["rect"][1] + sort["rect"][3], 968)  # above the tab bar

    def test_static_background(self):
        manifest = json.loads(MANIFEST.read_text())
        self.assertNotIn("texture_readback", manifest.get("module", {}))
        sources = [w.get("src", "") for w in manifest["pages"][0]["widgets"]]
        self.assertFalse(any(s.startswith("module:ffr:bg:") for s in sources))
        self.assertTrue(any(s.startswith("module:ffr:sea:") for s in sources))
