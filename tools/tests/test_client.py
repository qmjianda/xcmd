import pytest

from xcmd_tool.client import XcmdClient, XcmdTimeout, shell_quote
from xcmd_tool.symbols import Symbol, SymbolTable


class FakeTransport:
    def __init__(self):
        self.written = bytearray()
        self.rx = bytearray()

    def write(self, data: bytes) -> None:
        self.written.extend(data)

    def read_some(self, timeout: float = 0.0) -> bytes:
        if not self.rx:
            return b""
        data = bytes(self.rx)
        self.rx.clear()
        return data

    def close(self) -> None:
        pass


class RespondingTransport(FakeTransport):
    def __init__(self, response: bytes):
        super().__init__()
        self.response = response

    def write(self, data: bytes) -> None:
        super().write(data)
        if data.startswith(b"version"):
            self.rx.extend(self.response)


def test_probe_caps_and_mode():
    transport = RespondingTransport(
        b"version\r\nxcmd 2.0.0-rc2\r\n"
        b"caps: input=line interactive=0 utf8=0 history=0 completion=0 "
        b"line_max=96 param_max=8\r\n")
    client = XcmdClient(transport=transport)
    caps = client.probe(timeout=0.5)
    assert caps is not None and caps.input == "line"
    assert client.mode == "line"
    assert transport.written == b"version\n"
    assert b"caps:" in client.probe_transcript


def test_explicit_mode_overrides_caps():
    transport = RespondingTransport(
        b"caps: input=line interactive=0 utf8=0 history=0 completion=0 "
        b"line_max=64 param_max=8\r\n")
    client = XcmdClient(transport=transport, mode="editor")
    client.probe(timeout=0.5)
    assert client.mode == "editor"


def test_call_stat_and_quoting():
    transport = FakeTransport()
    table = SymbolTable()
    table.add(Symbol("foo", 0x08001235))
    client = XcmdClient(transport=transport, symbols=table, mode="line")
    client.mode = "line"

    transport.rx.extend(b"ret=0x2a\r\n")
    assert client.call("foo", 1, 0x10) == 0x2A
    assert transport.written == b"exec 0x8001235 0x1 0x10\n"

    transport.written.clear()
    transport.rx.extend(b"name: a b\r\ntype: file\r\nsize: 150\r\nattr:\r\n")
    assert client.stat_size("/dir/a b") == 150
    assert transport.written == b'stat "/dir/a b"\n'

    transport.written.clear()
    transport.rx.extend(b"ret=0x0\r\n")
    assert client.call(0x1000, "2") == 0
    assert transport.written == b"exec 0x1000 0x2\n"

    with pytest.raises(ValueError):
        client.call("missing")
    with pytest.raises(ValueError):
        client.call(0x1000, 1, 2, 3, 4, 5)
    with pytest.raises(ValueError):
        client.call(0x1000, -1)


class ChunkedTransport(FakeTransport):
    def __init__(self, chunks):
        super().__init__()
        self.chunks = list(chunks)
        self.ready_at = 0.0
        self.started = False

    def write(self, data: bytes) -> None:
        super().write(data)
        if data.startswith(b"version") and not self.started:
            # First response chunk arrives immediately, rest after a delay.
            import time
            self.started = True
            first = self.chunks.pop(0)
            self.rx.extend(first)
            self.ready_at = time.monotonic() + 0.08

    def read_some(self, timeout: float = 0.0) -> bytes:
        import time
        if self.started and self.chunks and \
                time.monotonic() >= self.ready_at:
            self.rx.extend(self.chunks.pop(0))
        return super().read_some(timeout)


def test_probe_waits_for_complete_caps_line():
    transport = ChunkedTransport([
        b"version\r\nxcmd 2.0.0-rc2\r\ncaps: input=line ",
        b"interactive=0 utf8=0 history=0 completion=0 "
        b"line_max=96 param_max=8\r\n",
    ])
    client = XcmdClient(transport=transport)
    caps = client.probe(timeout=1.0)
    assert caps is not None
    assert caps.input == "line"
    assert caps.line_max == 96


def test_call_and_stat_split_chunks_do_not_truncate():
    transport = FakeTransport()
    client = XcmdClient(transport=transport, mode="line")
    client.mode = "line"

    # Feed only a prefix of the number first; timeout should not yield 3.
    transport.rx.extend(b"ret=0x3")
    with pytest.raises(XcmdTimeout):
        client.call(0x1000, timeout=0.05)
    transport.rx.extend(b"2a\r\n")
    match, _ = client._read_until(rb"ret=0x([0-9a-fA-F]+)\r?\n", timeout=0.1)
    assert int(match.group(1), 16) == 0x32A

    transport.rx.extend(b"size: 3")
    with pytest.raises(XcmdTimeout):
        client.stat_size("/x", timeout=0.05)
    transport.rx.extend(b"20\r\n")
    match, _ = client._read_until(rb"size:\s*(\d+)\r?\n", timeout=0.1)
    assert int(match.group(1)) == 320


def test_call_timeout_and_shell_quote():
    transport = FakeTransport()
    client = XcmdClient(transport=transport, mode="line")
    client.mode = "line"
    with pytest.raises(XcmdTimeout):
        client.call(0x1000, timeout=0.05)

    assert shell_quote("plain") == "plain"
    assert shell_quote("a b") == '"a b"'
    assert shell_quote('a"b') == '"a\\"b"'
    assert shell_quote("a\\b") == '"a\\\\b"'
