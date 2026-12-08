# CMSIS-DAP — getting in and out

Part of the CMSIS-DAP documentation set.  This page owns the build
availability, the `0x0A` entry, the USB re-enumeration, the two deadlines and
the way back to CDC and `BBIO1`.  The transport bytes are in [usb.md](usb.md).

## Build availability

The personality is compiled into the **default v4 image**.  It is not a
terminal mode: there is no `m` menu entry and no `CMSIS-DAP>` prompt.

| Build | State | What `0x0A` does |
|---|---|---|
| v4 default | included | enters the personality |
| v4 all-features custom set | **not included** | answers `0x00`; `BBIO1` is reprinted |
| v3, any build | not available | the build stops if the switch is forced; a prebuilt image answers `0x00`, then `BBIO1` |

The v4 all-features custom set is a fixed list that leaves the personality
out.  The custom-build switch is `BP_ENABLE_CMSIS_DAP_SUPPORT`; add it to the
custom feature list to keep the personality.  The build route is
[dev/building.md](../../dev/building.md).  On v3 the switch cannot be used:
the firmware has no USB device port, and forcing it stops with:

```
#error "The CMSIS-DAP v2 personality requires Bus Pirate v4 hardware."
```

## The entry byte

There is no menu entry and no prompt.  From `BBIO1`, the entry byte is `0x0A`:

| Byte | Result | Host |
|---|---|---|
| `0x0A` | CDC detaches; the v4 re-enumerates as `04D8:FB01` | OpenOCD, pyOCD or a custom CMSIS-DAP host |

`0x0F` is not an entry byte; it is the `BBIO1` return-to-terminal action,
covered in §Getting out.

`0x0A` is accepted only from `BBIO1`.  A byte sent to the terminal is terminal
input; it does not enter the personality.  Reaching `BBIO1` is the shared
binary-layer step (20 × `0x00`); this page owns only the personality entry
that follows it.

The byte value `0x0A` is reused inside the personality: once DAP is active,
`0x0A` is `DAP_ResetTarget`, not an entry byte.  The entry byte is consumed by
the binary layer before the DAP interface exists.

## Entering from a host

A terminal emulator normally cannot send NUL bytes, so the entry is done by a
host program or script.  The example uses pyserial and a Windows port name;
use the port the host lists on another OS.

```python
import time

import serial

ser = serial.Serial("COM6", 115200, timeout=0.2)
for _ in range(20):
    ser.write(b"\x00")
reply = b""
deadline = time.monotonic() + 2.0
while len(reply) < 5 and time.monotonic() < deadline:
    reply += ser.read(5 - len(reply))
print(reply)                 # BBIO1

ser.write(b"\x0a")           # enter CMSIS-DAP; the CDC port disappears
ser.close()                  # release the port before starting the host tool
```

Close the terminal program first: only one program can hold the CDC port.
After `0x0A` the CDC port disappears; do not keep it open.

## What entering changes

The binary entry reset runs first, then the DAP layer initialises:

| Item | State after entry |
|---|---|
| header pins `AUX`, `MOSI`, `CLK`, `MISO`, `CS` | inputs, latches low |
| on-board `Vpu` pull-up source | off |
| target supply | not turned on by this personality |
| SWD pin functions | idle until the host sends `DAP_Connect` |
| `SWCLK`, `SWDIO`, `nRESET` | inputs until `DAP_Connect`; then push-pull outputs, idle high |
| `MISO` | input |
| DAP session state | SWD port disabled, 1 MHz clock request, 100 retries |

`DAP_Connect` selects SWD and arms the pins.  Before that, the header lines are
released.  The personality never switches a target supply on; power the target
externally.  The wiring is in [wiring.md](wiring.md).

## The USB route while entering

After `0x0A` the firmware detaches CDC, loads the CMSIS-DAP descriptors and
attaches.  The host sees the CDC device disappear and return as `04D8:FB01`;
the CDC serial port is gone for the duration.  The identity is in
[usb.md](usb.md).

- A host that enumerates slowly is covered by the startup budget.
- A host reset, bus reset or interface deconfiguration during the session does
  not end the personality: the same DAP descriptors stay loaded and the
  personality waits for the host to configure the interface again.
