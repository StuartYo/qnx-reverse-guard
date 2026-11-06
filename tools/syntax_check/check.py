#!/usr/bin/env python3
"""Front-end check of the C sources when no C compiler is available.

Parses every source with libclang (pip package `libclang`) against the small
header stubs in tools/syntax_check/stubs/. It catches syntax errors, undeclared
identifiers, wrong argument counts and types, and -Wall/-Wextra warnings.

It is NOT a compile: the stubs are hand-written, nothing is linked or run.
A real gcc (Linux) and qcc (QNX) build is still required; see README.

  python tools/syntax_check/check.py            # portable build (Linux flavour)
  python tools/syntax_check/check.py --qnx      # adds src/plat_qnx.c as QNX
"""
import glob
import os
import sys

try:
    import clang.cindex as ci
except ImportError:
    print("libclang not installed: pip install libclang (any machine, no compiler needed)")
    sys.exit(2)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PORTABLE = ["src/main.c", "src/common.c", "src/roles.c", "src/ivi.c", "src/supervise.c",
            "src/bench.c", "src/stats.c", "src/eval.c", "src/plat_posix.c",
            "tests/test_stats.c", "tests/test_eval.c"]


def check(files, defines):
    idx = ci.Index.create()
    args = ["-target", "x86_64-unknown-linux-gnu", "-x", "c", "-std=c99", "-Wall", "-Wextra", "-Werror=implicit-function-declaration",
            "-nostdinc", "-ffreestanding", "-I" + os.path.join(HERE, "stubs"),
            "-I" + os.path.join(ROOT, "src")] + ["-D" + d for d in defines]
    bad = 0
    for rel in files:
        tu = idx.parse(os.path.join(ROOT, rel), args=args)
        diags = [d for d in tu.diagnostics if d.severity >= ci.Diagnostic.Warning]
        for d in diags:
            loc = d.location
            where = f"{os.path.relpath(str(loc.file), ROOT)}:{loc.line}" if loc.file else rel
            print(f"  {where}: {d.spelling}")
        print(("ok   " if not diags else "FAIL ") + rel)
        bad += bool(diags)
    return bad


def main(argv):
    bad = check(PORTABLE, ["__linux__=1"])
    if "--qnx" in argv:
        bad += check(["src/plat_qnx.c", "docs/codelab/code/ipc_demo.c"], ["__QNXNTO__=1"])
    print("syntax check:", "clean" if not bad else f"{bad} file(s) with diagnostics")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
