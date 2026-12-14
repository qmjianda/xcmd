"""Byte stream transports used by the Python client."""

from __future__ import annotations

import os
import select
import time


class TransportError(Exception):
    pass


class SerialTransport:
    """pyserial-backed transport with non-blocking-ish timeout reads."""

    def __init__(self, port: str, baud: int = 115200) -> None:
        import serial  # imported lazily so pure tests do not need hardware

        self._serial = serial.Serial(port, baudrate=baud, timeout=0,
                                     write_timeout=5)
        self.port = port
        self.baud = baud

    def write(self, data: bytes) -> None:
        if not data:
            return
        self._serial.write(data)
        self._serial.flush()

    def read_some(self, timeout: float = 0.0) -> bytes:
        waiting = self._serial.in_waiting
        if waiting:
            return self._serial.read(waiting)
        if timeout <= 0:
            return b""
        # Wait up to timeout for at least one byte.
        self._serial.timeout = timeout
        try:
            return self._serial.read(1)
        finally:
            self._serial.timeout = 0

    def close(self) -> None:
        try:
            self._serial.close()
        except Exception:
            pass


class FdTransport:
    """Transport over file descriptors (useful for pipes and tests)."""

    def __init__(self, read_fd: int, write_fd: int) -> None:
        self.read_fd = read_fd
        self.write_fd = write_fd
        self._closed = False

    def write(self, data: bytes) -> None:
        view = memoryview(data)
        while view:
            written = os.write(self.write_fd, view)
            if written <= 0:
                raise TransportError("write failed")
            view = view[written:]

    def read_some(self, timeout: float = 0.0) -> bytes:
        try:
            ready, _, _ = select.select([self.read_fd], [], [],
                                        max(0.0, timeout))
        except (OSError, ValueError):
            return b""
        if not ready:
            return b""
        try:
            return os.read(self.read_fd, 4096)
        except OSError:
            return b""

    def close(self) -> None:
        self._closed = True


def wait_for_data(transport, timeout: float) -> bytes:
    deadline = time.monotonic() + max(0.0, timeout)
    while True:
        remaining = deadline - time.monotonic()
        data = transport.read_some(max(0.0, remaining))
        if data:
            return data
        if time.monotonic() >= deadline:
            return b""
