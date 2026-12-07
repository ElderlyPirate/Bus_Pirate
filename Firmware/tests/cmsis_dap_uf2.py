# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Convert an RP2040 UF2 image to a flat binary for SWD programming.

The RP2040 UF2 container is a sequence of 512-byte blocks.  Each block
carries a target address and up to 476 payload bytes.  OpenOCD and pyOCD
accept a flat binary at 0x10000000, so this helper reconstructs that binary
and prints the base address, size and SHA-256.

This is a test helper, not a production flashing tool.  It validates the
UF2 magic and refuses blocks that are not part of the normal RP2040 family.
"""

from __future__ import annotations

import argparse
import hashlib
import struct
from pathlib import Path

UF2_MAGIC_START0 = 0x0A324655
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_BLOCK_SIZE = 512
UF2_PAYLOAD_OFFSET = 32
UF2_PAYLOAD_MAX = 476
RP2040_FAMILY_ID = 0xE48BFF56


def convert(source: Path, destination: Path) -> tuple[int, int, str]:
    """Convert one UF2 file to a flat binary and return base/size/hash."""
    data = source.read_bytes()
    if len(data) % UF2_BLOCK_SIZE:
        raise ValueError(f"{source}: size is not a multiple of {UF2_BLOCK_SIZE}")

    blocks: dict[int, bytes] = {}
    family: int | None = None

    for offset in range(0, len(data), UF2_BLOCK_SIZE):
        block = data[offset : offset + UF2_BLOCK_SIZE]
        magic0, magic1, _flags, address, size, _block_no, _block_count, block_family = (
            struct.unpack_from("<IIIIIIII", block, 0)
        )
        magic_end = struct.unpack_from("<I", block, UF2_BLOCK_SIZE - 4)[0]

        if magic0 != UF2_MAGIC_START0 or magic1 != UF2_MAGIC_START1:
            raise ValueError(f"{source}: bad UF2 start magic at block {offset // 512}")
        if magic_end != UF2_MAGIC_END:
            raise ValueError(f"{source}: bad UF2 end magic at block {offset // 512}")
        if size > UF2_PAYLOAD_MAX:
            raise ValueError(f"{source}: payload too large at block {offset // 512}")
        if family is None:
            family = block_family
        elif family != block_family:
            raise ValueError(f"{source}: mixed UF2 family IDs")

        blocks[address] = block[UF2_PAYLOAD_OFFSET : UF2_PAYLOAD_OFFSET + size]

    if not blocks:
        raise ValueError(f"{source}: no UF2 blocks")
    if family is not None and family != RP2040_FAMILY_ID:
        raise ValueError(f"{source}: UF2 family 0x{family:08x} is not RP2040")

    base = min(blocks)
    end = max(address + len(payload) for address, payload in blocks.items())
    image = bytearray(b"\xff" * (end - base))
    for address, payload in blocks.items():
        image[address - base : address - base + len(payload)] = payload

    destination.write_bytes(image)
    digest = hashlib.sha256(image).hexdigest()
    return base, len(image), digest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("uf2", type=Path, help="input UF2 file")
    parser.add_argument("binary", type=Path, help="output flat binary")
    args = parser.parse_args()

    base, size, digest = convert(args.uf2, args.binary)
    print(f"base=0x{base:08x} size={size} sha256={digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
