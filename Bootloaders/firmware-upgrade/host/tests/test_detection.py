# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
from types import SimpleNamespace
import tempfile
import unittest
from pathlib import Path

from bp_bootloader_migrate.detection import (
    detect_source, validate_plan_geometry,
)
from bp_bootloader_migrate.hexfile import read_hex
from bp_bootloader_migrate.manifest import load_manifest
from bp_bootloader_migrate.plan import build_v3_plan, build_v4_plan
from bp_bootloader_migrate.p24qp import encode_frame
from bp_bootloader_migrate.transport import FakeTransport, SerialPortInfo

from helpers import make_v3_updater, make_v4_updater


def _plan(target: str):
    temp = tempfile.TemporaryDirectory()
    path = Path(temp.name)
    if target == "v3":
        updater, manifest = make_v3_updater(path)
        return temp, build_v3_plan(read_hex(updater), load_manifest(manifest))
    updater, manifest = make_v4_updater(path)
    return temp, build_v4_plan(read_hex(updater), load_manifest(manifest))


class DetectionTests(unittest.TestCase):
    def _detect(self, target, hello, port_info=None):
        temp, plan = _plan(target)
        self.addCleanup(temp.cleanup)

        def handler(data: bytes) -> bytes:
            if data == b"\xc1":
                return hello
            return b""

        result = detect_source(FakeTransport(handler), target, plan, 0.2,
                               port_info)
        return result

    def test_v3_accepts_expected_identity(self) -> None:
        result = self._detect("v3", b"\xd4\x05\x00K")
        self.assertTrue(result.accepted, result.reason)
        self.assertEqual(result.info.version, "5.00")

    def test_v3_accepts_clone_status(self) -> None:
        result = self._detect("v3", b"\xd4\x05\x00\x13")
        self.assertTrue(result.accepted, result.reason)
        self.assertTrue(any("clone" in note for note in result.notes))

    def test_v3_rejects_unsupported_parts_before_upload(self) -> None:
        for identity in (213, 2):
            with self.subTest(identity=identity):
                result = self._detect("v3", bytes((identity, 5, 0, 0x13)))
                self.assertFalse(result.accepted)

    def test_v3_rejects_v4_identity(self) -> None:
        result = self._detect("v3", b"\xf1\x05\x00K")
        self.assertFalse(result.accepted)
        self.assertIn("not a V3", result.reason)

    def test_v3_rejects_old_version(self) -> None:
        result = self._detect("v3", b"\xd4\x03\x00K")
        self.assertFalse(result.accepted)
        self.assertIn("4.x/5.x", result.reason)

    def test_v3_rejects_no_response(self) -> None:
        result = self._detect("v3", b"")
        self.assertFalse(result.accepted)
        self.assertIn("no valid ds30 HELLO", result.reason)

    def test_v3_detects_already_migrated(self) -> None:
        temp, plan = _plan("v3")
        self.addCleanup(temp.cleanup)
        rd_ver = encode_frame(b"\x00\x02")

        def handler(data: bytes) -> bytes:
            if data == b"\xc1":
                return b""
            if data == rd_ver:
                return encode_frame(b"\x00\x02\x00\x05")
            return b""

        result = detect_source(FakeTransport(handler), "v3", plan, 0.2)
        self.assertFalse(result.accepted)
        self.assertIn("already answers", result.reason)

    def test_v4_accepts_expected_identity(self) -> None:
        result = self._detect("v4", b"\xf1\x05\x00K",
                              SerialPortInfo("COM9", 0x04D8, 0xFAFF))
        self.assertTrue(result.accepted, result.reason)

    def test_v4_rejects_unqualified_minor_version(self) -> None:
        self.assertFalse(self._detect("v4", b"\xf1\x05\x01K").accepted)

    def test_cross_target_plan_does_not_send_a_probe(self) -> None:
        temp, plan = _plan("v4")
        self.addCleanup(temp.cleanup)
        transport = FakeTransport()
        result = detect_source(transport, "v3", plan, 0.1)
        self.assertFalse(result.accepted)
        self.assertFalse(transport.writes)

    def test_v4_rejects_clone_status(self) -> None:
        result = self._detect("v4", b"\xf1\x05\x00\x13")
        self.assertFalse(result.accepted)
        self.assertIn("expected 'K'", result.reason)

    def test_v4_rejects_wrong_port_identity(self) -> None:
        result = self._detect("v4", b"\xf1\x05\x00K",
                              SerialPortInfo("COM6", 0x04D8, 0xFB00))
        self.assertFalse(result.accepted)
        self.assertIn("04d8:faff", result.reason)

    def test_v4_rejects_wrong_device(self) -> None:
        result = self._detect("v4", b"\xd4\x05\x00K")
        self.assertFalse(result.accepted)
        self.assertIn("not the V4", result.reason)

    def test_plan_geometry_rejects_loader_writes(self) -> None:
        ok, reason = validate_plan_geometry(
            SimpleNamespace(target="v3", entry_target=0x8000,
                            pages=[SimpleNamespace(address=0xA800)]))
        self.assertFalse(ok)
        self.assertIn("outside", reason)
        ok, reason = validate_plan_geometry(
            SimpleNamespace(target="v4", entry_target=0x2400,
                            pages=[SimpleNamespace(address=0x0400)]))
        self.assertFalse(ok)
        self.assertIn("outside", reason)


if __name__ == "__main__":
    unittest.main()
