import os
import subprocess
from pathlib import Path

import pytest

from xcmd_tool.client import XcmdClient
from xcmd_tool.symbols import SymbolTable
from xcmd_tool.transport import FdTransport


def _fixture_path() -> Path:
    env = os.environ.get("XCMD_TOOL_FIXTURE")
    if env:
        return Path(env)
    return Path(__file__).resolve().parents[2] / "build" / "tool_fixture"


@pytest.fixture()
def client():
    fixture = _fixture_path()
    if not fixture.exists():
        pytest.skip("run `make tools-test` to build the integration fixture")
    proc = subprocess.Popen(
        [str(fixture)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE)
    transport = FdTransport(proc.stdout.fileno(), proc.stdin.fileno())
    symbols = SymbolTable.from_elf(fixture)
    cli = XcmdClient(transport=transport, symbols=symbols)
    try:
        yield cli
    finally:
        cli.close()
        proc.terminate()
        try:
            proc.wait(timeout=2)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=2)


def test_line_mode_caps_call_put_get(client):
    caps = client.probe(timeout=1.0)
    assert caps is not None
    assert caps.input == "line"
    assert caps.interactive is False
    assert caps.line_max == 64
    assert client.mode == "line"

    assert client.call("fixture_sum4", 1, 2, 3, 4) == 10

    data = bytes((i * 13 + 7) & 0xFF for i in range(300))
    assert client.put_bytes(data, "/data.bin") == len(data)
    assert client.get_bytes("/data.bin") == data

    assert client.put_bytes(b"", "/empty.bin") == 0
    assert client.get_bytes("/empty.bin") == b""


def test_editor_mode_probe_and_transfer_if_built():
    xcmder = Path(__file__).resolve().parents[2] / "example" / "linux" / "xcmder"
    if not xcmder.exists():
        pytest.skip("run `make example-linux` to test the interactive example")
    proc = subprocess.Popen(
        [str(xcmder)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE)
    transport = FdTransport(proc.stdout.fileno(), proc.stdin.fileno())
    client = XcmdClient(transport=transport)
    try:
        caps = client.probe(timeout=1.5)
        assert caps is not None and caps.input == "editor"
        assert client.mode == "editor"
        data = b"editor-mode\x00data" * 20
        assert client.put_bytes(data, "/tool_editor.bin") == len(data)
        assert client.get_bytes("/tool_editor.bin") == data
    finally:
        client.close()
        proc.terminate()
        try:
            proc.wait(timeout=2)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=2)
