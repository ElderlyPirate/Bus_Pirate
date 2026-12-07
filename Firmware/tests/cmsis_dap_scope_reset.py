# SPDX-License-Identifier: Apache-2.0

"""Capture the DAP_ResetTarget nRESET pulse on the OWON VDS1022I.

CH1 stays on CLK (header pin 2), CH2 must be on AUX/nRESET (pin 5), and both
grounds go to GND (pin 12).  The scope triggers on CH2 falling.  Run this first;
it opens the scope and waits for scope_go.  Then run the pattern generator with
DAP_SEQ=reset.
"""
import os
import sys
import time

import numpy as np

OWON = r"C:\Users\jschl\dev\Bus_Pirate\.bpv4-work\owon"
GO = r"C:\Users\jschl\AppData\Local\Temp\opencode\scope_go"
OUT = r"C:\Users\jschl\AppData\Local\Temp\opencode\swd_reset.npz"
PNG = r"C:\Users\jschl\AppData\Local\Temp\opencode\swd_reset.png"

sys.path.insert(0, os.path.join(OWON, "api", "python"))
dll = os.path.join(OWON, "lib", "win", "amd64")
os.environ["PATH"] = dll + os.pathsep + os.environ["PATH"]
if hasattr(os, "add_dll_directory"):
    os.add_dll_directory(dll)

import usb.backend.libusb0 as l0

l0._LibUSB.is_kernel_driver_active = lambda self, dev, intf: False
l0._LibUSB.detach_kernel_driver = lambda self, dev, intf: None
l0._LibUSB.attach_kernel_driver = lambda self, dev, intf: None

from vds1022 import VDS1022, CH1, CH2, DC, EDGE, FALL, NORMAL

dev = None
for attempt in range(10):
    try:
        dev = VDS1022(debug=0)
        break
    except Exception as exc:  # noqa: BLE001
        print("scope retry", attempt, repr(exc), flush=True)
        time.sleep(1.0)
if dev is None:
    print("SCOPE DID NOT OPEN", flush=True)
    sys.exit(4)

print("SCOPE OPEN", dev.serial, flush=True)
dev.set_timerange("50ms")
dev.set_channel(CH1, range="10v", offset=0.2, probe="x10", coupling=DC)
dev.set_channel(CH2, range="10v", offset=0.2, probe="x10", coupling=DC)
dev.set_trigger(CH2, EDGE, FALL, position=0.05, level=0.5, sweep=NORMAL)
time.sleep(1.0)
print("SCOPE READY", dev.serial, flush=True)

if os.path.exists(GO):
    os.remove(GO)
deadline = time.time() + 25
while not os.path.exists(GO) and time.time() < deadline:
    time.sleep(0.1)
print("GO", os.path.exists(GO), flush=True)

frame = dev.fetch()
# Discard the first acquisition; the VDS1022 can return a frame captured
# before the channel range/offset settings have settled.
time.sleep(0.05)
frame = dev.fetch()
ch1 = np.asarray(list(frame.ch1.y()), dtype=float)
ch2 = np.asarray(list(frame.ch2.y()), dtype=float)
rate = float(dev.sampling_rate)
dt = 1.0 / rate

mid2 = (ch2.min() + ch2.max()) / 2.0
hi2 = ch2 >= mid2
fall = np.where(hi2[:-1] & (~hi2[1:]))[0] + 1
rise = np.where((~hi2[:-1]) & hi2[1:])[0] + 1

print("samples", len(ch2), "rate", rate, "nRESET %.2f..%.2f V" %
      (ch2.min(), ch2.max()), flush=True)
print("falling_edges", len(fall), "rising_edges", len(rise), flush=True)
if len(fall) and len(rise):
    f0 = fall[0]
    r0 = rise[rise > f0]
    if len(r0):
        low_s = (r0[0] - f0) * dt
        print("first_low %.3f ms" % (low_s * 1e3), flush=True)
        f1 = fall[fall > r0[0]]
        if len(f1):
            high_s = (f1[0] - r0[0]) * dt
            print("following_high %.3f ms" % (high_s * 1e3), flush=True)
        else:
            print("following_high extends past capture", flush=True)
np.savez(OUT, ch1=ch1, ch2=ch2, rate=rate)

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    t = np.arange(len(ch2)) * 1e3 / rate
    fig, ax = plt.subplots(2, 1, figsize=(12, 5), sharex=True)
    ax[0].plot(t, ch1, lw=1)
    ax[0].set_ylabel("SWCLK (V)")
    ax[0].grid(True)
    ax[1].plot(t, ch2, lw=1)
    ax[1].set_ylabel("nRESET/AUX (V)")
    ax[1].set_xlabel("time (ms)")
    ax[1].grid(True)
    ax[0].set_title("BP v4 CMSIS-DAP ResetTarget nRESET pulse")
    fig.tight_layout()
    fig.savefig(PNG, dpi=130)
    print("PLOT", PNG, flush=True)
except Exception as exc:  # noqa: BLE001
    print("plot error", repr(exc), flush=True)

print("CAPTURE SAVED", flush=True)
