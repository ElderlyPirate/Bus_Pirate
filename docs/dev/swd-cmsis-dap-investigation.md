# SWD design decisions (CMSIS-DAP v2 personality)

**Status:** maintainer-facing **SWD design decisions** record.  This page keeps
the reasoning behind the shipped v4 CMSIS-DAP personality and the choices that
shaped it; the earlier investigation prose is retired and this is not a build
specification.  The shipped code is at build head **`3614f611`**.  The
architecture and build specification is
[swd-architecture.md](swd-architecture.md); evidence is
[swd-verification.md](swd-verification.md).

## Context

The goal was a native CMSIS-DAP v2 debug probe on the v4 so OpenOCD, pyOCD and
GDB can debug and program ARM Cortex-M targets with **no custom host tool**.
The v3 has no USB device port and is out of scope.  The probe is one runtime
personality in the default v4 image, entered from `BBIO1` with `0x0A`, like the
in-tree AVRISP-MKII personality.  It is not a separate firmware, a menu mode or
a new USB stack.

The acceptance target was the full SWD product, not a minimal subset: DP/AP
transfers, block transfers, SWJ/SWD sequences, multi-drop, nRESET, SWO trace,
atomic commands, and Windows/Linux host validation, with no regression to CDC
or AVRISP-MKII.

## Decision: one imported core plus a Bus Pirate wrapper

The implementation uses **Free-DAP** as the single CMSIS-DAP command engine and
puts every Bus Pirate-specific behaviour in wrapper files.  Free-DAP
(`dap/dap.c`, `dap/dap.h`) is imported unmodified under BSD-3-Clause; the
wrapper, SWO extension, atomic-command layer and USB bulk transport are
Apache-2.0 Bus Pirate work.

Why this split:

- The portable Free-DAP core already implements the SWD bit engine, DP/AP
  transfers, SWJ/SWD sequences, `DAP_TransferBlock` and the command loop.
- Keeping the core byte-identical makes a future upstream update a straight
  copy and keeps the licence boundary unambiguous.
- Free-DAP predates SWO and CMSIS-DAP v2.1, so the wrapper supplies exactly
  those gaps instead of forking the core.
- A single core avoids two CMSIS-DAP implementations in one image.

## Alternatives considered

| Alternative | Why it was not used |
|---|---|
| CMSIS-DAP reference firmware (`ARM-software/CMSIS-DAP`) | Larger; target- and platform-oriented; combining it with Free-DAP would violate the "one core" rule |
| DAPLink | Heavy; a full ARM probe project, not a short PIC24 port |
| dap42 | Useful compact reference, but tied to an STM32F042 design |
| Black Magic Debug | Full debugger/GDB server; much more than a transport |
| A new CMSIS-DAP core from scratch | Duplicates a well-tested portable core and its licence record |
| Two cores (Free-DAP plus a reference for the missing handlers) | Two implementations of one contract; real inconsistency risk |

The other projects were used as references for missing pieces (SWO and atomic
commands), not vendored.

## Command-surface decision

The SWD-complete surface is the core commands plus SWJ/SWD, SWO, and the v2.1
atomic pair.  JTAG, the CMSIS-DAP UART bridge and general vendor commands are
separate non-SWD features and are not part of the acceptance matrix.

| Range | Group | Shipped |
|---|---|---|
| `0x00`-`0x0A` | Info, HostStatus, Connect, Disconnect, TransferConfigure, Transfer, TransferBlock, TransferAbort, WriteABORT, Delay, ResetTarget | yes |
| `0x10`-`0x13` | SWJ_Pins, SWJ_Clock, SWJ_Sequence, SWD_Configure | yes |
| `0x14`-`0x16` | JTAG Sequence/Configure/IDCODE | no (SWD only) |
| `0x17`-`0x1E` | SWO Transport/Mode/Baudrate/Control/Status/Data/ExtendedStatus; SWD_Sequence | yes (NRZ UART only) |
| `0x7E`, `0x7F` | QueueCommands, ExecuteCommands | yes |
| `0x80` | Bus Pirate vendor exit `[0x80, 0x00]` | yes |
| v2.1 UART bridge | separate feature | no |

## Target and host decision

- **Single-drop proof:** STM32F103RBT6.  It covers SWD, DP/AP memory, flash
  erase/program/verify, reset/boot, SWO on PB3/TRACESWO and source-level GDB.
- **Multi-drop reference:** RP2040.  One board exposes several DPs on one
  SWCLK/SWDIO pair; OpenOCD and pyOCD already exercise the multi-drop path.
- **Husky:** a known-good reference probe and programmer, not the device under
  test.
- **Hosts:** Windows 10 with WinUSB/libusb, and WSL2 Ubuntu with `usbipd-win`
  passthrough.  There is no native non-WSL Linux result.
- **Rejected multi-drop candidates:** RP2350 (single DP; multi-drop is for
  several chips on one bus), LPC55S69 (one DP with CPU0/CPU1 APs, not
  multi-drop).  A two-part STM32H5 pair was considered for a QFP64 socket but
  was not needed for the validation.

The SWD command path and TARGETSEL support exist from the first bring-up; the
RP2040 validation is a milestone, not a separate firmware version.

## Closed open decisions

| Decision | Value | Note |
|---|---|---|
| USB identity | VID `0x04D8`, PID `0xFB01` | Bus Pirate VID; `0xFB00` stays the CDC image |
| Transport | vendor-class bulk, EP2 OUT/IN, 64-byte packets | CMSIS-DAP v2 bulk, not HID |
| nRESET pin | `AUX` | `CS` is not otherwise used and `AUX` is the side signal |
| SWO pin | `MISO` / `RD3` input | UART2 RX takeover; TX and MOSI PPS untouched |
| SWO transport | NRZ UART, synchronous `DAP_SWO_Data` | Manchester and WinUSB streaming are not implemented |
| SWD clock | 1 MHz request clamp; delivered rate lower | not calibrated; scope numbers are a starting point |
| Idle exit | 300 s after the last processed request | 300 s is the fixed value in this image; final policy is a product decision |
| v3 | compile-time refusal | no USB device port |

## Consequences and tradeoffs

- **Positive:** a standard host protocol, one image, one core, a clean licence
  boundary, and a wrapper that can track a Free-DAP update.
- **Negative:** the core has no SWO or atomic commands, so the wrapper carries
  real protocol code; the SWD clock is slower than the request; and the
  synchronous core cannot preempt a running transfer.
- **Kept out of the core:** every Bus Pirate workaround (16-bit clock scaling,
  256-clock sequence, pin wait, vendor exit) is in `dap_core.c` or
  `dap_queue.c`, not in `dap/dap.c`.
- **Sizing:** the personality forced the V4 image onto `-mlarge-code`; the V4
  program region is at 51% and data at 93% at `3614f611`.  The V3 image does
  not include the personality.

## Verification

The independent audit and the bench matrix are recorded in
[swd-verification.md](swd-verification.md); the native and host tests are in
[swd-testing.md](swd-testing.md); the procedures are the `swd-*-e2e.md` pages.
The audit passed the STM32 matrix and the RP2040 multi-drop matrix on the SWD
family probe images; the merged image at `3614f611` is build- and
native-verified.

## Follow-up work

- Manchester SWO and the WinUSB streaming transport are not implemented.
- The final idle budget is unresolved; 300 s works but is short for a long GDB
  session.  Options are a longer value, no timeout, or vendor-exit only.
- SWD clock calibration and the fast path remain bench work.
- A native non-WSL Linux host run is not recorded.
