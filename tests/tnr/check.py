"""Compare preserved semantics, then optionally time nine alternating baseline/current pairs."""
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "data/tnr"))
from reference import baseline, replay

sample = json.loads((ROOT / "data/tnr/sample.json").read_text())["sample"]
ids = list(map(int, sample))
current = ROOT / "build-ffr/ffr-replay"
observed = replay(current, ids)
for i, trace in observed.items():
    assert trace == sample[str(i)], (i, sample[str(i)], trace)
print(f"{len(ids)} parcours conformes")

if os.getenv("FFR_LATENCY") == "1":
    base = baseline()
    machine = ROOT / "build-ffr/latency.json"

    def measure(binary):
        start = time.perf_counter()
        subprocess.run([binary, "none", *map(str, ids)], stdout=subprocess.DEVNULL, check=True)
        return time.perf_counter() - start

    def series(first, second):
        ratios = []
        both = [[], []]
        for i in range(9):
            for side in ((0, 1) if i % 2 == 0 else (1, 0)):
                both[side].append(measure((first, second)[side]))
            ratios.append(both[1][-1] / both[0][-1])
        medians = list(map(statistics.median, both))
        print("médianes (s), ratio médian", medians, statistics.median(ratios))
        return ratios, medians

    if not machine.exists():
        noise, measured = series(base, base)
        limit = 1.02 + max(abs(r - 1) for r in noise)
        machine.write_text(json.dumps({"ratio_limit": limit, "baseline_s": measured[0], "noise": noise}))
    limits = json.loads(machine.read_text())
    for attempt in range(2):
        ratios, medians = series(base, current)
        if statistics.median(ratios) <= limits["ratio_limit"]:
            break
    else:
        sys.exit("Ralentissement confirmé sur deux séries")
    print("limite locale", limits["ratio_limit"], "référence locale (s)", limits["baseline_s"])
