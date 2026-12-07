# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Create a minimal STM32F103RBT6 flash test image.

The image is one 1 KiB flash page:

- initial SP = 0x20005000 (top of the 20 KiB SRAM)
- reset vector = 0x08000101 (Thumb)
- 0x08000100: ``b .`` (0xE7FE)
- remaining bytes 0xFF

It does not initialise clocks or peripherals.  It exists only to prove that
the SWD probe can erase, program, verify and boot a real STM32F103 target.
"""

from __future__ import annotations

import argparse
import hashlib
import struct
from pathlib import Path

IMAGE_SIZE = 0x400
INITIAL_SP = 0x20005000
RESET_VECTOR = 0x08000101
LOOP_ADDRESS = 0x08000100
THUMB_LOOP = b"\xfe\xe7"  # b .


def build_image() -> bytes:
    image = bytearray(b"\xff" * IMAGE_SIZE)
    struct.pack_into("<I", image, 0x00, INITIAL_SP)
    struct.pack_into("<I", image, 0x04, RESET_VECTOR)
    image[0x100:0x102] = THUMB_LOOP
    return bytes(image)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="output .bin path")
    args = parser.parse_args()

    image = build_image()
    args.output.write_bytes(image)
    print(
        f"wrote {args.output} size={len(image)} "
        f"sp=0x{INITIAL_SP:08x} reset=0x{RESET_VECTOR:08x} "
        f"loop=0x{LOOP_ADDRESS:08x} sha256={hashlib.sha256(image).hexdigest()}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
