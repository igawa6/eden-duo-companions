#!/usr/bin/env python3
"""release_empty_names.py <dualscreen dir>: "src_hold": false on every image whose src_names has "" (draw nothing).

From runtime 25 a host keeps an image's last picture while its new source is not there yet, and an empty name never is: a "?" or
"DOWN" stayed on the battle page of the next enemy (#71). Older runtimes ignore the key.
"""
import json
import sys
from pathlib import Path


def release(node) -> int:
    if isinstance(node, list):
        return sum(map(release, node))
    if not isinstance(node, dict):
        return 0
    mine = node.get("type") == "image" and "" in node.get("src_names", ())
    if mine:
        node["src_hold"] = False
    return mine + sum(map(release, node.values()))


if __name__ == "__main__":
    path = Path(sys.argv[1]) / "manifest.json"
    manifest = json.loads(path.read_text(encoding="utf-8"))
    print("released", release(manifest), "images")
    path.write_text(json.dumps(manifest, separators=(",", ":"), ensure_ascii=False) + "\n", encoding="utf-8")
