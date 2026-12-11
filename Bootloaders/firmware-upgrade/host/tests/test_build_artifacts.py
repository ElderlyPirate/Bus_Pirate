# SPDX-License-Identifier: Apache-2.0
"""Optional checks against the real updater builds in this worktree.

Skipped unless the updater Makefiles have run.  These tests are the bridge
between the XC16 build and the host's image/manifest logic.
"""
import _path  # noqa: F401
from pathlib import Path
import unittest

from bp_bootloader_migrate.hexfile import read_hex
from bp_bootloader_migrate.manifest import load_manifest
from bp_bootloader_migrate.plan import build_v3_plan, build_v4_plan

FIRMWARE_UPGRADE = Path(__file__).resolve().parents[2]
BOOTLOADERS = FIRMWARE_UPGRADE.parent
V3_MANIFEST = FIRMWARE_UPGRADE / "updaters" / "v3" / "build" / "manifest.json"
V4_MANIFEST = FIRMWARE_UPGRADE / "updaters" / "v4" / "build" / "manifest.json"
V3_LOADER = BOOTLOADERS / "v3" / "build" / "bpv3-bootloader.hex"
V4_LOADER = BOOTLOADERS / "v4" / "build" / "bpv4-bootloader.hex"

V3_HASH = "0e7550c46c24f300a4344316980a7fe76beda9be243237ee153b6e7571091e56"
V4_HASH = "14a7925fda1b67642a84c0b2b384a7297a293aaf9e019dbb8c19d41f976f4ce3"


class BuildArtifactTests(unittest.TestCase):
    @unittest.skipUnless(V3_MANIFEST.exists(), "build the V3 updater first")
    def test_v3_updater_matches_build_manifest(self) -> None:
        manifest = load_manifest(V3_MANIFEST)
        updater = read_hex(V3_MANIFEST.parent / "bp3-updater.hex")
        manifest.validate_updater(updater)
        plan = build_v3_plan(updater, manifest)
        self.assertEqual(manifest.image.loader_hex_sha256, V3_HASH)
        self.assertEqual(len(plan.expected_loader), 512 * 3)
        self.assertEqual(manifest.image.version, 0x0500)
        self.assertEqual(manifest.image.config.get("CONFIG2"), 0x799F)
        self.assertEqual(manifest.image.config.get("CONFIG1"), 0x3F7F)
        if V3_LOADER.exists():
            self.assertEqual(read_hex(V3_LOADER).sha256, V3_HASH)

    @unittest.skipUnless(V4_MANIFEST.exists(), "build the V4 updater first")
    def test_v4_updater_matches_build_manifest(self) -> None:
        manifest = load_manifest(V4_MANIFEST)
        updater = read_hex(V4_MANIFEST.parent / "bp4-updater.hex")
        manifest.validate_updater(updater)
        plan = build_v4_plan(updater, manifest)
        self.assertEqual(manifest.image.loader_hex_sha256, V4_HASH)
        self.assertEqual(len(plan.expected_loader), 0x0E00 * 3)
        self.assertEqual(manifest.image.version, 0x0500)
        self.assertEqual(manifest.image.config.get("CONFIG1"), 0x3E7F)
        self.assertEqual(manifest.image.config.get("CONFIG2"), 0x239E)
        self.assertEqual(manifest.image.config.get("CONFIG3"), 0xFFFF)
        if V4_LOADER.exists():
            self.assertEqual(read_hex(V4_LOADER).sha256, V4_HASH)


if __name__ == "__main__":
    unittest.main()
