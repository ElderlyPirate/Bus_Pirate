#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2009 Joseph Jezak <josejx@gentoo.org>
# Copyright (C) 2026 Bus Pirate contributors
"""AN1157/P24QP host, retaining Joseph Jezak's command API and GPL grant.

Not ds30. Packet framing and core CLI follow scripts/P24qp.py; see README.md
for provenance and the distributed COPYING for GPL version 2 or later.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import sys
import time
from typing import Protocol, TypedDict

import yaml

if __package__:
    from ihex import HEX_File, record
else:
    # Keep the historical standalone command usable without installing a package.
    sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "host"))
    from ihex import HEX_File, record

STX, ETX, DLE = 0x55, 4, 5
MAX_PACKET = 261
BAUD_RATE = 115200
RESPONSE_TIMEOUT = 3.0
ROW_PC = 128
ROW_BYTES = 256
PAGE_PC = 1024
BLANK_ROW = bytes([255, 255, 255, 0]) * 64
DEFAULT_DEVICES = Path(__file__).with_name("devices.yaml")


class ProtocolError(RuntimeError):
    """The loader rejected a command, or transport/readback was invalid."""


class SerialConnection(Protocol):
    def write(self, data: bytes) -> int: ...
    def read(self, size: int = 1) -> bytes: ...
    def flush(self) -> None: ...
    def close(self) -> None: ...


class DeviceProfile(TypedDict):
    name: str
    flash_end: int
    loader_start: int
    userresetvector: int
    config_start: int


class CommandArguments(TypedDict, total=False):
    LEN: int
    ADDR: int
    DATA: bytes


def frame(data: bytes) -> bytes:
    """Original TX_PKT encoding: two STX, escaped payload/checksum, ETX."""
    if len(data) > MAX_PACKET:
        raise ProtocolError("packet exceeds device buffer")
    wire = bytearray([STX, STX])
    for byte in bytes(data) + bytes([-sum(data) & 255]):
        if byte in (STX, ETX, DLE):
            wire.append(DLE)
        wire.append(byte)
    wire.append(ETX)
    return bytes(wire)


def decode(wire: bytes) -> bytes:
    if wire[:2] != bytes([STX, STX]):
        raise ProtocolError("missing frame start")
    data, escaped = bytearray(), False
    for index, byte in enumerate(wire[2:], 2):
        if escaped:
            data.append(byte)
            escaped = False
        elif byte == DLE:
            escaped = True
        elif byte == ETX:
            if index != len(wire) - 1 or not data or sum(data) & 255:
                raise ProtocolError("invalid frame checksum/termination")
            return bytes(data[:-1])
        elif byte == STX:
            raise ProtocolError("unescaped frame start")
        else:
            data.append(byte)
        if len(data) > MAX_PACKET + 1:
            raise ProtocolError("oversized response")
    raise ProtocolError("incomplete frame")


class DeviceLoader(yaml.SafeLoader):
    pass


def unique_mapping(loader: DeviceLoader, node: yaml.MappingNode) -> dict[str | int, object]:
    result: dict[str | int, object] = {}
    for key_node, value_node in node.value:
        key = loader.construct_object(key_node)
        if type(key) not in (str, int) or key in result:
            raise ValueError("invalid or duplicate YAML key")
        result[key] = loader.construct_object(value_node)
    return result


DeviceLoader.add_constructor(
    yaml.resolver.BaseResolver.DEFAULT_MAPPING_TAG, unique_mapping
)


def profiles(path: str | Path) -> dict[int, DeviceProfile]:
    doc = yaml.load(Path(path).read_text(encoding="utf-8"), Loader=DeviceLoader)
    if (not isinstance(doc, dict) or type(doc.get("schema")) is not int
            or doc["schema"] != 1 or not isinstance(doc.get("devices"), dict)
            or not doc["devices"]):
        raise ValueError("expected device schema 1 with nonempty devices")
    for devid, profile in doc["devices"].items():
        if type(devid) is not int or not 0 <= devid <= 65535 or not isinstance(profile, dict):
            raise ValueError("invalid device entry")
        if not isinstance(profile.get("name"), str) or not profile["name"]:
            raise ValueError("invalid device name")
        for key in ("flash_end", "loader_start", "userresetvector", "config_start"):
            if type(profile.get(key)) is not int:
                raise ValueError(f"invalid {key}")
        if not (0x200 < profile["userresetvector"] == profile["loader_start"] - 4
                < profile["loader_start"] < profile["config_start"]
                == profile["flash_end"] - 4 <= 0xFFFC):
            raise ValueError("inconsistent device memory map")
        if (profile["loader_start"] % PAGE_PC or profile["flash_end"] % PAGE_PC
                or profile["flash_end"] != profile["loader_start"] + PAGE_PC):
            raise ValueError("invalid loader/configuration page boundaries")
    return doc["devices"]


def reset_goto(data: bytes, entry_limit: int) -> None:
    target = int.from_bytes(data[:2], "little")
    if (len(data) != 8 or data[2:4] != b"\x04\0" or data[4:] != bytes(4)
            or target % 2 or not 0x200 <= target < entry_limit):
        raise ValueError("missing or invalid application reset GOTO")


class PIC24F_Prog:
    def __init__(self, device_list: str | Path = DEFAULT_DEVICES,
                 SerialPort: str | None = None,
                 connection: SerialConnection | None = None) -> None:
        self.devices = profiles(device_list)
        if connection is None:
            import serial
            connection = serial.Serial(
                port=SerialPort, baudrate=BAUD_RATE,
                bytesize=serial.EIGHTBITS, parity=serial.PARITY_NONE,
                stopbits=serial.STOPBITS_ONE, timeout=0.05,
                write_timeout=RESPONSE_TIMEOUT, xonxoff=False,
                rtscts=False, dsrdtr=False,
            )
        self.ser = connection
        self.last_cmd: str | None = None
        self._closed = False
        try:
            version = self.BootloaderCMD("RD_VER")
            if version != b"\x00\x02\x00\x05":
                raise ProtocolError("requires P24QP bootloader 5.0; install once via ICSP")
            self.devid = self.GetDevice()
            if self.devid not in self.devices:
                raise ProtocolError(f"unlisted device 0x{self.devid:04x}")
            self.device = self.devices[self.devid]
        except BaseException:
            self.close()
            raise

    def __enter__(self) -> PIC24F_Prog:
        return self

    def __exit__(self, *exc: object) -> None:
        self.close()

    def close(self) -> None:
        if not self._closed:
            self._closed = True
            self.ser.close()

    def TX_PKT(self, data: bytes) -> None:
        wire = frame(data)
        if self.ser.write(wire) != len(wire):
            raise ProtocolError("short serial write")
        self.ser.flush()

    def RX_PKT(self) -> bytes:
        deadline = time.monotonic() + RESPONSE_TIMEOUT
        wire, escaped, started = bytearray(), False, 0
        while time.monotonic() < deadline:
            raw = self.ser.read(1)
            if not raw:
                continue
            byte = raw[0]
            if started < 2:
                started = started + 1 if byte == STX else 0
                if started == 2:
                    wire.extend([STX, STX])
                continue
            wire.append(byte)
            if not escaped and byte == ETX:
                return decode(wire)
            if escaped:
                escaped = False
            elif byte == DLE:
                escaped = True
            if len(wire) > 2 * (MAX_PACKET + 1) + 3:
                raise ProtocolError("oversized serial frame")
        raise ProtocolError("serial frame timeout; requires fixed 115200 8N1 P24QP 5.0")

    def BootloaderCMD(self, cmd: str, args: CommandArguments | None = None) -> bytes:
        args = {} if args is None else args
        if cmd == "RESET":
            self.TX_PKT(b"\0\0")
            return b""
        if cmd == "RD_VER":
            payload = b"\0\2"
        elif cmd == "VERIFY_OK":
            payload = b"\x08"
        elif cmd in ("RD_FLASH", "WT_FLASH", "ER_FLASH"):
            code = {"RD_FLASH": 1, "WT_FLASH": 2, "ER_FLASH": 3}[cmd]
            count, address = args["LEN"], args["ADDR"]
            if (type(count) is not int or not 1 <= count <= 255
                    or type(address) is not int or not 0 <= address < 1 << 24):
                raise ValueError("invalid command length/address")
            payload = bytes([code, count]) + address.to_bytes(3, "little") + args.get("DATA", b"")
        else:
            raise ValueError("unsupported P24QP command")
        self.TX_PKT(payload)
        response = self.RX_PKT()
        if cmd in ("WT_FLASH", "ER_FLASH", "VERIFY_OK") and response != payload[:1]:
            raise ProtocolError(f"{cmd} rejected: {response.hex()}")
        self.last_cmd = cmd
        return response

    def ReadFlash(self, address: int, length: int) -> bytes:
        if (type(address) is not int or type(length) is not int
                or address < 0 or address % 2 or length < 0 or length % 4):
            raise ValueError("read requires nonnegative aligned address/whole instructions")
        end = address + length // 2
        flash_end = self.device["flash_end"] if hasattr(self, "device") else 0x10000
        if not (address <= end <= flash_end or 0xFF0000 <= address <= end <= 0xFF0004):
            raise ValueError("read exceeds flash/device identification range")
        result = bytearray()
        while length:
            count = min(length // 4, 64)
            response = self.BootloaderCMD("RD_FLASH", {"LEN": count, "ADDR": address})
            expected = bytes([1, count]) + address.to_bytes(3, "little")
            if response[:5] != expected or len(response) != 5 + count * 4:
                raise ProtocolError("invalid read response")
            result += response[5:]
            address += count * 2
            length -= count * 4
        return bytes(result)

    def GetDevice(self) -> int:
        return int.from_bytes(self.ReadFlash(0xFF0000, 4)[:2], "little")

    def EraseFlash(self) -> None:
        # Never erase the physical loader/configuration page.
        pages = self.device["loader_start"] // PAGE_PC
        self.BootloaderCMD("ER_FLASH", {"LEN": pages, "ADDR": 0})

    def WriteFlash(self, address: int, data: bytes) -> None:
        if (type(address) is not int or not 0 <= address < self.device["loader_start"]
                or address % ROW_PC or len(data) != ROW_BYTES):
            raise ValueError("one aligned application row required")
        data = bytes(data)
        if any(data[i] not in (0, 255) for i in range(3, ROW_BYTES, 4)):
            raise ValueError("noncanonical phantom byte")
        normalized = bytearray(data)
        normalized[3::4] = bytes(64)
        data = bytes(normalized)
        if not address:
            reset_goto(data[:8], self.device["userresetvector"])
        if address == self.device["loader_start"] - ROW_PC and data[-8:] != BLANK_ROW[:8]:
            raise ValueError("row overlaps reserved application entry")
        self.BootloaderCMD("WT_FLASH", {"LEN": 1, "ADDR": address, "DATA": data})
        expected = bytearray(data)
        if not address:
            expected[:8] = struct.pack("<II", 0x040000 | self.device["loader_start"], 0)
        # Only the physical reset is substituted. Reserved entry must remain blank.
        if self.ReadFlash(address, ROW_BYTES) != expected:
            raise ProtocolError(f"readback failed at {address:06x}")

    def image_rows(self, image: HEX_File) -> tuple[dict[int, bytes], bytes]:
        limit = self.device["userresetvector"] * 2
        config = self.device["config_start"] * 2
        for address, byte in image.data.items():
            if (type(address) is not int or not 0 <= address < self.device["flash_end"] * 2
                    or type(byte) is not int or not 0 <= byte <= 255):
                raise ValueError("invalid image address/byte or image exceeds device")
            if limit <= address < config and address % 4 != 3 and byte != 255:
                raise ValueError("image overlaps loader/reserved entry")
            if address % 4 == 3 and byte not in (0, 255):
                raise ValueError("noncanonical phantom byte")
            if address >= config and address % 4 == 2 and byte not in (0, 255):
                raise ValueError("noncanonical configuration padding")
        original = bytes(image.data.get(i, 255) for i in range(8))
        reset_goto(original, self.device["userresetvector"])
        rows: dict[int, bytes] = {}
        for address in range(0, self.device["loader_start"], ROW_PC):
            data = bytes(image.data.get(address * 2 + i, 255) if i % 4 != 3 else 0
                         for i in range(ROW_BYTES))
            if data != BLANK_ROW or not address:
                rows[address] = data
        return rows, original

    def _check_configuration(self, image: HEX_File) -> None:
        start = self.device["config_start"]
        requests: list[tuple[int, int]] = []
        for pc in range(start, self.device["flash_end"], 2):
            # GA002 configuration bits occupy the low 16 bits, not the upper byte.
            supplied = [(pc * 2 + i, image.data[pc * 2 + i])
                        for i in range(2) if pc * 2 + i in image.data]
            if any(byte != 255 for _, byte in supplied):
                requests.extend(supplied)
        if not requests:
            return
        actual = self.ReadFlash(start, (self.device["flash_end"] - start) * 2)
        # Entirely erased words are padding. Explicit replacements must match.
        for address, byte in requests:
            if actual[address - start * 2] != byte:
                raise ValueError(f"configuration change at HEX {address:06x} requires ICSP")

    def Program(self, image: HEX_File, finalize: bool = True) -> None:
        rows, original = self.image_rows(image)
        self._check_configuration(image)  # Reject conflicts before the first erase.
        self.EraseFlash()
        for address, data in sorted(rows.items()):
            self.WriteFlash(address, data)
        self.BootloaderCMD("VERIFY_OK")
        if self.ReadFlash(self.device["userresetvector"], 8) != original:
            raise ProtocolError("entry commit failed")
        if finalize:
            self.BootloaderCMD("RESET")

    def ReadFile(self, filename: str | Path) -> HEX_File:
        return HEX_File().read(filename)

    def WriteFile(self, filename: str | Path) -> None:
        data = bytearray(self.ReadFlash(0, self.device["loader_start"] * 2))
        entry = self.device["userresetvector"] * 2
        data[:8] = data[entry:entry + 8]
        data[entry:entry + 8] = BLANK_ROW[:8]
        image = HEX_File()
        image.data = dict(enumerate(data))
        image.write(filename)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-s", "--serial", required=True)
    parser.add_argument("-c", "--config", type=Path, default=DEFAULT_DEVICES,
                        help="host YAML metadata, not native P24QP INI")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("-i", "--info", action="store_true")
    mode.add_argument("-a", "--auto", type=Path)
    mode.add_argument("-w", "--write", type=Path, help="verified update, stay resident")
    mode.add_argument("-r", "--read", type=Path)
    mode.add_argument("-e", "--erase", action="store_true")
    mode.add_argument("-t", "--reset", action="store_true")
    args = parser.parse_args(argv)
    try:
        image = HEX_File().read(args.auto or args.write) if args.auto or args.write else None
        with PIC24F_Prog(args.config, args.serial) as connection:
            if args.info:
                print(f"P24QP loader 5.0; {connection.device['name']}; DEVID {connection.devid:04x}")
            elif image is not None:
                connection.Program(image, finalize=bool(args.auto))
                print("Write and independent serial readback passed")
            elif args.read:
                connection.WriteFile(args.read)
            elif args.erase:
                connection.EraseFlash()
            elif args.reset:
                connection.BootloaderCMD("RESET")
    except (OSError, ValueError, yaml.YAMLError, ProtocolError) as error:
        print(f"p24qp: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
