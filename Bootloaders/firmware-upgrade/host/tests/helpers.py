# SPDX-License-Identifier: Apache-2.0
"""Synthetic image/manifest builders for offline tests.

These do not contain a real bootloader image.  They exercise the host's
geometry, entry conversion, CRC and plan logic without importing GPL or
vendor binaries.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import zlib


def put_word(memory: dict[int, int], pc_address: int, low: int, high: int,
             upper: int, phantom: int = 0) -> None:
    base = pc_address * 2
    memory[base] = low & 0xFF
    memory[base + 1] = high & 0xFF
    memory[base + 2] = upper & 0xFF
    memory[base + 3] = phantom & 0xFF


def put_uint16_array(memory: dict[int, int], pc_base: int,
                     values: list[int]) -> None:
    for index, value in enumerate(values):
        put_word(memory, pc_base + 2 * index,
                 value & 0xFF, (value >> 8) & 0xFF, 0)


def synthetic_loader(words: int) -> tuple[list[int], list[int], bytes]:
    low = [(0x1234 + index * 7) & 0xFFFF for index in range(words)]
    upper = [(0x10 + index) & 0xFF for index in range(words)]
    canonical = b"".join(bytes((value & 0xFF, value >> 8, up))
                         for value, up in zip(low, upper))
    return low, upper, canonical


def synthetic_v3_loader() -> tuple[list[int], list[int], bytes]:
    """V3 page with the version and configuration words at their real places."""
    low, upper, _ = synthetic_loader(512)
    low[509], upper[509] = 0x0500, 0x00
    low[510], upper[510] = 0x799F, 0x00
    low[511], upper[511] = 0x3F7F, 0x00
    canonical = b"".join(bytes((value & 0xFF, value >> 8, up))
                         for value, up in zip(low, upper))
    return low, upper, canonical


def write_hex(path: Path, memory: dict[int, int]) -> None:
    lines: list[str] = []
    bank = 0
    addresses = sorted(memory)
    index = 0
    while index < len(addresses):
        start = addresses[index]
        current_bank = start >> 16
        if current_bank != bank:
            bank = current_bank
            payload = bytes((bank >> 8, bank & 0xFF))
            lines.append(_record(0, 0x04, payload))
        data = bytearray()
        cursor = start
        while (index < len(addresses) and addresses[index] == cursor
               and len(data) < 16 and (cursor >> 16) == bank):
            data.append(memory[addresses[index]])
            cursor += 1
            index += 1
        lines.append(_record(start & 0xFFFF, 0x00, bytes(data)))
    lines.append(":00000001FF")
    path.write_text("\n".join(lines) + "\n", encoding="ascii")


def _record(address: int, kind: int, payload: bytes) -> str:
    body = bytes((len(payload), (address >> 8) & 0xFF, address & 0xFF, kind)) + payload
    checksum = (-sum(body)) & 0xFF
    return ":" + (body + bytes((checksum,))).hex().upper()


def make_v3_updater(directory: Path,
                    extra_words: list[tuple[int, int, int, int]] | None = None,
                    ) -> tuple[Path, Path]:
    directory.mkdir(parents=True, exist_ok=True)
    memory: dict[int, int] = {}
    # Reset GOTO 0x8000 + NOP.
    put_word(memory, 0x0000, 0x00, 0x80, 0x04)
    put_word(memory, 0x0002, 0x00, 0x00, 0x00)
    # A little updater code.
    put_word(memory, 0x8000, 0x34, 0x12, 0x00)
    put_word(memory, 0x8002, 0x78, 0x56, 0x00)
    for pc, low_word, high_word, upper_word in extra_words or []:
        put_word(memory, pc, low_word, high_word, upper_word)
    low, upper, canonical = synthetic_v3_loader()
    put_uint16_array(memory, 0x9000, low)
    put_uint16_array(memory, 0x9800, upper)
    updater = directory / "v3-updater.hex"
    write_hex(updater, memory)
    manifest = _manifest(directory / "v3-manifest.json", "v3", updater, memory,
                         region_start=0xA800, words=512, pages=1,
                         version=0x0500, config={"CONFIG2": 0x799F,
                                                 "CONFIG1": 0x3F7F},
                         crc=zlib.crc32(canonical) & 0xFFFFFFFF,
                         array_low=0x9000, array_upper=0x9800,
                         entry_address=0x0000, entry_target=0x8000,
                         entry_raw=bytes((0x00, 0x80, 0x04, 0, 0, 0)))
    return updater, manifest


def make_v4_updater(directory: Path,
                    extra_words: list[tuple[int, int, int, int]] | None = None,
                    ) -> tuple[Path, Path]:
    directory.mkdir(parents=True, exist_ok=True)
    memory: dict[int, int] = {}
    put_word(memory, 0x0000, 0x00, 0x04, 0x04)          # GOTO 0x0400
    put_word(memory, 0x2000, 0x00, 0x24, 0x04)          # GOTO 0x2400
    put_word(memory, 0x2002, 0x00, 0x00, 0x00)          # NOP
    put_word(memory, 0x2400, 0x34, 0x12, 0x00)
    put_word(memory, 0x2402, 0x78, 0x56, 0x00)
    for pc, low_word, high_word, upper_word in extra_words or []:
        put_word(memory, pc, low_word, high_word, upper_word)
    low, upper, canonical = synthetic_loader(0x0E00)
    put_uint16_array(memory, 0x4000, low)
    put_uint16_array(memory, 0x6000, upper)
    updater = directory / "v4-updater.hex"
    write_hex(updater, memory)
    manifest = _manifest(directory / "v4-manifest.json", "v4", updater, memory,
                         region_start=0x0400, words=0x0E00, pages=7,
                         version=0x0500, config={},
                         crc=zlib.crc32(canonical) & 0xFFFFFFFF,
                         array_low=0x4000, array_upper=0x6000,
                         entry_address=0x2000, entry_target=0x2400,
                         entry_raw=bytes((0x00, 0x24, 0x04, 0, 0, 0)))
    return updater, manifest


def _manifest(path: Path, target: str, updater: Path, memory: dict[int, int],
              *, region_start: int, words: int, pages: int, version: int,
              config: dict[str, int], crc: int, array_low: int,
              array_upper: int, entry_address: int, entry_target: int,
              entry_raw: bytes) -> Path:
    used = sorted({(address // 2) // 0x400 for address in memory})
    used = [page for page in used if page != 0]
    data = {
        "schema": 1,
        "target": target,
        "updater_hex": updater.name,
        "updater_hex_sha256": hashlib.sha256(updater.read_bytes()).hexdigest(),
        "updater_pages": [f"0x{page * 0x400:06X}" for page in used],
        "updater_code_start": f"0x{min(used) * 0x400:06X}",
        "updater_code_end": f"0x{(max(used) + 1) * 0x400:06X}",
        "entry": {
            "address": f"0x{entry_address:06X}",
            "target": f"0x{entry_target:06X}",
            "raw_hex": entry_raw.hex(),
        },
        "image": {
            "target": target,
            "loader_hex": "synthetic.hex",
            "loader_hex_sha256": "0" * 64,
            "region_start": region_start,
            "region_words": words,
            "region_pages": pages,
            "region_end_exclusive": region_start + 2 * words,
            "version": f"0x{version:04X}",
            "config": {name: f"0x{value:04X}" for name, value in config.items()},
            "image_crc32": f"0x{crc:08X}",
            "array_low": f"0x{array_low:04X}",
            "array_upper": f"0x{array_upper:04X}",
        },
    }
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    return path
