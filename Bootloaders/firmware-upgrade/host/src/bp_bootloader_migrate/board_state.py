# SPDX-License-Identifier: Apache-2.0
"""V4 board-state selection for the ICSP -> old-loader -> DFU sequence.

The new v5 DFU loader and the old ds30 loader share VID:PID ``04d8:faff``.
They are different kinds of device:

* new v5 DFU: a DFU interface, never a serial port; this is a **valid current
  board state**, but the migration upload cannot run against it;
* old ds30 CDC: a serial port, the actual migration source;
* old application: serial ``04d8:fb00``; ``--enter`` can request the old
  loader through ``$``.

The ICSP install of the old ds30 loader needs only the XM64 and a powered
target with the expected ID/config. It must never require an application COM
port.
"""
from __future__ import annotations

from dataclasses import dataclass
from typing import Iterable

from .dfu import DFU_PID, DFU_VID, DfuDevice
from .transport import SerialPortInfo

V4_APP_VID = 0x04D8
V4_APP_PID = 0xFB00
V4_LOADER_VID = 0x04D8
V4_LOADER_PID = 0xFAFF

NEW_DFU = "new_dfu"
OLD_APP = "old_app"
OLD_LOADER = "old_loader"
UNKNOWN = "unknown"


@dataclass(frozen=True)
class V4BoardState:
    kind: str
    port: str | None
    dfu: DfuDevice | None
    migration_ready: bool
    message: str
    notes: tuple[str, ...] = ()

    @property
    def is_valid_board(self) -> bool:
        return self.kind in (NEW_DFU, OLD_APP, OLD_LOADER)


def _matching_ports(ports: Iterable[SerialPortInfo], vid: int,
                    pid: int) -> list[str]:
    return [port.device for port in ports
            if port.vid == vid and port.pid == pid]


def detect_v4_state(ports: Iterable[SerialPortInfo],
                    dfu_devices: Iterable[DfuDevice]) -> V4BoardState:
    """Classify the current V4 USB state without opening a port."""
    port_list = list(ports)
    old_loader_ports = _matching_ports(port_list, V4_LOADER_VID, V4_LOADER_PID)
    old_app_ports = _matching_ports(port_list, V4_APP_VID, V4_APP_PID)
    dfu = next((device for device in dfu_devices
                if (device.vid, device.pid) == (DFU_VID, DFU_PID)), None)

    # A serial 04d8:faff is the old ds30 CDC loader; prefer it over a DFU
    # interface with the same IDs (the migration can actually run).
    if old_loader_ports:
        notes = ()
        if dfu is not None:
            notes = ("both a DFU interface and a serial 04d8:faff are present; "
                     "using the old ds30 CDC serial port",)
        if len(old_loader_ports) > 1:
            return V4BoardState(
                UNKNOWN, None, dfu, False,
                "multiple old ds30 CDC loader ports are present; pass --port",
                tuple(old_loader_ports))
        return V4BoardState(
            OLD_LOADER, old_loader_ports[0], dfu, True,
            "old ds30 CDC loader is resident; the migration can run directly",
            notes)

    if dfu is not None:
        version = f"0x{dfu.version:04x}"
        serial = dfu.serial or "(no serial)"
        note = ""
        if dfu.version != 0x0500 or dfu.serial != "BP4DFU50":
            note = (f"DFU identity is {serial} ver={version}; expected "
                    "BP4DFU50/0x0500, treating it as a new-v5 DFU board")
        return V4BoardState(
            NEW_DFU, None, dfu, False,
            "new v5 DFU loader is resident (04d8:faff). This is a valid "
            "current state. The migration needs the old ds30 CDC loader: "
            "install dbfe7d0d... by ICSP, remove all ICSP wiring, boot, then "
            "run against the old loader's serial 04d8:faff port. No COM6/"
            "application port is required.",
            (note,) if note else ())

    if old_app_ports:
        if len(old_app_ports) > 1:
            return V4BoardState(
                UNKNOWN, None, None, False,
                "multiple old application CDC ports are present; pass --app-port",
                tuple(old_app_ports))
        return V4BoardState(
            OLD_APP, old_app_ports[0], None, False,
            "old application is running (04d8:fb00); use --enter to send '$' "
            "and enter the old ds30 loader, or enter it manually",
            ())

    return V4BoardState(
        UNKNOWN, None, None, False,
        "no V4 new-DFU, old-application, or old-loader USB state was found",
        ())
