# SPDX-License-Identifier: Apache-2.0
"""Minimal read-only P24QP/AN1157 client used to verify a V3 migration.

Only RD_VER and RD_FLASH are implemented.  The framing is two 0x55 start
bytes, DLE 0x05 escaping, an additive two's-complement checksum and ETX 0x04.
This is an independent implementation of the published AN1157 framing.
"""
from __future__ import annotations

from dataclasses import dataclass
import time

from .errors import ProtocolError, VerificationError
from .transport import Transport

STX = 0x55
DLE = 0x05
ETX = 0x04
MAX_READ_WORDS = 64


def encode_frame(payload: bytes) -> bytes:
    # The device packet buffer is 262 bytes; the largest read reply is a
    # five-byte header plus 64 four-byte words, i.e. 261 payload bytes.
    if len(payload) > 261:
        raise ProtocolError("P24QP payload is too long")
    body = payload + bytes(((-sum(payload)) & 0xFF,))
    wire = bytearray((STX, STX))
    for value in body:
        if value in (STX, ETX, DLE):
            wire.append(DLE)
        wire.append(value)
    wire.append(ETX)
    return bytes(wire)


def decode_frame(wire: bytes) -> bytes:
    if wire[:2] != bytes((STX, STX)):
        raise ProtocolError("P24QP response is missing the start bytes")
    data = bytearray()
    escaped = False
    for index, value in enumerate(wire[2:], 2):
        if escaped:
            data.append(value)
            escaped = False
        elif value == DLE:
            escaped = True
        elif value == ETX:
            if index != len(wire) - 1 or not data or sum(data) & 0xFF:
                raise ProtocolError("P24QP response checksum or termination is invalid")
            return bytes(data[:-1])
        elif value == STX:
            raise ProtocolError("P24QP response contains an unescaped start byte")
        else:
            data.append(value)
        if len(data) > 262:
            raise ProtocolError("P24QP response is too long")
    raise ProtocolError("P24QP response is incomplete")


def read_frame(transport: Transport, timeout: float) -> bytes:
    deadline = time.monotonic() + timeout
    wire = bytearray()
    escaped = False
    while time.monotonic() < deadline:
        chunk = transport.read(1, max(0.0, deadline - time.monotonic()))
        if not chunk:
            continue
        value = chunk[0]
        wire.append(value)
        if escaped:
            escaped = False
        elif value == DLE:
            escaped = True
        elif value == ETX:
            return bytes(wire)
        if len(wire) > 2 + 2 * (261 + 1) + 1:
            raise ProtocolError("P24QP response is too long")
    raise ProtocolError("P24QP response timed out")


@dataclass(frozen=True)
class V3Verification:
    rd_version: bytes
    loader_words: int
    loader_ok: bool
    version: int
    config: dict[str, int]
    config_ok: bool
    application_entry_blank: bool

    @property
    def passed(self) -> bool:
        return (
            self.rd_version == b"\x00\x02\x00\x05"
            and self.loader_ok
            and self.version == 0x0500
            and self.config_ok
            and self.application_entry_blank
        )

    def summary(self) -> str:
        parts = [
            f"RD_VER={self.rd_version.hex()}",
            f"loader_words={self.loader_words}",
            f"loader_match={self.loader_ok}",
            f"version=0x{self.version:04x}",
            f"config_match={self.config_ok}",
            f"app_entry_blank={self.application_entry_blank}",
        ]
        parts += [f"{name}=0x{value:04x}" for name, value in self.config.items()]
        return " ".join(parts)


class P24qpSession:
    def __init__(self, transport: Transport, timeout: float = 5.0):
        self.transport = transport
        self.timeout = timeout

    def command(self, payload: bytes) -> bytes:
        # Discard any updater tail or stale response before a new frame.
        self.transport.reset_input()
        self.transport.write(encode_frame(payload))
        return decode_frame(read_frame(self.transport, self.timeout))

    def rd_ver(self) -> bytes:
        response = self.command(b"\x00\x02")
        if len(response) != 4:
            raise ProtocolError(f"RD_VER response length {len(response)}")
        return response

    def read_flash(self, address: int, words: int) -> bytes:
        if words < 1 or words > MAX_READ_WORDS:
            raise ValueError(f"read_flash supports 1..{MAX_READ_WORDS} words")
        if address & 1 or address < 0:
            raise ValueError("read address must be even")
        request = bytes((1, words)) + address.to_bytes(3, "little")
        response = self.command(request)
        header = bytes((1, words)) + address.to_bytes(3, "little")
        if response[:5] != header or len(response) != 5 + words * 4:
            raise ProtocolError("RD_FLASH header or length is invalid")
        return response[5:]

    def read_word(self, address: int) -> int:
        raw = self.read_flash(address, 1)
        return raw[0] | (raw[1] << 8) | (raw[2] << 16)

    def verify_loader(self, expected: bytes, region_start: int, words: int,
                      version: int, config: dict[str, int],
                      application_entry: int = 0xA7FC) -> V3Verification:
        rd_version = self.rd_ver()
        actual = bytearray()
        remaining = words
        address = region_start
        while remaining:
            count = min(MAX_READ_WORDS, remaining)
            raw = self.read_flash(address, count)
            for index in range(count):
                base = index * 4
                actual += bytes((raw[base], raw[base + 1], raw[base + 2]))
            address += count * 2
            remaining -= count
        loader_ok = bytes(actual) == expected
        config_values: dict[str, int] = {}
        addresses = {"CONFIG2": 0xABFC, "CONFIG1": 0xABFE}
        for name in config:
            if name not in addresses:
                raise VerificationError(f"unknown configuration word {name}")
            config_values[name] = self.read_word(addresses[name])
        config_ok = config_values == config
        entry_blank = self.read_word(application_entry) == 0xFFFFFF
        return V3Verification(
            rd_version=rd_version,
            loader_words=words,
            loader_ok=loader_ok,
            version=self.read_word(0xABFA),
            config=config_values,
            config_ok=config_ok,
            application_entry_blank=entry_blank,
        )
