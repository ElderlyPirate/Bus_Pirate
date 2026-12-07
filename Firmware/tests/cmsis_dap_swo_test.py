#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Host-side check of the CMSIS-DAP SWO command surface.

This talks to the Bus Pirate CMSIS-DAP v2 USB device through pyusb.  It does
not require a target: it verifies DAP_Info(SWO_BUF_SIZE), the SWO capability
bit, and the transport/mode/baud/control/status/data command exchange. A
running target may also be attached; the data check accepts either an empty or
a non-empty capture.

Windows needs the libusb-1.0 DLL directory:

    python Firmware/tests/cmsis_dap_swo_test.py \
        --libusb-dir C:/path/to/libusb --enter --exit
"""
import argparse
import os
import sys
import time

import usb.backend.libusb1
import usb.core
import usb.util


def build_parser():
    parser = argparse.ArgumentParser()
    parser.add_argument("--vid", type=lambda value: int(value, 0), default=0x04D8)
    parser.add_argument("--pid", type=lambda value: int(value, 0), default=0xFB01)
    parser.add_argument("--libusb-dir", default=os.environ.get("LIBUSB_DIR", ""))
    parser.add_argument("--port", default="COM6")
    parser.add_argument("--enter", action="store_true",
                        help="enter BBIO1 then 0x0A before opening the DAP")
    parser.add_argument("--exit", action="store_true",
                        help="send the vendor exit command at the end")
    parser.add_argument("--timeout-ms", type=int, default=2000)
    return parser


def enter_dap(port):
    import serial

    serial_port = serial.Serial(port, 115200, timeout=0.2, write_timeout=2.0)
    try:
        serial_port.write(b"\x00" * 20)
        time.sleep(0.5)
        if b"BBIO1" not in serial_port.read(256):
            raise RuntimeError(f"{port} did not enter BBIO1")
        serial_port.write(b"\x0a")
        time.sleep(0.3)
    finally:
        serial_port.close()


def open_probe(args, backend):
    def find():
        return usb.core.find(idVendor=args.vid, idProduct=args.pid, backend=backend)

    device = find()
    if device is None and args.enter:
        enter_dap(args.port)
    last_error = None
    deadline = time.monotonic() + (10 if args.enter else 0)
    while True:
        if device is not None:
            try:
                interface = device.get_active_configuration()[(0, 0)]
                usb.util.claim_interface(device, interface.bInterfaceNumber)
                return device, interface
            except (usb.core.USBError, NotImplementedError) as exc:
                # Windows can enumerate the VID/PID before WinUSB is openable.
                last_error = exc
                usb.util.dispose_resources(device)
        if time.monotonic() >= deadline:
            if last_error is not None:
                raise RuntimeError(f"Could not open DAP: {last_error}") from last_error
            raise RuntimeError("DAP not found; use --enter while the BP is on CDC")
        time.sleep(0.2)
        device = find()


def valid_data(response, requested):
    count = int.from_bytes(response[2:4], "little")
    return len(response) == 4 + count and response[0] == 0x1C and count <= requested


def main():
    args = build_parser().parse_args()
    if args.libusb_dir and sys.platform == "win32":
        backend = usb.backend.libusb1.get_backend(
            find_library=lambda _: os.path.join(args.libusb_dir, "libusb-1.0.dll"))
    else:
        backend = usb.backend.libusb1.get_backend()
    if backend is None:
        print("Could not load the libusb-1.0 backend")
        return 2

    try:
        device, interface = open_probe(args, backend)
    except RuntimeError as exc:
        print(exc)
        return 2
    endpoint_out = usb.util.find_descriptor(
        interface,
        custom_match=lambda endpoint: usb.util.endpoint_direction(
            endpoint.bEndpointAddress) == usb.util.ENDPOINT_OUT)
    endpoint_in = usb.util.find_descriptor(
        interface,
        custom_match=lambda endpoint: usb.util.endpoint_direction(
            endpoint.bEndpointAddress) == usb.util.ENDPOINT_IN)

    failures = 0

    def xfer(request):
        device.write(endpoint_out, bytes(request), timeout=args.timeout_ms)
        return bytes(device.read(endpoint_in, 64, timeout=args.timeout_ms))

    def check(name, request, predicate):
        nonlocal failures
        try:
            response = xfer(request)
            passed = bool(predicate(response))
        except Exception as exc:  # noqa: BLE001
            response = None
            passed = False
            print(f"FAIL {name}: {type(exc).__name__}: {exc}")
        if passed:
            print(f"PASS {name}: {response.hex()}")
        else:
            failures += 1
            if response is not None:
                print(f"FAIL {name}: {response.hex()}")

    check("info_swo_buffer", [0x00, 0xFD],
          lambda response: response[:2] == b"\x00\x04" and len(response) == 6 and
          int.from_bytes(response[2:6], "little") == 512)
    check("caps_swd_swo_uart_atomic", [0x00, 0xF0],
          lambda response: len(response) >= 3 and response[0] == 0x00 and
          response[1] == len(response) - 2 and (response[2] & 0x15) == 0x15)
    check("transport_data", [0x17, 0x01],
          lambda response: response[:2] == b"\x17\x00")
    check("mode_uart", [0x18, 0x01],
          lambda response: response[:2] == b"\x18\x00")
    check("baud_1m", [0x19, 0x40, 0x42, 0x0F, 0x00],
          lambda response: response[0] == 0x19 and
          int.from_bytes(response[1:5], "little") == 1000000)
    check("control_start", [0x1A, 0x01],
          lambda response: response[:2] == b"\x1A\x00")
    check("status_active", [0x1B],
          lambda response: response[0] == 0x1B and
          (response[1] & 0x01) != 0 and len(response) == 6)
    check("data_request", [0x1C, 0x10, 0x00],
          lambda response: valid_data(response, 16))
    check("control_stop", [0x1A, 0x00],
          lambda response: response[:2] == b"\x1A\x00")
    check("status_inactive", [0x1B],
          lambda response: len(response) == 6 and response[0] == 0x1B and
          (response[1] & 0x01) == 0)
    check("extended_status_selected", [0x1E, 0x01],
          lambda response: len(response) == 2 and response[0] == 0x1E and
          (response[1] & 0x01) == 0)
    check("extended_count_selected", [0x1E, 0x02],
          lambda response: len(response) == 5 and response[0] == 0x1E and
          int.from_bytes(response[1:5], "little") <= 512)
    check("extended_timestamp_unsupported", [0x1E, 0x04],
          lambda response: response == b"\x1e")
    check("transport_streaming_rejected", [0x17, 0x02],
          lambda response: response[:2] == b"\x17\xFF")
    check("mode_manchester_rejected", [0x18, 0x02],
          lambda response: response[:2] == b"\x18\xFF")
    check("transport_none", [0x17, 0x00],
          lambda response: response[:2] == b"\x17\x00")
    check("mode_off", [0x18, 0x00],
          lambda response: response[:2] == b"\x18\x00")

    if args.exit:
        check("vendor_exit", [0x80, 0x00], lambda response: response == b"\x80\x00")
    usb.util.dispose_resources(device)

    if failures:
        print(f"{failures} SWO check(s) failed")
        return 1

    print("CMSIS-DAP SWO command checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
