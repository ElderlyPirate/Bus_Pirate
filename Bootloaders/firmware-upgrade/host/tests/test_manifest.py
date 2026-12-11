# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import json
import tempfile
import unittest
from pathlib import Path

from bp_bootloader_migrate.errors import ManifestError
from bp_bootloader_migrate.hexfile import read_hex
from bp_bootloader_migrate.manifest import expected_loader_image, load_manifest

from helpers import (
    make_v3_updater, make_v4_updater, synthetic_loader, synthetic_v3_loader,
)


class ManifestTests(unittest.TestCase):
    def test_v3_manifest_and_embedded_image(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v3_updater(Path(temp))
            updater = read_hex(updater_path)
            manifest = load_manifest(manifest_path)
            manifest.validate_updater(updater)
            expected = expected_loader_image(updater, manifest)
            _, _, canonical = synthetic_v3_loader()
            self.assertEqual(expected, canonical)
            self.assertEqual(manifest.image.version, 0x0500)
            self.assertEqual(manifest.entry.target, 0x8000)
            self.assertEqual(manifest.entry.ds30_bytes,
                             bytes((0x04, 0x00, 0x80, 0x00, 0x00, 0x00)))

    def test_v4_manifest_and_embedded_image(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v4_updater(Path(temp))
            updater = read_hex(updater_path)
            manifest = load_manifest(manifest_path)
            manifest.validate_updater(updater)
            expected = expected_loader_image(updater, manifest)
            _, _, canonical = synthetic_loader(0x0E00)
            self.assertEqual(expected, canonical)
            self.assertEqual(manifest.entry.target, 0x2400)

    def test_crc_mismatch_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v3_updater(Path(temp))
            data = json.loads(manifest_path.read_text(encoding="utf-8"))
            data["image"]["image_crc32"] = "0x00000000"
            manifest_path.write_text(json.dumps(data), encoding="utf-8")
            updater = read_hex(updater_path)
            manifest = load_manifest(manifest_path)
            with self.assertRaises(ManifestError):
                expected_loader_image(updater, manifest)

    def test_hex_hash_mismatch_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater_path, manifest_path = make_v3_updater(Path(temp))
            updater_path.write_text(updater_path.read_text() + "\n",
                                    encoding="ascii")
            # Appending whitespace changes the file hash but not the image.
            updater = read_hex(updater_path)
            manifest = load_manifest(manifest_path)
            with self.assertRaises(ManifestError):
                manifest.validate_updater(updater)


if __name__ == "__main__":
    unittest.main()
