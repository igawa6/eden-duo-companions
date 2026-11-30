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
