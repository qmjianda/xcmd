"""Firmware symbol table loading (ELF or JSON)."""

from __future__ import annotations

from dataclasses import dataclass
import json
from pathlib import Path
import re
import subprocess
from typing import Dict, Iterable, Optional, Union


@dataclass
class Symbol:
    name: str
    address: int
    size: int = 0
    type: str = "func"
    bind: str = "global"


class SymbolTable:
    def __init__(self) -> None:
        self._symbols: Dict[str, Symbol] = {}

    def __len__(self) -> int:
        return len(self._symbols)

    def __contains__(self, name: str) -> bool:
        return name in self._symbols

    def add(self, symbol: Symbol) -> None:
        existing = self._symbols.get(symbol.name)
        if existing is None:
            self._symbols[symbol.name] = symbol
            return
        # Prefer global/weak over local when duplicate names exist.
        if existing.bind == "local" and symbol.bind != "local":
            self._symbols[symbol.name] = symbol

    def get(self, name: str) -> Optional[Symbol]:
        return self._symbols.get(name)

    def names(self) -> list[str]:
        return sorted(self._symbols)

    def __iter__(self) -> Iterable[Symbol]:
        for name in self.names():
            yield self._symbols[name]

    def resolve(self, target: Union[str, int]) -> int:
        if isinstance(target, int):
            return target
        text = str(target).strip()
        if re.fullmatch(r"0[xX][0-9a-fA-F]+|[0-9]+", text):
            return int(text, 0)
        symbol = self._symbols.get(text)
        if symbol is None:
            raise KeyError(f"symbol not found: {text}")
        return symbol.address

    @classmethod
    def from_json(cls, path: Path | str) -> "SymbolTable":
        data = json.loads(Path(path).read_text(encoding="utf-8"))
        table = cls()
        symbols = data.get("symbols", data) if isinstance(data, dict) else {}
        if not isinstance(symbols, dict):
            raise ValueError("invalid symbol JSON")
        for name, entry in symbols.items():
            if isinstance(entry, dict):
                addr = entry.get("addr", entry.get("address"))
                if isinstance(addr, str):
                    addr = int(addr, 0)
                if addr is None:
                    continue
                table.add(Symbol(name=str(name), address=int(addr),
                                 size=int(entry.get("size", 0)),
                                 type=str(entry.get("type", "func")),
                                 bind=str(entry.get("bind", "global"))))
            elif isinstance(entry, (int, str)):
                addr = int(entry, 0) if isinstance(entry, str) else int(entry)
                table.add(Symbol(name=str(name), address=addr))
        return table

    def save_json(self, path: Path | str) -> None:
        symbols = {}
        for symbol in self:
            symbols[symbol.name] = {
                "addr": f"0x{symbol.address:x}",
                "size": symbol.size,
                "type": symbol.type,
            }
        data = {"version": 1, "symbols": symbols}
        Path(path).write_text(json.dumps(data, indent=2, sort_keys=True) + "\n",
                              encoding="utf-8")

    @classmethod
    def from_elf(cls, path: Path | str) -> "SymbolTable":
        path = Path(path)
        try:
            return cls._from_elf_pyelftools(path)
        except ImportError:
            return cls._from_elf_nm(path)

    @classmethod
    def _from_elf_pyelftools(cls, path: Path) -> "SymbolTable":
        from elftools.elf.elffile import ELFFile  # type: ignore

        table = cls()
        with open(path, "rb") as stream:
            elf = ELFFile(stream)
            symtab = elf.get_section_by_name(".symtab")
            if symtab is None:
                raise ValueError(f"no .symtab in {path}; build with symbols")
            for sym in symtab.iter_symbols():
                info = sym["st_info"]
                if info["type"] != "STT_FUNC":
                    continue
                address = int(sym["st_value"])
                if address == 0 or not sym.name:
                    continue
                bind = info["bind"]
                table.add(Symbol(name=sym.name, address=address,
                                 size=int(sym["st_size"]),
                                 type="func",
                                 bind="local" if bind == "STB_LOCAL" else bind,
                                 ))
        return table

    @classmethod
    def _from_elf_nm(cls, path: Path) -> "SymbolTable":
        for nm in ("nm", "arm-none-eabi-nm"):
            try:
                out = subprocess.check_output([nm, "--defined-only", str(path)],
                                              text=True, stderr=subprocess.DEVNULL)
                break
            except (FileNotFoundError, subprocess.CalledProcessError):
                out = None
        if out is None:
            raise ValueError(
                "cannot read ELF symbols: install pyelftools or nm")
        table = cls()
        for line in out.splitlines():
            parts = line.split(maxsplit=2)
            if len(parts) != 3:
                continue
            addr_text, kind, name = parts
            if kind not in ("t", "T", "w", "W"):
                continue
            try:
                address = int(addr_text, 16)
            except ValueError:
                continue
            if address == 0:
                continue
            table.add(Symbol(name=name, address=address, type="func",
                             bind="local" if kind.islower() else "global"))
        return table

    @classmethod
    def load(cls, path: Path | str) -> "SymbolTable":
        path = Path(path)
        if path.suffix.lower() == ".json":
            return cls.from_json(path)
        return cls.from_elf(path)
