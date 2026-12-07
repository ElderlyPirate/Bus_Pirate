# SPDX-License-Identifier: Apache-2.0

"""Capture an SWD wire sequence on the OWON VDS1022I (scope-only process)."""
import os
import sys
import time

import numpy as np

OWON = r"C:\Users\jschl\dev\Bus_Pirate\.bpv4-work\owon"
GO = r"C:\Users\jschl\AppData\Local\Temp\opencode\scope_go"
OUT = r"C:\Users\jschl\AppData\Local\Temp\opencode\swd_scope_full.npz"
PNG = r"C:\Users\jschl\AppData\Local\Temp\opencode\swd_scope_full.png"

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
dev.set_timerange("1ms")
dev.set_channel(CH1, range="10v", offset=0.2, probe="x10", coupling=DC)
dev.set_channel(CH2, range="10v", offset=0.2, probe="x10", coupling=DC)
dev.set_trigger(CH1, EDGE, FALL, position=0.05, level=0.5, sweep=NORMAL)
time.sleep(1.0)
print("SCOPE READY", dev.serial, flush=True)

if os.path.exists(GO):
    os.remove(GO)
deadline = time.time() + 25
while not os.path.exists(GO) and time.time() < deadline:
    time.sleep(0.1)
print("GO", os.path.exists(GO), flush=True)

frame = dev.fetch()
# Discard the first acquisition: the VDS1022 can return one frame captured
# before the channel range/offset settings have settled.
time.sleep(0.05)
frame = dev.fetch()
ch1 = np.asarray(list(frame.ch1.y()), dtype=float)
ch2 = np.asarray(list(frame.ch2.y()), dtype=float)
rate = float(dev.sampling_rate)
dt = 1.0 / rate
mid1 = (ch1.min() + ch1.max()) / 2.0
mid2 = (ch2.min() + ch2.max()) / 2.0
hi1 = ch1 >= mid1
rise = np.where((~hi1[:-1]) & hi1[1:])[0] + 1
fall = np.where(hi1[:-1] & (~hi1[1:]))[0] + 1
periods = np.diff(rise) * dt
print("samples", len(ch1), "rate", rate, "pp1=%.3f pp2=%.3f" %
      (ch1.max() - ch1.min(), ch2.max() - ch2.min()), flush=True)
print("rise_edges", len(rise), "fall_edges", len(fall), flush=True)
if len(periods):
    print("period median %.6g s freq %.3f Hz" %
          (np.median(periods), 1.0 / np.median(periods)), flush=True)
if len(rise) and len(fall):
    highs = []
    lows = []
    for r in rise:
        f = fall[fall > r]
        if len(f):
            highs.append((f[0] - r) * dt)
            nxt = rise[rise > f[0]]
            if len(nxt):
                lows.append((nxt[0] - f[0]) * dt)
    if highs:
        print("high median %.6g s low median %.6g s duty %.3f" %
              (np.median(highs), np.median(lows),
               np.median(highs) / (np.median(highs) + np.median(lows))), flush=True)
bits = "".join("1" if ch2[r] >= mid2 else "0" for r in rise)
if ch2.max() - ch2.min() < 0.6 and ch2.mean() > 1.5:
    # A constant-high sequence (for example a line reset) has no edges to
    # threshold; every sampled clock sees the same high level.
    bits = "1" * len(rise)
print("bits", bits[:64], flush=True)
print("bits_len", len(bits), "starts_0101", bits.startswith("0101"), flush=True)
np.savez(OUT, ch1=ch1, ch2=ch2, rate=rate)

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    t = np.arange(len(ch1)) * 1e6 / rate
    fig, ax = plt.subplots(2, 1, figsize=(12, 5), sharex=True)
    ax[0].plot(t, ch1, lw=1); ax[0].set_ylabel("SWCLK (V)"); ax[0].grid(True)
    ax[1].plot(t, ch2, lw=1); ax[1].set_ylabel("SWDIO (V)")
    ax[1].set_xlabel("time (us)"); ax[1].grid(True)
    ax[0].set_title("BP v4 CMSIS-DAP SWD capture")
    fig.tight_layout()
    fig.savefig(PNG, dpi=130)
    print("PLOT", PNG, flush=True)
except Exception as exc:  # noqa: BLE001
    print("plot error", repr(exc), flush=True)

print("CAPTURE SAVED", flush=True)
