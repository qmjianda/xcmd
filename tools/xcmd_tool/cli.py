"""Command line entry point for xcmd_tool."""

from __future__ import annotations

import argparse
import codecs
import sys
from pathlib import Path
from typing import List, Optional

from .client import XcmdClient
from .logging import TranscriptLogger, view_log
from .monitor import Monitor
from .symbols import SymbolTable
from .terminal import TerminalSession


def _load_symbols(args) -> Optional[SymbolTable]:
    path = getattr(args, "symbols", None) or getattr(args, "elf", None)
    if not path:
        return None
    return SymbolTable.load(path)


def _build_client(args) -> XcmdClient:
    symbols = _load_symbols(args)
    client = XcmdClient(port=args.port, baud=args.baud, mode=args.mode,
                        symbols=symbols)
    if getattr(args, "no_probe", False):
        client.mode = args.mode if args.mode != "auto" else "editor"
        return client
    client.probe()
    if args.mode != "auto" and client.caps is not None and \
            client.caps.valid_input and client.caps.input != args.mode:
        print(f"warning: requested mode={args.mode} but firmware reports "
              f"input={client.caps.input}", file=sys.stderr)
    return client


def _make_logger(args, default_enabled: bool = True) -> TranscriptLogger:
    if getattr(args, "no_log", False) or not default_enabled:
        return TranscriptLogger(None, enabled=False)
    log_dir = Path(args.log_dir) if getattr(args, "log_dir", None) \
        else Path("xcmd-logs")
    name = getattr(args, "port", None) or "session"
    return TranscriptLogger(log_dir, name=name,
                            raw=not getattr(args, "no_raw_log", False))


def cmd_term(args) -> int:
    client = _build_client(args)
    logger = _make_logger(args)
    monitor = Monitor(args.match or [])
    session = TerminalSession(client, logger=logger, monitor=monitor,
                              prompt=args.prompt)
    session.run()
    return 0


def cmd_monitor(args) -> int:
    client = _build_client(args)
    logger = _make_logger(args)
    monitor = Monitor(args.match or [])
    decoder = codecs.getincrementaldecoder("utf-8")("replace")
    partial = ""
    if client.probe_transcript:
        logger.rx(client.probe_transcript)
        text = client.probe_transcript.decode("utf-8", "replace")
        for line in text.splitlines():
            for match in monitor.feed_line(line):
                print(f"[monitor {match.pattern}] {match.line}", flush=True)
    try:
        while True:
            data = client.read_some(0.2)
            if not data:
                continue
            logger.rx(data)
            partial += decoder.decode(data)
            while "\n" in partial:
                line, partial = partial.split("\n", 1)
                for match in monitor.feed_line(line):
                    logger.event(f"MONITOR {match.pattern}: {match.line}")
                    print(f"[monitor {match.pattern}] {match.line}", flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        client.close()
        logger.close()
    return 0


def cmd_log(args) -> int:
    files = args.file if isinstance(args.file, list) else [args.file]
    for path in files:
        lines = view_log(path, grep=args.grep, tail=args.tail,
                         strip=args.strip_ansi)
        for line in lines:
            print(line)
    return 0


def cmd_symbols(args) -> int:
    table = SymbolTable.from_elf(args.elf)
    if args.output:
        table.save_json(args.output)
        print(f"wrote {len(table)} symbols to {args.output}")
    else:
        for symbol in table:
            print(f"0x{symbol.address:08x} {symbol.size:6d} {symbol.name}")
    return 0


def cmd_list(args) -> int:
    try:
        from serial.tools import list_ports
    except ImportError:
        print("pyserial is required to list serial ports", file=sys.stderr)
        return 1
    for port in list_ports.comports():
        print(f"{port.device}\t{port.description}")
    return 0


def _add_common_serial(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("port", help="serial port, e.g. /dev/ttyUSB0 or COM3")
    parser.add_argument("-b", "--baud", type=int, default=115200)
    parser.add_argument("--mode", choices=["auto", "editor", "line", "none"],
                        default="auto",
                        help="terminal mode; auto probes the version caps line")
    parser.add_argument("--no-probe", action="store_true",
                        help="do not send the version probe")
    parser.add_argument("--elf", help="firmware ELF for symbol lookup")
    parser.add_argument("--symbols", help="symbol JSON generated from ELF")
    parser.add_argument("--log-dir", default=None,
                        help="log directory (default: ./xcmd-logs)")
    parser.add_argument("--no-log", action="store_true")
    parser.add_argument("--no-raw-log", action="store_true")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="xcmd-tool",
        description="Python terminal/transfer/log/symbol helper for xcmd")
    sub = parser.add_subparsers(dest="command", required=True)

    p_term = sub.add_parser("term", help="interactive terminal")
    _add_common_serial(p_term)
    p_term.add_argument("--prompt", default="-> ",
                        help="local prompt in line mode")
    p_term.add_argument("--match", action="append", default=[],
                        help="monitor regex (repeatable)")
    p_term.set_defaults(func=cmd_term)

    p_mon = sub.add_parser("monitor", help="headless background monitor")
    _add_common_serial(p_mon)
    p_mon.add_argument("--match", action="append", default=[],
                       help="monitor regex (repeatable)")
    p_mon.set_defaults(func=cmd_monitor)

    p_log = sub.add_parser("log", help="view saved session logs")
    log_sub = p_log.add_subparsers(dest="log_command", required=True)
    p_view = log_sub.add_parser("view", help="view/grep/tail log file(s)")
    p_view.add_argument("file", nargs="+")
    p_view.add_argument("--grep", default=None)
    p_view.add_argument("--tail", type=int, default=None)
    p_view.add_argument("--strip-ansi", action="store_true")
    p_view.set_defaults(func=cmd_log)

    p_sym = sub.add_parser("symbols", help="extract function symbols from ELF")
    p_sym.add_argument("elf")
    p_sym.add_argument("-o", "--output", default=None,
                       help="write JSON symbol table")
    p_sym.set_defaults(func=cmd_symbols)

    p_list = sub.add_parser("list", help="list serial ports")
    p_list.set_defaults(func=cmd_list)

    return parser


def main(argv: Optional[List[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except BrokenPipeError:
        return 0
    except KeyboardInterrupt:
        return 130
    except (OSError, ValueError, KeyError, ImportError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