- If the host never configures the interface, the startup budget expires and
  the firmware restores CDC instead of waiting forever.

## The startup budget and the idle budget

- **Startup:** about **120 seconds** from attach to the first complete,
  non-empty request.  The budget covers enumeration, driver binding and a
  delayed first command.
- **Idle:** about **five minutes (300 seconds)** after the last request is
  processed.
- A bare zero-length OUT packet (ZLP) is not a request.  It neither counts as
  the first request nor renews the idle window.
- The idle clock starts when a request has been processed, so a long command
  does not consume the idle window.  A host that stops sending does; a host
  that stops reading a response is cut off by the IN-endpoint timeout.
- On a USB deconfiguration or bus reset, the first-request budget restarts
  after the interface is configured again.

When a deadline expires the personality ends cleanly: it releases the SWD
pins, restores CDC and returns to `BBIO1`.

## Host deconfiguration and bus reset

A USB bus reset or `SET_CONFIGURATION(0)` is **not** a personality exit.  The
main loop waits up to about 120 seconds for the host to configure the DAP
interface again:

- A reconfigured DAP interface keeps the same identity and continues.
- Replies queued for the old USB session are discarded; the new session does
  not see an old reply ahead of its first request.
- An SWD command that was already executing is not cancelled.  When it
  finishes, its reply belongs to the old session and is dropped.
- If the interface is not configured within the budget, the personality ends
  and CDC is restored.

This behaviour is what lets a USB/IP handover (Windows `usbipd` to WSL) keep
the probe in DAP mode across the deconfiguration the handover performs.

## Getting out

The personality has no exit command on the wire except the vendor byte pair.
It ends when:

| Trigger | Behaviour |
|---|---|
| idle budget expires | releases pins, restores CDC, prints `BBIO1` |
| startup budget expires | releases pins, restores CDC, prints `BBIO1` |
| vendor exit `[0x80, 0x00]` | replies `[0x80, 0x00]`, then ends as above |
| host deconfiguration not reconfigured in 120 s | ends as above |
| board reset | the board restarts; the personality is gone |

On the way out the DAP layer shuts down (releases `SWCLK`, `SWDIO`, `nRESET`
and `MISO`), the CDC descriptors are loaded and the CDC device re-enumerates.
The binary layer then prints `BBIO1` on the CDC port.  The host must configure
the CDC port before it can read that; if it does not, the firmware detaches
and retries rather than waiting forever.

From `BBIO1`, send `0x0F` for the terminal: the reply is `0x01`, then the v4
terminal reset runs and the banner and `HiZ>` prompt appear.

| Actor | Bytes | Meaning |
|---|---|---|
| host | `80 00` | vendor exit request |
| personality | `80 00` | accepted; CDC is restored next |
| personality | — | `BBIO1` after the host configures CDC |
| host | `0F` | return to the terminal |
| personality | `01` | accepted; banner and `HiZ>` follow |

Read the `[0x80, 0x00]` reply before closing the USB handle.  The firmware
waits up to about five seconds for the host to read it, then restores CDC
whether or not the read happened.

## Entering again and AVRISP coexistence

After the return to `BBIO1`, send `0x0A` again for another DAP session, or
`0x08` / `0x09` for the AVRISP-MKII personality.  The two personalities share
the v4 image but not a session: only one runs at a time.  Exit DAP first
(idle, vendor exit, or reset), then choose the next entry byte.  The entry
byte is never queued for a later session.

While DAP is active, `0x08` and `0x09` are **DAP commands**, not AVRISP entry
bytes: `0x08` is `DAP_WriteABORT` and `0x09` is `DAP_Delay`.  Exit to `BBIO1`
before entering the sibling.

## Related docs

- [usb.md](usb.md) — the identity and request framing.
- [edge-cases.md](edge-cases.md) — failed entry, CDC restore and timeout cases.
- [entering-and-framing.md](../../protocol/binary/entering-and-framing.md)
  — the shared `BBIO1` layer.
- [../avrisp/entry.md](../avrisp/entry.md) — the sibling v4 personality.
