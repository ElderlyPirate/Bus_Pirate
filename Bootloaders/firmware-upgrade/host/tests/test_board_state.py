# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import unittest

from bp_bootloader_migrate.board_state import (
    NEW_DFU, OLD_APP, OLD_LOADER, UNKNOWN, detect_v4_state,
)
from bp_bootloader_migrate.dfu import DfuDevice
from bp_bootloader_migrate.transport import SerialPortInfo

DFU = DfuDevice(0x04D8, 0xFAFF, 0x0500, "BP4DFU50", "Found DFU")
APP = SerialPortInfo("COM6", 0x04D8, 0xFB00)
LOADER = SerialPortInfo("COM7", 0x04D8, 0xFAFF)


class BoardStateTests(unittest.TestCase):
    def test_new_dfu_is_valid_current_state(self) -> None:
        state = detect_v4_state([], [DFU])
        self.assertEqual(state.kind, NEW_DFU)
        self.assertTrue(state.is_valid_board)
        self.assertFalse(state.migration_ready)
        self.assertIsNone(state.port)
        self.assertIn("ICSP", state.message)
        self.assertIn("No COM6", state.message)

    def test_old_loader_is_migration_ready(self) -> None:
        state = detect_v4_state([LOADER], [])
        self.assertEqual(state.kind, OLD_LOADER)
        self.assertTrue(state.migration_ready)
        self.assertEqual(state.port, "COM7")

    def test_old_application_needs_enter(self) -> None:
        state = detect_v4_state([APP], [])
        self.assertEqual(state.kind, OLD_APP)
        self.assertFalse(state.migration_ready)
        self.assertIn("--enter", state.message)

    def test_old_loader_preferred_over_dfu(self) -> None:
        state = detect_v4_state([LOADER], [DFU])
        self.assertEqual(state.kind, OLD_LOADER)
        self.assertTrue(state.migration_ready)
        self.assertTrue(any("both" in note for note in state.notes))

    def test_unknown_empty(self) -> None:
        state = detect_v4_state([], [])
        self.assertEqual(state.kind, UNKNOWN)
        self.assertFalse(state.is_valid_board)

    def test_unexpected_dfu_identity_is_not_a_valid_board(self) -> None:
        other = DfuDevice(0x04D8, 0xFAFF, 0x0100, "OTHER", "Found DFU")
        state = detect_v4_state([], [other])
        self.assertEqual(state.kind, UNKNOWN)
        self.assertFalse(state.is_valid_board)
        self.assertIn("expected", state.message)


if __name__ == "__main__":
    unittest.main()
