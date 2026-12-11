# SPDX-License-Identifier: Apache-2.0
"""Build/install checks in an isolated directory; no serial device is opened."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]


class P24QPPackageTests(unittest.TestCase):
    def test_sdist_wheel_and_installed_cli_without_source_tree(self):
        build = ROOT / "tests/build/p24qp-package"
        build.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as temporary:
            folder = Path(temporary)
            source = folder / "source"
            files = ["pyproject.toml", "host/ihex.py", "host/COPYING",
                     "v3/host/p24qp.py", "v3/host/__init__.py",
                     "v3/host/devices.yaml", "v3/host/README.md"]
            for name in files:
                target = source / name
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(ROOT / name, target)
            result = subprocess.run(
                [sys.executable, "-m", "build", "--no-isolation", "--outdir",
                 str(folder / "dist"), str(source)],
                capture_output=True, text=True, timeout=120,
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            wheel, = (folder / "dist").glob("*.whl")
            with zipfile.ZipFile(wheel) as archive:
                names = archive.namelist()
                self.assertIn("p24qp_host/devices.yaml", names)
                self.assertIn("ihex.py", names)
                self.assertFalse(any("dfu" in name for name in names))
                license_name, = (n for n in names if n.endswith("licenses/host/COPYING"))
                self.assertIn(b"GNU GENERAL PUBLIC LICENSE", archive.read(license_name))
                self.assertIn(b"2009 Joseph Jezak", archive.read("p24qp_host/p24qp.py"))
                target = folder / "installed"
                archive.extractall(target)
            # -I drops cwd/PYTHONPATH; only the extracted wheel and dependency site
            # packages are visible. This cannot accidentally import source ihex.py.
            code = """
import importlib.metadata
from pathlib import Path
import sys
sys.path.insert(0, sys.argv[1])
from p24qp_host import p24qp
import ihex
root = Path(sys.argv[1])
assert Path(p24qp.__file__).is_relative_to(root)
assert Path(ihex.__file__).is_relative_to(root)
assert p24qp.DEFAULT_DEVICES.is_file()
assert set(p24qp.profiles(p24qp.DEFAULT_DEVICES)) == {0x447}
assert p24qp.decode(p24qp.frame(bytes(range(256)))) == bytes(range(256))
distribution = importlib.metadata.distribution('buspirate-p24qp')
entry, = distribution.entry_points
assert entry.name == 'p24qp'
assert entry.load() is p24qp.main
entry.load()(['--help'])
"""
            installed = subprocess.run(
                [sys.executable, "-I", "-c", code, str(target)], cwd=folder,
                capture_output=True, text=True, timeout=30,
            )
            self.assertEqual(installed.returncode, 0, installed.stdout + installed.stderr)
            self.assertIn("--serial", installed.stdout)


if __name__ == "__main__":
    unittest.main()
