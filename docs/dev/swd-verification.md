# CMSIS-DAP / SWD verification record

**Status:** maintainer-facing.  Records the independent audit result, the
evidence behind the shipped SWD personality, and the limits that remain.  The
current code and image facts are at build head **`3614f611`**.  This page is
the SWD slice of the global record in [verification.md](verification.md); the
user set carries no evidence.

## Image status at `3614f611`

The merged image links V4 at 127,587 program bytes (`0x1F263`, 51%) and 15,312
data bytes (`0x3BD0`, 93%); V3 at 63,384 program bytes (`0xF798`, 99%) and
4,512 data bytes (`0x11A0`, 55%).  The full V3/V4 HEX sizes and SHA-256 values
are in [release.md §Current combined image](release.md#current-combined-image).
`VERSION=3614f611` is the reproducible build head and its banner carries
`3614f611`; the loaders are the separate **5.0** P24QP/DFU images from PR #214
and are not rebuilt by this application build.  The sizes are linker results;
the dynamic-memory figures are capacities, not measured worst-case stack
depths.

The merged image is build- and native-verified.  A full bench re-run on the
merged image is **not recorded**: the audit ran on the SWD family probe images
mapped below.

## Family-image provenance

The bench and audit pages cite several family images.  They are distinct from
the merged build:

| Identifier | Role | Where used |
|---|---|---|
| `6c263e88` | Author SWD probe image (initial bring-up) | author STM32 and RP2040 runs; locked-DP scan |
| `9c1e9ddc` | Author image with NRZ SWO added | author SWO capture |
| `0a2ee79c` | Audit-fixed image (independent audit) | both audit sessions; Session-2 CDC banner |
| `6e66b258` | Frozen family branch base | Session-1 starting point |
| `80e9c1cb` | RP2040 audit branch tip | Session 2 |
| `3614f611` | Merged combined image | build and native verification; no full bench re-run |

Session 1 started from the frozen family base `6e66b258` and finished on the
audit-fixed image `0a2ee79c`; Session 2 ran on branch `80e9c1cb` with CDC
banner `0a2ee79c`.  The author bench pages name the probe images `6c263e88`
(and `9c1e9ddc` for SWO).  The merged image `3614f611` is build- and
native-verified only.

## Independent audit

The personality was audited by an independent GPT auditor
(`chatgpt/gpt-6.2-sol`, OpenCode session, bench local time 2026-12-07) over two
sessions:

| Session | Scope | Probe image | Verdict |
|---|---|---|---|
| 1 | STM32F103RBT6 flash/boot, SWO, GDB, USB lifecycle, Windows and WSL | frozen `6e66b258`, fixed image `0a2ee79c` | PASS for the connected STM32 matrix |
| 2 | RP2040 multi-drop and flash/boot | branch `80e9c1cb`, CDC banner `0a2ee79c` | PASS for the RP2040 matrix |

The worklog records **eleven fixed issues**: seven firmware defects, two
bench/test improvements, and two Session-2 documentation corrections.  A
separate Session-1 behaviour-docs commit is outside that eleven.  The seven
firmware fixes are verified in the current tree by symbol and behaviour:

| Finding | Verified in the shipped tree |
|---|---|
| A deconfiguration during an executing atomic block returned a stale reply | `usb_session_generation()` is captured and compared in `cmsis_dap.c`; `usb_cmsis_dap_read_request()` / `send_response()` / `flush_response()` check the session and the configured state before touching EP2 |
| A short response buffer poisoned later SWO and atomic commands | `dap_core_process()` calls `dap_is_buf_error()` only after a dispatched request |
| A zero-rate `DAP_SWJ_Clock` wrote past a one-byte response buffer | the `0x11` branches check `resp_max < 2`; the zero branch writes `[0x11, 0xFF]` |
| `DAP_SWO_ExtendedStatus` ignored the control bits | `dap_swo_process()` emits only the selected status/count fields and no timestamp |
| The advertised 512-byte ring retained only 511 | `DAP_SWO_BUFFER_SIZE` is 512; `swo_pending()` and `dap_swo_rx_byte()` use the full count and mask only on index |
| A zero-count `DAP_SWJ_Sequence` acknowledged 256 clocks but emitted none | `dap_core_swj_sequence_256()` sends two byte-aligned halves through the normal path |
| Teardown drove a falling edge on `nRESET`/`SWCLK` | `bp_cmsis_dap_pins_release()` releases directions before it drives the latches low |

The two bench/test fixes are `cmsis_dap_swo_test.py` (retries the WinUSB claim
after entry and checks the exact data/extended-status shapes and the vendor
exit ACK) and `cmsis_dap_battery.py` (saves the `DAP_Info` firmware response
before the vendor exit so the JSON version field is populated).  The two
Session-2 fixes are documentation-only: the ROM hardware-breakpoint note and
the full-bank flash erase check in the RP2040 page.

The audit's local commit hashes are recorded in the source worklog and are not
part of the squashed family commit; this page records the behaviour, not the
original hashes.

## Bench evidence

| Leg | Evidence | Where |
|---|---|---|
| STM32F103RBT6 single-drop | DPIDR `0x1BA01477`, 128 KiB flash, erase/write/verify of a 1 KiB image, reset to `0x08000100`, execution, blank restore | [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md) |
| RP2040 multi-drop | DPIDR `0x0BC12477`, both Cortex-M0+ cores, halt/resume, SRAM, ROM hardware breakpoint, `SYSRESETREQ`, 16 MiB QSPI flash write/verify and boot | [swd-rp2040-e2e.md](swd-rp2040-e2e.md) |
| SWO NRZ | STM32F103RBT6 PB3/TRACESWO to `MISO`, 1 and 2 Mbaud, repeated `BP-SWO-OK\r\n`, 512-byte drain | [swd-swo-e2e.md](swd-swo-e2e.md) |
| Source-level GDB | symbols, hardware breakpoint, `next`, function breakpoint, `info args`, `bt`, `step`, `finish`, variable/memory reads | [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md) |
| No-target battery | identity, pins, sequences, transfers with no target, atomic commands, ZLP, error replies, vendor exit | [swd-testing.md](swd-testing.md) |
| Windows / Linux | Windows 10 and WSL2 Ubuntu; OpenOCD 0.12.0 and pyOCD 0.46.1 on both; Linux via `usbipd-win` | this page, below |
| AVRISP/CDC coexistence | AVRISP-MKII `0x08` enumerates and restores CDC after the DAP session | this page, below |
| Locked-DP scan | no-reset DPIDR read on a protected chip | [swd-locked-dp-scan.md](swd-locked-dp-scan.md) |

### Windows, Linux and USB passthrough

- Windows 10 22H2: OpenOCD 0.12.0, pyOCD 0.46.1, GDB 18.1; WinUSB binding
  of `04D8:FB01`.
- WSL2 Ubuntu 26.04.1: OpenOCD 0.12.0, pyOCD 0.46.1, `gdb-multiarch` 17.1,
  Python 3.14; USB passthrough with `usbipd-win`.
- The DAP personality survives the `usbipd` deconfiguration and waits for
  reconfiguration; a deconfiguration with no reconfiguration within 120 s
  restores CDC.
- There is **no native Linux host** result: the Linux legs ran in WSL2.

### AVRISP-MKII and CDC after a DAP session

After the DAP tests the same image entered AVRISP-MKII (`0x08`), enumerated as
`03EB:2104`, answered `CMD_SIGN_ON` with `AVRISP_MK2`, and restored CDC after
its idle timeout.  No AVR target operation was part of that check.  The normal
CDC boot and the `i` banner were re-checked before and after the session.

## Verified vs unverified

The `family image` qualifier marks a bench result on the SWD family probe
images; it is not a bench result on the merged `3614f611` image, which is
build- and native-verified only.

| Claim | Status |
|---|---|
| v4 default image includes the personality and enters at `0x0A` | Verified (build + bench, family image) |
| v3 build refuses the feature and answers `0x00` | Verified (source + XC16 gate) |
| SWD attach, memory, flash, reset on STM32F103RBT6 | Verified (bench, family image) |
| Multi-drop and both RP2040 cores | Verified (bench, family image) |
| NRZ SWO at 1 and 2 Mbaud | Verified (bench, family image) |
| Source-level GDB | Verified (bench, family image) |
| Windows and WSL2 hosts, `usbipd` passthrough | Verified (bench, family image) |
| AVRISP/CDC coexistence | Verified (bench, family image) |
| Manchester SWO | Not implemented |
| WinUSB SWO streaming | Not implemented |
| RP2040 SWO and electrical nRESET | Not wired on the bench board |
| Native Linux (non-WSL) host | Not run |
| Five-minute idle expiry after an audit re-run | Not re-run |
| SWD clock calibration on the merged image | Not re-measured |

## Recorded limits

- **Manchester SWO and WinUSB streaming** are not implemented.  Selecting them
  returns `DAP_ERROR`.
- **No RP2040 SWO or nRESET wire** was available on the bench board; SWO is
  proven on the STM32F103RBT6 and nRESET is driven through `AUX` only.
- **No native Linux host.**  The Linux evidence is WSL2 with `usbipd`.
- **The five-minute idle interval** works (measured about 295 s on an earlier
  image) but the independent audit did not re-run it; the final idle value is
  a product decision.
- **The SWD clock** is not calibrated: requests above 1 MHz clamp and the
  delivered rate is lower.  The scope numbers were taken on an earlier probe
  image and were not re-measured after `-mlarge-code`.
- **OpenOCD 0.12 cannot program** the RP2040 board's QSPI flash (unknown ID
  `0x00184068`); OpenOCD dev `eda6152` or pyOCD 0.46.1 does.
- **The old HRU STM32F103RFT6** was read-only and was not used in the audit.

## Documentation provenance

The global documentation-approval caveat is recorded in
[verification.md §Documentation provenance](verification.md#documentation-provenance).
This page does not restate it; it records only the SWD firmware and bench
evidence.

## Related docs

- [swd-architecture.md](swd-architecture.md) — the design under test.
- [swd-testing.md](swd-testing.md) — how to run each test.
- [verification.md](verification.md) — the global basis and labels.
- [release.md](release.md) — the release record and image hashes.
