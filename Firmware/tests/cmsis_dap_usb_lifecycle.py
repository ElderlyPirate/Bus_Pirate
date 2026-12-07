#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise DAP USB reset and SET_CONFIGURATION recovery on Linux.

Enter DAP mode before running; the process needs access to its USB device.
No target is needed. Use --exit to restore CDC after a successful run.
"""

import argparse
import time

import usb.control
import usb.core
import usb.util


def open_probe():
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        dev = usb.core.find(idVendor=0x04D8, idProduct=0xFB01, serial_number="00000001")
        if dev is not None:
            try:
                if dev.get_active_configuration().bConfigurationValue == 1:
                    return dev
            except usb.core.USBError:
                pass
            usb.util.dispose_resources(dev)
        time.sleep(0.1)
    raise RuntimeError("Configured CMSIS-DAP probe not found")


def xfer(dev, request):
    if dev.write(0x02, request, timeout=3000) != len(request):
        raise RuntimeError("Incomplete DAP request")
    return bytes(dev.read(0x82, 64, timeout=3000))


def check_info(dev):
    response = xfer(dev, b"\x00\xf0")
    if (len(response) < 3 or response[0] != 0 or
            len(response) != 2 + response[1] or response[2] & 0x15 != 0x15):
        raise RuntimeError(f"Expected fresh DAP_Info, got {response.hex()}")


def reconfigure(dev):
    usb.util.release_interface(dev, 0)
    dev.set_configuration(0)
    if usb.control.get_configuration(dev) != 0:
        raise RuntimeError("Deconfiguration did not reach the device")
    dev.set_configuration(1)
    if usb.control.get_configuration(dev) != 1:
        raise RuntimeError("Reconfiguration did not reach the device")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exit", action="store_true", help="restore CDC after the test")
    args = parser.parse_args()
    dev = open_probe()
    try:
        check_info(dev)
        reconfigure(dev)
        check_info(dev)
        print("PASS SET_CONFIGURATION(0), SET_CONFIGURATION(1)", flush=True)

        # Leave a request executing across the configuration change. The new
        # session must not see the old reply ahead of its first request.
        delay_block = b"\x7f\x14" + b"\x09\x60\xea" * 20  # 20 x 60 ms
        if dev.write(0x02, delay_block, timeout=2000) != len(delay_block):
            raise RuntimeError("Incomplete delay block")
        time.sleep(0.05)
        reconfigure(dev)
        check_info(dev)
        print("PASS no stale reply after reconfiguring during DAP_ExecuteCommands", flush=True)

        usb.util.release_interface(dev, 0)
        dev.reset()
    finally:
        usb.util.dispose_resources(dev)

    dev = open_probe()
    try:
        check_info(dev)
        print("PASS USB reset and new DAP_Info", flush=True)
        if args.exit and xfer(dev, b"\x80\x00") != b"\x80\x00":
            raise RuntimeError("Missing vendor exit ACK")
    finally:
        usb.util.dispose_resources(dev)


if __name__ == "__main__":
    main()
