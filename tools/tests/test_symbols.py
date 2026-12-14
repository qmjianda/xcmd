import json
import shutil
import subprocess

import pytest

from xcmd_tool.symbols import Symbol, SymbolTable


def test_symbol_table_json_round_trip(tmp_path):
    table = SymbolTable()
    table.add(Symbol("foo", 0x08001235, size=16))
    table.add(Symbol("bar", 0x2000))
    out = tmp_path / "fw.json"
    table.save_json(out)
    data = json.loads(out.read_text())
    assert data["symbols"]["foo"]["addr"] == "0x8001235"

    loaded = SymbolTable.from_json(out)
    assert len(loaded) == 2
    assert loaded.resolve("foo") == 0x08001235
    assert loaded.resolve("0x1000") == 0x1000
    assert loaded.resolve("4096") == 4096
    with pytest.raises(KeyError):
        loaded.resolve("missing")


@pytest.mark.skipif(shutil.which("gcc") is None, reason="gcc required")
def test_symbol_table_from_elf(tmp_path):
    src = tmp_path / "fw.c"
    src.write_text(
        "int add2(int a, int b) { return a + b; }\n"
        "int main(void) { return add2(1, 2); }\n")
    elf = tmp_path / "fw"
    subprocess.check_call([
        "gcc", "-O0", "-no-pie", str(src), "-o", str(elf)])
    table = SymbolTable.from_elf(elf)
    assert "add2" in table
    symbol = table.get("add2")
    assert symbol is not None
    assert symbol.address != 0
    assert table.resolve("add2") == symbol.address
