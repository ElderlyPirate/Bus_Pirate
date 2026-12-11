# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import tempfile
import unittest
from pathlib import Path

from bp_bootloader_migrate.errors import ImageError
from bp_bootloader_migrate.hexfile import read_hex

from helpers import put_word, write_hex


class HexFileTests(unittest.TestCase):
    def test_extended_linear_and_ds30_order(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "image.hex"
            memory: dict[int, int] = {}
            put_word(memory, 0x8000, 0x34, 0x12, 0x56)
            put_word(memory, 0x8002, 0x78, 0x56, 0x00)
            write_hex(path, memory)
            image = read_hex(path)
            word = image.word(0x8000)
            self.assertEqual(word.value, 0x561234)
            self.assertEqual(word.canonical, bytes((0x34, 0x12, 0x56)))
            self.assertEqual(word.ds30, bytes((0x56, 0x34, 0x12)))
            self.assertEqual(image.ds30_row(0x8000)[:6],
                             bytes((0x56, 0x34, 0x12, 0x00, 0x78, 0x56)))
            self.assertEqual(image.used_pc_pages(), [0x20])

    def test_bad_checksum_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "bad.hex"
            path.write_text(":0400000001020304F0\n:00000001FF\n", encoding="ascii")
            with self.assertRaises(ImageError):
                read_hex(path)

    def test_missing_eof_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "noeof.hex"
            path.write_text(":0400000001020304F2\n", encoding="ascii")
            with self.assertRaises(ImageError):
                read_hex(path)

    def test_overlap_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "overlap.hex"
            path.write_text(
                ":0400000001020304F2\n:0400000001020304F2\n:00000001FF\n",
                encoding="ascii")
            with self.assertRaises(ImageError):
                read_hex(path)

    def test_invalid_phantom_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "phantom.hex"
            memory: dict[int, int] = {}
            put_word(memory, 0x8000, 0x34, 0x12, 0x56, phantom=0x7E)
            write_hex(path, memory)
            image = read_hex(path)
            with self.assertRaises(ImageError):
                image.word(0x8000)


if __name__ == "__main__":
    unittest.main()
