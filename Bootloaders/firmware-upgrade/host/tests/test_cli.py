# SPDX-License-Identifier: Apache-2.0
import _path  # noqa: F401
import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

from bp_bootloader_migrate.cli import main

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

    def test_version(self) -> None:
        with contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaises(SystemExit) as context:
                main(["--version"])
        self.assertEqual(context.exception.code, 0)


if __name__ == "__main__":
    unittest.main()
