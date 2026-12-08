# CMSIS-DAP / SWD testing

**Status:** maintainer-facing.  This page inventories the SWD/SWO tests at
build head **`d82945f6`**: the hardware-free native simulation, the host USB
batteries, the SWO command check, the UART regression set the personality
depends on, and the target-image helpers.  It does not repeat the bench
procedures; those are the `swd-*-e2e.md` pages.

The generic test runner rules are in [tests.md](tests.md).  This page is the
SWD-specific slice: which files exist, what each covers, and whether it needs a
board.

## What is hardware-free and what is not

| Class | Needs a board | Where |
|---|---|---|
| Native core simulation | no | `Firmware/tests/test_cmsis_dap.py` and its support files |
| UART2 / UART regression | no | the eight `test_uart*.py` suites |
| AVRISP coexistence gates | no (XC16 for the two gates) | `test_avrisp.py` and the two XC16 gate suites |
| Host USB battery | yes, a v4 probe | `cmsis_dap_battery.py` |
| SWO command check | yes, a v4 probe (target optional) | `cmsis_dap_swo_test.py` |
| USB lifecycle | yes, a v4 probe on Linux | `cmsis_dap_usb_lifecycle.py` |
| Target images | yes, the matching target | `stm32f103_*`, `cmsis_dap_uf2.py` |
| Scope capture | yes, probe plus scope | `cmsis_dap_scope_*.py`, `cmsis_dap_pattern_gen.py` |

Run the native suites from the repository root.  A pass in one says nothing
about the others; there is no aggregate runner.

## Native core simulation

```
python Firmware/tests/test_cmsis_dap.py
```

The script copies the production `dap.c`, `dap_core.c`, `dap_queue.c` and
`dap_swo.c` into `Firmware/build/cmsis-dap-tests/`, substitutes a mock
`dap_config.h` (`cmsis_dap_mock_config.h`) and a mock `base.h`
(`cmsis_dap_test_base.h`), and compiles with host `gcc -std=gnu99 -O1 -Wall
-Wextra -Werror`.  It needs Python 3 and `gcc` on `PATH`; no board, no XC16.

The simulated SWD target (`cmsis_dap_sim.c`) decodes the bit-banged stream; the
simulated SWO receiver (`cmsis_dap_swo_sim.c`) provides the `dap_swo_hw_*` hooks
and injects bytes into the ring.  This is not a PIC24 or electrical simulation.

`cmsis_dap_test.c` is the harness.  It calls these groups:

| Test group | Covers |
|---|---|
| `test_info` | `DAP_Info` strings, packet size/count, capabilities `0x15`, SWO buffer size 512 |
| `test_connect_and_configure` | HostStatus, TransferConfigure, Delay, clock accept and zero-reject, SWJ_Pins, Disconnect, TransferAbort no-reply |
| `test_dp_idcode` | DP IDCODE read |
| `test_ap_memory` | AP writes/reads, posted read, WriteABORT and ResetTarget |
| `test_transfer_block` | block read/write and parity |
| `test_swj_sequence` | SWJ sequence and line-reset path |
| `test_swj_sequence_256` | zero-count sequence emits 256 clocks |
| `test_swd_sequence` | SWD line reset, TARGETSEL, input/output sequences |
| `test_malformed_requests` | truncated and unknown commands return the error reply |
| `test_buffer_error_isolation` | a short buffer does not poison later commands |
| `test_clock_response_bounds` | zero-rate clock response fits a 2-byte buffer |
| `test_vendor_exit` | `[0x80, 0x00]` reply and exit flag |
| `test_queued_commands` | `0x7E`/`0x7F`, reply shape, nesting |
| `test_swo` | transport, mode, baud, control, status, data, extended status, overflow/error bits, flush |
| `test_swo_ring_capacity` | 512-byte retention, 64-byte packet reads, FIFO order, cursor wrap |

Support files beside the suite are `cmsis_dap_mock_config.h`,
`cmsis_dap_test_base.h`, `cmsis_dap_sim.c/.h`, `cmsis_dap_swo_sim.c/.h` and
`cmsis_dap_test.c`.  Generated files stay under `Firmware/build/`.

## UART2 regression set

SWO capture takes over the UART2 receiver and depends on the #229 UART
prerequisite, so a change to the SWO hardware path is also checked against the
UART suites:

```
python Firmware/tests/test_uart.py
python Firmware/tests/test_uart_rx.py
python Firmware/tests/test_uart_tx_stream.py
python Firmware/tests/test_uart_hd_owner.py
python Firmware/tests/test_uart_hd_stream.py
python Firmware/tests/test_uart_bulk.py
python Firmware/tests/test_uart_backpressure.py
python Firmware/tests/test_uart_programming.py
```

These are hardware-free and covered in detail in [tests.md](tests.md).  The
SWO path must not change the normal UART ring, the TX queue/ISR, the
half-duplex owner or the programming owner.

## AVRISP coexistence

The two v4 personalities share the image but not a session.  The regression set
for this is:

```
python Firmware/tests/test_avrisp.py
python Firmware/tests/test_avrisp_board_gate.py [xc16-gcc]
python Firmware/tests/test_avrisp_cdc_gate.py [xc16-gcc]
```

