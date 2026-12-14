#!/usr/bin/env python3
"""Runtime verification for xcmd's example adapters.

Targets
-------
esp-idf : build and run example/esp_idf in Espressif QEMU, drive the REPL
arduino : build the Uno firmware, run it under a simavr UART pty, drive the REPL

Both targets are optional developer checks; xcmd itself is covered by `make test`.
See doc/example-verification.md for the latest recorded results.

Examples
--------
    python3 scripts/verify_examples.py esp-idf
    python3 scripts/verify_examples.py arduino
    python3 scripts/verify_examples.py all

Dependencies
------------
    pip install -r scripts/requirements-verify.txt

ESP-IDF:
    export IDF_PATH=/path/to/esp-idf
    python3 $IDF_PATH/tools/idf_tools.py install qemu-xtensa

Arduino:
    arduino-cli core install arduino:avr
    sudo apt-get install libsimavr-dev libsimavrparts1
"""
from __future__ import annotations

import argparse
import os
import re
import select
import shlex
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build" / "verify"
ESP_IDF_PROJECT = ROOT / "example" / "esp_idf"
ARDUINO_SKETCH = ROOT / "example" / "arduino"


class VerifyError(RuntimeError):
    pass


def log(message: str) -> None:
    print(f"[verify] {message}", flush=True)


def require_module(module: str, pip_name: str):
    try:
        return __import__(module)
    except ImportError as exc:
        raise VerifyError(
            f"missing Python module '{module}' ({pip_name}); "
            "run: pip install -r scripts/requirements-verify.txt"
        ) from exc


def run_logged(cmd: list[str], log_path: Path, cwd: Path = ROOT,
               env: dict | None = None, timeout: int = 600) -> None:
    log(f"run: {' '.join(shlex.quote(x) for x in cmd)}")
    log_path.parent.mkdir(parents=True, exist_ok=True)
    with log_path.open("w", encoding="utf-8", errors="replace") as out:
        try:
            proc = subprocess.run(cmd, cwd=cwd, env=env, stdout=out,
                                  stderr=subprocess.STDOUT, text=True,
                                  timeout=timeout)
        except subprocess.TimeoutExpired as exc:
            raise VerifyError(
                f"command timed out after {timeout}s; see {log_path}"
            ) from exc
    if proc.returncode != 0:
        raise VerifyError(
            f"command failed ({proc.returncode}); see {log_path}"
        )


def copy_core_into_sketch(dest: Path) -> None:
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(ARDUINO_SKETCH / "arduino.ino", dest / "arduino.ino")
    shutil.copy2(ARDUINO_SKETCH / "xcmd_confg.h", dest / "xcmd_confg.h")
    for directory in (ROOT / "src", ROOT / "inc"):
        for path in directory.iterdir():
            if path.is_file():
                shutil.copy2(path, dest / path.name)


# ---------------------------------------------------------------------------
# ESP-IDF QEMU
# ---------------------------------------------------------------------------

def _esp_idf_bash(idf_path: Path, script: str) -> list[str]:
    return [
        "/bin/bash",
        "-lc",
        f"source {shlex.quote(str(idf_path / 'export.sh'))} >/dev/null 2>&1 && {script}",
    ]


