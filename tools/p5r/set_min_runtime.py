#!/usr/bin/env python3
"""set_min_runtime.py <pkg dir> -- sync the manifest's min_runtime to package.json, with
p5style.MIN_RUNTIME as the base minimum. Runtimes >= 11 show a built-in "update Eden" page
for packages that require a newer runtime."""
import json
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
os.environ.setdefault('ASSET_MODE', 'png')
from p5style import MIN_RUNTIME  # noqa: E402

pkg = Path(sys.argv[1])
mp = pkg / 'dualscreen/manifest.json'
m = json.loads(mp.read_text(encoding='utf-8'))
value = max(MIN_RUNTIME, m.get('min_runtime', 0))
if len(sys.argv) > 2:  # override: gating tests only
    value = int(sys.argv[2])
m['min_runtime'] = value
mp.write_text(json.dumps(m, ensure_ascii=False, separators=(',', ':')) + '\n', encoding='utf-8')
pp = pkg / 'package.json'
meta = json.loads(pp.read_text())
meta['min_runtime'] = value
pp.write_text(json.dumps(meta, indent=1) + '\n')
print('min_runtime', value)
