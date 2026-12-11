# SPDX-License-Identifier: Apache-2.0
"""Safe write plans for the two legacy-bootloader migrations.

The plans deliberately omit the reset/IVT page.  The legacy loader already
owns the reset vector; the updater app does not need the IVT.  For V3 the old
loader's timeout jumps through 0xA7FC, so the host writes a relocated copy of
the updater's reset GOTO there last.  For V4 the legacy loader enters 0x2000,
so the host blanks that page first and writes the updater trampoline last.
"""
from __future__ import annotations

from dataclasses import dataclass

from .errors import ImageError
from .hexfile import HexImage
from .manifest import UpdaterManifest, expected_loader_image

BLANK_ROW = bytes((0xFF,)) * 192


@dataclass(frozen=True)
class WritePage:
    address: int
    rows: tuple[bytes, ...]
    label: str
    kind: str = "code"


@dataclass(frozen=True)
class MigrationPlan:
    target: str
    pages: tuple[WritePage, ...]
    entry_target: int
    expected_loader: bytes
    manifest: UpdaterManifest
    notes: tuple[str, ...]

    @property
    def row_count(self) -> int:
        return sum(len(page.rows) for page in self.pages)

    @property
    def byte_count(self) -> int:
        return self.row_count * 192


def _blank_page(address: int, label: str, kind: str) -> WritePage:
    return WritePage(address, (BLANK_ROW,) * 8, label, kind)


def _validate_no_loader_data(updater: HexImage, low: int, high: int,
                             description: str) -> None:
    for page in updater.used_pc_pages():
        address = page * 0x400
        if low <= address < high:
            raise ImageError(
                f"updater contains data in {description} at {address:#06x}; "
                "refusing to flash a mismatched image")


def build_v3_plan(updater: HexImage, manifest: UpdaterManifest) -> MigrationPlan:
    if manifest.target != "v3":
        raise ImageError("a V3 board needs a V3 updater")
    manifest.validate_updater(updater)
    expected = expected_loader_image(updater, manifest)

    _validate_no_loader_data(updater, 0xA400, 0xAC00,
                             "the application-entry/loader/configuration pages")
    # Page zero is the linker-generated reset/IVT page and is intentionally
    # skipped.  No other page below the updater is allowed.
    for page in updater.used_pc_pages():
        address = page * 0x400
        if 0x0400 <= address < 0x8000:
            raise ImageError(
                f"updater contains unexpected data at {address:#06x}")
    code_pages = [page * 0x400 for page in updater.used_pc_pages()
                  if 0x8000 <= page * 0x400 < 0xA400]
    if not code_pages:
        raise ImageError("updater has no code in 0x8000..0xA3FF")

    target = manifest.entry.target
    if not 0x8000 <= target < 0xA400 or target & 1:
        raise ImageError(
            f"V3 updater entry {target:#06x} is not a valid application address")

    pages = [WritePage(address, updater.page_rows(address),
                       f"updater code page {address:#06x}")
             for address in code_pages]

    rows = [bytearray(BLANK_ROW) for _ in range(8)]
    instruction = (0xA7FC - 0xA780) // 2
    offset = instruction * 3
    rows[7][offset:offset + 6] = manifest.entry.ds30_bytes
    pages.append(WritePage(0xA400, tuple(bytes(row) for row in rows),
                           "relocated legacy application entry", "entry"))

    return MigrationPlan(
        target="v3",
        pages=tuple(pages),
        entry_target=target,
        expected_loader=expected,
        manifest=manifest,
        notes=(
            "The reset/IVT page at 0x0000 is not uploaded; the legacy loader "
            "already owns it and the updater does not need the IVT.",
            "Code pages are written first and the 0xA400 entry page last so an "
            "interrupted upload leaves a usable retry path.",
            "After the upload the legacy loader times out and starts the updater; "
            "the host must then send the GO frame.",
            "The updater rewrites the whole 0xA800 loader page including "
            "configuration, then blanks 0xA7FC and commits the new reset GOTO.",
        ),
    )


def build_v4_plan(updater: HexImage, manifest: UpdaterManifest) -> MigrationPlan:
    if manifest.target != "v4":
        raise ImageError("a V4 board needs a V4 updater")
    manifest.validate_updater(updater)
    expected = expected_loader_image(updater, manifest)

    _validate_no_loader_data(updater, 0x0400, 0x2000,
                             "the legacy/new loader window")
    _validate_no_loader_data(updater, 0x2A800, 0x2AC00,
                             "the protected configuration page")
    used = [page * 0x400 for page in updater.used_pc_pages()]
    code_pages = [address for address in used if 0x2400 <= address < 0x2A800]
    if not code_pages:
        raise ImageError("updater has no code in 0x2400..0x2A7FF")

    target = manifest.entry.target
    if not 0x2400 <= target < 0x2A800 or target & 1:
        raise ImageError(
            f"V4 updater entry {target:#06x} is not a valid application address")
    if updater.used_pc_pages() and 0x2000 // 0x400 not in updater.used_pc_pages():
        raise ImageError("V4 updater has no 0x2000 entry trampoline")

    pages = [
        _blank_page(0x2000, "blank legacy application entry", "blank"),
    ]
    pages += [WritePage(address, updater.page_rows(address),
                        f"updater code page {address:#06x}")
              for address in code_pages]
    pages.append(WritePage(0x2000, updater.page_rows(0x2000),
                           "updater entry trampoline", "entry"))

    return MigrationPlan(
        target="v4",
        pages=tuple(pages),
        entry_target=target,
        expected_loader=expected,
        manifest=manifest,
        notes=(
            "The 0x2000 entry page is blanked first so an interrupted transfer "
            "leaves the legacy loader resident.",
            "The reset/IVT page at 0x0000 is not uploaded; its reset GOTO "
            "already points at the 0x0400 loader window.",
            "The protected configuration page at 0x2A800 is never touched.",
            "The updater replaces 0x0400..0x1FFF, verifies it, then blanks "
            "0x2000 so the new DFU loader stays resident.",
        ),
    )


def build_plan(updater: HexImage, manifest: UpdaterManifest) -> MigrationPlan:
    if manifest.target == "v3":
        return build_v3_plan(updater, manifest)
    if manifest.target == "v4":
        return build_v4_plan(updater, manifest)
    raise ImageError(f"unknown target {manifest.target!r}")


def describe_plan(plan: MigrationPlan) -> str:
    lines = [
        f"target: {plan.target}",
        f"entry target: {plan.entry_target:#06x}",
        f"pages: {len(plan.pages)}",
        f"rows: {plan.row_count}",
        f"ds30 bytes: {plan.byte_count}",
        f"embedded loader bytes: {len(plan.expected_loader)}",
        "write order:",
    ]
    for page in plan.pages:
        lines.append(f"  {page.address:#06x}  {page.kind:5s}  {page.label}")
    lines.append("notes:")
    lines.extend(f"  - {note}" for note in plan.notes)
    return "\n".join(lines)
