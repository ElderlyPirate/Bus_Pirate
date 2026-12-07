# CMSIS-DAP v2 personality

**Status:** SWD core and USB bulk personality implemented as a runtime
personality in the default v4 image; the core passes its host-native
simulation.  The `6c263e88` V4 image passes the no-target battery, both pyOCD
and OpenOCD discover it, and a Dollatek RP2040 multi-drop target is
bench-validated for attach, both cores, halt/resume, SRAM, hardware breakpoint,
SYSRESETREQ and flash erase/program/read with pyOCD and OpenOCD dev head
`eda6152` (Boya BY25Q128AS).  The written MicroPython image also enumerated as
`2E8A:0005` and its REPL answered.  An STM32F103RBT6 single-drop target is
validated for 128 KiB flash erase/write/verify, reset into main flash and
execution; it was restored to blank.  The `9c1e9ddc` V4 image adds **NRZ SWO
capture** on `MISO`/`RD3`; the same STM32F103RBT6 emitted ITM trace on
PB3/TRACESWO at 1 and 2 Mbaud and OpenOCD decoded repeated `BP-SWO-OK\r\n`.
OpenOCD 0.12 can debug but does not recognize the RP2040 board's QSPI ID
(`0x00184068`), so 0.12 cannot program that board.  Source-level GDB with an
ELF, symbols, flash breakpoints, stepping and a backtrace passes; the final
idle policy remains pending.  See
[`docs/dev/swd-rp2040-e2e.md`](../../docs/dev/swd-rp2040-e2e.md),
[`docs/dev/swd-stm32f103-e2e.md`](../../docs/dev/swd-stm32f103-e2e.md) and
[`docs/dev/swd-swo-e2e.md`](../../docs/dev/swd-swo-e2e.md).

This directory contains the native CMSIS-DAP v2 personality for the Bus Pirate
v4.  It is not a separate image: like AVRISP-MKII, it is entered from the
binary bitbang layer (`BBIO1`) with byte `0x0A`, re-enumerates the v4 as a
vendor-class bulk device, and restores the CDC device when it ends.  The
complete build specification is
[`docs/dev/swd-cmsis-dap-investigation.md`](../../docs/dev/swd-cmsis-dap-investigation.md);
the user-facing page is
[`docs/programmers/cmsis_dap/README.md`](../../docs/programmers/cmsis_dap/README.md).

## Files

| File | Responsibility |
|---|---|
| `dap/` | Imported Free-DAP core (`dap.c`, `dap.h`), kept unmodified |
| `dap_config.h` | v4 pin map, Free-DAP configuration, inline SWD physical layer |
| `dap_core.c` / `dap_core.h` | Public wrapper around Free-DAP |
| `dap_internal.h` | Private command shim shared with the atomic-command layer |
| `dap_queue.c` / `dap_queue.h` | CMSIS-DAP v2.1 `DAP_QueueCommands` and `DAP_ExecuteCommands` |
| `dap_swo.c` / `dap_swo.h` | SWO command surface, 512-byte capture ring and status bits |
| `dap_swo_hw.c` | PIC24 UART2 RX capture on `MISO`/`RD3` |
| `cmsis_dap.c` / `cmsis_dap.h` | Personality entry and USB request framing |
| `usb_cmsis_dap.c` / `usb_cmsis_dap.h` | Descriptors, EP2 bulk transport, re-enumeration |

The PHY stays inline in `dap_config.h`; it is small enough that a separate
`swd_phy.c` would add no value.

## Licensing

The Bus Pirate-authored SWD port, USB/build code and tests are
**Apache-2.0**.  The imported Free-DAP core remains **BSD-3-Clause**.
Existing Bus Pirate components retain their own terms.  See
[README.licensing.md](README.licensing.md).

## Build

The personality is part of the default v4 image and is selected at runtime:

```
make -C Firmware BP_VERSION=V4
# -> Firmware/bpv4.hex
```

