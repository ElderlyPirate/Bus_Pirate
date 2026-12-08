# SPDX-License-Identifier: Apache-2.0

"""Host-native conformance tests for the CMSIS-DAP core.

Compiles the production dap.c, dap_core.c and dap_queue.c against a mock
dap_config.h and a simulated SWD target.  The simulated target decodes the
bit-banged SWD stream; this is not a PIC24 or electrical simulation and it is
not hardware validation.

Run from the repository root with Python 3 and GCC on PATH:

    python Firmware/tests/test_cmsis_dap.py
"""
from pathlib import Path
import shutil
import subprocess

FIRMWARE = Path(__file__).resolve().parents[1]
PROGRAMMER = FIRMWARE / "programmer_cmsis_dap"
TESTS = FIRMWARE / "tests"
OUT = FIRMWARE / "build" / "cmsis-dap-tests"

OUT.mkdir(parents=True, exist_ok=True)
(OUT / "dap").mkdir(exist_ok=True)

for name in ("dap.c", "dap.h"):
    shutil.copyfile(PROGRAMMER / "dap" / name, OUT / "dap" / name)
for name in ("dap_core.c", "dap_core.h", "dap_internal.h", "dap_queue.c",
             "dap_queue.h", "dap_swo.c", "dap_swo.h"):
    shutil.copyfile(PROGRAMMER / name, OUT / name)
shutil.copyfile(TESTS / "cmsis_dap_mock_config.h", OUT / "dap_config.h")
shutil.copyfile(TESTS / "cmsis_dap_test_base.h", OUT / "base.h")
for name in ("cmsis_dap_sim.c", "cmsis_dap_sim.h", "cmsis_dap_swo_sim.c",
             "cmsis_dap_swo_sim.h", "cmsis_dap_test.c"):
    shutil.copyfile(TESTS / name, OUT / name)

sources = [
    OUT / "dap" / "dap.c",
    OUT / "dap_core.c",
    OUT / "dap_queue.c",
    OUT / "dap_swo.c",
    OUT / "cmsis_dap_sim.c",
    OUT / "cmsis_dap_swo_sim.c",
    OUT / "cmsis_dap_test.c",
]
executable = OUT / "test.exe"

subprocess.run(
    [
        "gcc",
        "-std=gnu99",
        "-O1",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-I",
        str(OUT),
        "-I",
        str(OUT / "dap"),
        *map(str, sources),
        "-o",
        str(executable),
    ],
    check=True,
)
subprocess.run([str(executable)], check=True)
