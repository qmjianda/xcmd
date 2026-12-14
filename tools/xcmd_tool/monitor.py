"""Host-side line monitor rules."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Dict, Iterable, List, Pattern
import re

from .caps import strip_ansi


@dataclass
class MonitorMatch:
    pattern: str
    line: str
    start: int = 0
    end: int = 0


class Monitor:
    def __init__(self, patterns: Iterable[str] = ()) -> None:
        self._rules: List[Pattern[str]] = []
        self._sources: List[str] = []
        self.counts: Dict[str, int] = {}
        for pattern in patterns:
            self.add(pattern)

    def add(self, pattern: str) -> None:
        compiled = re.compile(pattern)
        self._rules.append(compiled)
        self._sources.append(pattern)
        self.counts.setdefault(pattern, 0)

    def clear(self) -> None:
        self._rules.clear()
        self._sources.clear()
        self.counts.clear()

    @property
    def patterns(self) -> List[str]:
        return list(self._sources)

    def feed_line(self, line: str) -> List[MonitorMatch]:
        clean = strip_ansi(line.rstrip("\r\n"))
        matches: List[MonitorMatch] = []
        for source, rule in zip(self._sources, self._rules):
            found = rule.search(clean)
            if found:
                self.counts[source] = self.counts.get(source, 0) + 1
                matches.append(MonitorMatch(source, clean, found.start(),
                                            found.end()))
        return matches

    def feed_text(self, text: str) -> List[MonitorMatch]:
        matches: List[MonitorMatch] = []
        for line in text.splitlines():
            matches.extend(self.feed_line(line))
        return matches
