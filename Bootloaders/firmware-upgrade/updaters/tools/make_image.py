#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Generate the embedded loader image C arrays for a firmware-upgrade updater.

The generated data belongs to the bootloader image it embeds.  V3 embeds the
GPL-3.0-or-later P24QP loader image; V4 embeds the CC0/Apache-2.0/CC-BY-3.0
DFU loader image. See ../../../v3/COPYING.txt, ../../../v4/COPYING-USB.txt
and ../../../NOTICE.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from dataclasses import dataclass
from pathlib import Path
import zlib

TARGETS = {
    "v3": {
        "start": 0xA800,
        "words": 512,
        "pages": 1,
        "array_low": 0x9000,
        "array_upper": 0x9800,
        "version_address": 0xABFA,
        "config": {0xABFC: "CONFIG2", 0xABFE: "CONFIG1"},
        "license": "GPL-3.0-or-later embedded loader; see ../../../../v3/COPYING.txt and ../../../../NOTICE",
    },
    "v4": {
        "start": 0x0400,
        "words": 0x0E00,
        "pages": 7,
        "array_low": 0x4000,
        "array_upper": 0x6000,
        "version_address": 0x1FF6,
        "config": {0x2ABFA: "CONFIG3", 0x2ABFC: "CONFIG2", 0x2ABFE: "CONFIG1"},
        "license": "CC0-1.0/Apache-2.0/CC-BY-3.0 embedded loader; see ../../../../v4/COPYING-USB.txt and ../../../../NOTICE",
    },
}


def parse_hex(path: Path) -> dict[int, int]:
    """Strict Intel HEX reader keyed by byte address.  No outside imports."""
    memory: dict[int, int] = {}
    base = 0
    seen_eof = False
    for line_number, line in enumerate(path.read_text(encoding="ascii").splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        if seen_eof:
            raise ValueError(f"{path}: data after EOF at line {line_number}")
        if not line.startswith(":"):
            raise ValueError(f"{path}: no record marker at line {line_number}")
        try:
            record = bytes.fromhex(line[1:])
        except ValueError as exc:
            raise ValueError(f"{path}: invalid hex at line {line_number}") from exc
        if len(record) < 5 or len(record) != record[0] + 5:
            raise ValueError(f"{path}: bad record length at line {line_number}")
        if sum(record) & 0xFF:
            raise ValueError(f"{path}: bad checksum at line {line_number}")
        length = record[0]
        address = (record[1] << 8) | record[2]
        kind = record[3]
        payload = record[4:4 + length]
        if kind == 0x00:
            absolute = base + address
            for offset, value in enumerate(payload):
                if absolute + offset in memory:
                    raise ValueError(f"{path}: overlapping record at line {line_number}")
                memory[absolute + offset] = value
        elif kind == 0x01:
            if length or address:
                raise ValueError(f"{path}: malformed EOF at line {line_number}")
            seen_eof = True
        elif kind == 0x04:
            if length != 2 or address:
                raise ValueError(f"{path}: malformed extended address at line {line_number}")
            base = int.from_bytes(payload, "big") << 16
        else:
            raise ValueError(f"{path}: unsupported record type {kind:#04x}")
    if not seen_eof:
        raise ValueError(f"{path}: missing EOF record")
    return memory


@dataclass(frozen=True)
class Word:
    low: int
    high: int
    upper: int

    @property
    def value(self) -> int:
        return self.low | (self.high << 8) | (self.upper << 16)


def read_word(memory: dict[int, int], pc_address: int) -> Word:
    byte_address = pc_address * 2
    raw = [memory.get(byte_address + offset, 0xFF) for offset in range(4)]
    if raw[3] not in (0x00, 0xFF):
        raise ValueError(f"invalid phantom byte at PC {pc_address:#06x}: {raw[3]:#04x}")
    return Word(raw[0], raw[1], raw[2])


def c_array(name: str, address: int, values: list[int]) -> str:
    lines = [
        f"const uint16_t {name}[{len(values)}]"
        f" __attribute__((space(prog), address(0x{address:04X}))) = {{"
    ]
    for index in range(0, len(values), 8):
        chunk = ", ".join(f"0x{value:04X}u" for value in values[index:index + 8])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)


