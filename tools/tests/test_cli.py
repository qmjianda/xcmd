import json
import shutil
import subprocess

import pytest

from xcmd_tool import cli


def test_cli_log_view(tmp_path, capsys):
    log = tmp_path / "x.log"
    log.write_text("one\nmatch here\ntwo\n", encoding="utf-8")
    assert cli.main(["log", "view", str(log), "--grep", "match"]) == 0
    assert capsys.readouterr().out == "match here\n"
    assert cli.main(["log", "view", str(log), "--tail", "2"]) == 0
    assert capsys.readouterr().out == "match here\ntwo\n"

    log2 = tmp_path / "y.log"
    log2.write_text("other\n", encoding="utf-8")
    assert cli.main(["log", "view", str(log), str(log2), "--grep", "one"]) == 0
    assert capsys.readouterr().out == "one\n"

    assert cli.main(["log", "view", str(tmp_path / "missing.log")]) == 1
    assert "error:" in capsys.readouterr().err


@pytest.mark.skipif(shutil.which("gcc") is None, reason="gcc required")
def test_cli_symbols(tmp_path, capsys):
    src = tmp_path / "a.c"
    src.write_text("int helper(int x) { return x + 1; }\nint main(void) { return helper(1); }\n")
    elf = tmp_path / "a"
    subprocess.check_call(["gcc", "-O0", "-no-pie", str(src), "-o", str(elf)])
    out = tmp_path / "a.json"
    assert cli.main(["symbols", str(elf), "-o", str(out)]) == 0
    assert "helper" in json.loads(out.read_text())["symbols"]
    capsys.readouterr()