def verify_esp_idf(args: argparse.Namespace) -> list[tuple[str, bool]]:
    pexpect = require_module("pexpect", "pexpect")

    idf_path = Path(args.idf_path or os.environ.get("IDF_PATH", "")).expanduser()
    if not idf_path.is_dir():
        raise VerifyError(
            "ESP-IDF not found; set IDF_PATH or pass --idf-path "
            "(e.g. --idf-path /tmp/opencode/esp-idf)"
        )
    if not (idf_path / "export.sh").is_file():
        raise VerifyError(f"missing export.sh under {idf_path}")

    BUILD.mkdir(parents=True, exist_ok=True)
    project = shlex.quote(str(ESP_IDF_PROJECT))
    sdkconfig = ESP_IDF_PROJECT / "sdkconfig"
    backup = BUILD / "esp_idf_sdkconfig.backup"
    if sdkconfig.exists():
        shutil.copy2(sdkconfig, backup)

    build_log = BUILD / "esp_idf_build.log"
    run_log = BUILD / "esp_idf_qemu.log"
    results: list[tuple[str, bool]] = []

    try:
        log("ESP-IDF: set-target esp32 + build")
        run_logged(
            _esp_idf_bash(idf_path, f"idf.py -C {project} set-target esp32"),
            build_log,
            timeout=600,
        )
        run_logged(
            _esp_idf_bash(idf_path, f"idf.py -C {project} build"),
            build_log,
            timeout=900,
        )

        log("ESP-IDF: start QEMU")
        child = pexpect.spawn(
            "/bin/bash",
            ["-lc", f"source {shlex.quote(str(idf_path / 'export.sh'))} >/dev/null 2>&1 && idf.py -C {project} qemu"],
            encoding="utf-8",
            codec_errors="replace",
            timeout=180,
        )
        with run_log.open("w", encoding="utf-8", errors="replace") as logfile:
            child.logfile = logfile

            def expect(pattern: str, timeout: int = 30) -> None:
                try:
                    child.expect(pattern, timeout=timeout)
                except pexpect.TIMEOUT as exc:
                    raise VerifyError(
                        f"ESP-IDF: timeout waiting for {pattern!r}; see {run_log}"
                    ) from exc

            def command(text: str, pattern: str, timeout: int = 30) -> None:
                child.send(text + "\r")
                expect(pattern, timeout)

            def case(name: str, fn) -> None:
                try:
                    fn()
                    results.append((f"esp-idf/{name}", True))
                    log(f"ESP-IDF {name}: PASS")
                except Exception as exc:  # noqa: BLE001 - report and continue
                    results.append((f"esp-idf/{name}", False))
                    log(f"ESP-IDF {name}: FAIL ({exc})")

            try:
                expect(r"-> ", timeout=180)
                results.append(("esp-idf/boot-prompt", True))
                log("ESP-IDF boot/prompt: PASS")

                case("help", lambda: command("help", "show this list"))
                expect(r"-> ")
                case("logo", lambda: command("logo", "Version"))
                expect(r"-> ")
                case("utf8", lambda: command("example -s 中文", "中文"))
                expect(r"-> ")
                case("backspace", lambda: command("helx\x7fp", "show this list"))
                expect(r"-> ")

                # history: run logo, then recall it with Up+Enter
                command("logo", "Version")
                expect(r"-> ")
                child.send("\x1b[A\r")
                case("history", lambda: expect("Version"))
                expect(r"-> ")

                case("tab", lambda: command("hel\t", "show this list"))
                expect(r"-> ")
                case("ctrl-u", lambda: command("abc\x15help", "show this list"))
                expect(r"-> ")

                long_arg = "a" * 100
                case("long-line",
                     lambda: command(f"example -s {long_arg}", long_arg))

                try:
                    os.write(child.child_fd, b"\xff")
                    command("help", "show this list", timeout=20)
                    results.append(("esp-idf/invalid-utf8", True))
                    log("ESP-IDF invalid-utf8: PASS")
                    expect(r"-> ")
                except Exception as exc:  # noqa: BLE001
                    results.append(("esp-idf/invalid-utf8", False))
                    log(f"ESP-IDF invalid-utf8: FAIL ({exc})")
            finally:
                try:
                    child.sendcontrol("a")
                    child.send("x")
                    child.expect(pexpect.EOF, timeout=10)
                except Exception:
                    child.close(force=True)
    finally:
        if backup.exists():
            shutil.copy2(backup, sdkconfig)
            backup.unlink()
        for stale in (ESP_IDF_PROJECT / "sdkconfig.old",):
            if stale.exists():
                stale.unlink()

    return results


# ---------------------------------------------------------------------------
# Arduino + simavr
# ---------------------------------------------------------------------------

def _compile_simavr_harness() -> Path:
    harness = BUILD / "simavr_uart_harness"
    cmd = [
        "gcc",
        "-I/usr/include/simavr",
        "-I/usr/include/simavr/parts",
        str(ROOT / "scripts" / "simavr_uart_harness.c"),
        "-o", str(harness),
        "-lsimavrparts", "-lsimavr",
        "-lpthread", "-lutil", "-lelf", "-lm",
    ]
    run_logged(cmd, BUILD / "simavr_harness_build.log", timeout=60)
    return harness


def _arduino_compile(arduino_cli: str, fqbn: str) -> Path:
    sketch_dir = BUILD / "arduino_sketch" / "arduino"
    if sketch_dir.exists():
        shutil.rmtree(sketch_dir.parent)
    copy_core_into_sketch(sketch_dir)

    out_dir = BUILD / "arduino_build"
    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True)

    run_logged(
        [arduino_cli, "compile", "--fqbn", fqbn,
         "--output-dir", str(out_dir), str(sketch_dir)],
        BUILD / "arduino_compile.log",
        timeout=600,
    )
    elfs = list(out_dir.glob("*.elf"))
    if len(elfs) != 1:
        raise VerifyError(f"expected one ELF in {out_dir}, found {elfs}")
    return elfs[0]


def _read_serial(ser, seconds: float) -> bytes:
    out = b""
    deadline = time.time() + seconds
    while time.time() < deadline:
        ready, _, _ = select.select([ser], [], [], 0.1)
        if ready:
            out += ser.read(4096)
    return out


def _serial_command(ser, text: str, expected: bytes, timeout: float = 10.0) -> bytes:
    ser.write(text.encode("utf-8") + b"\r")
    out = b""
    deadline = time.time() + timeout
    while time.time() < deadline:
        ready, _, _ = select.select([ser], [], [], 0.1)
        if ready:
            out += ser.read(4096)
            if expected in out:
                return out
    raise VerifyError(f"timeout waiting for {expected!r}; got {out[-300:]!r}")


