# SPDX-License-Identifier: Apache-2.0
"""Identity and partition safety gate for the source ds30 loader.

The legacy ds30 loaders do not expose a general flash-read command.  On V3 the
old UART ds30 loader only offers its HELLO/version and erase/write commands; on
V4 the old CDC loader only offers enable-erase/write/restart.  The gate
therefore combines the strongest available evidence:

* a valid ds30 HELLO with the expected device ID, version and status;
* the fixed source/target partition for that identity;
* the generated plan's write windows (the plan must never touch the source
  loader/configuration pages).

The target-side readback (P24QP on V3, DFU/ICSP on V4) is the independent
post-migration check.  This limitation is documented in the README.
"""
from __future__ import annotations

from dataclasses import dataclass

from .ds30 import (
    DeviceInfo, Ds30Session, STATUS_CLONE_OK, STATUS_OK, V3_DEVICE_IDS,
    V4_DEVICE_IDS,
)
from .errors import ProtocolError
from .p24qp import P24qpSession
from .plan import MigrationPlan
from .transport import SerialPortInfo


@dataclass(frozen=True)
class DetectionResult:
    target: str
    accepted: bool
    reason: str
    info: DeviceInfo | None
    partition: str
    notes: tuple[str, ...] = ()

    def summary(self) -> str:
        if self.info is None:
            return f"{self.target}: {self.reason}"
        return (
            f"{self.target}: device={self.info.device_id} "
            f"version={self.info.version} status=0x{self.info.status:02x} "
            f"{self.partition}")


def _identity(target: str, info: DeviceInfo) -> tuple[bool, str, str, tuple[str, ...]]:
    notes: list[str] = []
    if target == "v3":
        if info.device_id not in V3_DEVICE_IDS:
            return False, f"device ID {info.device_id} is not a V3 ds30 source", "", ()
        if info.version_major not in (4, 5):
            return False, (
                f"V3 ds30 version {info.version} is not in the supported "
                "4.x/5.x source range"), "", ()
        if info.status not in (STATUS_OK, STATUS_CLONE_OK):
            return False, f"V3 ds30 status 0x{info.status:02x} is not OK", "", ()
        if info.status == STATUS_CLONE_OK:
            notes.append("Sandbox Electric BPv3.b clone status 0x13 accepted")
        return True, "", (
            "source loader 0xA800..0xABFF; entry 0xA7FC; "
            "updater window 0x8000..0x9FFF"), tuple(notes)

    if target == "v4":
        if info.device_id not in V4_DEVICE_IDS:
            return False, f"device ID {info.device_id} is not the V4 GB106 ds30 source", "", ()
        if (info.version_major, info.version_minor) != (5, 0):
            return False, (
                f"V4 ds30 version {info.version} is not the expected 5.0 "
                "CDC loader"), "", ()
        if info.status != STATUS_OK:
            return False, (
                f"V4 ds30 status 0x{info.status:02x} is not the expected 'K'; "
                "the V4 source must be the 5.0 CDC loader"), "", ()
        return True, "", (
            "source loader 0x0400..0x1FFF; application entry 0x2000; "
            "configuration 0x2A800..0x2ABFF; "
            "updater window 0x2000..0x7BFF"), ()

    return False, f"unknown target {target}", "", ()


def validate_plan_geometry(plan: MigrationPlan) -> tuple[bool, str]:
    if plan.target == "v3":
        for page in plan.pages:
            address = page.address
            if address == 0xA400:
                continue
            if not 0x8000 <= address < 0xA400:
                return False, (
                    f"V3 plan writes {address:#06x}, outside the updater "
                    "window and source loader/config protection")
        if not 0x8000 <= plan.entry_target < 0xA400:
            return False, (
                f"V3 entry target {plan.entry_target:#06x} is outside the "
                "updater window")
        return True, ""

    if plan.target == "v4":
        for page in plan.pages:
            address = page.address
            if not 0x2000 <= address < 0x2A800:
                return False, (
                    f"V4 plan writes {address:#06x}, outside the application "
                    "window or into the source loader/configuration")
        if not 0x2400 <= plan.entry_target < 0x2A800:
            return False, (
                f"V4 entry target {plan.entry_target:#06x} is outside the "
                "updater window")
        return True, ""

    return False, f"unknown plan target {plan.target}"


def detect_source(transport, target: str, plan: MigrationPlan,
                   timeout: float,
                   port_info: SerialPortInfo | None = None) -> DetectionResult:
    if target != plan.target:
        return DetectionResult(target, False, "source target and write plan differ",
                               None, "", ())
    try:
        info = Ds30Session(transport, timeout).hello()
    except ProtocolError as exc:
        if target == "v3":
            try:
                version = P24qpSession(transport, 2.0).rd_ver()
            except Exception:
                version = b""
            if version == b"\x00\x02\x00\x05":
                return DetectionResult(
                    target, False,
                    "the board already answers as a new v5 P24QP target; "
                    "nothing to migrate", None, "", ())
        return DetectionResult(
            target, False,
            f"no valid ds30 HELLO ({exc}); the source loader is not present, "
            "not functional, or the board is not in the ds30 loader",
            None, "", ())

    accepted, reason, partition, notes = _identity(target, info)
    if accepted and target == "v4" and port_info is not None:
        if port_info.vid is not None and port_info.pid is not None:
            if (port_info.vid, port_info.pid) != (0x04D8, 0xFAFF):
                accepted = False
                reason = (
                    f"V4 source port {port_info.device} is "
                    f"{port_info.vid:04x}:{port_info.pid:04x}, not the "
                    "04d8:faff ds30 CDC loader")
        else:
            notes += ("port VID/PID unavailable; HELLO identity is authoritative",)

    if accepted:
        accepted, geometry_reason = validate_plan_geometry(plan)
        if not accepted:
            reason = geometry_reason

    return DetectionResult(target, accepted, reason, info, partition,
                           tuple(notes))
