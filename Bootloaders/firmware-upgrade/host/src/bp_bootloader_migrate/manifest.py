# SPDX-License-Identifier: Apache-2.0
"""Build-manifest checks and embedded-loader reconstruction."""
from __future__ import annotations

from dataclasses import dataclass
import json
from pathlib import Path
import zlib

from .errors import ManifestError
from .hexfile import HexImage


def _int(value: object, name: str) -> int:
    if type(value) is int:
        return value
    if isinstance(value, str):
        try:
            return int(value, 0)
        except ValueError as exc:
            raise ManifestError(f"{name} is not an integer: {value!r}") from exc
    raise ManifestError(f"{name} is not an integer: {value!r}")


@dataclass(frozen=True)
class ImageManifest:
    target: str
    loader_hex_sha256: str
    region_start: int
    region_words: int
    region_pages: int
    version: int
    config: dict[str, int]
    image_crc32: int
    array_low: int
    array_upper: int

    @property
    def region_bytes(self) -> int:
        return self.region_words * 3


@dataclass(frozen=True)
class EntryVector:
    address: int
    target: int
    raw: bytes

    @property
    def ds30_bytes(self) -> bytes:
        """Six canonical bytes -> two ``upper, low, high`` instructions."""
        if len(self.raw) != 6:
            raise ManifestError("entry vector must be six bytes")
        first = bytes((self.raw[2], self.raw[0], self.raw[1]))
        second = bytes((self.raw[5], self.raw[3], self.raw[4]))
        return first + second


@dataclass(frozen=True)
class UpdaterManifest:
    target: str
    updater_hex_sha256: str
    updater_pages: tuple[int, ...]
    entry: EntryVector
    image: ImageManifest
    path: Path

    def validate_updater(self, updater: HexImage) -> None:
        if self.target != self.image.target:
            raise ManifestError("manifest target is inconsistent")
        expected = {"v3": (0xA800, 512, 1, 0), "v4": (0x400, 3584, 7, 0x2000)}
        if self.target not in expected:
            raise ManifestError("unsupported updater target")
        start, words, pages_count, entry_address = expected[self.target]
        if ((self.image.region_start, self.image.region_words, self.image.region_pages)
                != (start, words, pages_count) or self.image.version != 0x0500):
            raise ManifestError("manifest loader geometry/version differs from target")
        if self.entry.address != entry_address:
            raise ManifestError("manifest entry address differs from target")
        if updater.sha256 != self.updater_hex_sha256:
            raise ManifestError(
                "updater HEX hash does not match the build manifest; rebuild it")
        pages = {page * 0x400 for page in self.updater_pages}
        actual = {page * 0x400 for page in updater.used_pc_pages()
                  if page * 0x400 != 0}
        if pages != actual:
            raise ManifestError(
                f"updater page list does not match the HEX: "
                f"manifest={sorted(map(hex, pages))} hex={sorted(map(hex, actual))}")
        if len(self.entry.raw) != 6:
            raise ManifestError("entry vector must be six bytes")
        word0 = updater.word(self.entry.address)
        word1 = updater.word(self.entry.address + 2)
        if ((word0.value, word1.value) !=
                (0x040000 | (self.entry.target & 0xFFFF), self.entry.target >> 16)):
            raise ManifestError("entry target does not match the updater HEX")
        if self.entry.raw != word0.canonical + word1.canonical:
            raise ManifestError("entry bytes do not match the updater HEX")


def _parse_image(data: object) -> ImageManifest:
    if not isinstance(data, dict):
        raise ManifestError("manifest image section is missing")
    config_raw = data.get("config", {})
    if not isinstance(config_raw, dict):
        raise ManifestError("manifest image config is malformed")
    config = {str(name): _int(value, f"config {name}")
              for name, value in config_raw.items()}
    return ImageManifest(
        target=str(data["target"]),
        loader_hex_sha256=str(data["loader_hex_sha256"]),
        region_start=_int(data["region_start"], "region_start"),
        region_words=_int(data["region_words"], "region_words"),
        region_pages=_int(data["region_pages"], "region_pages"),
        version=_int(data["version"], "version"),
        config=config,
        image_crc32=_int(data["image_crc32"], "image_crc32"),
        array_low=_int(data["array_low"], "array_low"),
        array_upper=_int(data["array_upper"], "array_upper"),
    )


def _parse_entry(data: object) -> EntryVector:
    if not isinstance(data, dict):
        raise ManifestError("manifest entry section is missing")
    try:
        raw = bytes.fromhex(str(data["raw_hex"]))
    except ValueError as exc:
        raise ManifestError("manifest entry raw_hex is malformed") from exc
    return EntryVector(
        address=_int(data["address"], "entry address"),
        target=_int(data["target"], "entry target"),
        raw=raw,
    )


def load_manifest(path: Path) -> UpdaterManifest:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ManifestError(f"cannot read manifest {path}: {exc}") from exc
    if not isinstance(data, dict):
        raise ManifestError("manifest root must be an object")
    if type(data.get("schema")) is not int or data["schema"] != 1:
        raise ManifestError("unsupported manifest schema")
    try:
        image = _parse_image(data.get("image"))
        entry = _parse_entry(data.get("entry"))
    except (KeyError, TypeError) as exc:
        raise ManifestError(f"missing or malformed manifest field: {exc}") from exc
    pages_raw = data.get("updater_pages", [])
    if not isinstance(pages_raw, list):
        raise ManifestError("updater_pages must be a list")
    addresses = tuple(_int(page, "updater page") for page in pages_raw)
    if any(address < 0 or address % 0x400 for address in addresses):
        raise ManifestError("updater pages must be nonnegative and page-aligned")
    if len(set(addresses)) != len(addresses):
        raise ManifestError("duplicate updater pages")
    pages = tuple(address // 0x400 for address in addresses)
    target = str(data.get("target", ""))
    if target not in ("v3", "v4"):
        raise ManifestError(f"unknown manifest target {target!r}")
    return UpdaterManifest(
        target=target,
        updater_hex_sha256=str(data.get("updater_hex_sha256", "")),
        updater_pages=tuple(sorted(pages)),
        entry=entry,
        image=image,
        path=path,
    )


def expected_loader_image(updater: HexImage, manifest: UpdaterManifest) -> bytes:
    """Reconstruct the embedded loader from the updater's own arrays.

    The generated arrays are one program word per entry: ``loader_low[i]`` is
    a 16-bit low word and ``loader_upper[i]`` is an 8-bit upper byte.  Their
    CRC is checked against the build manifest before the bytes are trusted.
    """
    image = manifest.image
    low_base = image.array_low
    upper_base = image.array_upper
    canonical = bytearray()
    for index in range(image.region_words):
        low_word = updater.word(low_base + 2 * index).value & 0xFFFF
        upper = updater.word(upper_base + 2 * index).value & 0xFF
        canonical += bytes((low_word & 0xFF, (low_word >> 8) & 0xFF, upper))
    if zlib.crc32(canonical) & 0xFFFFFFFF != image.image_crc32:
        raise ManifestError(
            "embedded loader image CRC does not match the build manifest")
    return bytes(canonical)
