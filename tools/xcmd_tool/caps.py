"""Firmware capability line parsing."""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import Dict, Optional

_ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[ -/]*[@-~]")
_CAPS_RE = re.compile(r"caps:\s*([^\r\n]+)")


def strip_ansi(text: str) -> str:
    return _ANSI_RE.sub("", text)


@dataclass
class DeviceCaps:
    input: str = "unknown"  # editor | line | none | unknown
    interactive: bool = False
    utf8: bool = False
    history: int = 0
    completion: bool = False
    line_max: int = 64
    param_max: int = 8
    version: Optional[str] = None
    raw: Dict[str, str] = field(default_factory=dict)

    @property
    def valid_input(self) -> bool:
        return self.input in ("editor", "line", "none")


def parse_caps(text: str) -> Optional[DeviceCaps]:
    """Parse the ``caps: key=value ...`` line printed by ``version``."""
    clean = strip_ansi(text)
    match = _CAPS_RE.search(clean)
    if not match:
        return None

    raw: Dict[str, str] = {}
    for token in match.group(1).split():
        if "=" in token:
            key, value = token.split("=", 1)
            raw[key] = value

    caps = DeviceCaps(raw=raw)
    if "input" in raw:
        caps.input = raw["input"]
    if "interactive" in raw:
        caps.interactive = raw["interactive"] in ("1", "true", "yes", "on")
    if "utf8" in raw:
        caps.utf8 = raw["utf8"] in ("1", "true", "yes", "on")
    if "history" in raw:
        try:
            caps.history = int(raw["history"], 0)
        except ValueError:
            caps.history = 0
    if "completion" in raw:
        caps.completion = raw["completion"] in ("1", "true", "yes", "on")
    if "line_max" in raw:
        try:
            caps.line_max = int(raw["line_max"], 0)
        except ValueError:
            caps.line_max = 64
    if "param_max" in raw:
        try:
            caps.param_max = int(raw["param_max"], 0)
        except ValueError:
            caps.param_max = 8

    version_match = re.search(r"(?:^|\r?\n)xcmd\s+([^\r\n]+)", clean)
    if version_match:
        caps.version = version_match.group(1).strip()
    return caps


def resolve_mode(override: str, caps: Optional[DeviceCaps],
                 transcript: str = "") -> str:
    """Return editor/line/none based on an explicit override or caps line."""
    if override and override != "auto":
        return override
    if caps is not None and caps.valid_input:
        return caps.input
    if re.search(r"(?:^|\r?\n)xcmd\s+\S+", strip_ansi(transcript)):
        # Older interactive firmware only prints the xcmd version line.
        return "editor"
    return "none"
