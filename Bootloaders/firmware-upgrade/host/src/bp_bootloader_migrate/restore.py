# SPDX-License-Identifier: Apache-2.0
"""Compose/check V4 ICSP restore images without replacing application vectors.

This module only handles files. It never opens a programmer or writes a target.
It uses this package's independent HEX implementation, not GPL host code.
"""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import sys

from .errors import ImageError
from .hexfile import HexImage, read_hex

FLASH_END = 0x2AC00
CONFIG_PAGE = 0x2A800
CONFIG_START = 0x2ABFA
LOADER_START = 0x400
APP_START = 0x2000


def _validate_words(image: HexImage) -> None:
    for pc in {address // 4 * 2 for address in image.memory}:
        if not 0 <= pc < FLASH_END:
            raise ImageError(f"{image.path}: data outside V4 flash at {pc:#x}")
        if not all(pc * 2 + i in image.memory for i in range(3)):
            raise ImageError(f"{image.path}: incomplete instruction at {pc:#x}")
        image.word(pc)


def _source_owner(pc: int) -> str:
    if pc < 4 or LOADER_START <= pc < APP_START or pc >= CONFIG_START:
        return "loader"
    return "application"


def compose_v4(loader: HexImage, application: HexImage) -> HexImage:
    """Loader owns reset/code/config; application owns both interrupt tables."""
    for image in (loader, application):
        _validate_words(image)
    if (loader.word(0).value, loader.word(2).value) != (0x040400, 0):
        raise ImageError("V4 loader reset must be GOTO 0x0400")
    if loader.word(0x1FF6).value != 0x0500:
        raise ImageError("requires the V4 5.0 loader version word")
    for pc, value in ((0x2ABFA, 0xFFFF), (0x2ABFC, 0x239E), (0x2ABFE, 0x3E7F)):
        if loader.word(pc).value & 0xFFFF != value:
            raise ImageError(f"unexpected V4 loader configuration at {pc:#x}")
        supplied = application.word(pc).value
        if supplied != 0xFFFFFF and supplied & 0xFFFF != value:
            raise ImageError(f"application/loader configuration conflict at {pc:#x}")
    if (application.word(0).value, application.word(2).value) != (0x042000, 0):
        raise ImageError("V4 application reset must be GOTO 0x2000")
    if application.word(APP_START).is_blank():
        raise ImageError("application entry is blank")
    for start, end in ((4, 0x100), (0x104, 0x200)):
        vectors = [application.word(pc).value for pc in range(start, end, 2)]
        if all(value == 0xFFFFFF for value in vectors):
            raise ImageError(f"application interrupt table at {start:#x} is missing")
        if any(value != 0xFFFFFF and (value % 2 or not APP_START <= value < CONFIG_PAGE)
               for value in vectors):
            raise ImageError(f"application interrupt table at {start:#x} points outside application")
    for image, allowed in ((loader, "loader"), (application, "application")):
        for pc in {address // 4 * 2 for address in image.memory}:
            if image.word(pc).is_blank():
                continue
            # Both linked images contain reset/vectors/config; resolve those
            # explicitly, never by file/dictionary overlay order.
            if pc < 0x200 or pc >= CONFIG_START:
                continue
            in_region = (LOADER_START <= pc < APP_START if allowed == "loader"
                         else APP_START <= pc < CONFIG_PAGE)
            if not in_region:
                raise ImageError(f"{image.path}: unexpected component data at {pc:#x}")
    memory: dict[int, int] = {}
    for pc in range(0, FLASH_END, 2):
        source = loader if _source_owner(pc) == "loader" else application
        if any(pc * 2 + i in source.memory for i in range(4)):
            raw = source.word(pc).canonical + b"\0"
            memory.update((pc * 2 + i, byte) for i, byte in enumerate(raw))
    return HexImage(Path("<composed-v4-restore>"), "", memory)


def verify_v4_restore(restore: HexImage, loader: HexImage, application: HexImage) -> None:
    expected = compose_v4(loader, application)
    _validate_words(restore)
    for pc in range(0, FLASH_END, 2):
        got, wanted = restore.word(pc).value, expected.word(pc).value
        if got != wanted:
            raise ImageError(f"restore mismatch at PC {pc:#06x} ({_source_owner(pc)}): "
                             f"got {got:#08x}, expected {wanted:#08x}")


def _record(address: int, kind: int, data: bytes) -> str:
    raw = bytes((len(data), address >> 8, address & 255, kind)) + data
    return ":" + (raw + bytes((-sum(raw) & 255,))).hex().upper()


def write_restore(image: HexImage, path: Path) -> None:
    lines = []
    bank = -1
    # Emit only populated blocks; never wrap a record over a 64 KiB bank.
    for start in sorted({address // 16 * 16 for address in image.memory}):
        if start >> 16 != bank:
            bank = start >> 16
            lines.append(_record(0, 4, bank.to_bytes(2, "big")))
        data = bytes(image.memory.get(start + i, 0 if i % 4 == 3 else 255)
                     for i in range(16))
        lines.append(_record(start & 65535, 0, data))
    lines.append(_record(0, 1, b""))
    with path.open("x", encoding="ascii", newline="\n") as stream:
        stream.write("\n".join(lines) + "\n")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--loader", required=True, type=Path)
    parser.add_argument("--application", required=True, type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--output", type=Path)
    mode.add_argument("--verify", type=Path)
    args = parser.parse_args(argv)
    try:
        loader, application = read_hex(args.loader), read_hex(args.application)
        if args.output:
            write_restore(compose_v4(loader, application), args.output)
        path = args.verify or args.output
        verify_v4_restore(read_hex(path), loader, application)
        print(f"V4 restore verified (including IVT/AIVT): {path}")
        print(f"SHA-256: {hashlib.sha256(path.read_bytes()).hexdigest()}")
    except (OSError, ValueError, ImageError) as error:
        print(f"restore: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
