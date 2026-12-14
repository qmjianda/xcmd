"""Pure-ish local line editing helpers (no terminal I/O)."""

from __future__ import annotations

from dataclasses import dataclass
import codecs
import re
import unicodedata
from typing import Callable, List, Optional, Tuple

_ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[ -/]*[@-~]")
_COMPLETE_CB = Callable[[str, int], List[str]]


def char_width(ch: str) -> int:
    if not ch:
        return 0
    if unicodedata.combining(ch):
        return 0
    if unicodedata.east_asian_width(ch) in ("W", "F"):
        return 2
    return 1


def display_width(text: str) -> int:
    text = _ANSI_RE.sub("", text)
    return sum(char_width(ch) for ch in text)


@dataclass
class KeyEvent:
    kind: str
    text: str = ""


class InputDecoder:
    """Incrementally decode terminal bytes into semantic key events."""

    _SEQ = {
        "A": "up",
        "B": "down",
        "C": "right",
        "D": "left",
        "H": "home",
        "F": "end",
        "1~": "home",
        "4~": "end",
        "7~": "home",
        "8~": "end",
        "3~": "delete",
        "2~": "insert",
        "5~": "page_up",
        "6~": "page_down",
    }

    def __init__(self) -> None:
        self._utf8 = codecs.getincrementaldecoder("utf-8")("replace")
        self._esc = bytearray()

    def feed(self, data: bytes) -> List[KeyEvent]:
        events: List[KeyEvent] = []
        for byte in data:
            if self._esc:
                self._esc.append(byte)
                if len(self._esc) == 2 and byte not in (0x5B, 0x4F):
                    # ESC followed by something else: emit as escape/char.
                    self._esc.clear()
                    continue
                if len(self._esc) >= 3 and 0x40 <= byte <= 0x7E:
                    body = bytes(self._esc[2:]).decode("ascii", "ignore")
                    # Handle bracket forms like '1;5C' by using final byte.
                    mapped = self._SEQ.get(body)
                    if mapped is None and body:
                        mapped = self._SEQ.get(body[-1:])
                    if mapped:
                        events.append(KeyEvent(mapped))
                    self._esc.clear()
                elif len(self._esc) > 16:
                    self._esc.clear()
                continue

            if byte == 0x1B:
                self._esc.append(byte)
                continue

            if byte >= 0x80:
                decoded = self._utf8.decode(bytes([byte]))
                for ch in decoded:
                    events.append(KeyEvent("char", ch))
                continue

            if byte in (0x0D, 0x0A):
                events.append(KeyEvent("enter"))
            elif byte in (0x7F, 0x08):
                events.append(KeyEvent("backspace"))
            elif byte == 0x09:
                events.append(KeyEvent("tab"))
            elif byte == 0x03:
                events.append(KeyEvent("ctrl_c"))
            elif byte == 0x04:
                events.append(KeyEvent("ctrl_d"))
            elif byte == 0x0C:
                events.append(KeyEvent("ctrl_l"))
            elif byte == 0x15:
                events.append(KeyEvent("ctrl_u"))
            elif byte == 0x0B:
                events.append(KeyEvent("ctrl_k"))
            elif byte == 0x17:
                events.append(KeyEvent("ctrl_w"))
            elif byte == 0x01:
                events.append(KeyEvent("home"))
            elif byte == 0x05:
                events.append(KeyEvent("end"))
            elif byte == 0x1D:
                events.append(KeyEvent("ctrl_escape"))
            elif 0x20 <= byte < 0x7F:
                events.append(KeyEvent("char", chr(byte)))
            # Other control bytes are ignored.
        return events


