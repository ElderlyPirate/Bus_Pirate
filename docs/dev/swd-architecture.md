# CMSIS-DAP / SWD architecture (v4 personality)

**Status:** maintainer-facing.  Describes the shipped v4 CMSIS-DAP v2 SWD/SWO
personality and the imported Free-DAP core it absorbs.  Current code and image
facts are at build head **`3614f611`** on branch `flash/combined-final` (the
`Firmware/` tree at this docs worktree's base).

This page is the internal design record: module boundaries, request flow,
lifecycle, Free-DAP absorption rules, build integration and licensing.  The
user-facing behaviour is the committed set under
[docs/programmers/cmsis_dap/](../programmers/cmsis_dap/README.md); the tests are
in [swd-testing.md](swd-testing.md); the audit and bench evidence is in
[swd-verification.md](swd-verification.md) and the `swd-*-e2e.md` pages.

## Scope

- **In:** the v4 personality entry and framing, the Free-DAP wrapper, atomic
  commands, SWO capture, USB bulk transport, pin map, clock model, build
  wiring and the three-layer licence boundary.
- **Out:** how to use the probe (the user set), host tool installation, the
  bench procedures (separate pages), and the separate JTAG/OpenOCD paths.
- **Board:** v4 only.  The v3 has no USB device port and the build refuses the
  feature.

## What the personality is

CMSIS-DAP v2 is a runtime personality in the **default v4 image**, not a
separate firmware.  It is entered from the binary bitbang layer (`BBIO1`) with
byte `0x0A`.  The CDC device detaches, the v4 re-enumerates as a vendor-class
USB bulk device (`04D8:FB01`), and a host (OpenOCD, pyOCD, or a custom
CMSIS-DAP host) drives it.  When it ends, the SWD pins are released, CDC is
restored and the binary layer prints `BBIO1`.

It is the same integration pattern as AVRISP-MKII: one image, one runtime
personality, one standard host protocol, and the host owns the target
database, flash algorithm and reset policy.

## The Free-DAP absorption boundary

The imported core is **Free-DAP** (`dap/dap.c`, `dap/dap.h`) from
<https://github.com/ataradov/free-dap> at commit
`49a30aa350828b6ce16c09620c8d65985a7fdda8`, BSD-3-Clause (Alex Taradov).
It is kept **unmodified** and is not a separate product, library, submodule or
build artifact.  `dap/dap_build.c` compiles it into the v4 image (abridged;
`base.h` comes first so the feature macro is defined before the guard):

```c
#include "base.h"

#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT
#include "dap.c"
#endif
```

Everything the Bus Pirate adds lives in wrapper files.  That boundary is
deliberate: a future upstream update is a straight copy of `dap.c`/`dap.h`,
and every Bus Pirate workaround is visible in code that is **not** the
imported core.

| Layer | Owns | Licence |
|---|---|---|
| `dap/dap.c`, `dap/dap.h` | CMSIS-DAP command engine, SWD bit engine, transfer/sequence parsing | BSD-3-Clause |
| `dap_build.c` | Build shim; compiles the core only when the feature is on | Apache-2.0 |
| `dap_core.c` / `.h` | Public wrapper; request pre-checks, workarounds, vendor exit | Apache-2.0 |
| `dap_internal.h` | Private command shim shared with the atomic layer | Apache-2.0 |
| `dap_queue.c` / `.h` | `0x7E`/`0x7F` atomic blocks and request-length derivation | Apache-2.0 |
| `dap_swo.c` / `.h` | SWO command surface, 512-byte ring, status bits | Apache-2.0 |
| `dap_swo_hw.c` | PIC24 UART2 RX capture on `MISO`/`RD3` | Apache-2.0 |
| `dap_config.h` | Pin map, clock constants, inline SWD PHY, reset hook | Apache-2.0 |
| `cmsis_dap.c` / `.h` | Personality entry, request loop, deadlines, exit | Apache-2.0 |
| `usb_cmsis_dap.c` / `.h` | Descriptors, EP2 bulk path, CDC re-enumeration | Apache-2.0 |

`dap_config.h` stays header-only.  The comment in that file says an
out-of-line PHY should be added as `swd_phy.c/h` rather than growing the
header; the current inline PHY is small enough that a separate file would add
no value.

## Component and call flow

```
BBIO1 (protocol_binary/binary_io.c, 0x0A)
  -> cmsis_dap_enter()                 cmsis_dap.c
       -> usb_cmsis_dap_switch_to_dap() usb_cmsis_dap.c
       -> dap_core_init()               dap_core.c -> dap_init(), dap_swo_init()
       -> loop: usb_cmsis_dap_read_request() -> dap_core_process()
                 -> dap_queue_handle_block()      (0x7E / 0x7F)
                 -> dap_internal_process_one()
                      -> dap_swo_process()          (SWO + DAP_Info SWO size)
                      -> dap_process_request()      dap/dap.c
                           -> DAP_CONFIG_* inline PHY (dap_config.h)
                 -> usb_cmsis_dap_send_response()
       -> dap_core_shutdown() -> dap_swo_shutdown(), DAP_CONFIG_DISCONNECT()
       -> usb_cmsis_dap_restore_cdc()
  -> binary layer prints BBIO1
```

`dap_swo_hw.c` is the only production code that touches UART2 for trace:
`dap_swo_hw_start()` calls `uart2_swo_start()`, which maps the UART2 receiver
to `MISO`/`RD3` and routes the RX interrupt to `dap_swo_rx_isr()`.  The UART2
transmitter and the SWDIO/MOSI PPS output are left alone, so SWD keeps working
while trace is captured.

## Lifecycle

1. `0x0A` is accepted only from `BBIO1`.  The byte is consumed by the binary
   layer before any DAP interface exists.  On v3, or a v4 build without the
   feature, the binary layer answers `0x00` and reprints `BBIO1`.
2. `cmsis_dap_enter()` detaches CDC, loads the DAP descriptors and attaches
   with a bounded SE0 wait (`usb_cmsis_dap_attach()`), then initialises the DAP
   core and SWO state.
3. The loop waits up to **120 s** for the host to configure the interface
   (`CMSIS_DAP_STARTUP_TIMEOUT_US`).
4. Steady state: one bulk OUT packet is read, processed, and one bulk IN
   packet is sent.  A bare ZLP is ignored.  The first processed request starts
   the **300 s inactivity budget** (`CMSIS_DAP_IDLE_TIMEOUT_US`), and every
   processed request restarts it.
5. A USB deconfiguration or bus reset is **not** an exit.  The loop waits up
   to the startup budget for the host to reconfigure the DAP interface.  The
   session generation (`usb_session_generation()`) is compared before and
   after each transfer; stale replies from the old session are dropped, and a
   command already executing is allowed to finish but its reply is discarded.
   This is what lets a `usbipd`/WSL handover keep the probe in DAP mode.
6. Exit happens on the idle budget, the startup budget when the host never
   configures, the vendor exit `[0x80, 0x00]`, or a board reset.  The SWD pins
   are released, CDC is restored, and the binary layer prints `BBIO1`.  Send
   `0x0F` from `BBIO1` for the terminal.

## Request and response contract

| Rule | Behaviour |
|---|---|
| Request unit | one bulk OUT packet, up to 64 bytes; a full 64-byte packet is complete, not a fragment |
| Response unit | one bulk IN packet, up to 64 bytes; no ZLP terminator |
| Bare ZLP | ignored; does not count as a request or renew a budget |
| Trailing bytes | ignored after a complete command |
| Truncated command | rejected with the one-byte `0xFF` before the handler runs |
| Oversized response | normal command returns `0xFF`; an atomic block truncates at the packet and reduces its count |
| Unknown command | `0xFF` |
| `DAP_TransferAbort` (`0x07`) | no reply; the next request is served normally |
| Vendor exit `0x80 0x00` | replies `0x80 0x00`, then exits |
| Other vendor bytes | `0xFF` (or the command byte plus `0xFF`) |

The response buffer is `CMSIS_DAP_RESPONSE_SIZE` = 64 bytes, matching the
endpoint packet size.  A longer response would leave bytes queued on the IN
endpoint while the host reads exactly one packet, desynchronising the next
command.

## What the wrapper adds around Free-DAP

Free-DAP predates SWO and CMSIS-DAP v2.1.  `dap_core.c` and `dap_queue.c`
supply the missing behaviour without editing the core.

| Added behaviour | Where | Why |
|---|---|---|
| `DAP_Delay` via `bp_delay_us()` | `dap_core_delay()` | delay must be real microseconds, independent of the SWD clock |
| `DAP_SWJ_Pins` write/read and bounded wait | `dap_core_swj_pins()` | Free-DAP's pin handling does not do the CMSIS-DAP wait contract; the wait is clamped to 3 s |
| `DAP_SWJ_Clock` scaling | `dap_core_scale_clock()` | Free-DAP stores the request in a 16-bit XC16 `int`; a raw 1 MHz would truncate |
| 256-clock `DAP_SWJ_Sequence` | `dap_core_swj_sequence_256()` | Free-DAP treats a zero count as no clocks; the wrapper sends two 128-bit halves |
| `DAP_TransferBlock` size pre-check | `dap_internal_process_one()` | reject an oversized read or write before the block starts |
| SWO commands and `DAP_Info(SWO_BUF_SIZE)` | `dap_swo_process()` | the core has no SWO |
| Atomic-command capability bit | `dap_internal_process_one()` | advertise `0x10` without editing the core |
| `0x7E`/`0x7F` atomic blocks | `dap_queue_handle_block()` | Free-DAP has neither command |
| Vendor exit | `dap_core_process()` | Bus Pirate extension outside the CMSIS-DAP command set |
| `TransferAbort` no-reply and request-length check | `dap_filter_request()` / `dap_expected_request_length()` | a synchronous core has no in-flight transfer; reject malformed input safely |
| Buffer-error isolation | `dap_core_process()` | check `dap_is_buf_error()` only after a dispatched request, so a short buffer cannot poison later commands |

## Atomic commands (`0x7E`, `0x7F`)

Both commands carry one complete block in one packet:

```
request:  [0x7E or 0x7F, NumCmd, command requests...]
response: [0x7F, NumCmd, command responses...]
```

There is no state between USB packets.  `dap_queue_request_length()` derives
each sub-command's length from the CMSIS-DAP definition; `dap_queue_run_block()`
dispatches each slice through `dap_internal_process_one()` and assembles the
reply in the one 64-byte response buffer.  `0x7E` is executed in order and is
not allowed inside a block; a nested `0x7F` is accepted to a depth of
`DAP_QUEUE_MAX_DEPTH` (2).  A block whose replies do not fit, or whose next
sub-command is truncated, stops at the last complete sub-command and reports
the executed count.

## SWO capture

SWO is captured as **NRZ UART** on `MISO` (header pin 3, `RD3`) by the PIC24
UART2 receiver: 8 data bits, no parity, one stop bit, LSB first.  Only the
synchronous `DAP_SWO_Data` transport is implemented; Manchester and the WinUSB
streaming transport are rejected with `DAP_ERROR`.

| Item | Value |
|---|---|
| Ring | 512 usable bytes (`DAP_SWO_BUFFER_SIZE`), 16-bit cursors masked only on index |
| Transport | `0x17` Data only |
| Mode | `0x18` UART only |
| Baud | `0x19` returns the UART solver's actual rate; `0` returns `0`; an ungenerable rate returns `0` |
| Control | `0x1A` start clears the ring and sticky errors; stop releases the receiver |
| Status | `0x1B` = `[0x1B, status, count32]`; bits `0x01` active, `0x40` stream error, `0x80` overrun |
| Data | `0x1C` returns at most 60 bytes in one 64-byte packet |
| ExtendedStatus | `0x1E` emits only the selected status/count fields; no timestamp |

The producer side (`dap_swo_rx_byte()`, `dap_swo_rx_error()`,
`dap_swo_rx_overrun()`) is ISR-safe: it publishes a 16-bit head and sets
sticky flags.  `dap_swo_hw.c` snapshots `U2STA` before reading `U2RXREG`
because `FERR`/`PERR` describe the character at the top of the FIFO, drains up
to the four-deep FIFO per interrupt, drops damaged bytes and reports a stream
error, and clears `OERR` while reporting an overrun.

## USB bulk transport

The personality is a vendor-class bulk device, not a HID CMSIS-DAP device:

| Item | Value |
|---|---|
| VID:PID | `04D8:FB01` (`0xFB00` stays the CDC image) |
| `bcdUSB` / `bcdDevice` | 2.00 / 0.02 (`0x0002`; the same `USB_DEV` constant as the CDC image) |
| interface | 1 (interface number 0), class `0xFF`, subclass 0, protocol 0, string `CMSIS-DAP` |
| endpoints | bulk OUT `0x02`, bulk IN `0x82`, 64-byte packets |
| power | bus powered, 200 mA requested |

`usb_cmsis_dap_switch_to_dap()` detaches CDC for 100 ms, loads the DAP
descriptors with `usb_init()` and attaches with a bounded SE0 wait.  The
endpoint pair is armed from `user_configured_init()` in `core_usb/cdc.c`: when
`cmsis_dap_usb_personality_active` is set it calls
`usb_cmsis_dap_configure_endpoints()` and returns instead of the CDC/AVRISP
path.  That keeps the shared USB stack unchanged apart from the dispatch hook.

`usb_cmsis_dap_restore_cdc()` is the reverse path.  It loops detach, reload the
CDC descriptors, `initCDC()` and attach until the host configures the CDC
device; a slow or restarted host gets a fresh detach/attach rather than an
unbounded wait.  The bind wait is bounded at 120 s per attempt.

## Pin map and electrical boundary

| Signal | Bus Pirate pin | PIC24FJ256GB106 pin | Direction |
|---|---|---|---|
| `SWCLK` | `CLK` | `RD2` | push-pull output |
| `SWDIO` | `MOSI` | `RD1` | push-pull, bidirectional (input during turnaround) |
| `nRESET` | `AUX` (`A0`) | `RD5` | push-pull output, idle high |
| `SWO` | `MISO` | `RD3` | input only |

Outputs are written through the `LATx` aliases, not `PORTx`, because a `PORT`
write is a read-modify-write whose read side samples the pin.  `nRESET` is
`AUX` rather than `CS` because `CS` is not otherwise used by SWD and `AUX` is
the conventional Bus Pirate side signal.  `CS`, `AUX1`, `AUX2`, `ADC` and the
5 V rail are not used.

`bp_cmsis_dap_pins_release()` releases directions **before** driving the
latches low, so teardown does not produce a falling edge on `nRESET` or
`SWCLK`.  `DAP_CONFIG_CONNECT_SWD` sets the latches high before making the pins
outputs.  The probe never enables a target supply; the entry reset leaves the
v4 `Vpu` source off and the personality does not turn it back on.

## Clock model

Free-DAP stores the SWD frequency in a plain `int`, which is 16 bits on XC16.
The wrapper scales `DAP_SWJ_Clock` by `BP_CMSIS_DAP_TIMING_CLOCK_SCALE` (32)
and compensates with `DAP_CONFIG_DELAY_CONSTANT` (64), so the requested rate
remains the target of the delay calculation:

```
delay = (DAP_CONFIG_DELAY_CONSTANT * 1000) / scaled_frequency
      = (64000 * 32) / frequency
      = 2048000 / frequency
```

The default scaled value is 31250 (`1,000,000 / 32`), i.e. a 1 MHz request.
`BP_CMSIS_DAP_TIMING_MAX_SCALED_CLOCK` is 31250, so requests above 1 MHz clamp
to that rate.  The no-delay fast path is compiled but unreachable because no
host request can exceed the clamp.

Recorded scope measurements (earlier SWD probe image, not re-measured on the
merged image): 1 MHz request -> 357-370 kHz, 500 kHz -> 250 kHz, 250 kHz ->
156.25 kHz, 100 kHz -> 71.43 kHz.  The GPIO bit-loop overhead dominates; the
requested rate is not the delivered rate.  Treat this as a calibration
starting point, not a timing guarantee.

## Build integration

The V4 source list in `Firmware/Makefile` adds:

```
programmer_cmsis_dap/cmsis_dap.c
programmer_cmsis_dap/usb_cmsis_dap.c
programmer_cmsis_dap/dap_core.c
programmer_cmsis_dap/dap_queue.c
programmer_cmsis_dap/dap_swo.c
programmer_cmsis_dap/dap_swo_hw.c
programmer_cmsis_dap/dap/dap_build.c
```

with `-Iprogrammer_cmsis_dap` in the include set.  The same list is **not** in
the V3 branch.

| Item | V4 | V3 |
|---|---|---|
| Sources | the seven files above | not built |
| `-mlarge-code` | yes (the personality pushes the image over the small-code reach) | no |
| Section flags | — | `-ffunction-sections -fdata-sections` |
| Feature switch | `BP_ENABLE_CMSIS_DAP_SUPPORT` in the default block | absent; forcing it is a compile error |
| `0x0A` result | enters the personality | `0x00`, then `BBIO1` |

The v3 guard is in `configuration.h`:

```
#error "The CMSIS-DAP v2 personality requires Bus Pirate v4 hardware."
```

and `binary_io.c` also guards the `0x0A` case with `BP_ENABLE_CMSIS_DAP_SUPPORT
&& BUSPIRATEV4`, so a v3 image reports I/O failure and stays in `BBIO1`.

The `BP_CUSTOM_FEATURE_SET` all-features block does **not** include
`BP_ENABLE_CMSIS_DAP_SUPPORT`; a custom v4 build must add the switch to keep
the personality.

Build and artifacts:

```
make -C Firmware BP_VERSION=V4 VERSION=3614f611   # -> Firmware/bpv4.hex
make -C Firmware BP_VERSION=V3 VERSION=3614f611   # -> Firmware/bpv3.hex
```

`VERSION` defaults to `git rev-parse --short HEAD`; a command-line assignment
overrides it.  A `VERSION=3614f611` build's banner carries `3614f611`; a build
from the docs tip without it embeds the docs commit hash and differs only in the
banner and the resulting HEX hash.

The merged image at head **`3614f611`** links V4 at 127,587 program bytes
(`0x1F263`, 51%) and 15,312 data bytes (`0x3BD0`, 93%); V3 at 63,384 program
bytes (`0xF798`, 99%) and 4,512 data bytes (`0x11A0`, 55%).  The full V3/V4 HEX
sizes and SHA-256 values, with the bootloader images, are in the authoritative
[release.md §Current combined image](release.md#current-combined-image) table.
The loaders are the separate **5.0** P24QP/DFU images and are not rebuilt by
this application build.  The stack figures are the linker's maximum
dynamic-memory capacity, not measured worst-case depths.  Build details are
in [building.md](building.md); the release record is [release.md](release.md).

## Licensing boundary

The personality is **not** uniformly one licence.  Three layers apply:

| Layer | Licence | Notice |
|---|---|---|
| Bus Pirate SWD port, USB/build integration, tests | Apache-2.0 | [`LICENSE`](../../Firmware/programmer_cmsis_dap/LICENSE), [`NOTICE`](../../Firmware/programmer_cmsis_dap/NOTICE), [`README.licensing.md`](../../Firmware/programmer_cmsis_dap/README.licensing.md) |
| Imported Free-DAP core (`dap/dap.c`, `dap/dap.h`) | BSD-3-Clause | [`dap/LICENSE`](../../Firmware/programmer_cmsis_dap/dap/LICENSE), [`dap/README.md`](../../Firmware/programmer_cmsis_dap/dap/README.md) |
| Existing Bus Pirate components | their own terms | root [`NOTICE`](../../NOTICE), [`COMBINED.md`](../../COMBINED.md), per-file SPDX headers |

The existing-component layer includes the v4 DFU loader's inherited USB stack
(**CC BY 3.0**), the base firmware (**CC0** where noted), the
AVRISP-MKII/LUFA pattern (MIT-style; the USB re-enumeration and descriptor
structure in `usb_cmsis_dap.c` adapts it, as the module `NOTICE` records; see
[avrisp-design-notes.md](avrisp-design-notes.md) and the AVRISP licence
page), the v3 P24QP loader (GPL-3.0-or-later for inherited portions plus
scoped Apache-2.0 contributions) and the v4 DFU loader (Apache-2.0 with the
inherited CC BY 3.0 USB stack).  The loaders are separate images and are not
part of this personality.

The Bus Pirate-authored files are Apache-2.0 only for the original
contributions; the `0x0A` entry and feature-switch snippets added to existing
Bus Pirate files keep those files' own terms for the inherited material.  If
you redistribute a combined image, keep every component's notice; the
module-level `NOTICE`/`LICENSE` files and the root `NOTICE` are the
authoritative record.  The user-facing summary is
[licensing.md](../programmers/cmsis_dap/licensing.md).

## Known limits

- **SWD only.** The core's JTAG path is compiled out; `0x14`/`0x15` answer the
  error byte and `0x16` has no IDCODE to scan.
- **NRZ SWO only.** Manchester and the WinUSB streaming transport are not
  implemented.
- **No target power and no target database.** The probe shifts SWD; the host
  owns the target type, flash algorithm, breakpoints and reset policy.
- **v4 only.** The v3 has no USB device port.
- **Synchronous core.** `DAP_TransferAbort` cannot preempt an already-running
  transfer; it only has no reply.

## Related docs

- User set: [docs/programmers/cmsis_dap/README.md](../programmers/cmsis_dap/README.md).
- Tests: [swd-testing.md](swd-testing.md).
- Audit and evidence: [swd-verification.md](swd-verification.md).
- Bench: [swd-rp2040-e2e.md](swd-rp2040-e2e.md),
  [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md),
  [swd-swo-e2e.md](swd-swo-e2e.md),
  [swd-locked-dp-scan.md](swd-locked-dp-scan.md).
- Design decisions: [swd-cmsis-dap-investigation.md](swd-cmsis-dap-investigation.md).
- Code map: [code-map.md](code-map.md).
- Core USB stack: [../core/usb.md](../core/usb.md) — the shared control/CDC
  transport and the personality dispatch.
- Build and flash: [building.md](building.md), [flashing.md](flashing.md).
