from xcmd_tool.caps import parse_caps, resolve_mode, strip_ansi


def test_parse_caps_editor():
    text = (
        "version\r\n"
        "xcmd 2.0.0-rc2\r\n"
        "caps: input=editor interactive=1 utf8=1 history=8 completion=1 "
        "line_max=128 param_max=12\r\n"
        "-> "
    )
    caps = parse_caps(text)
    assert caps is not None
    assert caps.input == "editor"
    assert caps.interactive is True
    assert caps.utf8 is True
    assert caps.history == 8
    assert caps.completion is True
    assert caps.line_max == 128
    assert caps.param_max == 12
    assert caps.version == "2.0.0-rc2"
    assert resolve_mode("auto", caps, text) == "editor"


def test_parse_caps_line_with_ansi_and_override():
    text = "\x1b[32mcaps:\x1b[0m input=line interactive=0 utf8=0 history=0 " \
           "completion=0 line_max=64 param_max=8\r\n"
    caps = parse_caps(text)
    assert caps is not None
    assert caps.input == "line"
    assert caps.interactive is False
    assert caps.line_max == 64
    assert resolve_mode("auto", caps, text) == "line"
    assert resolve_mode("editor", caps, text) == "editor"


def test_parse_caps_none_and_missing():
    assert parse_caps("xcmd 2.0.0-rc2\r\n-> ") is None
    caps = parse_caps(
        "caps: input=none interactive=0 utf8=0 history=0 completion=0 "
        "line_max=64 param_max=8\r\n")
    assert caps is not None and caps.input == "none"
    assert resolve_mode("auto", caps, "") == "none"
    # Legacy firmware only prints version line: assume full editor.
    assert resolve_mode("auto", None, "xcmd 1.9\r\n") == "editor"
    assert resolve_mode("auto", None, "") == "none"
    assert strip_ansi("\x1b[31mred\x1b[0m") == "red"
