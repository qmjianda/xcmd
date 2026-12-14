"""Interactive terminal front-end with local line editing and commands."""

from __future__ import annotations

import codecs
import glob
import os
import re
import select
import sys
import time
from typing import List, Optional, Tuple

from .client import XcmdClient
from .line_editor import InputDecoder, KeyEvent, LineBuffer, display_width
from .logging import TranscriptLogger
from .monitor import Monitor

LOCAL_COMMANDS = [
    "help", "put", "get", "call", "mon", "log", "mode", "quit", "exit",
]

DEFAULT_REMOTE_COMMANDS = [
    "help", "clear", "echo", "history", "version", "ls", "cd", "pwd", "cat",
    "stat", "mount", "umount", "df", "mkdir", "rm", "touch", "cp", "mv",
    "md", "mw", "hexdump", "log", "rx", "tx", "exec", "run",
]


class ConsoleInput:
    """Raw terminal input (POSIX termios; basic Windows msvcrt fallback)."""

    def __init__(self) -> None:
        self.fd = None
        self._old = None
        self._tty = False

    def __enter__(self) -> "ConsoleInput":
        if os.name == "nt":
            return self
        try:
            self.fd = sys.stdin.fileno()
            self._tty = sys.stdin.isatty()
        except (AttributeError, ValueError, OSError):
            return self
        if self._tty:
            import termios
            import tty

            self._old = termios.tcgetattr(self.fd)
            tty.setraw(self.fd)
        return self

    def __exit__(self, *exc) -> None:
        if os.name != "nt" and self._old is not None and self.fd is not None:
            import termios

            termios.tcsetattr(self.fd, termios.TCSADRAIN, self._old)
            self._old = None

    def read(self, timeout: float = 0.0) -> bytes:
        if os.name == "nt":
            import msvcrt

            deadline = time.monotonic() + timeout
            out = bytearray()
            while True:
                while msvcrt.kbhit():
                    ch = msvcrt.getwch()
                    if ch in ("\x00", "\xe0"):
                        ch2 = msvcrt.getwch()
                        mapping = {
                            "H": b"\x1b[A", "P": b"\x1b[B",
                            "M": b"\x1b[C", "K": b"\x1b[D",
                            "G": b"\x1b[H", "O": b"\x1b[F",
                            "S": b"\x1b[3~", "R": b"\x1b[2~",
                        }
                        out.extend(mapping.get(ch2, b""))
                    else:
                        out.extend(ch.encode("utf-8", "ignore"))
                if out or time.monotonic() >= deadline:
                    return bytes(out)
                time.sleep(0.005)
        if self.fd is None:
            return b""
        try:
            ready, _, _ = select.select([self.fd], [], [], max(0.0, timeout))
        except (OSError, ValueError):
            return b""
        if not ready:
            return b""
        data = os.read(self.fd, 1024)
        if not data:
            raise EOFError
        return data


