#!/usr/bin/env python3
"""Guard against accidental core size regressions (host -Os object report)."""

import glob
import os
import subprocess
import sys

CORE_GLOB = "build-size/core/*.o"
TEXT_BUDGET = int(os.environ.get("XCMD_CORE_TEXT_BUDGET", "32000"))
BSS_BUDGET = int(os.environ.get("XCMD_CORE_BSS_BUDGET", "1024"))


def main() -> int:
    objs = sorted(glob.glob(CORE_GLOB))
    if not objs:
        print(f"no objects found ({CORE_GLOB}); run `make size` first")
        return 2

    out = subprocess.check_output(["size", *objs], text=True)
    text = bss = 0
    for line in out.splitlines()[1:]:
        parts = line.split()
        if len(parts) < 6:
            continue
        text += int(parts[0])
        bss += int(parts[2])

    print(f"core size: text={text} (budget {TEXT_BUDGET}), "
          f"bss={bss} (budget {BSS_BUDGET})")
    if text > TEXT_BUDGET or bss > BSS_BUDGET:
        print("size budget exceeded")
        return 1
    print("size budget OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
