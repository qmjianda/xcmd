from xcmd_tool.line_editor import (InputDecoder, LineBuffer, display_width)


def test_input_decoder_sequences_and_utf8():
    dec = InputDecoder()
    assert [e.kind for e in dec.feed(b"a")] == ["char"]
    assert dec.feed(b"a")[0].text == "a"

    events = dec.feed(b"\x1b[A\x1b[B\x1b[C\x1b[D\x1b[H\x1b[F\x1b[3~")
    assert [e.kind for e in events] == [
        "up", "down", "right", "left", "home", "end", "delete"]

    # Split escape sequence across feeds.
    assert dec.feed(b"\x1b[") == []
    assert [e.kind for e in dec.feed(b"A")] == ["up"]

    # Split UTF-8 Chinese character (中 = e4 b8 ad).
    assert dec.feed(b"\xe4\xb8") == []
    events = dec.feed(b"\xad")
    assert len(events) == 1 and events[0].kind == "char"
    assert events[0].text == "中"

    assert [e.kind for e in dec.feed(b"\x03\x04\x09\x7f\x1d")] == [
        "ctrl_c", "ctrl_d", "tab", "backspace", "ctrl_escape"]


def test_line_buffer_editing():
    buf = LineBuffer(max_bytes=16)
    assert buf.insert("abc")
    assert buf.text == "abc" and buf.cursor == 3
    assert buf.left() and buf.cursor == 2
    assert buf.insert("X") and buf.text == "abXc" and buf.cursor == 3
    assert buf.backspace() and buf.text == "abc" and buf.cursor == 2
    assert buf.delete() and buf.text == "ab" and buf.cursor == 2
    assert buf.left() and buf.cursor == 1
    assert buf.delete() and buf.text == "a" and buf.cursor == 1
    assert buf.home() and buf.cursor == 0
    assert buf.insert("Z") and buf.text == "Za" and buf.cursor == 1
    assert buf.end() and buf.cursor == 2
    assert buf.insert(" a b") and buf.text == "Za a b" and buf.cursor == 6
    assert buf.delete_word_left() and buf.text == "Za a " and buf.cursor == 5
    assert buf.home() and buf.cursor == 0
    assert buf.delete_to_end() and buf.text == ""


def test_line_buffer_utf8_byte_limit():
    buf = LineBuffer(max_bytes=4)
    assert buf.insert("中")           # 3 bytes
    assert not buf.insert("中")      # would be 6 bytes
    assert buf.insert("a")            # 4 bytes total
    assert buf.text == "中a"


def test_line_buffer_history_and_completion():
    buf = LineBuffer()
    buf.insert("first"); buf.add_history(); buf.clear()
    buf.insert("second"); buf.add_history(); buf.clear()
    assert buf.history_prev() and buf.text == "second"
    assert buf.history_prev() and buf.text == "first"
    assert not buf.history_prev()
    assert buf.history_next() and buf.text == "second"
    assert buf.history_next() and buf.text == ""
    assert not buf.history_next()

    buf.clear()
    buf.insert("ca")
    assert buf.complete(lambda text, cur: ["cat", "call"]) == ["cat", "call"]
    assert buf.text == "ca"
    # Common prefix extends.
    buf.clear(); buf.insert("c")
    assert buf.complete(lambda text, cur: ["cat", "call"]) == []
    assert buf.text == "ca"
    # Unique completes with a space.
    buf.clear(); buf.insert("ver")
    assert buf.complete(lambda text, cur: ["version"]) == []
    assert buf.text == "version "
    # Ambiguous with no common extension returns candidates.
    buf.clear(); buf.insert("x")
    assert buf.complete(lambda text, cur: ["xa", "xb"]) == ["xa", "xb"]


def test_display_width_cjk_and_ansi():
    assert display_width("abc") == 3
    assert display_width("中文") == 4
    assert display_width("\x1b[31mab\x1b[0m") == 2
