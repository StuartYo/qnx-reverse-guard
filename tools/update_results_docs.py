#!/usr/bin/env python3
"""Regenerate the results table in docs/results.md and README.md from
results/*-dev-seed42.json (whichever platforms exist), via tools/compare.py.

  python3 tools/update_results_docs.py

README.md keeps the table between the markers
<!-- results:begin --> and <!-- results:end -->; nothing else is touched.
Also prints the evidence counters from the bench logs.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ORDER = ["linux-rt-qemu", "qnx-portable-qemu", "qnx-native-qemu"]


def main():
    files = [os.path.join("results", f"{p}-dev-seed42.json") for p in ORDER]
    files = [f for f in files if os.path.exists(os.path.join(ROOT, f))]
    if not files:
        print("no results/*-dev-seed42.json yet")
        return 1
    table = subprocess.run([sys.executable, os.path.join("tools", "compare.py")] + files,
                           cwd=ROOT, check=True, capture_output=True, text=True).stdout
    with open(os.path.join(ROOT, "docs", "results.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# Results (generated)\n\n" + table)
    readme = os.path.join(ROOT, "README.md")
    s = open(readme, encoding="utf-8").read()
    block = ("<!-- results:begin -->\n" + table.rstrip() + "\n\nPlatforms present: "
             + ", ".join(os.path.basename(f) for f in files) + ".\n<!-- results:end -->")
    s, n = re.subn(r"<!-- results:begin -->.*?<!-- results:end -->", lambda m: block, s, flags=re.S)
    if n != 1:
        print("README.md: results markers not found")
        return 1
    with open(readme, "w", encoding="utf-8", newline="\n") as f:
        f.write(s)
    for f in files:
        log = os.path.join(ROOT, f[:-5] + ".log")
        if os.path.exists(log):
            for line in open(log, encoding="utf-8", errors="replace"):
                if "plat=" in line:
                    print(os.path.basename(log) + ": " + line.strip())
    print("updated docs/results.md and README.md from", ", ".join(files))
    return 0


if __name__ == "__main__":
    sys.exit(main())
