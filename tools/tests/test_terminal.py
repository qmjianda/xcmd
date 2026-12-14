from xcmd_tool.client import XcmdClient
from xcmd_tool.symbols import Symbol, SymbolTable
from xcmd_tool.terminal import TerminalSession, _split_local_command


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


def test_split_local_command():
    assert _split_local_command('put "a b.bin" /data/x.bin') == [
        "put", "a b.bin", "/data/x.bin"]
    assert _split_local_command(r'call foo 0x1 "a\"b"') == [
        "call", "foo", "0x1", 'a"b']
    try:
        _split_local_command('put "unterminated')
    except ValueError:
        pass
    else:
        raise AssertionError("expected ValueError")


def test_line_mode_editing_and_submit(capsys):
    transport = FakeTransport()
    table = SymbolTable()
    table.add(Symbol("foo", 0x1234))
    client = XcmdClient(transport=transport, symbols=table, mode="line")
    client.mode = "line"
    session = TerminalSession(client)

    # Type "ab", backspace, left, insert "c" -> "ca", then Enter.
    session._handle_input_default(b"ab\x7f\x1b[Dc\n")
    assert bytes(transport.written) == b"ca\n"
    assert session.remote_editor.history == ["ca"]
    capsys.readouterr()

    # Multiple pasted lines in one input chunk are all processed.
    session._handle_input_default(b"one\ntwo\n")
    assert bytes(transport.written) == b"ca\none\ntwo\n"
    capsys.readouterr()

    # Ctrl-] + local call + Enter.
    transport.rx.extend(b"ret=0x7\n")
    session._handle_input_default(b"\x1d")
    assert session.local_mode
    session._handle_input_local(b"call foo 1\n")
    out = capsys.readouterr().out
    assert "ret=0x7" in out
    assert not session.local_mode
    assert bytes(transport.written) == b"ca\none\ntwo\nexec 0x1234 0x1\n"

    # Local completer offers symbols after call.
    assert session._local_completer("call fo", len("call fo")) == ["foo"]
    assert "mode" in session._local_completer("mo", 2)
