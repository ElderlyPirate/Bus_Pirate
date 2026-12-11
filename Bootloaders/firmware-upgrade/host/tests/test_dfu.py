# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import unittest

from bp_bootloader_migrate.dfu import (
    APP_ENTRY_RAW, APP_REGION_BYTES, LOADER_RAW_START,
    parse_listing, verify_app_region,
)
from bp_bootloader_migrate.errors import VerificationError


class DfuTests(unittest.TestCase):
    def test_parse_listing(self) -> None:
        text = (
            'Found DFU: [04d8:faff] ver=0500, devnum=7, cfg=1, intf=0, '
            'path="1-1", alt=0, name="@Flash", serial="BP4DFU50"\n'
            'Found Runtime: [04d8:fb00] ver=0100, devnum=8, cfg=1, intf=2, '
            'path="1-1", alt=0, name="CDC"\n')
        devices = parse_listing(text)
        self.assertEqual(len(devices), 1)
        self.assertTrue(devices[0].is_bpv4_loader)
        self.assertEqual(devices[0].version, 0x0500)
        self.assertEqual(devices[0].serial, "BP4DFU50")

    def test_verify_app_region(self) -> None:
        blank = b"\xFF\xFF\xFF\x00" * (APP_REGION_BYTES // 4)
        self.assertEqual(verify_app_region(blank), (True, True))
        data = bytearray(blank)
        data[LOADER_RAW_START] = 0
        self.assertEqual(verify_app_region(bytes(data)), (False, True))
        data = bytearray(blank)
        data[APP_ENTRY_RAW] = 0
        self.assertEqual(verify_app_region(bytes(data)), (True, False))

    def test_flat_ff_is_not_canonical(self) -> None:
        # A flat 0xFF file is wrong because the phantom byte must be 0.
        data = b"\xFF" * APP_REGION_BYTES
        self.assertEqual(verify_app_region(data), (False, False))

    def test_wrong_upload_length(self) -> None:
        with self.assertRaises(VerificationError):
            verify_app_region(b"\xFF" * 100)


if __name__ == "__main__":
    unittest.main()
