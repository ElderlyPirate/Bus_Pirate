# SPDX-License-Identifier: Apache-2.0
"""No target access: catch the loader-vector overlay that breaks USB interrupts."""
import _path  # noqa: F401
from dataclasses import replace
from pathlib import Path
import tempfile
import unittest

from bp_bootloader_migrate.errors import ImageError
from bp_bootloader_migrate.hexfile import read_hex
from bp_bootloader_migrate.restore import compose_v4, verify_v4_restore, write_restore
from helpers import put_word, write_hex


class RestoreTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        loader, app = {}, {}
        for pc, value in ((0, 0x040400), (2, 0), (0x400, 0x123456),
                          (0x4C8, 0xFE0000), (0x1FF6, 0x0500),
                          (0x2ABFA, 0xFFFF), (0x2ABFC, 0x239E), (0x2ABFE, 0x3E7F)):
            put_word(loader, pc, value, value >> 8, value >> 16)
        for pc, value in ((0, 0x042000), (2, 0), (0x2000, 0x123456),
                          (0x10000, 0x654321), (0x2A7FE, 0xABCDEF)):
            put_word(app, pc, value, value >> 8, value >> 16)
        for pc in (4, 0x9C, 0x104, 0x19C):
            put_word(loader, pc, 0xC8, 4, 0)
            put_word(app, pc, 0x74, 0x23, 0)
        write_hex(self.root / "loader.hex", loader)
        write_hex(self.root / "app.hex", app)
        self.loader = read_hex(self.root / "loader.hex")
        self.app = read_hex(self.root / "app.hex")

    def test_application_vectors_and_loader_reset_are_both_preserved(self):
        result = compose_v4(self.loader, self.app)
        self.assertEqual(result.word(0).value, 0x040400)
        for pc in (4, 0x9C, 0x104, 0x19C):
            self.assertEqual(result.word(pc), self.app.word(pc))
        for pc in (0x400, 0x4C8, 0x1FF6, 0x2ABFA, 0x2ABFC, 0x2ABFE):
            self.assertEqual(result.word(pc), self.loader.word(pc))
        for pc in (0x2000, 0x10000, 0x2A7FE):
            self.assertEqual(result.word(pc), self.app.word(pc))

    def test_plain_loader_overlay_is_rejected(self):
        # This reproduces the faulty restore merge, not a loader-code change.
        bad = replace(self.app, memory=dict(self.app.memory) | dict(self.loader.memory))
        with self.assertRaisesRegex(ImageError, "PC 0x0004.*application"):
            verify_v4_restore(bad, self.loader, self.app)

    def test_every_region_is_compared_not_only_entry_words(self):
        good = compose_v4(self.loader, self.app)
        for pc in (0, 4, 0x104, 0x400, 0x1FF6, 0x2000, 0x10000, 0x2A7FE, 0x2ABFE):
            memory = dict(good.memory)
            memory[pc * 2] ^= 1
            with self.subTest(pc=pc), self.assertRaises(ImageError):
                verify_v4_restore(replace(good, memory=memory), self.loader, self.app)

    def test_rejects_bad_component_boundaries_configuration_and_vectors(self):
        for pc, value in ((0x200, 0x123456), (0x400, 0x123456), (0x2A800, 0x123456),
                          (0x2AC00, 0x123456), (0x2ABFE, 0x3E7E),
                          (0, 0x040400), (0x2000, 0xFFFFFF), (4, 0x4C8)):
            memory = dict(self.app.memory)
            put_word(memory, pc, value, value >> 8, value >> 16)
            with self.subTest(pc=pc), self.assertRaises(ImageError):
                compose_v4(self.loader, replace(self.app, memory=memory))

    def test_serialized_image_roundtrip_and_no_overwrite(self):
        good = compose_v4(self.loader, self.app)
        output = self.root / "restore.hex"
        write_restore(good, output)
        verify_v4_restore(read_hex(output), self.loader, self.app)
        with self.assertRaises(FileExistsError):
            write_restore(good, output)


if __name__ == "__main__":
    unittest.main()