The default V4 and V3 builds are unchanged in structure: V4 includes the
personality, V3 does not (the v4-only guard in `configuration.h` stops a v3
build that forces the feature).  There is no separate CMSIS-DAP hex.

## Entry and exit

1. Reach `BBIO1` (20 × `0x00`).
2. Send byte `0x0A`.  The CDC device detaches and the v4 re-enumerates as
   `04D8:FB01`.
3. Open the probe with OpenOCD or pyOCD.  The startup budget is 120 seconds
   to the first complete request; after that the provisional idle budget is
   five minutes.
4. The personality ends on the idle budget, a board reset, the vendor command
   `[0x80, 0x00]`, or a host deconfiguration/bus reset that is not followed by
   DAP reconfiguration within 120 seconds.  It releases the SWD pins, restores
   CDC and returns to `BBIO1`; send `0x0F` from `BBIO1` for the terminal.
  A USB reset/deconfiguration followed by reconfiguration keeps the same DAP
  identity; this is what makes `usbipd`/WSL passthrough work.

Reconfiguration discards bulk replies from the old USB session. It does not
cancel an SWD command that was already executing.

The idle budget is provisional and belongs to the bench test list; a long GDB
idle session may require no timeout or a longer value.

## Public interface

```c
int dap_core_init(void);
int dap_core_process(const uint8_t *req, int req_len,
                     uint8_t *resp, int resp_max);
```