The two gate suites need `xc16-gcc`; they resolve `XC16_GCC`, then
`XC16_DIR/bin`, then `PATH`, and accept an explicit compiler path.  The
CMSIS-DAP feature must not disturb the AVRISP entry or the CDC dispatch hook;
the user-facing coexistence rules are in
[../programmers/cmsis_dap/entry.md](../programmers/cmsis_dap/entry.md).

## Host USB batteries (need a v4 probe)

These open the `04D8:FB01` bulk device with `pyusb`, so they need a probe in DAP
mode and, on Windows, the libusb-1.0 DLL directory.  `--enter` runs the `BBIO1`
20 x `0x00` + `0x0A` sequence on a CDC port first; `--exit` sends the vendor
exit at the end.

| Script | Covers | Target |
|---|---|---|
| `cmsis_dap_battery.py` | `DAP_Info`, Connect/Disconnect, TransferConfigure, clock, SWJ pins, SWJ/SWD sequences and TARGETSEL, no-target transfers, WriteABORT, Delay, ResetTarget, HostStatus, atomic commands, exact 64-byte request, ignored ZLP, truncated/oversized/unknown `0xFF`, TransferAbort no-reply, vendor exit | deliberately absent |
| `cmsis_dap_swo_test.py` | SWO buffer size, capabilities, transport/mode/baud/start/status/data/stop, extended-status field selection, stream/Manchester rejection, vendor exit | optional; accepts empty or non-empty capture |
| `cmsis_dap_usb_lifecycle.py` | `SET_CONFIGURATION(0)`/`(1)`, reconfiguration during an executing `DAP_ExecuteCommands` block (no stale reply), `dev.reset()` | none; Linux |

Examples:

```
python Firmware/tests/cmsis_dap_battery.py --enter --exit \
  --libusb-dir <libusb-1.0 directory> --json <report.json>
python Firmware/tests/cmsis_dap_swo_test.py --enter --exit \
  --libusb-dir <libusb-1.0 directory>
python3 Firmware/tests/cmsis_dap_usb_lifecycle.py --exit
```

The lifecycle script is intended for Linux (or WSL with the device passed
through); it uses the raw endpoint addresses and standard control requests.
The battery and SWO scripts run on Windows and Linux.

## Target images and helpers

| File | Role |
|---|---|
| `stm32f103_minimal_image.py` | builds the 1 KiB `b .` image (SP `0x20005000`, reset `0x08000101`) used to prove erase/write/verify/boot on an STM32F103RBT6 |
| `stm32f103_swo/` | bare-metal STM32F103RBT6 image that frees PB3/TRACESWO, enables ITM/TPIU and emits `BP-SWO-OK\r\n` |
| `stm32f103_gdb/` | `-O0 -g3` symbol-bearing STM32F103RBT6 image for the source-level GDB session |
| `cmsis_dap_uf2.py` | converts an RP2040 UF2 to a flat binary and prints base/size/SHA-256; test helper, not a production flasher |
| `swd_no_reset_dp_scan.cfg` | OpenOCD no-reset DPIDR scan; no target, halt or reset |

The two STM32 image directories each carry a `README.md` with build, flash and
restore commands.  They need an ARM GNU toolchain, and the procedures use a v4
probe in DAP mode.  See [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md) and
[swd-swo-e2e.md](swd-swo-e2e.md).

## Scope helpers

`cmsis_dap_scope_full.py`, `cmsis_dap_scope_reset.py` and
`cmsis_dap_pattern_gen.py` are bench tooling for the OWON VDS1022I: the two
scope scripts configure the channels, discard the first acquisition, wait for
a `scope_go` marker and capture; the generator enters `0x0A`, selects a
requested clock, emits the selected SWD sequence (`aa`, `line_reset`,
`jtag_swd`, `dormant`, `targetsel`, `reset`) and vendor-exits.  They are not
part of the native suite and need the scope plus a probe.

## What the tests do not cover

- PIC24 instruction timing, interrupt latency, code size and the real SWD
  clock; those come from the XC16 map and the scope pages.
- USB enumeration, host driver binding and real USB/SIE behaviour.
- Electrical levels, target pull-ups, signal integrity and protocol
  conformance on a physical bus.
- The v3 path (the personality is not available there).
- Manchester SWO and the WinUSB streaming transport, which are not
  implemented.

## Adding a test

A new hardware-free suite belongs in `Firmware/tests/`, must be added to
[tests.md](tests.md) with its coverage and runner, and must not need a board.
A new bench step belongs in the matching `swd-*-e2e.md` page and, if it changes
the acceptance set, in [swd-verification.md](swd-verification.md).

## Related docs

- [tests.md](tests.md) — the full native inventory and runner rules.
- [swd-architecture.md](swd-architecture.md) — the modules under test.
- [swd-verification.md](swd-verification.md) — the audit result and limits.
- [swd-rp2040-e2e.md](swd-rp2040-e2e.md),
  [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md),
  [swd-swo-e2e.md](swd-swo-e2e.md) — the bench procedures.
