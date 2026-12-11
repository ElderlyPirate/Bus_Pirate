# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import tempfile
import unittest
from pathlib import Path

from bp_bootloader_migrate.errors import ImageError, ManifestError
from bp_bootloader_migrate.hexfile import read_hex
from bp_bootloader_migrate.manifest import load_manifest
from bp_bootloader_migrate.plan import build_plan, build_v3_plan, build_v4_plan

from helpers import make_v3_updater, make_v4_updater


class PlanTests(unittest.TestCase):
    def test_v3_plan_order_and_entry(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v3_updater(Path(temp))
            plan = build_v3_plan(read_hex(updater_path),
                                 load_manifest(manifest_path))
            self.assertEqual([page.address for page in plan.pages],
                             [0x8000, 0x9000, 0x9800, 0xA400])
            self.assertEqual(plan.pages[-1].kind, "entry")
            entry_row = plan.pages[-1].rows[7]
            self.assertEqual(entry_row[186:192],
                             bytes((0x04, 0x00, 0x80, 0x00, 0x00, 0x00)))
            self.assertEqual(len(plan.expected_loader), 512 * 3)
            self.assertNotIn(0x0000, [page.address for page in plan.pages])
            self.assertNotIn(0xA800, [page.address for page in plan.pages])

    def test_v4_plan_order_and_entry(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v4_updater(Path(temp))
            plan = build_v4_plan(read_hex(updater_path),
                                 load_manifest(manifest_path))
            self.assertEqual(plan.pages[0].address, 0x2000)
            self.assertEqual(plan.pages[0].kind, "blank")
            self.assertEqual(plan.pages[-1].address, 0x2000)
            self.assertEqual(plan.pages[-1].kind, "entry")
            self.assertEqual(plan.pages[-1].rows[0][:6],
                             bytes((0x04, 0x00, 0x24, 0x00, 0x00, 0x00)))
            addresses = [page.address for page in plan.pages]
            self.assertNotIn(0x0400, addresses)
            self.assertNotIn(0x2A800, addresses)
            self.assertEqual(len(plan.expected_loader), 0x0E00 * 3)

    def test_v3_rejects_loader_page_data(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v3_updater(
                Path(temp), extra_words=[(0xA800, 0x34, 0x12, 0x00)])
            with self.assertRaises(ImageError):
                build_v3_plan(read_hex(updater_path),
                              load_manifest(manifest_path))

    def test_v4_rejects_loader_page_data(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v4_updater(
                Path(temp), extra_words=[(0x0400, 0x34, 0x12, 0x00)])
            with self.assertRaises(ImageError):
                build_v4_plan(read_hex(updater_path),
                              load_manifest(manifest_path))

    def test_target_mismatch_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            v3_path, _ = make_v3_updater(Path(temp))
            _, v4_manifest = make_v4_updater(Path(temp) / "v4")
            with self.assertRaises((ManifestError, ImageError)):
                build_plan(read_hex(v3_path), load_manifest(v4_manifest))


if __name__ == "__main__":
    unittest.main()
