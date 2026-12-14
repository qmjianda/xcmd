#!/usr/bin/env python3
"""Run the xcmd FreeRTOS adapter on FreeRTOS-Kernel's POSIX port.

This is a Linux host process, not an MCU simulation: the real FreeRTOS kernel
runs on top of pthreads, and a feeder task pushes stdin bytes into the same
queue that a UART ISR would use on a board.

Usage:
    export FREERTOS_PATH=/path/to/FreeRTOS-Kernel
    python3 scripts/verify_freertos_posix.py

Dependencies:
    pip install -r scripts/requirements-verify.txt
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build" / "verify"


class VerifyError(RuntimeError):
    pass


def log(message: str) -> None:
    print(f"[freertos] {message}", flush=True)


def require_pexpect():
    try:
        import pexpect
        return pexpect
    except ImportError as exc:
        raise VerifyError(
            "missing pexpect; run: pip install -r scripts/requirements-verify.txt"
        ) from exc


def build(freertos: Path) -> Path:
    work = BUILD / "freertos"
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    shutil.copy2(ROOT / "scripts" / "freertos_posix_config.h",
                 work / "FreeRTOSConfig.h")

    kernel = freertos
    binary = work / "xcmd_freertos"
    sources = [
        ROOT / "example" / "freertos" / "port.c",
        ROOT / "scripts" / "freertos_posix_main.c",
        *sorted((ROOT / "src").glob("*.c")),
        kernel / "tasks.c",
        kernel / "queue.c",
        kernel / "list.c",
        kernel / "portable" / "ThirdParty" / "GCC" / "Posix" / "port.c",
        kernel / "portable" / "ThirdParty" / "GCC" / "Posix" / "utils" / "wait_for_event.c",
        kernel / "portable" / "MemMang" / "heap_3.c",
    ]
    for src in sources:
        if not src.is_file():
            raise VerifyError(f"missing source: {src}")

    cmd = [
        "gcc", "-std=gnu99", "-D_GNU_SOURCE", "-O1", "-Wall", "-Wextra",
        "-I", str(ROOT / "inc"),
        "-I", str(ROOT / "example" / "freertos"),
        "-I", str(kernel / "include"),
        "-I", str(kernel / "portable" / "ThirdParty" / "GCC" / "Posix"),
        "-I", str(work),
        *map(str, sources),
        "-lpthread", "-o", str(binary),
    ]
    log_path = BUILD / "freertos_build.log"
    log(f"build: gcc ... (log: {log_path})")
    with log_path.open("w", encoding="utf-8", errors="replace") as out:
        try:
            proc = subprocess.run(cmd, stdout=out, stderr=subprocess.STDOUT,
                                  text=True, timeout=300)
        except subprocess.TimeoutExpired as exc:
            raise VerifyError(f"gcc timed out; see {log_path}") from exc
    if proc.returncode != 0:
        raise VerifyError(f"gcc failed ({proc.returncode}); see {log_path}")
    return binary


def run_sim(pexpect, binary: Path) -> list[tuple[str, bool]]:
    log_path = BUILD / "freertos_posix.log"
    child = pexpect.spawn(str(binary), encoding="utf-8",
                          codec_errors="replace", timeout=30)
    results: list[tuple[str, bool]] = []

    with log_path.open("w", encoding="utf-8", errors="replace") as logfile:
        child.logfile = logfile

        def expect(pattern: str, timeout: int = 20) -> None:
            try:
                child.expect(pattern, timeout=timeout)
            except pexpect.TIMEOUT as exc:
                raise VerifyError(
                    f"timeout waiting for {pattern!r}; see {log_path}"
                ) from exc

        def command(text: str, pattern: str, timeout: int = 20) -> None:
            child.send(text + "\r")
            expect(pattern, timeout)

        def case(name: str, fn) -> None:
            try:
                fn()
                results.append((f"freertos/{name}", True))
                log(f"{name}: PASS")
            except Exception as exc:  # noqa: BLE001
                results.append((f"freertos/{name}", False))
                log(f"{name}: FAIL ({exc})")

        try:
            expect(r"-> ", timeout=30)
            results.append(("freertos/boot-prompt", True))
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
            case("long-line", lambda: command("help " + "a" * 20, "a" * 20))

            try:
                os.write(child.child_fd, b"\xff")
                command("help", "show this list", timeout=20)
                results.append(("freertos/invalid-utf8", True))
                log("invalid-utf8: PASS")
            except Exception as exc:  # noqa: BLE001
                results.append(("freertos/invalid-utf8", False))
                log(f"invalid-utf8: FAIL ({exc})")
        finally:
            child.close(force=True)

    return results


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--freertos-path",
                        help="FreeRTOS-Kernel root (or set FREERTOS_PATH)")
    args = parser.parse_args()

    freertos = Path(args.freertos_path or os.environ.get("FREERTOS_PATH", "")).expanduser()
    if not freertos.is_dir():
        print("[freertos] ERROR: set FREERTOS_PATH or pass --freertos-path",
              file=sys.stderr)
        return 1

    pexpect = require_pexpect()
    BUILD.mkdir(parents=True, exist_ok=True)

    try:
        binary = build(freertos)
        results = run_sim(pexpect, binary)
    except VerifyError as exc:
        log(f"ERROR: {exc}")
        return 1

    print("\nFreeRTOS POSIX verification summary:")
    for name, ok in results:
        print(f"  {'PASS' if ok else 'FAIL'}  {name}")
    return 0 if all(ok for _, ok in results) else 1


if __name__ == "__main__":
    sys.exit(main())
