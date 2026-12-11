# SPDX-License-Identifier: Apache-2.0
"""V4 orchestration: legacy entry, DFU wait and readback verification."""
from __future__ import annotations

from pathlib import Path
import time

from .dfu import DfuDevice, DfuUtil, DfuVerification, verify_v4
from .errors import VerificationError
from .transport import SerialTransport, find_serial_ports

APP_VID = 0x04D8
APP_PID = 0xFB00
LEGACY_LOADER_VID = 0x04D8
LEGACY_LOADER_PID = 0xFAFF


def enter_legacy_bootloader(app_port: str, timeout: float = 12.0) -> str:
    """Use the application's '$' command and wait for the CDC loader port."""
    with SerialTransport(app_port) as transport:
        transport.reset_input()
        transport.write(b"\r")
        time.sleep(0.2)
        prompt = transport.read(256, 0.2)
        if b"HiZ>" not in prompt:
            # Return to the top-level HiZ prompt; '$' is only handled there.
            transport.write(b"#\r")
            time.sleep(0.3)
            transport.read(256, 0.2)
            transport.write(b"\r")
            time.sleep(0.2)
            transport.read(256, 0.2)
        transport.write(b"$\r")
        deadline = time.monotonic() + 4.0
        confirmation = bytearray()
        accepted = False
        while time.monotonic() < deadline:
            try:
                chunk = transport.read(1, 0.2)
            except Exception:
                break
            if not chunk:
                continue
            confirmation += chunk
            if b"Are you sure" in confirmation:
                transport.write(b"y")
                accepted = True
                break
            if len(confirmation) > 8192:
                confirmation.clear()
        if not accepted:
            raise VerificationError(
                "the running V4 firmware did not show the '$' confirmation")
        # Do not close immediately: the application waits for its CDC
        # transmission to drain before executing RESET.  Keep reading until
        # the port detaches or the loader PID appears.
        detach_deadline = time.monotonic() + 3.0
        while time.monotonic() < detach_deadline:
            try:
                transport.read(256, 0.2)
            except Exception:
                break
            if find_serial_ports(LEGACY_LOADER_VID, LEGACY_LOADER_PID):
                break

    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        ports = find_serial_ports(LEGACY_LOADER_VID, LEGACY_LOADER_PID)
        if len(ports) == 1:
            return ports[0]
        if len(ports) > 1:
            raise VerificationError(
                "multiple V4 legacy CDC loader ports are present; pass --port")
        time.sleep(0.2)
    raise VerificationError(
        "the V4 legacy CDC loader did not appear; enter it manually with the "
        "NORMAL button or '$' and retry")


def wait_for_dfu(dfu: DfuUtil, timeout: float = 30.0) -> DfuDevice:
    started = time.monotonic()
    deadline = started + timeout
    while time.monotonic() < deadline:
        device = dfu.bpv4_loader()
        if device is not None:
            return device
        # The legacy CDC device takes a moment to disappear after the restart
        # command.  If it is still present well after that, the updater
        # aborted and is recoverable without ICSP.
        if time.monotonic() - started > 3.0 and \
                find_serial_ports(LEGACY_LOADER_VID, LEGACY_LOADER_PID):
            raise VerificationError(
                "the legacy CDC loader returned instead of the DFU loader; "
                "the updater aborted before replacing the loader. The loader "
                "is already resident, so retry without --enter (or use "
                "--port with the 04d8:faff port).")
        time.sleep(0.4)
    raise VerificationError(
        "the V4 DFU loader did not enumerate; the updater may have aborted. "
        "If the legacy CDC port is present, retry; otherwise use ICSP recovery.")


def wait_for_legacy_return(timeout: float = 8.0) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if find_serial_ports(LEGACY_LOADER_VID, LEGACY_LOADER_PID):
            return True
        time.sleep(0.3)
    return False


def final_verify(dfu: DfuUtil, readback: bool,
                 readback_path: Path | None) -> DfuVerification:
    device = wait_for_dfu(dfu)
    return verify_v4(device, dfu, readback_path if readback else None)
