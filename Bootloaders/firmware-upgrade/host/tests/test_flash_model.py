# SPDX-License-Identifier: Apache-2.0
"""Data-flow flash simulation for the two migration plans.

This is not an electrical/timing model.  It applies the host's exact ds30 row
encoding to a word-addressed flash image, then applies the updater's documented
loader-page operations, and checks the final bytes and preserved regions.
"""
import _path  # noqa: F401
import tempfile
import unittest
from pathlib import Path

from bp_bootloader_migrate.hexfile import read_hex
from bp_bootloader_migrate.manifest import load_manifest
from bp_bootloader_migrate.plan import MigrationPlan, build_v3_plan, build_v4_plan

from helpers import make_v3_updater, make_v4_updater


def ds30_row_to_words(row: bytes) -> list[int]:
    assert len(row) == 192
    words = []
    for index in range(64):
        upper, low, high = row[3 * index:3 * index + 3]
        words.append(low | (high << 8) | (upper << 16))
    return words


def canonical_to_words(data: bytes) -> list[int]:
    assert len(data) % 3 == 0
    words = []
    for index in range(0, len(data), 3):
        low, high, upper = data[index:index + 3]
        words.append(low | (high << 8) | (upper << 16))
    return words


def apply_plan(flash: dict[int, int], plan: MigrationPlan) -> None:
    for page in plan.pages:
        for row_index, row in enumerate(page.rows):
            words = ds30_row_to_words(row)
            base = page.address + row_index * 0x80
            for index, word in enumerate(words):
                flash[base + 2 * index] = word


class FlashModelTests(unittest.TestCase):
    def test_v3_end_state(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v3_updater(Path(temp))
            plan = build_v3_plan(read_hex(updater_path),
                                 load_manifest(manifest_path))
        flash = {pc: 0xFFFFFF for pc in range(0xAC00)}
        # Old loader page plus a configuration sentinel.
        for pc in range(0xA800, 0xAC00, 2):
            flash[pc] = 0x112233
        flash[0xABFC] = 0xAAAA
        flash[0xABFE] = 0xBBBB
        apply_plan(flash, plan)

        # Updater: replace the loader page, blank the entry page, commit GOTO.
        for index, word in enumerate(canonical_to_words(plan.expected_loader)):
            flash[0xA800 + 2 * index] = word
        for pc in range(0xA400, 0xA800, 2):
            flash[pc] = 0xFFFFFF
        flash[0x0000] = 0x04A800

        expected = canonical_to_words(plan.expected_loader)
        for index, word in enumerate(expected):
            self.assertEqual(flash[0xA800 + 2 * index], word)
        self.assertEqual(flash[0xA7FC], 0xFFFFFF)
        self.assertEqual(flash[0x0000], 0x04A800)
        self.assertEqual(flash[0xABFC], plan.manifest.image.config["CONFIG2"])
        self.assertEqual(flash[0xABFE], plan.manifest.image.config["CONFIG1"])

    def test_v4_end_state_and_config_preserved(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v4_updater(Path(temp))
            plan = build_v4_plan(read_hex(updater_path),
                                 load_manifest(manifest_path))
        flash = {pc: 0xFFFFFF for pc in range(0x2AC00)}
        flash[0x0000] = 0x040400
        flash[0x2000] = 0x112233                 # old application entry
        for pc in range(0x0400, 0x2000, 2):
            flash[pc] = 0x445566                 # old loader
        flash[0x2ABFA] = 0xDEAD                  # configuration sentinel
        flash[0x2ABFC] = 0x239E
        flash[0x2ABFE] = 0x3E7F
        apply_plan(flash, plan)

        # Updater: replace the loader window and blank the entry page.
        for index, word in enumerate(canonical_to_words(plan.expected_loader)):
            flash[0x0400 + 2 * index] = word
        for pc in range(0x2000, 0x2400, 2):
            flash[pc] = 0xFFFFFF

        expected = canonical_to_words(plan.expected_loader)
        for index, word in enumerate(expected):
            self.assertEqual(flash[0x0400 + 2 * index], word)
        self.assertEqual(flash[0x2000], 0xFFFFFF)
        self.assertEqual(flash[0x0000], 0x040400)
        self.assertEqual(flash[0x2ABFA], 0xDEAD)
        self.assertEqual(flash[0x2ABFC], 0x239E)
        self.assertEqual(flash[0x2ABFE], 0x3E7F)


if __name__ == "__main__":
    unittest.main()
