# SPDX-License-Identifier: Apache-2.0

"""Generate a repeating SWD wire sequence for the scope, then leave.

Select the sequence with DAP_SEQ (default aa), the requested clock with
DAP_CLOCK, and the run length with GEN_SECONDS.  The process enters the 0x0A
personality when it is not already present, creates the scope_go marker after
selecting SWD and the clock, sends the sequence continuously, and vendor-exits.
"""
import os
import sys
import time

BP_PORT = "COM6"
BP_DLL = r"C:\Users\jschl\dev\chipwhisperer\.venv\Lib\site-packages\libusb_package"
GO = r"C:\Users\jschl\AppData\Local\Temp\opencode\scope_go"
CLOCK = int(os.environ.get("DAP_CLOCK", "1000000"))
DURATION = float(os.environ.get("GEN_SECONDS", "25.0"))

os.environ["PATH"] = BP_DLL + os.pathsep + os.environ["PATH"]
if hasattr(os, "add_dll_directory"):
    os.add_dll_directory(BP_DLL)

import usb.core
import usb.util
import usb.backend.libusb1 as l1

BE = l1.get_backend()


def find_bp():
    return usb.core.find(idVendor=0x04D8, idProduct=0xFB01, backend=BE)


def enter_dap():
    import serial
    ser = serial.Serial(BP_PORT, 115200, timeout=0.2, write_timeout=2.0)
    try:
        ser.write(b"\x00" * 20)
        time.sleep(0.5)
        ser.read(256)
        ser.write(b"\x0a")
        time.sleep(0.3)
    finally:
        ser.close()


bp = find_bp()
if bp is None:
    print("DAP not present; entering 0x0A", flush=True)
    enter_dap()
    for _ in range(25):
        bp = find_bp()
        if bp is not None:
            break
        time.sleep(0.2)
if bp is None:
    print("DAP NOT FOUND", flush=True)
    sys.exit(2)

cfg = bp.get_active_configuration()
intf = cfg[(0, 0)]
usb.util.claim_interface(bp, intf.bInterfaceNumber)
ep_out = usb.util.find_descriptor(intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT)
ep_in = usb.util.find_descriptor(intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN)

TARGETSEL = 0x04740041
SEQ_TARGETSEL = bytes([0x1D, 4, 0x38] + [0xFF] * 7 + [0x08, 0x99, 0x85, 0x21]
                      + list(TARGETSEL.to_bytes(4, "little"))
                      + [bin(TARGETSEL).count("1") & 1])
SEQS = {
    # 255 clocks, 0xAA LSB first: the full data burst.
    "aa": bytes([0x12, 255] + [0xAA] * 32),
    # 56 clocks with SWDIO high: the SWD line reset.
    "line_reset": bytes([0x1D, 1, 0x38] + [0xFF] * 7),
    # 16-bit JTAG-to-SWD magic 0xE79E, LSB first on the wire.
    "jtag_swd": bytes([0x12, 16, 0x9E, 0xE7]),
    # 16-bit SWD-to-dormant magic 0xE3BC, LSB first on the wire.
    "dormant": bytes([0x12, 16, 0xBC, 0xE3]),
    # Line reset, 8 output bits 0x99, 5 input clocks, TARGETSEL + parity.
    "targetsel": SEQ_TARGETSEL,
    # DAP_ResetTarget: nRESET/AUX low for 10 ms, then high and settle.
    "reset": bytes([0x0A]),
}
SEQ_NAME = os.environ.get("DAP_SEQ", "aa")
if SEQ_NAME not in SEQS:
    print("unknown DAP_SEQ; choose", ", ".join(sorted(SEQS)), flush=True)
    sys.exit(2)
REQ = SEQS[SEQ_NAME]

if os.path.exists(GO):
    os.remove(GO)
print("GEN READY clock", CLOCK, "seq", SEQ_NAME, flush=True)

# Select SWD and the requested clock before the scope is armed.
bp.write(ep_out, b"\x02\x01", timeout=1000)
bp.read(ep_in, 64, timeout=1000)
bp.write(ep_out, bytes([0x11]) + CLOCK.to_bytes(4, "little"), timeout=1000)
print("CLOCK RESP", bytes(bp.read(ep_in, 64, timeout=1000)).hex(), flush=True)

open(GO, "w").close()

start = time.time()
count = 0
while time.time() - start < DURATION:
    try:
        bp.write(ep_out, REQ, timeout=1000)
        bp.read(ep_in, 64, timeout=1000)
        count += 1
    except Exception as exc:  # noqa: BLE001
        print("GEN ERROR", repr(exc), flush=True)
        break
    time.sleep(0.001)

print("GEN DONE", count, flush=True)
try:
    bp.write(ep_out, b"\x80\x00", timeout=1000)
    try:
        print("EXIT RESP", bytes(bp.read(ep_in, 64, timeout=1000)).hex(), flush=True)
    except Exception as exc:  # noqa: BLE001
        print("EXIT READ", repr(exc), flush=True)
except Exception as exc:  # noqa: BLE001
    print("EXIT WRITE", repr(exc), flush=True)
try:
    usb.util.release_interface(bp, intf.bInterfaceNumber)
except Exception:
    pass
try:
    usb.util.dispose_resources(bp)
except Exception:
    pass
