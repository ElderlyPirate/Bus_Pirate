# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
from types import SimpleNamespace
import unittest

from bp_bootloader_migrate.ds30 import (
    CMD_ERASE, CMD_RESTART, CMD_WRITE, DeviceInfo, Ds30Session, build_frame,
)
from bp_bootloader_migrate.errors import (
    ChecksumError, ProtocolError, ProtectedError,
)
from bp_bootloader_migrate.plan import BLANK_ROW, WritePage
from bp_bootloader_migrate.transport import FakeTransport


class FrameTests(unittest.TestCase):
    def test_erase_frame(self) -> None:
        frame = build_frame(0x2000, CMD_ERASE, size=1)
        self.assertEqual(frame[:5], bytes((0x00, 0x20, 0x00, CMD_ERASE, 0x01)))
        self.assertEqual(sum(frame) & 0xFF, 0)
        self.assertEqual(len(frame), 6)

    def test_write_frame(self) -> None:
        payload = bytes((0xAA,)) * 192
        frame = build_frame(0x2080, CMD_WRITE, payload)
        self.assertEqual(frame[4], 193)
        self.assertEqual(frame[5:5 + 192], payload)
        self.assertEqual(sum(frame) & 0xFF, 0)

    def test_rejects_bad_size(self) -> None:
        with self.assertRaises(ValueError):
            build_frame(0, CMD_WRITE, b"\x00", size=1)


class SessionTests(unittest.TestCase):
    def test_hello(self) -> None:
        transport = FakeTransport(lambda data: b"\xf1\x05\x00K"
                                  if data == b"\xc1" else b"")
        info = Ds30Session(transport).hello()
        self.assertEqual(info, DeviceInfo(241, 5, 0, ord("K")))
        self.assertEqual(info.board, "v4")
        self.assertEqual(info.version, "5.00")

    def test_clone_status_is_accepted(self) -> None:
        transport = FakeTransport(lambda data: b"\x02\x05\x00\x13")
        info = Ds30Session(transport).hello()
        self.assertEqual(info.board, "v3")
        self.assertEqual(info.status, 0x13)

    def test_hello_timeout(self) -> None:
        transport = FakeTransport(lambda data: b"")
        with self.assertRaises(ProtocolError):
            Ds30Session(transport, hello_timeout=0.01).hello()

    def test_plan_frames(self) -> None:
        transport = FakeTransport(lambda data: b"K")
        session = Ds30Session(transport)
        page = WritePage(0x2000, (BLANK_ROW,) * 8, "test")
        session.write_plan(SimpleNamespace(pages=(page,)))  # type: ignore[arg-type]
        self.assertEqual(len(transport.writes), 9)
        self.assertEqual(transport.writes[0][3], CMD_ERASE)
        for frame in transport.writes[1:]:
            self.assertEqual(frame[3], CMD_WRITE)
            self.assertEqual(frame[4], 193)

    def test_protected_status(self) -> None:
        transport = FakeTransport(lambda data: b"P")
        with self.assertRaises(ProtectedError):
            Ds30Session(transport).erase_page(0x2000)

    def test_checksum_status(self) -> None:
        transport = FakeTransport(lambda data: b"N")
        with self.assertRaises(ChecksumError):
            Ds30Session(transport).erase_page(0x2000)

    def test_verify_status(self) -> None:
        transport = FakeTransport(lambda data: b"V")
        with self.assertRaises(ProtocolError):
            Ds30Session(transport).erase_page(0x2000)

    def test_restart(self) -> None:
        transport = FakeTransport(lambda data: b"K")
        session = Ds30Session(transport)
        self.assertTrue(session.restart())
        self.assertEqual(transport.writes[0][3], CMD_RESTART)
        self.assertEqual(transport.writes[0][:3], b"\x01\x02\x03")


if __name__ == "__main__":
    unittest.main()
