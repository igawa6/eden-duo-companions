#!/usr/bin/env python3
"""Run gen.py with rpil recording, then write the picture recipes (companion/recipes/raw.json.gz).

Usage (from the companion folder):  python3 record.py
The normal art is still written to pkg/dualscreen/art (for the pixel check)."""
import gzip
import json
import os
import runpy
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import rpil  # noqa: E402

rpil.install(HERE / 'gameart' / 'tex')
sys.argv = [str(HERE / 'gen.py')]
runpy.run_path(str(HERE / 'gen.py'), run_name='__main__')

art = (HERE / 'pkg' / 'dualscreen' / 'art').resolve()
pics = {}
for path, node in rpil.SAVED.items():
    p = Path(path).resolve()
    try:
        rel = p.relative_to(art).as_posix()
    except ValueError:
        continue
    pics[rel] = node
# keep only the nodes the saved pictures need
need, stack = set(), list(pics.values())
while stack:
    n = stack.pop()
    if n in need:
        continue
    need.add(n)
    stack.extend(rpil.NODES[n]['i'])
order = sorted(need)
remap = {old: new for new, old in enumerate(order)}
nodes = []
for old in order:
    d = dict(rpil.NODES[old])
    d['i'] = [remap[x] for x in d['i']]
    nodes.append(d)
fonts = {v: os.path.basename(k) for k, v in rpil.FONT_IDS.items()}
out = HERE / 'recipes'
out.mkdir(exist_ok=True)
with gzip.open(out / 'raw.json.gz', 'wt', encoding='utf-8') as f:
    json.dump({'fonts': fonts, 'nodes': nodes, 'pics': {k: remap[v] for k, v in pics.items()}}, f, separators=(',', ':'))
print(f'recorded {len(pics)} pictures, {len(nodes)} nodes (of {len(rpil.NODES)}), fonts {fonts}')
