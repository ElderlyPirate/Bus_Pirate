# SPDX-License-Identifier: Apache-2.0
"""Clean-room implementation of the legacy ds30 wire protocol.

The wire facts are the interoperability contract: ``0xC1`` hello, four status
bytes, a three-byte big-endian PC address, a command byte, a size byte that
includes the checksum, an additive two's-complement checksum and a one-byte
status response.  No GPL source was copied.
"""
from __future__ import annotations

from dataclasses import dataclass
from typing import Callable

from .errors import ChecksumError, ProtectedError, ProtocolError
from .plan import MigrationPlan, WritePage
from .transport import Transport

HELLO = 0xC1
CMD_ERASE = 0x01
CMD_WRITE = 0x02
CMD_RESTART = 0xFF

STATUS_OK = 0x4B       # 'K'
STATUS_CLONE_OK = 0x13
STATUS_PROTECTED = 0x50  # 'P'
STATUS_CHECKSUM = 0x4E   # 'N'
STATUS_VERIFY = 0x56     # 'V'
STATUS_UNKNOWN = 0x55    # 'U'

V3_DEVICE_IDS = {212, 213, 2}
V4_DEVICE_IDS = {241}
ROW_BYTES = 64 * 3
ROW_PC = 64 * 2
PAGE_PC = 512 * 2


@dataclass(frozen=True)
class DeviceInfo:
    device_id: int
    version_major: int
    version_minor: int
    status: int

    @property
    def board(self) -> str:
        if self.device_id in V3_DEVICE_IDS:
            return "v3"
        if self.device_id in V4_DEVICE_IDS:
            return "v4"
        return "unknown"

    @property
    def version(self) -> str:
        return f"{self.version_major}.{self.version_minor:02d}"


def build_frame(address: int, command: int, payload: bytes = b"",
                size: int | None = None) -> bytes:
    if not 0 <= address <= 0xFFFFFF:
        raise ValueError("address must fit in 24 bits")
    if size is None:
        size = len(payload) + 1
    if not 0 <= size <= 0xFF:
        raise ValueError("frame size must fit in one byte")
    if len(payload) + 1 != size:
        raise ValueError("size byte must include the checksum")
    body = address.to_bytes(3, "big") + bytes((command, size)) + payload
    return body + bytes(((-sum(body)) & 0xFF,))


class Ds30Session:
    def __init__(self, transport: Transport, timeout: float = 5.0,
                 hello_timeout: float = 3.0):
        self.transport = transport
        self.timeout = timeout
        self.hello_timeout = hello_timeout

    def hello(self) -> DeviceInfo:
        self.transport.reset_input()
        self.transport.write(bytes((HELLO,)))
        response = self.transport.read(4, self.hello_timeout)
        if len(response) != 4:
            raise ProtocolError(
                "no legacy ds30 hello response; the board may already have the "
                "new loader, may not be in the legacy bootloader, or the port is "
                "wrong")
        device_id, major, minor, status = response
        if status not in (STATUS_OK, STATUS_CLONE_OK):
            raise ProtocolError(
                f"legacy loader rejected hello with status {status:#04x}")
        return DeviceInfo(device_id, major, minor, status)

    def _status(self, address: int, command: int) -> None:
        response = self.transport.read(1, self.timeout)
        if not response:
            raise ProtocolError(
                f"timeout waiting for status after address {address:#08x} "
                f"command {command:#04x}")
        status = response[0]
        if status in (STATUS_OK, STATUS_CLONE_OK):
            return
        if status == STATUS_PROTECTED:
            raise ProtectedError(
                f"loader protected page at {address:#08x}; this normally means "
                "the updater tried to write loader/configuration space")
        if status == STATUS_CHECKSUM:
            raise ChecksumError(
                f"loader checksum error at {address:#08x}")
        if status == STATUS_VERIFY:
            raise ProtocolError(f"loader row verification failed at {address:#08x}")
        if status == STATUS_UNKNOWN:
            raise ProtocolError(f"loader rejected unknown command at {address:#08x}")
        raise ProtocolError(
            f"loader returned unexpected status {status:#04x} at {address:#08x}")

    def erase_page(self, address: int) -> None:
        if address & 0x3FF:
            raise ValueError("erase address must be 512-word page aligned")
        self.transport.write(build_frame(address, CMD_ERASE, size=1))
        self._status(address, CMD_ERASE)

    def write_row(self, address: int, row: bytes) -> None:
        if address & 0x7F:
            raise ValueError("row address must be 64-word aligned")
        if len(row) != ROW_BYTES:
            raise ValueError("one row is exactly 192 ds30 bytes")
        self.transport.write(build_frame(address, CMD_WRITE, row))
        self._status(address, CMD_WRITE)

    def restart(self, expect_ack: bool = True) -> bool:
        self.transport.write(build_frame(0x010203, CMD_RESTART, size=1))
        if not expect_ack:
            return False
        response = self.transport.read(1, self.timeout)
        return bool(response and response[0] in (STATUS_OK, STATUS_CLONE_OK))

    def write_plan(self, plan: MigrationPlan,
                   progress: Callable[[str, int], None] | None = None) -> None:
        for page in plan.pages:
            if progress:
                progress("erase", page.address)
            self.erase_page(page.address)
            for row_index, row in enumerate(page.rows):
                row_address = page.address + row_index * ROW_PC
                if progress:
                    progress("write", row_address)
                self.write_row(row_address, row)


def page_from_rows(address: int, rows: tuple[bytes, ...], label: str) -> WritePage:
    if len(rows) != 8:
        raise ValueError("a PIC24 page is eight rows")
    return WritePage(address=address, rows=rows, label=label)
