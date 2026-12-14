#!/usr/bin/env python3
"""Run the xcmd RT-Thread adapter on the RT-Thread Linux simulator.

This avoids MCU register-level simulation: the RT-Thread simulator BSP is a
normal Linux process (``bsp/simulator``), and xcmd talks to its ``console``
device just like it would talk to ``uart1`` on a board.

Usage:
    export RTTHREAD_PATH=/path/to/rt-thread
    python3 scripts/verify_rtthread_sim.py

Dependencies:
    sudo apt-get install scons libsdl2-dev
    pip install -r scripts/requirements-verify.txt

The script copies the needed RT-Thread directories into build/verify/rtthread,
patches the copy (disable finsh, add xcmd application), and never modifies the
original RT-Thread source tree.
"""
from __future__ import annotations

import argparse
import os
import re
import select
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build" / "verify"
RTT_DIRS = ("components", "include", "libcpu", "src", "tools", "bsp/simulator")


class VerifyError(RuntimeError):
    pass


def log(message: str) -> None:
    print(f"[rt-thread] {message}", flush=True)


def require_pexpect():
    try:
        import pexpect
        return pexpect
    except ImportError as exc:
        raise VerifyError(
            "missing pexpect; run: pip install -r scripts/requirements-verify.txt"
        ) from exc


def copy_tree(src: Path, dst: Path) -> None:
    ignore = shutil.ignore_patterns(
        "build", "*.o", "*.a", "*.so", "rtthread", "rtthread-linux.map",
        "sd.bin", "nand.bin", "nor.bin", ".git",
    )
    shutil.copytree(src, dst, ignore=ignore)


def prepare_tree(rt: Path) -> Path:
    work = BUILD / "rtthread"
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)

    for rel in RTT_DIRS:
        src = rt / rel
        if not src.exists():
            raise VerifyError(f"missing RT-Thread path: {src}")
        copy_tree(src, work / rel)

    bsp = work / "bsp" / "simulator"
    if not (bsp / "SConstruct").is_file():
        raise VerifyError(f"not an RT-Thread simulator BSP: {bsp}")

    # Disable finsh so xcmd owns the console device.
    rtconfig = bsp / "rtconfig.h"
    text = rtconfig.read_text(encoding="utf-8", errors="replace")
    for key in ("RT_USING_MSH", "RT_USING_FINSH", "FINSH_USING_MSH"):
        text = re.sub(rf"^(#define {key}\b.*)$", r"/* \1 */", text,
                      flags=re.MULTILINE)
    rtconfig.write_text(text, encoding="utf-8")

    # Replace the simulator application with the xcmd startup.
    shutil.copy2(ROOT / "scripts" / "rtthread_sim_application.c",
                 bsp / "applications" / "application.c")

    xcmd_dir = bsp / "applications" / "xcmd"
    xcmd_dir.mkdir(parents=True, exist_ok=True)
    for directory in (ROOT / "src", ROOT / "inc"):
        for src in directory.iterdir():
            if src.is_file():
                shutil.copy2(src, xcmd_dir / src.name)
    shutil.copy2(ROOT / "example" / "rt-thread" / "port.c",
                 xcmd_dir / "port.c")
    shutil.copy2(ROOT / "example" / "rt-thread" / "xcmd_confg.h",
                 xcmd_dir / "xcmd_confg.h")
    (xcmd_dir / "SConscript").write_text(
        "import os\n"
        "from building import *\n"
        "cwd = GetCurrentDir()\n"
        "src = Glob('*.c')\n"
        "CPPPATH = [cwd]\n"
        "group = DefineGroup('xcmd', src, depend=[''], CPPPATH=CPPPATH)\n"
        "Return('group')\n",
        encoding="utf-8",
    )
    return bsp


def build(bsp: Path) -> Path:
    log_path = BUILD / "rtthread_build.log"
    log(f"build: scons -j4 (log: {log_path})")
    env = os.environ.copy()
    env["SDL_VIDEODRIVER"] = "dummy"
    with log_path.open("w", encoding="utf-8", errors="replace") as out:
        try:
            proc = subprocess.run(
                ["scons", "-j4"], cwd=bsp, env=env,
                stdout=out, stderr=subprocess.STDOUT, text=True, timeout=900,
            )
        except subprocess.TimeoutExpired as exc:
            raise VerifyError(f"scons timed out; see {log_path}") from exc
    if proc.returncode != 0:
        raise VerifyError(f"scons failed ({proc.returncode}); see {log_path}")
    binary = bsp / "rtthread"
    if not binary.is_file():
        raise VerifyError(f"missing simulator binary: {binary}")
    return binary