class LineBuffer:
    def __init__(self, max_bytes: int = 256) -> None:
        self.max_bytes = max_bytes
        self.text = ""
        self.cursor = 0  # character index
        self.history: List[str] = []
        self._hist_pos: Optional[int] = None
        self._hist_saved = ""

    def _byte_len(self, text: str) -> int:
        return len(text.encode("utf-8", "replace"))

    def clear(self) -> None:
        self.text = ""
        self.cursor = 0
        self._hist_pos = None
        self._hist_saved = ""

    def set_text(self, text: str) -> None:
        self.text = text
        while self._byte_len(self.text) > self.max_bytes and self.text:
            self.text = self.text[:-1]
        self.cursor = len(self.text)

    def insert(self, text: str) -> bool:
        text = "".join(ch for ch in text if ch.isprintable())
        if not text:
            return False
        new = self.text[: self.cursor] + text + self.text[self.cursor:]
        if self._byte_len(new) > self.max_bytes:
            return False
        self.text = new
        self.cursor += len(text)
        self._hist_pos = None
        return True

    def backspace(self) -> bool:
        if self.cursor == 0:
            return False
        self.text = self.text[: self.cursor - 1] + self.text[self.cursor:]
        self.cursor -= 1
        self._hist_pos = None
        return True

    def delete(self) -> bool:
        if self.cursor >= len(self.text):
            return False
        self.text = self.text[: self.cursor] + self.text[self.cursor + 1:]
        self._hist_pos = None
        return True

    def left(self) -> bool:
        if self.cursor == 0:
            return False
        self.cursor -= 1
        return True

    def right(self) -> bool:
        if self.cursor >= len(self.text):
            return False
        self.cursor += 1
        return True

    def home(self) -> bool:
        changed = self.cursor != 0
        self.cursor = 0
        return changed

    def end(self) -> bool:
        changed = self.cursor != len(self.text)
        self.cursor = len(self.text)
        return changed

    def delete_to_end(self) -> bool:
        if self.cursor >= len(self.text):
            return False
        self.text = self.text[: self.cursor]
        self._hist_pos = None
        return True

    def delete_word_left(self) -> bool:
        if self.cursor == 0:
            return False
        start = self.cursor
        while start > 0 and self.text[start - 1].isspace():
            start -= 1
        while start > 0 and not self.text[start - 1].isspace():
            start -= 1
        self.text = self.text[:start] + self.text[self.cursor:]
        self.cursor = start
        self._hist_pos = None
        return True

    def add_history(self, line: Optional[str] = None) -> None:
        line = self.text if line is None else line
        if not line:
            return
        if self.history and self.history[-1] == line:
            self._hist_pos = None
            return
        self.history.append(line)
        if len(self.history) > 200:
            self.history.pop(0)
        self._hist_pos = None
        self._hist_saved = ""

    def history_prev(self) -> bool:
        if not self.history:
            return False
        if self._hist_pos is None:
            self._hist_saved = self.text
            self._hist_pos = len(self.history) - 1
        elif self._hist_pos > 0:
            self._hist_pos -= 1
        else:
            return False
        self.text = self.history[self._hist_pos]
        self.cursor = len(self.text)
        return True

    def history_next(self) -> bool:
        if self._hist_pos is None:
            return False
        if self._hist_pos < len(self.history) - 1:
            self._hist_pos += 1
            self.text = self.history[self._hist_pos]
        else:
            self._hist_pos = None
            self.text = self._hist_saved
        self.cursor = len(self.text)
        return True

    def _token_bounds(self) -> Tuple[int, int, int]:
        start = self.cursor
        while start > 0 and not self.text[start - 1].isspace():
            start -= 1
        end = self.cursor
        while end < len(self.text) and not self.text[end].isspace():
            end += 1
        return start, end, self.cursor

    def complete(self, completer: Optional[_COMPLETE_CB]) -> List[str]:
        """Complete the word at the cursor. Returns candidates to display.

        An empty list means either no completion or the line was updated with
        a unique/common-prefix completion.
        """
        if completer is None:
            return []
        candidates = completer(self.text, self.cursor)
        if not candidates:
            return []
        start, end, _ = self._token_bounds()
        word = self.text[start:self.cursor]
        if len(candidates) == 1:
            candidate = candidates[0]
            suffix = ""
            if candidate and not candidate.endswith("/") and end == len(self.text):
                suffix = " "
            new = self.text[:start] + candidate + suffix + self.text[end:]
            if self._byte_len(new) > self.max_bytes:
                return []
            self.text = new
            # cursor after candidate (and optional space)
            self.cursor = start + len(candidate) + len(suffix)
            self._hist_pos = None
            return []

        common = candidates[0]
        for cand in candidates[1:]:
            limit = min(len(common), len(cand))
            i = 0
            while i < limit and common[i] == cand[i]:
                i += 1
            common = common[:i]
        if len(common) > len(word):
            new = self.text[:start] + common + self.text[self.cursor:]
            if self._byte_len(new) <= self.max_bytes:
                self.text = new
                self.cursor = start + len(common)
                self._hist_pos = None
                return []
        return candidates
