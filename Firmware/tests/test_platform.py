# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Portable paths shared by the native test harnesses.

The harnesses were first written on Windows and hard-coded both a per-user
AppData scratch directory and the Microchip XC16 installer path.  Resolve both
portably instead:

* :data:`TEMP` is a per-user scratch directory under the platform temporary
  directory.  It is created on import so callers can hand it straight to
  ``tempfile.TemporaryDirectory(dir=TEMP)``.
* :func:`find_xc16_gcc` locates the XC16 C compiler driver, honouring the
  ``XC16_GCC`` and ``XC16_DIR`` environment variables and falling back to
  ``PATH``.  It raises a descriptive error when the compiler is absent.
"""

import os
import shutil
import tempfile
from pathlib import Path

#: Per-user scratch directory for the native harnesses.
TEMP = Path(tempfile.gettempdir()) / "opencode"
TEMP.mkdir(parents=True, exist_ok=True)


def find_xc16_gcc():
    """Return the path to the XC16 C compiler driver.

    Resolution order:

    1. ``XC16_GCC`` - the full path to the compiler executable.
    2. ``XC16_DIR`` - the installation root; ``bin/xc16-gcc`` (or
       ``bin/xc16-gcc.exe``) is used.
    3. ``xc16-gcc`` on ``PATH``.

    Raises :class:`RuntimeError` with an actionable message when the compiler
    cannot be found, so a harness never silently falls back to a guessed
    Windows path.
    """
    explicit = os.environ.get("XC16_GCC")
    if explicit:
        candidate = Path(explicit)
        if candidate.is_file():
            return candidate
        raise RuntimeError(
            "XC16_GCC is set to %r but no executable exists there" % explicit
        )

    install_root = os.environ.get("XC16_DIR")
    if install_root:
        bin_dir = Path(install_root) / "bin"
        for name in ("xc16-gcc.exe", "xc16-gcc"):
            candidate = bin_dir / name
            if candidate.is_file():
                return candidate
        raise RuntimeError(
            "XC16_DIR is set to %r but %s has no xc16-gcc(.exe)"
            % (install_root, bin_dir)
        )

    for name in ("xc16-gcc", "xc16-gcc.exe"):
        found = shutil.which(name)
        if found:
            return Path(found)

    raise RuntimeError(
        "XC16 compiler not found: set XC16_GCC to the xc16-gcc executable, "
        "set XC16_DIR to the installation root (containing bin/xc16-gcc), or "
        "add xc16-gcc to PATH"
    )
