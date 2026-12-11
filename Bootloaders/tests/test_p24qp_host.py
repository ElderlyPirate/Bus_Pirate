# SPDX-License-Identifier: Apache-2.0
"""P24QP host regressions. All serial connections are in-memory fakes."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from test_p24qp import ROOT, Serial, host


def application():
    image = host.HEX_File()
    image.data = dict(enumerate(b"\0\2\4\0" + bytes(4)))
    image.data.update({0x400 + i: b for i, b in enumerate(b"\x34\x12\x56\0")})
    return image


class TrackedSerial(Serial):
    def __init__(self):
        super().__init__()
        self.events = []

    def write(self, data):
        self.events.append(("write", host.decode(data)))
        return super().write(data)

    def flush(self):
        self.events.append(("flush",))

    def close(self):
        self.events.append(("close",))


class P24QPHostTests(unittest.TestCase):
    def setUp(self):
        self.serial = TrackedSerial()
        self.prog = host.PIC24F_Prog(connection=self.serial)
        self.serial.events.clear()

    def test_reads_validate_entire_range_before_sending(self):
        invalid = [(-2, 4), (0, -4), (0, 3), (1, 4), (True, 4), (0, False),
                   (0xABFE, 8), (0xAC02, 0), (0x10000, 4),
                   (0xFEFFFE, 8), (0xFF0002, 8), (0xFFFFFE, 8)]
        for address, length in invalid:
            with self.subTest(address=address, length=length), self.assertRaises(ValueError):
                self.prog.ReadFlash(address, length)
        self.assertFalse(self.serial.events)
        self.assertEqual(self.prog.ReadFlash(0xAC00, 0), b"")
        self.assertEqual(len(self.prog.ReadFlash(0xABFC, 8)), 8)
        self.assertEqual(len(self.prog.ReadFlash(0xFF0000, 8)), 8)
        self.assertEqual(len(self.prog.ReadFlash(0x200, 516)), 516)

    def test_direct_write_preflight_never_sends_invalid_rows(self):
        row = bytearray(host.BLANK_ROW)
        bad_phantom = bytearray(row)
        bad_phantom[3] = 7
        bad_entry = bytearray(row)
        bad_entry[-8] = 0
        cases = [(-128, row), (True, row), (1, row), (0xA800, row),
                 (0xFF0000, row), (0x200, row[:-1]), (0x200, bad_phantom),
                 (0, row), (0xA780, bad_entry)]
        for address, data in cases:
            with self.subTest(address=address), self.assertRaises(ValueError):
                self.prog.WriteFlash(address, data)
        self.assertFalse(self.serial.events)
        self.assertFalse(self.serial.vm.commits)

    def test_phantoms_are_normalized_not_compared_as_real_flash(self):
        row = bytes([0x12, 0x34, 0x56, 255]) * 64
        self.prog.WriteFlash(0x200, row)
        self.assertEqual(self.prog.ReadFlash(0x200, 256), bytes([0x12, 0x34, 0x56, 0]) * 64)

    def test_configuration_omitted_matching_and_blank_are_preserved(self):
        expected = self.prog.ReadFlash(0xABFC, 8)
        padded = bytearray(expected)
        padded[2::4] = b"\xff\xff"
        padded[3::4] = b"\xff\xff"
        for config in (None, expected, padded, host.BLANK_ROW[:8]):
            image = application()
            if config is not None:
                image.data.update({0xABFC * 2 + i: b for i, b in enumerate(config)})
            self.prog.Program(image, finalize=False)
            self.assertEqual(self.prog.ReadFlash(0xABFC, 8), expected)
            self.assertTrue(all(address < 0xA800 for _, address in self.serial.vm.commits))

    def test_configuration_conflicts_fail_before_any_erase_or_write(self):
        original = self.prog.ReadFlash(0xABFC, 8)
        for offset, byte in ((0, 0), (0, 255), (4, 0)):
            image = application()
            config = bytearray(original)
            config[offset] = byte
            image.data.update({0xABFC * 2 + i: b for i, b in enumerate(config)})
            with self.subTest(offset=offset, byte=byte), self.assertRaisesRegex(ValueError, "requires ICSP"):
                self.prog.Program(image)
            self.assertFalse(self.serial.vm.commits)
            self.assertFalse(self.serial.vm.reset)

    def test_program_rejects_malformed_mapping_and_reserved_data(self):
        for address, byte in ((-1, 0), (True, 0), (0x400, -1), (0x400, 256),
                              (0x400, True), (0xA7FC * 2, 0), (0xA800 * 2, 0),
                              (0xABFC * 2 + 2, 7)):
            image = application()
            image.data[address] = byte
            with self.subTest(address=address, byte=byte), self.assertRaises(ValueError):
                self.prog.Program(image)
        self.assertFalse(self.serial.events)

    def test_only_expected_protected_differences_are_accepted(self):
        self.prog.Program(application(), finalize=False)
        self.assertEqual(self.serial.vm.flash[0], 0x04A800)
        self.assertEqual(self.serial.vm.flash[0xA7FC], 0x040200)
        # Inject independent flash corruption immediately after write acknowledgement.
        real_command = self.prog.BootloaderCMD
        for address, corrupt_pc in ((0, 0), (0, 4), (0x200, 0x200), (0xA780, 0xA7FC)):
            self.prog.EraseFlash()
            row = (b"\0\2\4\0" + bytes(4) + host.BLANK_ROW[8:]
                   if address == 0 else host.BLANK_ROW)

            def corrupt(cmd, args=None):
                response = real_command(cmd, args)
                if cmd == "WT_FLASH":
                    self.serial.vm.flash[corrupt_pc] = 0x123456
                return response

            with patch.object(self.prog, "BootloaderCMD", side_effect=corrupt):
                with self.subTest(address=address, corrupt_pc=corrupt_pc), self.assertRaisesRegex(host.ProtocolError, "readback failed"):
                    self.prog.WriteFlash(address, row)

    def test_committed_entry_is_independently_verified(self):
        real_command = self.prog.BootloaderCMD

        def corrupt(cmd, args=None):
            response = real_command(cmd, args)
            if cmd == "VERIFY_OK":
                self.serial.vm.flash[0xA7FC] = 0x040400
            return response

        with patch.object(self.prog, "BootloaderCMD", side_effect=corrupt):
            with self.assertRaisesRegex(host.ProtocolError, "entry commit failed"):
                self.prog.Program(application())
        self.assertFalse(self.serial.vm.reset)

    def test_fixed_serial_settings_and_drain_before_reset_close(self):
        serial = TrackedSerial()
        with patch("serial.Serial", return_value=serial) as factory:
            with host.PIC24F_Prog(SerialPort="FAKE") as prog:
                prog.BootloaderCMD("RESET")
            prog.close()
        settings = factory.call_args.kwargs
        self.assertEqual(settings, dict(port="FAKE", baudrate=115200, bytesize=8,
                         parity="N", stopbits=1, timeout=0.05, write_timeout=3.0,
                         xonxoff=False, rtscts=False, dsrdtr=False))
        self.assertEqual(serial.events[-3:], [("write", b"\0\0"), ("flush",), ("close",)])
        self.assertEqual(serial.events.count(("close",)), 1)

    def test_identification_failures_close_without_erasing(self):
        for identity in (0x1234, 0xFFFF):
            serial = TrackedSerial()
            serial.vm.flash[0xFF0000] = identity
            with self.assertRaisesRegex(host.ProtocolError, "unlisted device"):
                host.PIC24F_Prog(connection=serial)
            self.assertEqual(serial.events[-1], ("close",))
            self.assertFalse(serial.vm.commits)
        for response in (b"bad", KeyboardInterrupt()):
            serial = TrackedSerial()
            with patch.object(host.PIC24F_Prog, "RX_PKT", side_effect=[response]):
                with self.assertRaises((host.ProtocolError, KeyboardInterrupt)):
                    host.PIC24F_Prog(connection=serial)
            self.assertEqual(serial.events[-1], ("close",))

    def test_transport_timeout_short_write_and_malformed_response(self):
        with patch.object(self.serial, "read", return_value=b""), patch.object(host.time, "monotonic", side_effect=[0, 1, 4]):
            with self.assertRaisesRegex(host.ProtocolError, "timeout"):
                self.prog.RX_PKT()
        with patch.object(self.serial, "write", return_value=0):
            with self.assertRaisesRegex(host.ProtocolError, "short serial write"):
                self.prog.TX_PKT(b"\0\2")
        self.assertFalse(self.serial.events)
        for response in (b"\1\1\0\2\0", b"\1\2\0\2\0" + bytes(4), b"\xff"):
            with patch.object(self.prog, "BootloaderCMD", return_value=response):
                with self.assertRaisesRegex(host.ProtocolError, "invalid read response"):
                    self.prog.ReadFlash(0x200, 4)
        for wire in (b"", b"UU\5", b"UU\0\1\4", b"UU" + bytes(263) + b"\4"):
            with self.subTest(wire=wire[:10]), self.assertRaises(host.ProtocolError):
                host.decode(wire)

    def test_backup_roundtrip_preserves_application_not_loader_reset(self):
        self.prog.Program(application(), finalize=False)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "backup.hex"
            self.prog.WriteFile(path)
            backup = self.prog.ReadFile(path)
        self.assertEqual(bytes(backup.data[i] for i in range(8)), b"\0\2\4\0" + bytes(4))
        self.prog.Program(backup, finalize=False)
        self.assertEqual(self.serial.vm.flash[0x200], 0x561234)

    def test_yaml_geometry_and_cli_failure_before_opening_port(self):
        original = host.DEFAULT_DEVICES.read_text()
        cases = ["schema: 1\ndevices: {}", original.replace("0xABFC", "0xABFA"),
                 original.replace("0xAC00", "0xB000")]
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "devices.yaml"
            for text in cases:
                path.write_text(text)
                with self.subTest(text=text), self.assertRaises(ValueError):
                    host.profiles(path)
            with patch("serial.Serial") as factory, contextlib.redirect_stderr(io.StringIO()) as errors:
                self.assertEqual(host.main(["-s", "FAKE", "-a", str(path.with_name("missing.hex"))]), 1)
            factory.assert_not_called()
            self.assertIn("p24qp:", errors.getvalue())
        with patch.object(host, "PIC24F_Prog", return_value=self.prog), contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(host.main(["-s", "FAKE", "-i"]), 0)
        self.assertEqual(self.serial.events[-1], ("close",))


if __name__ == "__main__":
    unittest.main()
