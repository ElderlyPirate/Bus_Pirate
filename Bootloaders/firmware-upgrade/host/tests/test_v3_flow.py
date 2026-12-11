# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import unittest

from bp_bootloader_migrate import v3
from bp_bootloader_migrate.errors import VerificationError
from bp_bootloader_migrate.transport import FakeTransport


class V3FlowTests(unittest.TestCase):
    def test_banner_crc_match(self) -> None:
        transport = FakeTransport()
        transport.feed(b"boot\r\nBP3-MIGRATE 1 image=5D57A0E1\r\n")
        line = v3.wait_for_banner(transport, 0x5D57A0E1, timeout=1.0)
        self.assertIn("image=5D57A0E1", line)

    def test_banner_crc_mismatch_blocks_go(self) -> None:
        transport = FakeTransport()
        transport.feed(b"BP3-MIGRATE 1 image=00000000\r\n")
        with self.assertRaises(VerificationError):
            v3.wait_for_banner(transport, 0x5D57A0E1, timeout=1.0)
        self.assertEqual(transport.writes, [])

    def test_missing_banner_crc_blocks_go(self) -> None:
        transport = FakeTransport()
        transport.feed(b"BP3-MIGRATE 1 image=\r\n")
        with self.assertRaisesRegex(VerificationError, "missing.*CRC"):
            v3.wait_for_banner(transport, 0x5D57A0E1, timeout=1.0)
        self.assertFalse(transport.writes)

    def test_go_and_pass(self) -> None:
        def handler(data: bytes) -> bytes:
            if data == v3.GO_FRAME:
                return (
                    b"BP3-MIGRATE GO\r\n"
                    b"BP3-MIGRATE loader OK\r\n"
                    b"BP3-MIGRATE entry blanked\r\n"
                    b"BP3-MIGRATE reset OK\r\n"
                    b"BP3-MIGRATE PASS\r\n")
            return b""

        transport = FakeTransport(handler)
        lines = v3.send_go_and_wait(transport, timeout=2.0)
        self.assertTrue(any("PASS" in line for line in lines))
        self.assertEqual(transport.writes[0], v3.GO_FRAME)

    def test_go_failure_is_reported(self) -> None:
        def handler(data: bytes) -> bytes:
            if data == v3.GO_FRAME:
                return b"BP3-MIGRATE GO\r\nBP3-MIGRATE FAIL 00000020\r\n"
            return b""

        transport = FakeTransport(handler)
        with self.assertRaises(VerificationError):
            v3.send_go_and_wait(transport, timeout=2.0)


if __name__ == "__main__":
    unittest.main()
