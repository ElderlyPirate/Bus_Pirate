# SPDX-License-Identifier: Apache-2.0
"""Thin dfu-util wrapper and raw-upload checks for the V4 DFU loader."""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import re
import shutil
import subprocess

from .errors import VerificationError

DFU_VID = 0x04D8
DFU_PID = 0xFAFF
DFU_SERIAL = "BP4DFU50"
APP_REGION_BYTES = 0x2A800 * 2
LOADER_RAW_START = 0x0400 * 2
LOADER_RAW_END = 0x2000 * 2
APP_ENTRY_RAW = 0x2000 * 2
# The DFU image is canonical PIC24 rows, not a flat byte array: an erased
# instruction is FF FF FF and its phantom byte is 00.
CANONICAL_BLANK_WORD = b"\xFF\xFF\xFF\x00"

_FOUND = re.compile(
    r"Found DFU:\s*\[([0-9a-fA-F]{4}):([0-9a-fA-F]{4})\]\s*"
    r"ver=([0-9a-fA-F]+)(.*)")
_SERIAL = re.compile(r'serial="([^"]*)"')


@dataclass(frozen=True)
class DfuDevice:
    vid: int
    pid: int
    version: int
    serial: str | None
    line: str

    @property
    def is_bpv4_loader(self) -> bool:
        return ((self.vid, self.pid) == (DFU_VID, DFU_PID)
                and self.version == 0x0500 and self.serial == DFU_SERIAL)


@dataclass(frozen=True)
class DfuVerification:
    device: DfuDevice
    readback_checked: bool
    readback_ok: bool
    loader_masked: bool | None
    application_entry_blank: bool | None

    @property
    def passed(self) -> bool:
        return self.device.is_bpv4_loader and self.device.version == 0x0500 and (
            not self.readback_checked or self.readback_ok)

    def summary(self) -> str:
        return (
            f"dfu={self.device.vid:04x}:{self.device.pid:04x} "
            f"version=0x{self.device.version:04x} serial={self.device.serial} "
            f"readback_checked={self.readback_checked} "
            f"readback_ok={self.readback_ok} "
            f"loader_masked={self.loader_masked} "
            f"app_entry_blank={self.application_entry_blank}")


def parse_listing(text: str) -> list[DfuDevice]:
    devices: list[DfuDevice] = []
    for line in text.splitlines():
        match = _FOUND.search(line)
        if not match:
            continue
        serial = _SERIAL.search(match.group(4))
        devices.append(DfuDevice(
            vid=int(match.group(1), 16),
            pid=int(match.group(2), 16),
            version=int(match.group(3), 16),
            serial=serial.group(1) if serial else None,
            line=line.strip(),
        ))
    return devices


def verify_app_region(data: bytes) -> tuple[bool, bool]:
    if len(data) != APP_REGION_BYTES:
        raise VerificationError(
            f"DFU upload is {len(data)} bytes, expected {APP_REGION_BYTES}")
    if data[:8] != bytes.fromhex("0004040000000000"):
        raise VerificationError("DFU upload reset is not the complete GOTO 0x0400")
    loader_masked = all(
        data[offset:offset + 4] == CANONICAL_BLANK_WORD
        for offset in range(LOADER_RAW_START, LOADER_RAW_END, 4))
    app_entry_blank = (
        data[APP_ENTRY_RAW:APP_ENTRY_RAW + 4] == CANONICAL_BLANK_WORD)
    return loader_masked, app_entry_blank


class DfuUtil:
    def __init__(self, executable: str | None = None):
        self.executable = executable or shutil.which("dfu-util")

    @property
    def available(self) -> bool:
        return bool(self.executable)

    def _run(self, arguments: list[str], timeout: float = 60.0) -> subprocess.CompletedProcess[str]:
        if not self.executable:
            raise VerificationError("dfu-util is not installed or not on PATH")
        try:
            return subprocess.run(
                [self.executable, *arguments],
                capture_output=True, text=True, timeout=timeout, check=False)
        except (OSError, subprocess.TimeoutExpired) as exc:
            raise VerificationError(f"dfu-util failed: {exc}") from exc

    def list_devices(self) -> list[DfuDevice]:
        result = self._run(["-l"], timeout=15.0)
        return parse_listing(result.stdout + result.stderr)

    def bpv4_loader(self) -> DfuDevice | None:
        devices = [device for device in self.list_devices() if device.is_bpv4_loader]
        if len(devices) > 1:
            raise VerificationError("multiple matching DFU devices; disconnect other boards")
        return devices[0] if devices else None

    def readback(self, output: Path) -> bytes:
        result = self._run([
            "-d", ",04d8:faff", "-S", DFU_SERIAL, "-a", "0",
            "-U", str(output),
        ], timeout=120.0)
        if result.returncode != 0:
            raise VerificationError(
                f"dfu-util upload failed ({result.returncode}): "
                f"{result.stdout.strip()} {result.stderr.strip()}".strip())
        return output.read_bytes()


def verify_v4(device: DfuDevice, dfu: DfuUtil, readback_path: Path | None = None) -> DfuVerification:
    if not device.is_bpv4_loader:
        raise VerificationError("the DFU device is not the Bus Pirate V4 loader")
    if readback_path is None:
        return DfuVerification(device, False, False, None, None)
    data = dfu.readback(readback_path)
    loader_masked, entry_blank = verify_app_region(data)
    return DfuVerification(
        device=device,
        readback_checked=True,
        readback_ok=loader_masked and entry_blank,
        loader_masked=loader_masked,
        application_entry_blank=entry_blank,
    )
