import queue
import threading
import time

import pytest

from xcmd_tool import xmodem


class Endpoint:
    def __init__(self, in_q, out_q):
        self.in_q = in_q
        self.out_q = out_q

    def write(self, data: bytes) -> None:
        for byte in data:
            self.out_q.put(byte)

    def read_byte(self, timeout: float):
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return None
            try:
                return self.in_q.get(timeout=min(remaining, 0.05))
            except queue.Empty:
                if time.monotonic() >= deadline:
                    return None


def _run_transfer(data: bytes, corrupt_first: bool = False) -> bytes:
    a_to_b = queue.Queue()
    b_to_a = queue.Queue()
    sender = Endpoint(b_to_a, a_to_b)
    receiver = Endpoint(a_to_b, b_to_a)

    if corrupt_first:
        original_write = sender.write
        state = {"first": True}

        def corrupting_write(chunk: bytes) -> None:
            if state["first"] and chunk and chunk[0] == xmodem.SOH:
                state["first"] = False
                chunk = bytearray(chunk)
                chunk[10] ^= 0xFF
                chunk = bytes(chunk)
            original_write(chunk)

        sender.write = corrupting_write

    errors = []

    def recv():
        try:
            recv_result["data"] = xmodem.xmodem_receive(
                receiver.read_byte, receiver.write, size=len(data),
                timeout=0.5)
        except Exception as exc:  # pragma: no cover - asserted below
            errors.append(exc)

    recv_result = {}
    thread = threading.Thread(target=recv)
    thread.start()
    xmodem.xmodem_send(sender.write, sender.read_byte, data, timeout=0.5)
    thread.join(timeout=5)
    assert not thread.is_alive()
    assert not errors, errors
    return recv_result["data"]


@pytest.mark.parametrize("size", [0, 1, 127, 128, 129, 300, 1025])
def test_xmodem_round_trip(size):
    data = bytes((index * 37 + 11) & 0xFF for index in range(size))
    assert _run_transfer(data) == data


def test_xmodem_retry_on_corrupt_block():
    data = bytes(range(256)) + b"tail"
    assert _run_transfer(data, corrupt_first=True) == data


def test_crc16_known_vector():
    assert xmodem.crc16_xmodem(b"123456789") == 0x31C3
    packet = xmodem.pack_packet(1, b"A" * 128)
    assert len(packet) == 133
    assert packet[0] == xmodem.SOH
    assert packet[1] == 1 and packet[2] == 0xFE