def read_until(ser, expected: bytes, timeout: float = 10.0) -> bytes:
    out = b""
    deadline = time.time() + timeout
    while time.time() < deadline:
        ready, _, _ = select.select([ser], [], [], 0.1)
        if ready:
            out += ser.read(4096)
            if expected in out:
                return out
    raise VerifyError(f"timeout waiting for {expected!r}; got {out[-300:]!r}")


def run_sim(pexpect, binary: Path, bsp: Path) -> list[tuple[str, bool]]:
    log_path = BUILD / "rtthread_sim.log"
    env = os.environ.copy()
    env["SDL_VIDEODRIVER"] = "dummy"
    child = pexpect.spawn(str(binary), cwd=str(bsp), env=env,
                          encoding="utf-8", codec_errors="replace",
                          timeout=60)
    results: list[tuple[str, bool]] = []

    with log_path.open("w", encoding="utf-8", errors="replace") as logfile:
        child.logfile = logfile

        def expect(pattern: str, timeout: int = 30) -> None:
            try:
                child.expect(pattern, timeout=timeout)
            except pexpect.TIMEOUT as exc:
                raise VerifyError(
                    f"timeout waiting for {pattern!r}; see {log_path}"
                ) from exc

        def command(text: str, pattern: str, timeout: int = 30) -> None:
            child.send(text + "\r")
            expect(pattern, timeout)

        def case(name: str, fn) -> None:
            try:
                fn()
                results.append((f"rt-thread/{name}", True))
                log(f"{name}: PASS")
            except Exception as exc:  # noqa: BLE001
                results.append((f"rt-thread/{name}", False))
                log(f"{name}: FAIL ({exc})")

        try:
            expect(r"-> ", timeout=60)
            results.append(("rt-thread/boot-prompt", True))
            log("boot-prompt: PASS")

            case("help", lambda: command("help", "show this list"))
            expect(r"-> ")
            case("logo", lambda: command("logo", "Version"))
            expect(r"-> ")
            case("utf8", lambda: command("help 中文", "中文"))
            expect(r"-> ")
            case("backspace", lambda: command("helx\x7fp", "show this list"))
            expect(r"-> ")

            command("logo", "Version")
            expect(r"-> ")
            child.send("\x1b[A\r")
            case("history", lambda: expect("Version"))
            expect(r"-> ")

            case("tab", lambda: command("hel\t", "show this list"))
            expect(r"-> ")
            case("ctrl-u", lambda: command("abc\x15help", "show this list"))
            expect(r"-> ")
            case("long-line",
                 lambda: command("help " + "a" * 20, "a" * 20))

            try:
                os.write(child.child_fd, b"\xff")
                command("help", "show this list", timeout=20)
                results.append(("rt-thread/invalid-utf8", True))
                log("invalid-utf8: PASS")
            except Exception as exc:  # noqa: BLE001
                results.append(("rt-thread/invalid-utf8", False))
                log(f"invalid-utf8: FAIL ({exc})")
        finally:
            child.close(force=True)

    return results


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rtthread-path",
                        help="RT-Thread source root (or set RTTHREAD_PATH)")
    parser.add_argument("--keep", action="store_true",
                        help="keep build/verify/rtthread on failure")
    args = parser.parse_args()

    rt = Path(args.rtthread_path or os.environ.get("RTTHREAD_PATH", "")).expanduser()
    if not rt.is_dir():
        print("[rt-thread] ERROR: set RTTHREAD_PATH or pass --rtthread-path",
              file=sys.stderr)
        return 1
    if not shutil.which("scons"):
        print("[rt-thread] ERROR: scons not found; apt-get install scons",
              file=sys.stderr)
        return 1

    pexpect = require_pexpect()
    BUILD.mkdir(parents=True, exist_ok=True)

    try:
        bsp = prepare_tree(rt)
        binary = build(bsp)
        results = run_sim(pexpect, binary, bsp)
    except VerifyError as exc:
        log(f"ERROR: {exc}")
        return 1

    print("\nRT-Thread simulator verification summary:")
    for name, ok in results:
        print(f"  {'PASS' if ok else 'FAIL'}  {name}")
    return 0 if all(ok for _, ok in results) else 1


if __name__ == "__main__":
    sys.exit(main())
