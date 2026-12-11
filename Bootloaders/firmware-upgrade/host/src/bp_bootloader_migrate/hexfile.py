# SPDX-License-Identifier: Apache-2.0
"""Strict, dependency-free Intel HEX handling for PIC24 images.

The legacy ds30 wire format packs one program word as three bytes in
``upper, low, high`` order.  Intel HEX stores the same word as four bytes at
``2 * PC address`` in ``low, high, upper, phantom`` order.  Keeping the two
representations explicit avoids the byte-order mistakes in the historical
upgrader.
"""
from __future__ import annotations

from dataclasses import dataclass
import hashlib
from pathlib import Path
from typing import Iterator, Mapping

from .errors import ImageError

PHANTOM_VALUES = (0x00, 0xFF)
BLANK_BYTE = 0xFF


@dataclass(frozen=True)
class ProgramWord:
    low: int
    high: int
    upper: int

    @property
    def value(self) -> int:
        return self.low | (self.high << 8) | (self.upper << 16)

    @property
    def canonical(self) -> bytes:
        return bytes((self.low, self.high, self.upper))

    @property
    def ds30(self) -> bytes:
        return bytes((self.upper, self.low, self.high))

    def is_blank(self) -> bool:
        return self.low == 0xFF and self.high == 0xFF and self.upper == 0xFF


@dataclass(frozen=True)
class HexImage:
    path: Path
    sha256: str
    memory: Mapping[int, int]

    def contains(self, byte_address: int) -> bool:
        return byte_address in self.memory

    def word(self, pc_address: int) -> ProgramWord:
        if pc_address < 0 or pc_address & 1:
            raise ImageError(f"unaligned or negative PC address {pc_address:#x}")
        base = pc_address * 2
        low = self.memory.get(base, BLANK_BYTE)
        high = self.memory.get(base + 1, BLANK_BYTE)
        upper = self.memory.get(base + 2, BLANK_BYTE)
        phantom = self.memory.get(base + 3, BLANK_BYTE)
        if phantom not in PHANTOM_VALUES:
            raise ImageError(
                f"invalid phantom byte {phantom:#04x} at PC {pc_address:#06x}")
        return ProgramWord(low, high, upper)

    def canonical(self, pc_address: int, words: int) -> bytes:
        return b"".join(self.word(pc_address + 2 * index).canonical
                        for index in range(words))

    def ds30_row(self, row_address: int) -> bytes:
        if row_address & 0x7F:
            raise ImageError(f"row address {row_address:#x} is not 64-word aligned")
        return b"".join(self.word(row_address + 2 * index).ds30
                        for index in range(64))

    def used_pc_pages(self, page_size: int = 0x400) -> list[int]:
        pages = {(byte_address // 2) // page_size for byte_address in self.memory}
        return sorted(pages)

    def used_byte_ranges(self) -> list[tuple[int, int]]:
        ranges: list[tuple[int, int]] = []
        for address in sorted(self.memory):
            if ranges and address == ranges[-1][1]:
                ranges[-1] = (ranges[-1][0], address + 1)
            else:
                ranges.append((address, address + 1))
        return ranges

    def page_rows(self, page_address: int) -> tuple[bytes, ...]:
        return tuple(self.ds30_row(page_address + row * 0x80) for row in range(8))

    def byte_hashes(self) -> dict[str, str]:
        return {"sha256": self.sha256, "bytes": str(len(self.memory))}


def read_hex(path: Path) -> HexImage:
    data = path.read_bytes()
    text = data.decode("ascii")
    memory: dict[int, int] = {}
    base = 0
    seen_eof = False
    for line_number, raw_line in enumerate(text.splitlines(), 1):
        line = raw_line.strip()
        if not line:
            continue
        if seen_eof:
            raise ImageError(f"{path}: data after EOF at line {line_number}")
        if not line.startswith(":"):
            raise ImageError(f"{path}: no record marker at line {line_number}")
        try:
            record = bytes.fromhex(line[1:])
        except ValueError as exc:
            raise ImageError(f"{path}: invalid hex at line {line_number}") from exc
        if len(record) < 5 or len(record) != record[0] + 5:
            raise ImageError(f"{path}: bad record length at line {line_number}")
        if sum(record) & 0xFF:
            raise ImageError(f"{path}: bad checksum at line {line_number}")
        length = record[0]
        address = (record[1] << 8) | record[2]
        kind = record[3]
        payload = record[4:4 + length]
        if kind == 0x00:
            absolute = base + address
            for offset, value in enumerate(payload):
                target = absolute + offset
                if target in memory:
                    raise ImageError(
                        f"{path}: overlapping record at line {line_number}")
                memory[target] = value
        elif kind == 0x01:
            if length or address:
                raise ImageError(f"{path}: malformed EOF at line {line_number}")
            seen_eof = True
        elif kind == 0x02:
            if length != 2 or address:
                raise ImageError(
                    f"{path}: malformed segment address at line {line_number}")
            base = int.from_bytes(payload, "big") << 4
        elif kind == 0x04:
            if length != 2 or address:
                raise ImageError(
                    f"{path}: malformed linear address at line {line_number}")
            base = int.from_bytes(payload, "big") << 16
        else:
            raise ImageError(
                f"{path}: unsupported record type {kind:#04x} at line {line_number}")
    if not seen_eof:
        raise ImageError(f"{path}: missing EOF record")
    return HexImage(path, hashlib.sha256(data).hexdigest(), memory)


def iter_pages(pages: list[int], page_size: int = 0x400) -> Iterator[int]:
    for page in pages:
        yield page * page_size