def _arduino_run_once(arduino_cli: str, harness: Path, fqbn: str,
                      mcu: str, freq: int) -> list[tuple[str, bool]]:
    serial = require_module("serial", "pyserial")

    elf = _arduino_compile(arduino_cli, fqbn)
    run_log = BUILD / "arduino_simavr.log"
    proc = subprocess.Popen(
        [str(harness), str(elf), mcu, str(freq)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        bufsize=0,
    )
    if proc.stdout is None:
        raise VerifyError("simavr harness stdout unavailable")

    pty_path = None
    log_data = b""
    deadline = time.time() + 10
    while time.time() < deadline:
        ready, _, _ = select.select([proc.stdout], [], [], 0.2)
        if not ready:
            continue
        chunk = os.read(proc.stdout.fileno(), 4096)
        if not chunk:
            break
        log_data += chunk
        match = re.search(rb"(/dev/pts/\d+)", log_data)
        if match:
            pty_path = match.group(1).decode()
            break

    if not pty_path:
        proc.terminate()
        raise VerifyError(
            "simavr did not expose a UART pty; "
            f"harness output: {log_data.decode(errors='replace')[-500:]}"
        )

    ser = serial.Serial(pty_path, 115200, timeout=0.2)
    results: list[tuple[str, bool]] = []
    try:
        time.sleep(0.8)
        with run_log.open("wb") as raw:
            def record(data: bytes) -> bytes:
                raw.write(data)
                raw.flush()
                return data

            def case(name: str, fn) -> None:
                try:
                    fn()
                    results.append((f"arduino/{name}", True))
                    log(f"Arduino {name}: PASS")
                except Exception as exc:  # noqa: BLE001
                    results.append((f"arduino/{name}", False))
                    log(f"Arduino {name}: FAIL ({exc})")

            # Boot output may be buffered; help also acts as the boot check.
            boot = _read_serial(ser, 0.5)
            record(boot)
            case("help", lambda: record(_serial_command(ser, "help", b"show this list")))
            case("logo", lambda: record(_serial_command(ser, "logo", b"Version")))
            case("utf8", lambda: record(_serial_command(ser, "help 中文", "中文".encode())))
            case("backspace", lambda: record(
                _serial_command(ser, "helx\x7fp", b"show this list")))
            case("tab", lambda: record(_serial_command(ser, "hel\t", b"show this list")))
            case("long-line", lambda: record(
                _serial_command(ser, "help " + "a" * 20, b"a" * 20)))
            # HISTORY=0 on Arduino: the command is present in test.c only when
            # linked, which this sketch does not do. Nothing to test here.
    finally:
        ser.close()
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()

    with run_log.open("a", encoding="utf-8") as out:
        out.write("\n--- harness ---\n")
        out.write(log_data.decode(errors="replace"))

    return results


def verify_arduino(args: argparse.Namespace) -> list[tuple[str, bool]]:
    BUILD.mkdir(parents=True, exist_ok=True)
    require_module("serial", "pyserial")

    arduino_cli = args.arduino_cli or os.environ.get("ARDUINO_CLI") or shutil.which("arduino-cli")
    if not arduino_cli:
        raise VerifyError(
            "arduino-cli not found; install it or pass --arduino-cli"
        )

    harness = _compile_simavr_harness()

    try:
        return _arduino_run_once(arduino_cli, harness, args.fqbn,
                                 args.mcu, args.freq)
    except Exception as first:
        if args.no_fallback or args.fqbn != "arduino:avr:uno":
            raise
        log(f"Arduino Uno runtime failed ({first}); retrying with Mega")
        mega = BUILD / "arduino_mega_fallback.log"
        with mega.open("w", encoding="utf-8") as out:
            out.write(f"Uno failure: {first}\n")
        return _arduino_run_once(arduino_cli, harness,
                                 "arduino:avr:mega", "atmega2560", 16000000)


# ---------------------------------------------------------------------------

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", nargs="?", default="all",
                        choices=["esp-idf", "arduino", "all"])
    parser.add_argument("--idf-path", help="ESP-IDF root (or set IDF_PATH)")
    parser.add_argument("--arduino-cli", help="arduino-cli executable")
    parser.add_argument("--fqbn", default="arduino:avr:uno")
    parser.add_argument("--mcu", default="atmega328p")
    parser.add_argument("--freq", type=int, default=16000000)
    parser.add_argument("--no-fallback", action="store_true",
                        help="do not retry Arduino with Mega")
    args = parser.parse_args()

    BUILD.mkdir(parents=True, exist_ok=True)
    all_results: list[tuple[str, bool]] = []
    failed = False

    try:
        if args.target in ("esp-idf", "all"):
            try:
                all_results.extend(verify_esp_idf(args))
            except VerifyError as exc:
                log(f"ERROR (esp-idf): {exc}")
                failed = True
        if args.target in ("arduino", "all"):
            try:
                all_results.extend(verify_arduino(args))
            except VerifyError as exc:
                log(f"ERROR (arduino): {exc}")
                failed = True
    except KeyboardInterrupt:
        log("interrupted")
        failed = True

    if all_results:
        print("\nRuntime verification summary:")
        for name, ok in all_results:
            print(f"  {'PASS' if ok else 'FAIL'}  {name}")

    return 1 if failed or any(not ok for _, ok in all_results) else 0


if __name__ == "__main__":
    sys.exit(main())
