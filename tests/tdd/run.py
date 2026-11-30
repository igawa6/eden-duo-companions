"""Time the offline fast suite, excluding compilation."""
import subprocess
import sys
import time

start = time.monotonic()
subprocess.run(["ctest", "--test-dir", "build-ffr", "-R", "^dsmod-ffr$", "--output-on-failure"], check=True)
subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", "tests/tdd"], check=True)
elapsed = time.monotonic() - start
print(f"Tests rapides {elapsed:.3f} s / 1.10 s")
if elapsed > 1.10:
    sys.exit("Budget rapide dépassé")