def build(target: str, hex_path: Path, output: Path) -> dict[str, object]:
    spec = TARGETS[target]
    memory = parse_hex(hex_path)
    start = int(spec["start"])
    words = int(spec["words"])
    pages = int(spec["pages"])
    if words != pages * 512:
        raise ValueError("image word count must be whole 512-word pages")
    image: list[Word] = []
    for index in range(words):
        word = read_word(memory, start + 2 * index)
        if word.value == 0xFFFFFF and word.high != 0xFF:
            raise ValueError(f"noncanonical blank word at PC {start + 2 * index:#06x}")
        image.append(word)

    version = read_word(memory, int(spec["version_address"]))
    configs: dict[str, int] = {}
    for address, name in dict(spec["config"]).items():
        configs[name] = read_word(memory, int(address)).value

    # The updater's CRC is over the canonical low/high/upper bytes, in the
    # same order the C runtime reads them from the two program arrays.
    canonical = b"".join(bytes((word.low, word.high, word.upper))
                         for word in image)
    crc = zlib.crc32(canonical) & 0xFFFFFFFF

    output.mkdir(parents=True, exist_ok=True)
    # loader_low is the 16-bit low program word; loader_upper is the upper
    # byte (0..255) of the same 24-bit instruction.
    low_values = [word.low | (word.high << 8) for word in image]
    upper_values = [word.upper for word in image]
    source = "/* Generated by tools/make_image.py. Do not edit.\n"
    source += f" * Embedded loader license: {spec['license']}\n */\n"
    source += "#include <xc.h>\n#include <stdint.h>\n\n"
    source += c_array("loader_low", int(spec["array_low"]), low_values) + "\n\n"
    source += c_array("loader_upper", int(spec["array_upper"]), upper_values) + "\n"
    (output / "image_data.c").write_text(source, encoding="ascii")

    meta = [
        "/* Generated by tools/make_image.py. Do not edit.",
        f" * Embedded loader license: {spec['license']}",
        " */",
        "#ifndef BP_UPGRADE_IMAGE_META_H",
        "#define BP_UPGRADE_IMAGE_META_H",
        "",
        f"#define LOADER_REGION_START 0x{start:04X}u",
        f"#define LOADER_ARRAY_LOW_ADDRESS 0x{int(spec['array_low']):04X}u",
        f"#define LOADER_ARRAY_UPPER_ADDRESS 0x{int(spec['array_upper']):04X}u",
        f"#define LOADER_IMAGE_WORDS {words}u",
        f"#define LOADER_IMAGE_PAGES {pages}u",
        f"#define LOADER_VERSION 0x{version.value:04X}u",
        f"#define LOADER_IMAGE_CRC32 0x{crc:08X}u",
    ]
    for name, value in configs.items():
        meta.append(f"#define LOADER_{name} 0x{value:04X}u")
    meta += ["", "#endif", ""]
    (output / "image_meta.h").write_text("\n".join(meta), encoding="ascii")

    manifest: dict[str, object] = {
        "target": target,
        "loader_hex": str(hex_path),
        "loader_hex_sha256": hashlib.sha256(hex_path.read_bytes()).hexdigest(),
        "region_start": start,
        "region_words": words,
        "region_pages": pages,
        "region_end_exclusive": start + 2 * words,
        "version": f"0x{version.value:04X}",
        "config": {name: f"0x{value:04X}" for name, value in configs.items()},
        "image_crc32": f"0x{crc:08X}",
        "array_low": f"0x{int(spec['array_low']):04X}",
        "array_upper": f"0x{int(spec['array_upper']):04X}",
    }
    (output / "image_manifest.json").write_text(json.dumps(manifest, indent=2) + "\n",
                                                 encoding="ascii")
    return manifest


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", choices=sorted(TARGETS), required=True)
    parser.add_argument("--hex", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    manifest = build(args.target, args.hex, args.out)
    print(f"{args.target}: {manifest['region_words']} words, "
          f"version {manifest['version']}, image CRC {manifest['image_crc32']}")


if __name__ == "__main__":
    main()
