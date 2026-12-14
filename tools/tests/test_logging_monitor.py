
from xcmd_tool.logging import TranscriptLogger, view_log
from xcmd_tool.monitor import Monitor


def test_transcript_logger_and_view(tmp_path):
    logger = TranscriptLogger(tmp_path, name="ttyUSB0")
    assert logger.is_enabled
    logger.rx(b"\x1b[32mhello\x1b[0m\r\nwor")
    logger.rx(b"ld\n")
    logger.tx_line("version")
    logger.local_line("mode")
    logger.event("test event")
    logger.close()
    assert logger.log_path is not None and logger.log_path.exists()
    assert logger.raw_path is not None and logger.raw_path.exists()
    assert logger.raw_path.read_bytes() == (
        b"\x1b[32mhello\x1b[0m\r\nworld\n")

    text = logger.log_path.read_text(encoding="utf-8")
    assert "RX hello" in text
    assert "RX world" in text
    assert "\x1b" not in text
    assert "TX version" in text
    assert "LOCAL mode" in text
    assert "EVENT test event" in text

    assert len(view_log(logger.log_path, grep="world")) == 1
    assert view_log(logger.log_path, tail=1)[0].endswith("EVENT test event")

    raw = tmp_path / "raw.log"
    raw.write_bytes(b"\x1b[31mone\x1b[0m\ntwo\n")
    assert view_log(raw, strip=True) == ["one", "two"]


def test_monitor_rules():
    mon = Monitor([r"panic|assert", r"tick=(\d+)"])
    assert mon.feed_line("normal line") == []
    matches = mon.feed_line("\x1b[31mPANIC: boom\x1b[0m")
    # Case sensitive by default, so only tick pattern would match if present.
    assert matches == []
    matches = mon.feed_line("panic: bad \x1b[0m")
    assert len(matches) == 1
    assert matches[0].pattern == "panic|assert"
    assert mon.feed_line("tick=42")[0].line == "tick=42"
    assert mon.counts["panic|assert"] == 1
    assert mon.counts["tick=(\\d+)"] == 1
    mon.clear()
    assert mon.patterns == []
    mon.add(r"x")
    assert mon.feed_text("no\nx marks\n") and mon.counts["x"] == 1