class TerminalSession:
    def __init__(self, client: XcmdClient,
                 logger: Optional[TranscriptLogger] = None,
                 monitor: Optional[Monitor] = None,
                 prompt: str = "-> ",
                 local_prompt: str = "xcmd> ",
                 remote_commands: Optional[List[str]] = None) -> None:
        self.client = client
        self.logger = logger or TranscriptLogger(None, enabled=False)
        self.monitor = monitor or Monitor()
        self.prompt = prompt
        self.local_prompt = local_prompt
        self.mode = client.mode if client.mode in ("editor", "line", "none") \
            else "editor"
        line_max = client.caps.line_max if client.caps else 256
        self.remote_editor = LineBuffer(max_bytes=max(1, line_max))
        self.local_editor = LineBuffer(max_bytes=512)
        self.remote_decoder = InputDecoder()
        self.local_decoder = InputDecoder()
        self.local_mode = False
        self.running = True
        self.remote_commands = remote_commands or DEFAULT_REMOTE_COMMANDS
        self._mon_decoder = codecs.getincrementaldecoder("utf-8")("replace")
        self._mon_partial = ""
        self._progress_last = 0.0

    # ------------------------------------------------------------------
    # stdout/logger helpers
    # ------------------------------------------------------------------
    def _stdout_write(self, data: bytes) -> None:
        try:
            sys.stdout.buffer.write(data)
            sys.stdout.buffer.flush()
        except AttributeError:
            sys.stdout.write(data.decode("utf-8", "replace"))
            sys.stdout.flush()

    def _stdout_text(self, text: str) -> None:
        self._stdout_write(text.encode("utf-8", "replace"))

    def _erase_line(self) -> None:
        self._stdout_write(b"\r\x1b[2K")

    def _current_editing(self) -> Optional[Tuple[LineBuffer, str]]:
        if self.local_mode:
            return self.local_editor, self.local_prompt
        if self.mode == "line":
            return self.remote_editor, self.prompt
        return None

    def _draw_line(self) -> None:
        current = self._current_editing()
        if current is None:
            return
        editor, prompt = current
        self._erase_line()
        self._stdout_text(prompt + editor.text)
        tail = display_width(editor.text[editor.cursor:])
        if tail > 0:
            self._stdout_text(f"\x1b[{tail}D")

    def _redraw_line(self) -> None:
        if self._current_editing() is not None:
            self._draw_line()

    def _write_rx_display(self, data: bytes) -> None:
        if self._current_editing() is not None:
            self._erase_line()
            self._stdout_write(data)
            self._draw_line()
        else:
            self._stdout_write(data)

    def _write_alert(self, text: str) -> None:
        if self._current_editing() is not None:
            self._erase_line()
        self._stdout_text(text + "\r\n")
        self._redraw_line()

    # ------------------------------------------------------------------
    # completion
    # ------------------------------------------------------------------
    def _remote_completer(self, text: str, cursor: int) -> List[str]:
        start = cursor
        while start > 0 and not text[start - 1].isspace():
            start -= 1
        word = text[start:cursor]
        before = text[:start]
        if not before.strip():
            return [cmd for cmd in self.remote_commands if cmd.startswith(word)]
        return []

    def _local_completer(self, text: str, cursor: int) -> List[str]:
        start = cursor
        while start > 0 and not text[start - 1].isspace():
            start -= 1
        word = text[start:cursor]
        parts = text[:start].split()
        if not parts:
            return [cmd for cmd in LOCAL_COMMANDS if cmd.startswith(word)]
        if parts[0] == "call" and len(parts) == 1:
            return [name for name in self.client.symbols.names()
                    if name.startswith(word)]
        if parts[0] == "put" and len(parts) == 1:
            matches = []
            for path in sorted(glob.glob((word or "") + "*")):
                if os.path.isdir(path):
                    path += "/"
                matches.append(path)
            return matches
        return []

    # ------------------------------------------------------------------
    # key handling
    # ------------------------------------------------------------------
    def _handle_events(self, events: List[KeyEvent], editor: LineBuffer,
                       prompt: str, completer, local: bool) -> None:
        for event in events:
            kind = event.kind
            changed = False
            if kind == "char":
                changed = editor.insert(event.text)
            elif kind == "backspace":
                changed = editor.backspace()
            elif kind == "delete":
                changed = editor.delete()
            elif kind == "left":
                changed = editor.left()
            elif kind == "right":
                changed = editor.right()
            elif kind == "home":
                changed = editor.home()
            elif kind == "end":
                changed = editor.end()
            elif kind == "up":
                changed = editor.history_prev()
            elif kind == "down":
                changed = editor.history_next()
            elif kind == "ctrl_u":
                changed = bool(editor.text)
                editor.clear()
            elif kind == "ctrl_k":
                changed = editor.delete_to_end()
            elif kind == "ctrl_w":
                changed = editor.delete_word_left()
            elif kind == "ctrl_a":
                changed = editor.home()
            elif kind == "ctrl_e":
                changed = editor.end()
            elif kind == "ctrl_l":
                self._stdout_write(b"\x1b[2J\x1b[H")
                self._draw_line()
                continue
            elif kind == "ctrl_d":
                if not editor.text:
                    self.running = False
                    return
                changed = editor.delete()
            elif kind == "tab":
                candidates = editor.complete(completer)
                if candidates:
                    self._erase_line()
                    self._stdout_text("  ".join(candidates) + "\r\n")
                    self._draw_line()
                else:
                    self._draw_line()
                continue
            elif kind == "ctrl_c":
                if local and not editor.text:
                    self._exit_local_mode()
                    return
                editor.clear()
                self._erase_line()
                self._stdout_text("^C\r\n")
                self._draw_line()
                continue
            elif kind == "ctrl_escape":
                if local:
                    self._exit_local_mode()
                    return
                self._enter_local_mode()
                return
            elif kind == "enter":
                line = editor.text
                if local:
                    self._submit_local(line)
                    return
                self._submit_remote(line)
                continue  # keep processing pasted text after a newline
            else:
                continue
            if changed:
                self._draw_line()

    def _handle_input_default(self, data: bytes) -> None:
        events = self.remote_decoder.feed(data)
        self._handle_events(events, self.remote_editor, self.prompt,
                            self._remote_completer, local=False)

    def _handle_input_local(self, data: bytes) -> None:
        events = self.local_decoder.feed(data)
        self._handle_events(events, self.local_editor, self.local_prompt,
                            self._local_completer, local=True)

    def _handle_input_editor(self, data: bytes) -> None:
        pending = bytearray()
        for byte in data:
            if byte == 0x1D:
                if pending:
                    self.client.write(bytes(pending))
                    pending.clear()
                self._enter_local_mode()
                return
            pending.append(byte)
        if pending:
            self.client.write(bytes(pending))

    # ------------------------------------------------------------------
    # mode transitions
    # ------------------------------------------------------------------
    def _enter_local_mode(self) -> None:
        if self.local_mode:
            return
        self.local_mode = True
        self.local_editor.clear()
        self.local_decoder = InputDecoder()
        if self.mode == "editor":
            self._stdout_write(b"\r\n")
        else:
            self._erase_line()
        self._draw_line()

    def _exit_local_mode(self) -> None:
        if not self.local_mode:
            return
        self.local_mode = False
        self._erase_line()
        self._stdout_write(b"\r\n")
        self.local_editor.clear()
        if self.mode == "line":
            self._draw_line()
        elif self.mode == "editor":
            # Ask the firmware line editor to redraw its prompt/line.
            self.client.write(b"\x0c")

    def _submit_remote(self, line: str) -> None:
        self._erase_line()
        self._stdout_write(b"\r\n")
        if line:
            self.logger.tx_line(line)
            self.client.write_line(line)
            self.remote_editor.add_history(line)
        self.remote_editor.clear()
        if self.mode == "line":
            self._draw_line()

    def _submit_local(self, line: str) -> None:
        text = line.strip()
        self.local_editor.add_history(line)
        self._erase_line()
        self._stdout_write(b"\r\n")
        if not text:
            self._exit_local_mode()
            return
        self.logger.local_line(text)
        self._execute_local(text)
        if self.running:
            self._exit_local_mode()

    # ------------------------------------------------------------------
    # local commands
    # ------------------------------------------------------------------
    def _progress_callback(self, label: str):
        def callback(sent: int, total: int) -> None:
            now = time.monotonic()
            if total > 0:
                pct = int(sent * 100 / total)
            else:
                pct = 100
            if sent == total or now - self._progress_last >= 0.1:
                self._progress_last = now
                self._stdout_text(f"\r{label} {pct}% ({sent}/{total})")
        return callback

    def _execute_local(self, text: str) -> None:
        try:
            parts = _split_local_command(text)
        except ValueError as exc:
            self._stdout_text(f"error: {exc}\r\n")
            return
        if not parts:
            return
        cmd, args = parts[0], parts[1:]
        if cmd in ("quit", "exit"):
            self._stdout_text("bye\r\n")
            self.running = False
            return
        if cmd == "help":
            self._stdout_text(
                "local commands: " + " ".join(LOCAL_COMMANDS) + "\r\n"
                "Ctrl-] enters local mode; Ctrl-] again/Ctrl-C on an empty "
                "line returns.\r\n")
            return
        if cmd == "mode":
            caps = self.client.caps
            if caps:
                self._stdout_text(
                    f"mode={self.mode} caps.input={caps.input} "
                    f"line_max={caps.line_max} param_max={caps.param_max} "
                    f"version={caps.version or '?'}\r\n")
            else:
                self._stdout_text(f"mode={self.mode} caps=unavailable\r\n")
            return
        if cmd == "log":
            if self.logger.is_enabled:
                self._stdout_text(
                    f"log={self.logger.log_path} raw={self.logger.raw_path}\r\n")
            else:
                self._stdout_text("logging disabled\r\n")
            return
        if cmd == "mon":
            if not args:
                if not self.monitor.patterns:
                    self._stdout_text("no monitor rules\r\n")
                else:
                    for pat in self.monitor.patterns:
                        self._stdout_text(
                            f"{pat}  matches={self.monitor.counts.get(pat, 0)}\r\n")
                return
            if args[0] == "add" and len(args) >= 2:
                try:
                    self.monitor.add(" ".join(args[1:]))
                except re.error as exc:
                    self._stdout_text(f"bad regex: {exc}\r\n")
                else:
                    self._stdout_text("monitor added\r\n")
                return
            if args[0] == "clear":
                self.monitor.clear()
                self._stdout_text("monitor cleared\r\n")
                return
            self._stdout_text("usage: mon [add <regex>|clear]\r\n")
            return
        if cmd == "put":
            if len(args) != 2:
                self._stdout_text("usage: put <local> <remote>\r\n")
                return
            try:
                size = self.client.put_file(
                    args[0], args[1],
                    progress=self._progress_callback("put"))
                self._stdout_write(b"\r\n")
                self._stdout_text(f"put {size} bytes -> {args[1]}\r\n")
            except Exception as exc:
                self._stdout_write(b"\r\n")
                self._stdout_text(f"put failed: {exc}\r\n")
            return
        if cmd == "get":
            if len(args) != 2:
                self._stdout_text("usage: get <remote> <local>\r\n")
                return
            try:
                size = self.client.get_file(
                    args[0], args[1],
                    progress=self._progress_callback("get"))
                self._stdout_write(b"\r\n")
                self._stdout_text(f"get {size} bytes <- {args[0]}\r\n")
            except Exception as exc:
                self._stdout_write(b"\r\n")
                self._stdout_text(f"get failed: {exc}\r\n")
            return
        if cmd == "call":
            if not args:
                self._stdout_text("usage: call <symbol|addr> [args...]\r\n")
                return
            try:
                value = self.client.call(args[0], *args[1:])
                self._stdout_text(f"ret=0x{value:x}\r\n")
            except Exception as exc:
                self._stdout_text(f"call failed: {exc}\r\n")
            return
        self._stdout_text(f"unknown local command: {cmd}\r\n")

    # ------------------------------------------------------------------
    # rx / monitor
    # ------------------------------------------------------------------
    def _feed_monitor(self, data: bytes) -> None:
        if not self.monitor.patterns:
            return
        text = self._mon_decoder.decode(data)
        if not text:
            return
        self._mon_partial += text
        while "\n" in self._mon_partial:
            line, self._mon_partial = self._mon_partial.split("\n", 1)
            self._process_monitor_line(line)

    def _process_monitor_line(self, line: str) -> None:
        matches = self.monitor.feed_line(line)
        for match in matches:
            self.logger.event(f"MONITOR {match.pattern}: {match.line}")
            self._write_alert(f"[monitor {match.pattern}] {match.line}")

    def _handle_rx(self, data: bytes) -> None:
        self.logger.rx(data)
        self._write_rx_display(data)
        self._feed_monitor(data)

    # ------------------------------------------------------------------
    # main loop
    # ------------------------------------------------------------------
    def run(self) -> None:
        try:
            if self.client.probe_transcript:
                transcript = self.client.probe_transcript
                self.logger.rx(transcript)
                self._write_rx_display(transcript)
            if self.mode == "line":
                self._draw_line()
            elif self.mode == "none":
                self._stdout_text(
                    "Device has no interactive input mode. "
                    "Enable XCMD_ENABLE_LINE_INPUT in min firmware or use "
                    "--mode explicitly. Script commands may still work.\r\n")
                return

            with ConsoleInput() as console:
                while self.running:
                    data = self.client.read_some(0.02)
                    if data:
                        self._handle_rx(data)
                    keys = console.read(0.0)
                    if keys:
                        if self.local_mode:
                            self._handle_input_local(keys)
                        elif self.mode == "line":
                            self._handle_input_default(keys)
                        else:
                            self._handle_input_editor(keys)
        except (EOFError, KeyboardInterrupt):
            pass
        finally:
            self.client.close()
            self.logger.close()


def _split_local_command(text: str) -> List[str]:
    """Small POSIX-ish splitter for local commands (supports quotes)."""
    parts: List[str] = []
    current: List[str] = []
    quote: Optional[str] = None
    i = 0
    while i < len(text):
        ch = text[i]
        if quote:
            if ch == quote:
                quote = None
            elif ch == "\\" and quote == '"' and i + 1 < len(text):
                i += 1
                current.append(text[i])
            else:
                current.append(ch)
        else:
            if ch.isspace():
                if current:
                    parts.append("".join(current))
                    current = []
            elif ch in ("'", '"'):
                quote = ch
            elif ch == "\\" and i + 1 < len(text):
                i += 1
                current.append(text[i])
            else:
                current.append(ch)
        i += 1
    if quote:
        raise ValueError("unterminated quote")
    if current:
        parts.append("".join(current))
    return parts
