#!/usr/bin/env python3
"""Fail if a public xcmd_* function is declared but not defined.

This guards against the "header says it exists, link says otherwise" class of
bug that xcmd had before 2.0.
"""

import glob
import re
import subprocess
import sys

OBJ_GLOB = "build/core/*.o"


def defined_symbols():
    objs = sorted(glob.glob(OBJ_GLOB))
    if not objs:
        print(f"no objects found ({OBJ_GLOB}); run `make core` first")
        sys.exit(2)

    out = subprocess.check_output(
        ["nm", "-g", "--defined-only", *objs], text=True
    )
    symbols = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[1] in ("T", "D", "B", "R"):
            symbols.add(parts[2])
    return symbols


def declared_functions():
    pattern = re.compile(
        r"(?m)^\s*(?!static\s+inline)"
        r"(?!return\b|if\b|while\b|for\b|switch\b|case\b)"
        r"(?:extern\s+)?(?:[A-Za-z_][\w\s\*]*?)\b"
        r"(xcmd_[A-Za-z0-9_]+)\s*\([^;{]*\)\s*;"
    )
    decls = {}
    for path in sorted(glob.glob("inc/*.h")):
        text = open(path, encoding="utf-8", errors="ignore").read()
        for match in pattern.finditer(text):
            prefix = text[match.start():match.start(1)]
            if "static inline" in prefix or re.search(r"\bstatic\b", prefix):
                continue
            decls.setdefault(match.group(1), path)
    return decls


def main():
    defined = defined_symbols()
    decls = declared_functions()
    missing = [
        (name, path)
        for name, path in sorted(decls.items())
        if name not in defined
    ]

    if missing:
        print("public functions declared but not defined:")
        for name, path in missing:
            print(f"  {name}  ({path})")
        return 1

    print(f"symbol check OK: {len(decls)} public functions defined")
    return 0


if __name__ == "__main__":
    sys.exit(main())
