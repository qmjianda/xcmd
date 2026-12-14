"""Script-friendly xcmd serial client."""

from __future__ import annotations

import re
import time
from typing import Callable, Optional, Pattern, Tuple, Union

from .caps import DeviceCaps, parse_caps, resolve_mode, strip_ansi
from .symbols import SymbolTable
from .transport import SerialTransport
from .xmodem import XmodemError, xmodem_receive, xmodem_send

__all__ = ["XcmdClient", "XcmdTimeout", "XmodemError"]


class XcmdTimeout(TimeoutError):
    def __init__(self, message: str, partial: str = "") -> None:
        super().__init__(message)
        self.partial = partial


def _as_pattern(pattern: Union[str, Pattern[str], bytes]) -> Pattern[bytes]:
    if isinstance(pattern, bytes):
        return re.compile(pattern)
    if isinstance(pattern, str):
        return re.compile(pattern.encode("utf-8"))
    raw = pattern.pattern
    if isinstance(raw, str):
        raw = raw.encode("utf-8")
    return re.compile(raw, pattern.flags)


def shell_quote(arg: str) -> str:
    """Quote one argument for xcmd_parse_argv (double-quote + escapes)."""
    if arg and not re.search(r'[\s"\'\\]', arg):
        return arg
    return '"' + arg.replace("\\", "\\\\").replace('"', '\\"') + '"'


