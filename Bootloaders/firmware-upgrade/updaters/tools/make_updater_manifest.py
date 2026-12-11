#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Add updater identity, entry vector and write-plan data to a manifest.

The host refuses to flash an updater whose SHA-256, target, embedded image
identity or write plan does not match this manifest.  This is build-time
metadata for the migration tool, not a signature.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

from make_image import parse_hex, read_word

# Page-aligned code windows each target may occupy.
FORBIDDEN = {
    "v3": [(0x0000, 0x8000), (0xA400, 0xAC00)],
    "v4": [(0x0400, 0x2000), (0x2A800, 0x2AC00)],
}


def used_pages(memory: dict[int, int]) -> list[int]:
    pages = set()
    for byte_address in memory:
        pages.add((byte_address // 2) // 0x400)
    return sorted(pages)


def entry(memory: dict[int, int], address: int) -> dict[str, object]:
    word0 = read_word(memory, address)
    word1 = read_word(memory, address + 2)
    if (word0.upper & 0x7F) != 0x04:
        raise ValueError(f"entry at {address:#06x} is not a GOTO")
    return {
        "address": f"0x{address:06X}",
        "target": f"0x{word0.value & 0xFFFF:06X}",
        "raw_hex": bytes((word0.low, word0.high, word0.upper,
                          word1.low, word1.high, word1.upper)).hex(),
    }


def build(target: str, hex_path: Path, image_manifest: Path, output: Path) -> dict[str, object]:
    memory = parse_hex(hex_path)
    # Page zero is the linker-generated reset/IVT page.  The host never
    # uploads it: the old bootloader already owns the reset vector and the
    # updater does not need the IVT.
    pages = [page for page in used_pages(memory) if page != 0]
    for page in pages:
        start = page * 0x400
        for low, high in FORBIDDEN[target]:
            if low <= start < high:
                raise ValueError(f"updater uses forbidden PC page {start:#06x}")
    if not pages:
        raise ValueError("updater HEX contains no data")
    image = json.loads(image_manifest.read_text(encoding="utf-8"))
    if image.get("target") != target:
        raise ValueError("image manifest target mismatch")
    entry_address = 0x2000 if target == "v4" else 0x0000
    manifest = {
        "schema": 1,
        "target": target,
        "updater_hex": hex_path.name,
        "updater_hex_sha256": hashlib.sha256(hex_path.read_bytes()).hexdigest(),
        "updater_pages": [f"0x{page * 0x400:06X}" for page in pages],
        "updater_code_start": f"0x{min(pages) * 0x400:06X}",
        "updater_code_end": f"0x{(max(pages) + 1) * 0x400:06X}",
        "entry": entry(memory, entry_address),
        "image": image,
    }
    if target == "v3":
        # The host copies these six canonical bytes, converted to the old
        # ds30 upper/low/high row order, to 0xA7FC.
        if entry_address != 0:
            raise ValueError("v3 entry address mismatch")
    output.write_text(json.dumps(manifest, indent=2) + "\n", encoding="ascii")
    return manifest


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", choices=("v3", "v4"), required=True)
    parser.add_argument("--hex", type=Path, required=True)
    parser.add_argument("--image-manifest", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    manifest = build(args.target, args.hex, args.image_manifest, args.out)
    print(f"{args.target}: updater {manifest['updater_hex_sha256'][:16]}..., "
          f"entry {manifest['entry']['target']}")


if __name__ == "__main__":
    main()