`dap_core_process()` returns the number of response bytes, `0` for a
`DAP_TransferAbort` (Free-DAP's no-response convention), or `-1` for invalid
arguments or an unusable response buffer.  The transport owns USB packet
framing and must supply a response buffer large enough for one atomic block.

## Pin map

| Signal | Bus Pirate pin | PIC24FJ256GB106 pin |
|---|---|---|
| SWCLK | CLK | RD2 |
| SWDIO | MOSI | RD1 |
| nRESET | AUX | RD5 |
| SWO | MISO | RD3 (input) |

AUX is used for nRESET rather than CS because AUX is the conventional Bus
Pirate side signal and CS is not otherwise needed by SWD.  All outputs are
push-pull and are driven through the `LATx` latch aliases.  SWO is input-only:
`dap_swo_hw.c` takes over the UART2 receiver on `MISO`/`RD3` and leaves the
UART2 transmitter and the SWDIO/MOSI PPS output alone.

## Clock configuration

Free-DAP stores the requested SWD frequency in a plain `int`, which is 16 bits
on XC16.  The wrapper scales `DAP_SWJ_Clock` by 32 and compensates with the
delay constant so the requested rate remains the actual target; the default
scaled value (31250) corresponds to 1 MHz.  Requests above 1 MHz clamp to that
rate until the delay calibration is measured.

`DAP_Delay` and the `DAP_SWJ_Pins` wait are handled by the wrapper in
microseconds with `bp_delay_us()`, so they are independent of the SWD clock
scaling.  All constants are in the `BP_CMSIS_DAP_TIMING_*` block in
`dap_config.h`.

Timing is a conservative starting point, not a calibration.  The requested SWD
rate and pulse widths are bench-pending.  Scope measurements: 1 MHz→357–370 kHz,
500 kHz→250 kHz, 250 kHz→156.25 kHz and 100 kHz→71.43 kHz.  A full 255-bit 0xAA
burst has 255 clocks and LSB-first bits; the bit-loop overhead dominates and
1 MHz is not reached yet.

`DAP_SWJ_Sequence` supports all 1 to 256 clocks. The wrapper handles the
zero count (256 clocks) as two byte-aligned chunks through Free-DAP.

## Atomic commands

The CMSIS-DAP v2.1 commands have the same packet layout:

```
request:  [0x7E or 0x7F, NumCmd, command requests...]
response: [0x7F, NumCmd, command responses...]
```

`DAP_QueueCommands` (0x7E) and `DAP_ExecuteCommands` (0x7F) each carry one
complete block and are answered in the same request/response exchange.
0x7F is the strict atomic form used by OpenOCD and pyOCD; 0x7E packets are
executed in the order they arrive, matching the CMSIS-DAP reference firmware.
The atomic-command capability bit is reported in `DAP_Info(Capabilities)`.

## SWO trace

SWO NRZ is captured on `MISO` / `RD3` by the UART2 receiver.  The receiver is
configured RX-only at the requested baud rate, so the UART2 transmitter and the
SWDIO/MOSI pin remain owned by SWD.  `dap_swo.c` keeps a 512-byte ring and
implements:

| Command | Response |
|---|---|
| `0x17` Transport | `[0x17, status]`; only transport 1 (Data) is accepted |
| `0x18` Mode | `[0x18, status]`; only mode 1 (UART) is accepted |
| `0x19` Baudrate | `[0x19, actual-baud32]` |
| `0x1A` Control | `[0x1A, status]`; start flushes the ring |
| `0x1B` Status | `[0x1B, status, count32]` |
| `0x1C` Data | `[0x1C, status, count16, data...]` |
| `0x1E` ExtendedStatus | `[0x1E, (status), (count32)]`; control bits 0 and 1 select the fields |

`DAP_Info(SWO_BUF_SIZE)` returns 512, and `DAP_Info(Capabilities)` adds
`DAP_CAP_SWO_UART` (bit 2).  Status bit 0 is capture active, bit 6 is a
framing/parity stream error and bit 7 is a ring or UART overrun.  Manchester
mode and the WinUSB streaming transport are rejected with `DAP_ERROR`.
Timestamp capability is not advertised, so ExtendedStatus omits the optional
index/timestamp pair.

The STM32F103RBT6 test image is `Firmware/tests/stm32f103_swo/`; the full
procedure is [`docs/dev/swd-swo-e2e.md`](../../docs/dev/swd-swo-e2e.md).

## USB transport

The personality enumerates as a vendor-class device at `04D8:FB01` with one
bulk OUT and one bulk IN endpoint on EP2, 64-byte packets and a `CMSIS-DAP`
interface string.  One bulk packet is one request, up to 64 bytes; the response
is one packet of up to 64 bytes.  No ZLP terminator is used, and a stray ZLP is
ignored.  Re-enumeration follows the AVRISP-MKII path.

## Tests

The host-native harness is at `Firmware/tests/test_cmsis_dap.py`.  It compiles
the production `dap.c`, `dap_core.c`, `dap_queue.c` and `dap_swo.c` against a
mock `dap_config.h`, drives a simulated SWD target and a simulated SWO
receiver, and covers DAP_Info, Connect, TransferConfigure, Delay, SWJ_Pins, the
clock path, DP IDCODE, AP memory, TransferBlock, WriteABORT, SWJ_Sequence,
SWD_Sequence line reset/TARGETSEL, TransferAbort, both atomic command forms,
and the complete SWO command surface (transport, mode, baud, control, status,
data, extended status, overflow/error bits and flush):

```
python Firmware/tests/test_cmsis_dap.py
```

The real-device SWO command check is:

```
python Firmware/tests/cmsis_dap_swo_test.py --libusb-dir <dir> --enter --exit
```

The core translation units are also compiled for the PIC24 with XC16 2.10
using the project include set.  The remaining XC16 warnings are inside
upstream `dap.c`: `1 << 16` in the unused JTAG abort enum and `1 << 30` in the
`dap_clock_test()` diagnostic.  JTAG is compiled out and `dap_clock_test()` is
not part of the personality.

The STM32F103RBT6 SWO/ITM target image lives at
`Firmware/tests/stm32f103_swo/` with its own build and capture instructions.

## Not done here

- SWO Manchester mode and the WinUSB streaming transport.  NRZ with the
  synchronous `DAP_SWO_Data` transport is implemented and bench-validated.
- Sustained SWO overflow stress beyond the 512-byte ring.
- `DAP_TransferAbort` is accepted without a reply but cannot preempt the
  synchronous transfer already executing.
- The five-minute idle exit works (measured 295 s); the final idle value is a
  product decision: 30 minutes recommended for GDB, or no timeout.