class XcmdClient:
    def __init__(self, port: Optional[str] = None, baud: int = 115200,
                 transport=None, mode: str = "auto",
                 symbols: Optional[SymbolTable] = None,
                 timeout: float = 1.0,
                 xfer_timeout: float = 3.0) -> None:
        self.transport = transport or SerialTransport(port, baud)
        self.requested_mode = mode
        self.mode = mode
        self.caps: Optional[DeviceCaps] = None
        self.symbols = symbols or SymbolTable()
        self.timeout = timeout
        self.xfer_timeout = xfer_timeout
        self._buf = bytearray()
        self.probe_transcript = b""

    # ------------------------------------------------------------------
    # lifecycle / raw io
    # ------------------------------------------------------------------
    def close(self) -> None:
        self.transport.close()

    def __enter__(self) -> "XcmdClient":
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    def write(self, data: bytes) -> None:
        self.transport.write(data)

    def write_line(self, line: str, eol: str = "\n") -> None:
        # xcmd's line editor and line-input mode both map LF to Enter. Using a
        # single LF avoids a second empty Enter in line-input firmware and
        # keeps raw commands (rx/tx) free of a trailing CRLF byte.
        self.write(line.encode("utf-8") + eol.encode("ascii"))

    def _pop_byte(self) -> int:
        value = self._buf[0]
        del self._buf[0]
        return value

    def _read_byte(self, timeout: float) -> Optional[int]:
        if self._buf:
            return self._pop_byte()
        deadline = time.monotonic() + max(0.0, timeout)
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                data = self.transport.read_some(0.0)
                if not data:
                    return None
            else:
                data = self.transport.read_some(min(remaining, 0.05))
                if not data:
                    continue
            self._buf.extend(data)
            if self._buf:
                return self._pop_byte()
            if time.monotonic() >= deadline:
                return None

    def read_some(self, timeout: float = 0.0) -> bytes:
        """Return pending bytes (buffer first, then transport)."""
        if self._buf:
            data = bytes(self._buf)
            self._buf.clear()
            return data
        return self.transport.read_some(timeout)

    def drain_input(self, quiet: float = 0.05, max_time: float = 0.5) -> bytes:
        """Discard pending input (used before raw binary transfers)."""
        self._buf.clear()
        discarded = bytearray()
        deadline = time.monotonic() + max_time
        while time.monotonic() < deadline:
            data = self.transport.read_some(min(quiet, max(0.0, deadline -
                                                          time.monotonic())))
            if not data:
                break
            discarded.extend(data)
        self._buf.clear()
        return bytes(discarded)

    def _read_until(self, pattern: Union[str, Pattern[str], bytes],
                    timeout: Optional[float] = None) -> Tuple[re.Match, str]:
        regex = _as_pattern(pattern)
        deadline = time.monotonic() + (self.timeout if timeout is None
                                       else timeout)
        while True:
            match = regex.search(bytes(self._buf))
            if match:
                consumed = match.end()
                raw = bytes(self._buf[:consumed])
                del self._buf[:consumed]
                return match, raw.decode("utf-8", "replace")
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                partial = bytes(self._buf).decode("utf-8", "replace")
                raise XcmdTimeout("timeout waiting for response", partial)
            data = self.transport.read_some(min(remaining, 0.05))
            if data:
                self._buf.extend(data)

    def expect(self, pattern: Union[str, Pattern[str], bytes],
               timeout: Optional[float] = None) -> Tuple[re.Match, str]:
        return self._read_until(pattern, timeout)

    # ------------------------------------------------------------------
    # capability probe / mode
    # ------------------------------------------------------------------
    def probe(self, timeout: float = 1.5) -> Optional[DeviceCaps]:
        self.drain_input(quiet=0.03, max_time=0.2)
        self.write_line("version")
        deadline = time.monotonic() + timeout
        collected = bytearray()
        last_data = time.monotonic()
        while time.monotonic() < deadline:
            remaining = max(0.0, deadline - time.monotonic())
            data = self.transport.read_some(min(remaining, 0.02))
            now = time.monotonic()
            if data:
                collected.extend(data)
                last_data = now
                continue
            clean = strip_ansi(collected.decode("utf-8", "replace"))
            if re.search(r"caps:[^\r\n]*\r?\n", clean):
                if now - last_data >= 0.04:
                    break
            elif re.search(r"(?:^|\n)xcmd [^\r\n]*\r?\n", clean):
                # Old firmware without caps line: wait briefly for stragglers.
                if now - last_data >= 0.12:
                    break
        self.probe_transcript = bytes(collected)
        self._buf.clear()
        text = collected.decode("utf-8", "replace")
        self.caps = parse_caps(text)
        self.mode = resolve_mode(self.requested_mode, self.caps, text)
        return self.caps

    def _skip_echo_if_editor(self, timeout: Optional[float] = None) -> None:
        if self.mode != "editor":
            return
        deadline = time.monotonic() + (self.timeout if timeout is None
                                       else timeout)
        while time.monotonic() < deadline:
            remaining = max(0.0, deadline - time.monotonic())
            byte = self._read_byte(min(remaining, 0.1))
            if byte is None:
                continue
            if byte == 0x0A:
                return

    # ------------------------------------------------------------------
    # high-level commands
    # ------------------------------------------------------------------
    def call(self, target: Union[str, int], *args: Union[str, int],
             timeout: Optional[float] = None) -> int:
        try:
            address = self.symbols.resolve(target)
        except KeyError as exc:
            raise ValueError(str(exc)) from exc
        if len(args) > 4:
            raise ValueError("exec supports at most four arguments")
        values = []
        for arg in args:
            if isinstance(arg, int):
                value = arg
            else:
                try:
                    value = int(str(arg), 0)
                except ValueError as exc:
                    raise ValueError(f"invalid argument: {arg}") from exc
            if value < 0 or value > 0xFFFFFFFFFFFFFFFF:
                raise ValueError(f"argument out of range: {arg}")
            values.append(value)
        cmd = f"exec 0x{address:x}"
        if values:
            cmd += " " + " ".join(f"0x{value & 0xFFFFFFFFFFFFFFFF:x}"
                                  for value in values)
        self.write_line(cmd)
        # Wait for the complete line: a chunk split inside the hex digits must
        # not truncate the return value (e.g. ...3 + 20\r\n).
        match, _text = self._read_until(rb"ret=0x([0-9a-fA-F]+)\r?\n",
                                        timeout=timeout or self.timeout)
        return int(match.group(1), 16)

    def stat_size(self, remote_path: str,
                  timeout: Optional[float] = None) -> int:
        cmd = f"stat {shell_quote(remote_path)}"
        self.write_line(cmd)
        match, _text = self._read_until(rb"size:\s*(\d+)\r?\n",
                                        timeout=timeout or self.timeout)
        return int(match.group(1))

    def put_file(self, local_path: str, remote_path: str,
                 progress: Optional[Callable[[int, int], None]] = None
                 ) -> int:
        with open(local_path, "rb") as stream:
            data = stream.read()
        return self.put_bytes(data, remote_path, progress=progress)

    def put_bytes(self, data: bytes, remote_path: str,
                  progress: Optional[Callable[[int, int], None]] = None
                  ) -> int:
        self.drain_input(quiet=0.04, max_time=0.3)
        cmd = f"rx {shell_quote(remote_path)} {len(data)}"
        self.write_line(cmd)
        self._skip_echo_if_editor()
        xmodem_send(self.write, self._read_byte, data,
                    timeout=self.xfer_timeout, progress=progress)
        return len(data)

    def get_bytes(self, remote_path: str,
                  progress: Optional[Callable[[int, int], None]] = None
                  ) -> bytes:
        size = self.stat_size(remote_path)
        self.drain_input(quiet=0.04, max_time=0.3)
        cmd = f"tx {shell_quote(remote_path)}"
        self.write_line(cmd)
        self._skip_echo_if_editor()
        return xmodem_receive(self._read_byte, self.write, size=size,
                              timeout=self.xfer_timeout, progress=progress)

    def get_file(self, remote_path: str, local_path: str,
                 progress: Optional[Callable[[int, int], None]] = None
                 ) -> int:
        data = self.get_bytes(remote_path, progress=progress)
        with open(local_path, "wb") as stream:
            stream.write(data)
        return len(data)
