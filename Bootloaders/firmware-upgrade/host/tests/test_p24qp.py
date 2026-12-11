# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import unittest

from bp_bootloader_migrate.errors import ProtocolError
from bp_bootloader_migrate.p24qp import (
    P24qpSession, decode_frame, encode_frame,
)
from bp_bootloader_migrate.transport import FakeTransport

from helpers import synthetic_loader


class FakeP24qpDevice:
    def __init__(self, memory: dict[int, int]):
        self.memory = memory

    def __call__(self, wire: bytes) -> bytes:
        payload = decode_frame(wire)
        if payload == b"\x00\x02":
            return encode_frame(b"\x00\x02\x00\x05")
        if len(payload) == 5 and payload[0] == 1:
            count = payload[1]
            address = payload[2] | (payload[3] << 8) | (payload[4] << 16)
            data = bytearray(payload)
            for index in range(count):
                value = self.memory.get(address + 2 * index, 0xFFFFFF)
                low = value & 0xFFFF
                upper = (value >> 16) & 0xFF
                data += bytes((low & 0xFF, (low >> 8) & 0xFF, upper, 0))
            return encode_frame(bytes(data))
        raise AssertionError(f"unexpected P24QP payload {payload.hex()}")


class P24qpTests(unittest.TestCase):
    def test_fully_escaped_flash_row_is_not_truncated(self) -> None:
        row = bytes((0x55, 4, 5, 0)) * 64
        header = bytes((1, 64, 0, 0xA8, 0))
        wire = encode_frame(header + row)
        self.assertGreater(len(wire), 300)
        transport = FakeTransport(lambda request: wire)
        self.assertEqual(P24qpSession(transport).read_flash(0xA800, 64), row)

    def test_escaping_roundtrip(self) -> None:
        payload = bytes((0x55, 0x04, 0x05, 0x00, 0xAA))
        wire = encode_frame(payload)
        self.assertEqual(wire[:2], b"\x55\x55")
        self.assertEqual(wire[-1], 0x04)
        self.assertEqual(decode_frame(wire), payload)

    def test_bad_checksum(self) -> None:
        wire = bytearray(encode_frame(b"\x00\x02"))
        wire[-2] ^= 0xFF
        with self.assertRaises(ProtocolError):
            decode_frame(bytes(wire))

    def test_rd_ver(self) -> None:
        transport = FakeTransport(FakeP24qpDevice({}))
        self.assertEqual(P24qpSession(transport).rd_ver(),
                         b"\x00\x02\x00\x05")

    def test_verify_loader(self) -> None:
        low, upper, _ = synthetic_loader(512)
        # The last three words of the loader page are the version and the two
        # configuration words; the expected image must contain them too.
        low[509], upper[509] = 0x0500, 0x00
        low[510], upper[510] = 0x799F, 0x00
        low[511], upper[511] = 0x3F7F, 0x00
        canonical = b"".join(bytes((value & 0xFF, value >> 8, up))
                             for value, up in zip(low, upper))
        memory: dict[int, int] = {}
        for index, (low_word, upper_byte) in enumerate(zip(low, upper)):
            memory[0xA800 + 2 * index] = low_word | (upper_byte << 16)
        memory[0xA7FC] = 0xFFFFFF
        memory[0xA7FE] = 0xFFFFFF
        transport = FakeTransport(FakeP24qpDevice(memory))
        result = P24qpSession(transport).verify_loader(
            canonical, 0xA800, 512, 0x0500,
            {"CONFIG2": 0x799F, "CONFIG1": 0x3F7F}, 0xA7FC)
        self.assertTrue(result.passed, result.summary())
        self.assertEqual(result.version, 0x0500)
        self.assertTrue(result.application_entry_blank)

    def test_verify_loader_mismatch(self) -> None:
        low, upper, canonical = synthetic_loader(512)
        memory: dict[int, int] = {}
        for index, (low_word, upper_byte) in enumerate(zip(low, upper)):
            memory[0xA800 + 2 * index] = low_word | (upper_byte << 16)
        memory[0xABFA] = 0x0500
        memory[0xABFC] = 0x799F
        memory[0xABFE] = 0x3F7F
        memory[0xA7FC] = 0xFFFFFF
        memory[0xA7FE] = 0xFFFFFF
        transport = FakeTransport(FakeP24qpDevice(memory))
        result = P24qpSession(transport).verify_loader(
            bytes((0xFF,)) * len(canonical), 0xA800, 512, 0x0500,
            {"CONFIG2": 0x799F, "CONFIG1": 0x3F7F}, 0xA7FC)
        self.assertFalse(result.passed)


if __name__ == "__main__":
    unittest.main()
