"""Transcript logging and log viewing."""

from __future__ import annotations

import codecs
from datetime import datetime
from pathlib import Path
import re
from typing import List, Optional

from .caps import strip_ansi

_ANSI_CSI_RE = re.compile(r"\x1b\[[0-9;?]*[ -/]*[@-~]")


def _safe_name(text: str) -> str:
    return re.sub(r"[^A-Za-z0-9_.-]+", "_", text).strip("_") or "session"


class TranscriptLogger:
    """Writes a timestamped text transcript plus an optional raw RX capture."""

    def __init__(self, log_dir: Optional[Path | str], name: str = "session",
                 enabled: bool = True, raw: bool = True) -> None:
        self.enabled = bool(enabled and log_dir is not None)
        self.log_path: Optional[Path] = None
        self.raw_path: Optional[Path] = None
        self._text = None
        self._raw = None
        self._decoder = codecs.getincrementaldecoder("utf-8")("replace")
        self._partial = ""
        if not self.enabled:
            return

        directory = Path(log_dir)
        directory.mkdir(parents=True, exist_ok=True)
        stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
        base = f"session-{stamp}-{_safe_name(name)}"
        self.log_path = directory / f"{base}.log"
        self._text = open(self.log_path, "w", encoding="utf-8", newline="\n")
        if raw:
            self.raw_path = directory / f"{base}.raw"
            self._raw = open(self.raw_path, "wb")

    @property
    def is_enabled(self) -> bool:
        return self.enabled

    def _write_text(self, direction: str, text: str) -> None:
        if not self.enabled or self._text is None:
            return
        stamp = datetime.now().strftime("%Y-%m-%d %H:%M:%S.%f")[:-3]
        self._text.write(f"[{stamp}] {direction} {text}\n")
        self._text.flush()

    def event(self, text: str) -> None:
        self._write_text("EVENT", text)

    def local_line(self, text: str) -> None:
        self._write_text("LOCAL", text)

    def tx_line(self, text: str) -> None:
        self._write_text("TX", text)

    def rx(self, data: bytes) -> None:
        if not self.enabled:
            return
        if self._raw is not None:
            self._raw.write(data)
            self._raw.flush()
        text = self._decoder.decode(data)
        if not text:
            return
        self._partial += text
        while True:
            idx = -1
            for sep in ("\n", "\r"):
                pos = self._partial.find(sep)
                if pos >= 0 and (idx < 0 or pos < idx):
                    idx = pos
            if idx < 0:
                break
            line = self._partial[:idx]
            sep = self._partial[idx]
            # Treat CRLF as one line ending.
            rest = self._partial[idx + 1:]
            if sep == "\r" and rest.startswith("\n"):
                rest = rest[1:]
            self._partial = rest
            if sep == "\r" and not rest and not line:
                continue
            self._write_text("RX", strip_ansi(line))
        if len(self._partial) > 4096:
            self._write_text("RX", strip_ansi(self._partial))
            self._partial = ""

    def close(self) -> None:
        if not self.enabled:
            return
        if self._partial:
            self._write_text("RX", strip_ansi(self._partial))
            self._partial = ""
        if self._text is not None:
            self._text.close()
            self._text = None
        if self._raw is not None:
            self._raw.close()
            self._raw = None

    def __enter__(self) -> "TranscriptLogger":
        return self

    def __exit__(self, *exc) -> None:
        self.close()


def view_log(path: Path | str, grep: Optional[str] = None,
             tail: Optional[int] = None, strip: bool = False) -> List[str]:
    """Read a session log (or raw capture), with optional filter/tail."""
    raw = Path(path).read_bytes()
    text = raw.decode("utf-8", "replace")
    if strip:
        text = _ANSI_CSI_RE.sub("", text)
    lines = text.splitlines()
    if grep:
        pattern = re.compile(grep)
        lines = [line for line in lines if pattern.search(line)]
    if tail is not None and tail >= 0:
        lines = lines[-tail:] if tail else []
    return lines
