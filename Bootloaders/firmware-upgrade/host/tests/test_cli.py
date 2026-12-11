# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from bp_bootloader_migrate import cli
from bp_bootloader_migrate.cli import main
from bp_bootloader_migrate.dfu import DfuDevice

from helpers import make_v3_updater, make_v4_updater


class CliTests(unittest.TestCase):
    def test_v3_dry_run(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater, manifest = make_v3_updater(Path(temp))
            stdout = io.StringIO()
            with contextlib.redirect_stdout(stdout):
                code = main(["v3", "--updater", str(updater),
                             "--manifest", str(manifest), "--dry-run"])
            self.assertEqual(code, 0)
            output = stdout.getvalue()
            self.assertIn("target: v3", output)
            self.assertIn("0xa400", output)
            self.assertIn("write order", output)

    def test_requires_yes(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater, manifest = make_v3_updater(Path(temp))
            stderr = io.StringIO()
            with contextlib.redirect_stderr(stderr):
                code = main(["v3", "--updater", str(updater),
                             "--manifest", str(manifest)])
            self.assertEqual(code, 1)
            self.assertIn("refusing", stderr.getvalue())

    def test_target_mismatch(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater, _ = make_v3_updater(Path(temp) / "v3")
            _, manifest = make_v4_updater(Path(temp) / "v4")
            stderr = io.StringIO()
            with contextlib.redirect_stderr(stderr):
                code = main(["v3", "--updater", str(updater),
                             "--manifest", str(manifest), "--dry-run"])
            self.assertEqual(code, 1)
            self.assertIn("ERROR", stderr.getvalue())

    def test_dry_run_log(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater, manifest = make_v3_updater(Path(temp))
            log = Path(temp) / "log.json"
            with contextlib.redirect_stdout(io.StringIO()):
                code = main(["v3", "--updater", str(updater),
                             "--manifest", str(manifest), "--dry-run",
                             "--log", str(log)])
            self.assertEqual(code, 0)
            data = json.loads(log.read_text(encoding="utf-8"))
            self.assertEqual(data["result"], "dry-run")
            self.assertIn("plan", [record["event"] for record in data["records"]])

    def test_v4_new_dfu_is_a_valid_state_not_a_com6_error(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            updater, manifest = make_v4_updater(Path(temp))
            device = DfuDevice(0x04D8, 0xFAFF, 0x0500, "BP4DFU50", "Found DFU")

            class FakeDfu:
                available = True

                def __init__(self, executable=None):
                    pass

                def list_devices(self):
                    return [device]

            stdout = io.StringIO()
            with contextlib.redirect_stdout(stdout), \
                    patch.object(cli, "DfuUtil", FakeDfu), \
                    patch.object(cli, "list_serial_ports", return_value=[]), \
                    patch.object(cli, "find_serial_port", return_value=None):
                code = main(["v4", "--updater", str(updater),
                             "--manifest", str(manifest), "--yes"])
            self.assertEqual(code, 4)
            output = stdout.getvalue()
            self.assertIn("new v5 DFU", output)
            self.assertIn("ICSP", output)
            self.assertIn("No COM6", output)
            self.assertNotIn("application CDC port", output)

    def test_version(self) -> None:
        with contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaises(SystemExit) as context:
                main(["--version"])
        self.assertEqual(context.exception.code, 0)


if __name__ == "__main__":
    unittest.main()
