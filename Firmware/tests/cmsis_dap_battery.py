#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""No-target CMSIS-DAP v2 battery for the Bus Pirate v4.

The target is intentionally absent.  Transfer tests assert that the probe
answers without hanging and returns a no-ACK result; they do not assert IDCODE
or memory contents.  Enter the personality with --enter (BBIO1 0x0A) and use
--exit to exercise the vendor exit.

Example:
    python Firmware/tests/cmsis_dap_battery.py --enter --libusb-dir <dir>

The JSON report is written with --json.
"""
import argparse
import json
import os
import sys
import time
import usb.core
import usb.util
import usb.backend.libusb1


def build_parser():
    p = argparse.ArgumentParser()
    p.add_argument("--vid", type=lambda s: int(s, 0), default=0x04D8)
    p.add_argument("--pid", type=lambda s: int(s, 0), default=0xFB01)
    p.add_argument("--libusb-dir", default=os.environ.get("LIBUSB_DIR", ""))
    p.add_argument("--port", default="COM6")
    p.add_argument("--enter", action="store_true", help="enter BBIO1 0x0A first")
    p.add_argument("--exit", action="store_true", help="send vendor exit at the end")
    p.add_argument("--json", default="")
    p.add_argument("--timeout-ms", type=int, default=2000)
    return p


def enter_dap(port):
    import serial
    ser = serial.Serial(port, 115200, timeout=0.2, write_timeout=2.0)
    try:
        ser.write(b"\x00" * 20)
        time.sleep(0.5)
        ser.read(256)
        ser.write(b"\x0a")
        time.sleep(0.3)
    finally:
        ser.close()


def find_bp(vid, pid, backend):
    return usb.core.find(idVendor=vid, idProduct=pid, backend=backend)


def main():
    args = build_parser().parse_args()
    if args.libusb_dir:
        os.add_dll_directory(args.libusb_dir)
        os.environ["PATH"] = args.libusb_dir + os.pathsep + os.environ["PATH"]

    backend = usb.backend.libusb1.get_backend()
    dev = find_bp(args.vid, args.pid, backend)
    if dev is None and args.enter:
        enter_dap(args.port)
        for _ in range(50):
            dev = find_bp(args.vid, args.pid, backend)
            if dev is not None:
                break
            time.sleep(0.2)
    if dev is None:
        print("DAP NOT FOUND; use --enter while the BP is on the CDC port")
        return 2

    cfg = dev.get_active_configuration()
    intf = cfg[(0, 0)]
    usb.util.claim_interface(dev, intf.bInterfaceNumber)
    ep_out = usb.util.find_descriptor(
        intf,
        custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress)
        == usb.util.ENDPOINT_OUT,
    )
    ep_in = usb.util.find_descriptor(
        intf,
        custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress)
        == usb.util.ENDPOINT_IN,
    )

    results = []

    def xfer(req):
        dev.write(ep_out, bytes(req), timeout=args.timeout_ms)
        return bytes(dev.read(ep_in, 64, timeout=args.timeout_ms))

    def check(name, req, predicate, note=""):
        try:
            resp = xfer(req)
            ok = predicate(resp)
            results.append({
                "name": name, "pass": bool(ok), "request": bytes(req).hex(),
                "response": resp.hex(), "note": note,
            })
            print(("PASS " if ok else "FAIL ") + name, req.hex() if isinstance(req, bytes) else bytes(req).hex(), "->", resp.hex())
            return resp if ok else None
        except Exception as exc:  # noqa: BLE001
            results.append({
                "name": name, "pass": False, "request": bytes(req).hex(),
                "response": None, "note": f"{type(exc).__name__}: {exc}",
            })
            print("FAIL", name, type(exc).__name__, exc)

    # Identity and transport.
    check("USB01_DAP_Info_vendor", [0x00, 0x01],
          lambda r: r[0] == 0x00 and len(r) >= 2)
    check("USB02_DAP_Info_product", [0x00, 0x02],
          lambda r: r[0] == 0x00 and b"Bus Pirate" in r[2:])
    check("USB03_DAP_Info_serial", [0x00, 0x03],
          lambda r: r[0] == 0x00 and r[1] > 0)
    check("USB04_DAP_Info_cmsis", [0x00, 0x04],
          lambda r: r[0] == 0x00 and r[2:2 + r[1]].startswith(b"2.1"))
    firmware = check("USB05_DAP_Info_fw", [0x00, 0x09],
                     lambda r: len(r) > 2 and r[0] == 0x00 and r[1] == len(r) - 2)
    check("USB06_DAP_Info_caps", [0x00, 0xF0],
          lambda r: r[0] == 0x00 and (r[2] & 0x01) != 0)
    check("USB07_DAP_Info_packet_size", [0x00, 0xFF],
          lambda r: r[0] == 0x00 and r[2] == 64)

    # Connect / clock / pins / sequences.
    check("USB08_connect_swd", [0x02, 0x01], lambda r: r[:2] == b"\x02\x01")
    check("USB08b_disconnect", [0x03], lambda r: r[0] == 0x03)
    check("USB08c_connect_again", [0x02, 0x01], lambda r: r[:2] == b"\x02\x01")
    check("USB09_transfer_configure", [0x04, 0, 0, 0, 0, 0],
          lambda r: r[0] == 0x04)
    check("USB10_clock_1mhz", [0x11, 0x40, 0x42, 0x0F, 0x00],
          lambda r: r[:2] == b"\x11\x00")
    check("USB11_clock_zero_rejected", [0x11, 0, 0, 0, 0],
          lambda r: r[:2] == b"\x11\xff")
    check("USB12_pins_reset_high", [0x10, 0x80, 0x80, 0, 0, 0, 0],
          lambda r: r[0] == 0x10 and (r[1] & 0x80) != 0)
    check("USB12b_pins_swdio_high", [0x10, 0x02, 0x02, 0, 0, 0, 0],
          lambda r: r[0] == 0x10 and (r[1] & 0x02) != 0)
    check("USB12c_pins_swdio_low", [0x10, 0x00, 0x02, 0, 0, 0, 0],
          lambda r: r[0] == 0x10 and (r[1] & 0x02) == 0)
    check("USB13_pins_reset_low", [0x10, 0x00, 0x80, 0, 0, 0, 0],
          lambda r: r[0] == 0x10 and (r[1] & 0x80) == 0)
    check("USB14_pins_reset_high", [0x10, 0x80, 0x80, 0, 0, 0, 0],
          lambda r: r[0] == 0x10 and (r[1] & 0x80) != 0)
    check("USB15_swj_sequence", [0x12, 16, 0x33, 0xCC],
          lambda r: r[:2] == b"\x12\x00")
    check("USB16_swd_line_reset", [0x1D, 1, 0x38] + [0xFF] * 8,
          lambda r: r[0] == 0x1D)
    check("USB17_jtag_to_swd", [0x12, 16, 0x9E, 0xE7],
          lambda r: r[:2] == b"\x12\x00")
    check("USB18_swd_to_dormant", [0x12, 16, 0xBC, 0xE3],
          lambda r: r[:2] == b"\x12\x00")

    targetsel = 0x04740041
    seq = [0x1D, 4, 0x38] + [0xFF] * 7 + [0x08, 0x99, 0x85, 0x21]
    seq += list(targetsel.to_bytes(4, "little"))
    seq.append(bin(targetsel).count("1") & 1)
    check("USB19_targetsel_sequence", seq, lambda r: r[0] == 0x1D)

    # No-target transfers: answer required, no-ACK accepted.
    check("USB20_transfer_no_target", [0x05, 0x00, 0x01, 0x02],
          lambda r: r[0] == 0x05, "no target: no-ACK is expected")
    check("USB21_transfer_block_no_target", [0x06, 0x00, 0x04, 0x00, 0x0F],
          lambda r: r[0] == 0x06, "no target: status is not a pass criterion")
    check("USB22_write_abort", [0x08, 0x00, 0x1E, 0, 0, 0],
          lambda r: r[0] == 0x08)
    check("USB23_delay", [0x09, 0x01, 0x00],
          lambda r: r[:2] == b"\x09\x00")
    check("USB24_reset_target", [0x0A],
          lambda r: r[0] == 0x0A and len(r) >= 2)
    check("USB25_host_status", [0x01, 0x00, 0x01],
          lambda r: r[0] == 0x01)

    exec_block = [0x7F, 0x02,
                  0x10, 0x80, 0x80, 0, 0, 0, 0,
                  0x09, 0x01, 0x00]
    check("USB26_execute_commands", exec_block,
          lambda r: r[:3] == b"\x7f\x02\x10")
    check("USB27_queue_commands", [0x7E] + exec_block[1:],
          lambda r: r[:3] == b"\x7f\x02\x10")

    # 64-byte request and transport edge cases.
    big = [0x05, 0x00, 61] + [0x02] * 61
    check("USB28_exact_64_byte_request", big,
          lambda r: r[0] == 0x05, "one packet, no ZLP")
    try:
        dev.write(ep_out, b"", timeout=args.timeout_ms)
        check("USB29_zlp_ignored_then_info", [0x00, 0x01],
              lambda r: r[0] == 0x00, "bare ZLP then Info")
    except Exception as exc:  # noqa: BLE001
        results.append({"name": "USB29_zlp_ignored_then_info",
                        "pass": False, "request": "", "response": None,
                        "note": f"pyusb ZLP: {type(exc).__name__}: {exc}"})
        print("FAIL USB29_zlp_ignored_then_info", type(exc).__name__, exc)

    check("USB30_truncated_clock", [0x11],
          lambda r: r == b"\xff")
    check("USB31_truncated_write_abort", [0x08, 0x00],
          lambda r: r == b"\xff")
    check("USB32_oversized_block", [0x06, 0x00, 0xFE, 0x7F, 0x0F],
          lambda r: r == b"\xff")
    check("USB33_unknown_command", [0xFE],
          lambda r: r == b"\xff")

    try:
        dev.write(ep_out, b"\x07", timeout=args.timeout_ms)
        time.sleep(0.05)
        check("USB35_abort_no_reply_then_info", [0x00, 0x01],
              lambda r: r[0] == 0x00, "abort has no reply; next Info must work")
    except Exception as exc:  # noqa: BLE001
        results.append({"name": "USB35_abort_no_reply_then_info",
                        "pass": False, "request": "07", "response": None,
                        "note": f"{type(exc).__name__}: {exc}"})
        print("FAIL USB35_abort_no_reply_then_info", type(exc).__name__, exc)

    check("USB36_disconnect", [0x03], lambda r: r[0] == 0x03)

    if args.exit:
        check("USB37_vendor_exit", [0x80, 0x00],
              lambda r: r == b"\x80\x00")

    passed = sum(1 for r in results if r["pass"])
    failed = len(results) - passed
    print(f"SUMMARY {passed} passed, {failed} failed")
    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump({"device": {"vid": hex(args.vid), "pid": hex(args.pid)},
                       "firmware": (firmware or b"")[2:].rstrip(b"\x00").decode("ascii", "replace"),
                       "results": results}, f, indent=2)
    try:
        if not args.exit:
            usb.util.release_interface(dev, intf.bInterfaceNumber)
        usb.util.dispose_resources(dev)
    except Exception:
        pass
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
