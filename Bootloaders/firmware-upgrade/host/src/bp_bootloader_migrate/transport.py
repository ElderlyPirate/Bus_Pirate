# SPDX-License-Identifier: Apache-2.0
"""Serial and test transports plus USB-port discovery."""
from __future__ import annotations

from collections import deque
from dataclasses import dataclass, field
import time
from typing import Callable, Protocol

from .errors import TransportError


class Transport(Protocol):
    def write(self, data: bytes) -> None: ...
    def read(self, count: int, timeout: float) -> bytes: ...
    def reset_input(self) -> None: ...
    def close(self) -> None: ...


class SerialTransport:
    """Thin pyserial wrapper with a bounded read-until-count helper."""

    def __init__(self, port: str, baudrate: int = 115200, write_timeout: float = 5.0):
        try:
            import serial  # type: ignore[import-not-found]
        except ImportError as exc:  # pragma: no cover - exercised on hardware
            raise TransportError(
                "pyserial is required for hardware use; "
                "install it with 'pip install pyserial'") from exc
        self.port = port
        try:
            self._serial = serial.Serial(
                port, baudrate, bytesize=serial.EIGHTBITS, parity=serial.PARITY_NONE,
                stopbits=serial.STOPBITS_ONE, timeout=0.05, write_timeout=write_timeout,
                xonxoff=False, rtscts=False, dsrdtr=False)
        except Exception as exc:  # pyserial raises several unrelated types
            raise TransportError(f"cannot open {port}: {exc}") from exc

    def write(self, data: bytes) -> None:
        try:
            if self._serial.write(data) != len(data):
                raise TransportError("short serial write")
            self._serial.flush()
        except Exception as exc:
            raise TransportError(f"write to {self.port} failed: {exc}") from exc

    def read(self, count: int, timeout: float) -> bytes:
        deadline = time.monotonic() + timeout
        data = bytearray()
        while len(data) < count and time.monotonic() < deadline:
            try:
                chunk = self._serial.read(count - len(data))
            except Exception as exc:
                raise TransportError(f"read from {self.port} failed: {exc}") from exc
            if chunk:
                data += chunk
        return bytes(data)

    def reset_input(self) -> None:
        try:
            self._serial.reset_input_buffer()
        except Exception as exc:
            raise TransportError(f"cannot flush {self.port}: {exc}") from exc

    def close(self) -> None:
        try:
            self._serial.close()
        except Exception:
            pass

    def __enter__(self) -> "SerialTransport":
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.close()


class FakeTransport:
    """Deterministic transport for offline protocol and plan tests."""

    def __init__(self, handler: Callable[[bytes], bytes] | None = None):
        self.handler = handler
        self.writes: list[bytes] = []
        self._rx: deque[int] = deque()
        self.closed = False

    def feed(self, data: bytes) -> None:
        self._rx.extend(data)

    def write(self, data: bytes) -> None:
        self.writes.append(bytes(data))
        if self.handler is not None:
            self.feed(self.handler(bytes(data)))

    def read(self, count: int, timeout: float) -> bytes:
        result = bytearray()
        while self._rx and len(result) < count:
            result.append(self._rx.popleft())
        return bytes(result)

    def reset_input(self) -> None:
        self._rx.clear()

    def close(self) -> None:
        self.closed = True


@dataclass(frozen=True)
class SerialPortInfo:
    device: str
    vid: int | None
    pid: int | None
    description: str = ""
    serial_number: str | None = None


def list_serial_ports() -> list[SerialPortInfo]:
    try:
        from serial.tools import list_ports  # type: ignore[import-not-found]
    except ImportError as exc:  # pragma: no cover
        raise TransportError("pyserial is required to list serial ports") from exc
    return [
        SerialPortInfo(port.device, port.vid, port.pid,
                       port.description or "", port.serial_number)
        for port in list_ports.comports()
    ]


def find_serial_ports(vid: int, pid: int) -> list[str]:
    return [port.device for port in list_serial_ports()
            if port.vid == vid and port.pid == pid]


def find_serial_port(vid: int, pid: int) -> str | None:
    ports = find_serial_ports(vid, pid)
    return ports[0] if len(ports) == 1 else None


def get_port_info(device: str) -> SerialPortInfo | None:
    """Return pyserial metadata for a port, or None for manual/unknown ports."""
    try:
        for port in list_serial_ports():
            if port.device == device:
                return port
    except TransportError:
        return None
    return None


def describe_ports() -> str:
    ports = list_serial_ports()
    if not ports:
        return "no serial ports found"
    return "\n".join(
        f"  {port.device}: {port.description}"
        + (f" [{port.vid:04x}:{port.pid:04x}]" if port.vid is not None else "")
        for port in ports)


@dataclass
class RecordingTransport:
    """Wrap a transport and record every byte for logs and diagnostics."""

    inner: Transport
    reads: bytearray = field(default_factory=bytearray)
    writes: bytearray = field(default_factory=bytearray)

    def write(self, data: bytes) -> None:
        self.writes += data
        self.inner.write(data)

    def read(self, count: int, timeout: float) -> bytes:
        data = self.inner.read(count, timeout)
        self.reads += data
        return data

    def reset_input(self) -> None:
        self.inner.reset_input()

    def close(self) -> None:
        self.inner.close()
