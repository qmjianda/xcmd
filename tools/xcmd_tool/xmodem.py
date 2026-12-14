"""Minimal XMODEM-CRC (128-byte blocks) send/receive implementation.

The callbacks decouple the protocol from pyserial so the same code is used
by the CLI client and by unit tests.
"""

from __future__ import annotations

from typing import Callable, Optional

SOH = 0x01
EOT = 0x04
ACK = 0x06
NAK = 0x15
CAN = 0x18
CRC_REQ = ord("C")
BLOCK_SIZE = 128
PAD = 0x1A


class XmodemError(Exception):
    pass


def crc16_xmodem(data: bytes) -> int:
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def pack_packet(seq: int, data: bytes) -> bytes:
    if len(data) != BLOCK_SIZE:
        raise ValueError("XMODEM payload must be 128 bytes")
    seq &= 0xFF
    crc = crc16_xmodem(data)
    return bytes([SOH, seq, 0xFF - seq]) + data + bytes(
        [(crc >> 8) & 0xFF, crc & 0xFF])


def xmodem_send(write: Callable[[bytes], None],
                read_byte: Callable[[float], Optional[int]],
                data: bytes,
                timeout: float = 1.0,
                max_retries: int = 10,
                progress: Optional[Callable[[int, int], None]] = None) -> None:
    """Send data to an XMODEM-CRC receiver (which initiates with 'C')."""
    failures = 0
    while True:
        reply = read_byte(timeout)
        if reply is None:
            failures += 1
            if failures > max_retries:
                raise XmodemError("receiver did not request CRC transfer")
            continue
        if reply in (CAN, 0x03):
            raise XmodemError("transfer cancelled by receiver")
        if reply == CRC_REQ:
            break

    total = len(data)
    sent = 0
    seq = 1
    offset = 0
    while offset < total:
        chunk = data[offset:offset + BLOCK_SIZE]
        if len(chunk) < BLOCK_SIZE:
            chunk = chunk + bytes([PAD]) * (BLOCK_SIZE - len(chunk))
        packet = pack_packet(seq, chunk)
        for _attempt in range(max_retries + 1):
            write(packet)
            reply = read_byte(timeout)
            if reply == ACK:
                break
            if reply in (CAN, 0x03):
                raise XmodemError("transfer cancelled by receiver")
            if reply is None or reply == NAK:
                continue
            # Unexpected byte: keep waiting within another timeout slice.
            reply = read_byte(timeout)
            if reply == ACK:
                break
            if reply in (CAN, 0x03):
                raise XmodemError("transfer cancelled by receiver")
        else:
            raise XmodemError(f"too many retries on block {seq}")
        sent = min(total, offset + BLOCK_SIZE)
        offset += BLOCK_SIZE
        seq = (seq + 1) & 0xFF
        if progress:
            progress(sent, total)

    for _attempt in range(max_retries + 1):
        write(bytes([EOT]))
        reply = read_byte(timeout)
        if reply == ACK:
            return
        if reply in (CAN, 0x03):
            raise XmodemError("transfer cancelled by receiver")
    raise XmodemError("no ACK for EOT")


def xmodem_receive(read_byte: Callable[[float], Optional[int]],
                   write: Callable[[bytes], None],
                   size: Optional[int] = None,
                   timeout: float = 1.0,
                   max_retries: int = 10,
                   progress: Optional[Callable[[int, int], None]] = None
                   ) -> bytes:
    """Receive a file as XMODEM-CRC; optionally trim to exactly ``size``."""
    received = bytearray()
    expected = 1
    received_any = False
    failures = 0

    def send_byte(value: int) -> None:
        write(bytes([value]))

    def recover() -> None:
        nonlocal failures
        failures += 1
        if failures > max_retries:
            send_byte(CAN)
            raise XmodemError("too many retries")
        send_byte(NAK if received_any else CRC_REQ)

    send_byte(CRC_REQ)
    while True:
        first = read_byte(timeout)
        if first is None:
            recover()
            continue
        if first in (CAN, 0x03):
            raise XmodemError("transfer cancelled by sender")
        if first == EOT:
            send_byte(ACK)
            break
        if first != SOH:
            recover()
            continue

        rest = bytearray()
        for _ in range(132):
            byte = read_byte(timeout)
            if byte is None:
                break
            rest.append(byte)
        if len(rest) != 132:
            recover()
            continue

        seq = rest[0]
        comp = rest[1]
        payload = bytes(rest[2:130])
        crc_recv = (rest[130] << 8) | rest[131]
        if ((seq + comp) & 0xFF) != 0xFF or crc_recv != crc16_xmodem(payload):
            recover()
            continue
        if received_any and seq == ((expected - 1) & 0xFF):
            send_byte(ACK)
            continue
        if seq != expected:
            recover()
            continue

        received.extend(payload)
        received_any = True
        expected = (expected + 1) & 0xFF
        failures = 0
        send_byte(ACK)
        if progress:
            progress(len(received), size if size is not None else len(received))

    if size is not None:
        if len(received) < size:
            raise XmodemError(
                f"short transfer: got {len(received)} bytes, expected {size}")
        return bytes(received[:size])
    return bytes(received)
