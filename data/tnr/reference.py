"""Build the pinned reference and validate the stratified sample before writing it."""
import hashlib
import io
import json
import os
from pathlib import Path
import random
import shutil
import statistics
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data/tnr"
SHA = "104e199bd7845b2cbed81a4f969ceb00594a20df"
SEED = 30112026


def baseline():
    """Compile the current replay harness against unmodified game module sources at SHA."""

    dest = ROOT / "build-ffr/reference"
    dest.mkdir(parents=True, exist_ok=True)
    files = subprocess.check_output(["git", "archive", SHA, "native/modules"], cwd=ROOT)
    with tarfile.open(fileobj=io.BytesIO(files)) as archive:
        archive.extractall(dest, filter="data")
    modules = Path("native/modules")
    shutil.copy(ROOT / modules / "CMakeLists.txt", dest / modules)
    replay = Path("tests/tnr/replay.cpp")
    (dest / replay.parent).mkdir(parents=True, exist_ok=True)
    shutil.copy(ROOT / replay, dest / replay)
    shutil.copy(ROOT / "tests/tnr/profile.h", dest / replay.parent)

    sdk = Path(os.getenv("EDEN_SOURCE_ROOT", ROOT.parent / "sdk/eden-duo-1.4.0")).resolve()
    build = dest / "build"
    subprocess.run(["cmake", "-S", dest / modules, "-B", build, "-G", "Ninja",
                    f"-DEDEN_SOURCE_ROOT={sdk}", "-DEDEN_FFR_STANDALONE=ON",
                    "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Release"], check=True)
    subprocess.run(["cmake", "--build", build, "-j6", "--target", "ffr-replay"], check=True)
    return build / "ffr-replay"


def replay(binary, ids, mutation="none"):
    argv = [binary, mutation, *map(str, ids)]
    lines = subprocess.check_output(argv, text=True).splitlines()
    traces = {}
    for line in lines:
        index, trace, *profile = line.split()
        traces[int(index)] = trace
    assert set(traces) == set(ids)
    return traces


if __name__ == "__main__":
    binary = baseline()
    population = list(range(64))
    normal = replay(binary, population)
    rng = random.Random(SEED)
    sample = []
    for start in range(0, 64, 16):
        sample.extend(sorted(rng.sample(range(start, start + 16), 8)))

    # Journal length varies between complete trajectories, independently of the render checks.
    lengths = [int(normal[i].split("/")[0]) for i in range(16, 32)]
    means = sorted(statistics.mean(rng.choices(lengths, k=16)) for _ in range(2000))
    interval = [means[49], means[1949]]
    sample_mean = statistics.mean(lengths[i-16] for i in sample if 16 <= i < 32)
    assert interval[0] <= sample_mean <= interval[1], (interval, sample_mean)
    # In every stratum the header fixture survives composition at the specified coordinate.
    assert all(trace.endswith("/251/6/181/255") for trace in normal.values())
    sensitivity = {}
    for mut in ("reset", "target", "marker"):
        changed = replay(binary, population, mut)
        affected = [i for i in population if changed[i] != normal[i]]
        counts = [len(affected), len(set(affected).intersection(sample))]
        assert counts == [16, 8], (mut, counts)
        sensitivity[mut] = counts

    result = {"base": SHA, "seed": SEED, "source": "synthetic", "length_ci95": interval,
              "sample_length_mean": sample_mean, "mutation_failures": sensitivity,
              "complete_sha256": hashlib.sha256(json.dumps(normal).encode()).hexdigest(),
              "sample": {i: normal[i] for i in sample}}
    (DATA / "sample.json").write_text(json.dumps(result, indent=2) + "\n")
    print(interval, sample_mean, sensitivity)
