# Maintainer verification record

**Status:** maintainer material.  This is **never part of the user docs** (user
pages keep at most short `unverified` caveats).  It records the basis of each
documentation set so a later reviewer can tell what rests on a hardware
history, what is source-derived, and what is explicitly unverified.

## Scope and labels

| Label | Meaning |
|---|---|
| `source-only` | The claims come from the grouped source and the native fixtures; no hardware basis is recorded for the set. |
| `source + v4 history` | The v4 behaviour had a hardware basis at some point; the rest of the set is source-derived.  No dates or pass counts are recorded here. |
| `source + partial history` | Only part of the set (named in the note) has a hardware basis; the remainder is source-derived. |
| `unverified` | The hardware path itself is unavailable or not covered, so the set is code-derived and says so. |

Two standing facts:

- **v3 hardware is unverified throughout.**  No v3 hardware basis is claimed
  by any set.
- A label covers only what its note lists; the rest of that set is still
  source-derived.  A set not marked with a history label is not thereby
  claimed never to have been used — this record simply does not claim it.

This is a documentation-basis record, not an electrical-conformance report and
not a test report.  Native fixtures are named in [tests.md](tests.md).

## Per-set basis

| Set | Basis | Note |
|---|---|---|
| [generic](../generic/README.md) | source + v4 history | v4 prompt layer (reset, binary/SUMP entry, macros, supplies); v3 build-only |
| [core](../core/README.md) | source-only | internals plus the native fixtures; architecture claims are structural |
| [wire/1wire](../protocol/wire/1wire/README.md) | source + v4 history | READ ROM round trip, overdrive toggle, reset/bit widths; macros, roster and binary source-only |
| [wire/2wire](../protocol/wire/2wire/README.md) | source + v4 history | smart-card ATR trigger/parse, `m6 2` partial form; binary path source-only |
| [wire/3wire](../protocol/wire/3wire/README.md) | source + v4 history | CS polarity, bulk-byte reply, clock idle; VPU/wiring values unverified |
| [spi](../protocol/spi/README.md) | source-only | terminal, sniffer and binary contracts from source |
| [i2c](../protocol/i2c/README.md) | source + v4 history | terminal legs, sniffer, on-board EEPROM path; scanner, hardware rates, the binary layer and the `bp eeprom` frontend are source-only |
| [uart](../protocol/uart/README.md) | source + v4 history | HDUART and terminal loops; the receive path is a **127-usable-word ring**; the terminal output buffer is **2048 bytes on v3 / 4096 on v4**.  The binary `ART1` path and the terminal bridge/monitor are removed; the v4 CDC programming owner is gated and not production-qualified |
| [jtag](../protocol/jtag/README.md) | source + v4 history | XSVF player history; OpenOCD adapter source-only; host-tool caveats in the XSVF set |
| [dio](../protocol/dio/README.md) | source + v4 history | read-back (`r` bits 4–0); the safe-park contract covers five pins on v3 and seven on v4 (`AUX1`/`AUX2` included); v3 unverified |
| [keyboard](../protocol/keyboard/README.md) | source-only | frame/parity/ACK from source; `TIMEOUT` is a line message; host-write timing and pull-ups unverified |
| [binary](../protocol/binary/README.md) | source-only | byte layer and sub-protocol entry; v3 unverified |
| [sump](../protocol/sump/README.md) | source-only | entry, exit bytes, tiers and capacities; the v4 sample buffer is **4096 bytes**, the v3 buffer is **2048 bytes** (v3 depth tiers one step lower); v3 large captures unverified |
| [tools/basic](../tools/basic/README.md) | source-only | interpreter limits from source; `FREQ`/`DUTY` are usable, `DEBUG` is off in the default image and a build option, the EEPROM filesystem is disabled |
| [tools/xsvf](../tools/xsvf/README.md) | source + v4 history | firmware player history; the 400-bit shift, 4096-byte chunk limits, bounded chain scan and standalone scan/reset behaviour are source-only; the host side is `bp xsvf` (see [tooling.md](tooling.md)) |
| [tools/openocd](../tools/openocd/README.md) | source-only | version matrix and shift contract from source; v3 build-only |
| [capabilities/adc](../capabilities/adc/README.md) | source-only | probe/continuous contracts; SMPS ownership refusal is the gate; v3 build-only |
| [capabilities/auxiliary](../capabilities/auxiliary/README.md) | source-only | PWM/servo/frequency/edge-wait contracts; external wiring unverified |
| [capabilities/selftest](../capabilities/selftest/README.md) | source-only | check rows and the `0x10` column from source |
| [capabilities/smps](../capabilities/smps/README.md) | unverified | board unavailable for an electrical check; connector/pinout and jumper from the legacy schematic/BOM; input/output ratings undocumented; firmware behaviour code-derived |
| [capabilities/lcd](../capabilities/lcd/README.md) | unverified | no adapter available for an electrical check; board revisions and connector/supply are described from the legacy design material; `hardware/lcd-adapter/` tracks only the v3a photo and SketchUp model; on-glass glyphs and timing code-derived |
| [programmers/avrisp](../programmers/avrisp/README.md) | source + partial history | ISP/PDI had a hardware basis; TPI and the remainder are source-only; see [avrisp-design-notes.md](avrisp-design-notes.md) |
| [programmers/pic](../programmers/pic/README.md) | source-only | ICSP bit engine pinned by the native ICSP fixture; the state reset and display-width checks are source/native; v3 unverified |
| [programmers/cmsis_dap](../programmers/cmsis_dap/README.md) | source + partial history | SWD, RP2040 multi-drop, STM32F103RBT6 flash/boot, NRZ SWO and source-level GDB on the SWD family probe images; the merged image at `3614f611` is build/native-verified; v3 is not available |

## Developer pages

| Page | Basis |
|---|---|
| [building.md](building.md) | Makefile, `configuration.h`, the MPLAB-X project, `tools/packstrings/` and `Firmware/tests/`; the combined default v3/v4 link results are reproducible build results |
| [flashing.md](flashing.md) | the firmware `$` path, the v3 P24QP host, the v4 DFU host/descriptors and `dfu_image.py`, and the PR #214 v4 hardware record; the `pk2cmd` switch set and per-OS driver installation are unverified; v3 is build-only |
| [bootloaders.md](bootloaders.md) | the v3 P24QP and v4 DFU sources, their host tools, image/native tests and the migration package; v3 is build/host-evidence only; v4 is hardware-qualified on the tested board per PR #214 |
| [tooling.md](tooling.md) | the tracked host tree, `scripts/bp/` package metadata and command source; the removed legacy tools are mapped to their `bp` replacements |
| [tests.md](tests.md) | the current `Firmware/tests/test_*.py` set and each suite's source/docstring; no aggregate runner exists |
| [release.md](release.md) | the combined default image state from §Current combined image, the Makefile, loader Makefiles and `scripts/bp/pyproject.toml`; the application hashes are the recorded `3614f611` values, not re-verified in this tree; the loader hashes are the PR #214 record; the MPLAB-X `dist/` output directory is IDE-generated and unverified |
| [shared-machinery.md](shared-machinery.md) | the shipped core helpers named in its table |
| [code-map.md](code-map.md) | file + symbol locations; no line numbers |
| [avrisp-design-notes.md](avrisp-design-notes.md) | the AVRISP sources and the user set; AVR053 and the custom-build omission are recorded there |
| [swd-architecture.md](swd-architecture.md) | the shipped `programmer_cmsis_dap/` sources, the imported Free-DAP boundary and the build wiring |
| [swd-testing.md](swd-testing.md) | the native `test_cmsis_dap.py`, the host batteries, the UART/AVRISP regression set and the target/scope helpers |
| [swd-verification.md](swd-verification.md) | the independent audit, the bench evidence and the verified/unverified limits |
| [swd-rp2040-e2e.md](swd-rp2040-e2e.md) | the RP2040 multi-drop procedure and recorded result |
| [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md) | the STM32F103RBT6 flash/boot/GDB procedure and result |
| [swd-swo-e2e.md](swd-swo-e2e.md) | the NRZ SWO/ITM procedure and result |
| [swd-locked-dp-scan.md](swd-locked-dp-scan.md) | the no-reset locked-chip DPIDR scan |
| [swd-cmsis-dap-investigation.md](swd-cmsis-dap-investigation.md) | the SWD design decisions and rejected alternatives |

## Host frontend basis

`scripts/bp/` is hardware-free tested with fake transports and protocol
sessions.  The no-target hardware paths that its own README records as
exercised are the port listing, banner read, binary entry/reset/pins, mode
configuration, 1-Wire reset/scan, I2C scan, a script reset and the XSVF
reset/scan/leave sequence.  EEPROM, LCD, 1-Wire device commands and SPI
chip-ID/read/write remain fake-transport and source-level only.  There is no
binary UART host group: the firmware refuses the `0x03` entry, so the legacy
`bp uart` command was removed.  These are coverage statements, not pass
counts; the authoritative list is `scripts/bp/README.md`
§Limitations and known issues.

The release-record host run (host suite) and its environment are recorded in
the build record at [release.md §Current combined image](release.md#current-combined-image)
and the audit fix record; they are not duplicated per page.

## CMSIS-DAP / SWD evidence

The v4 CMSIS-DAP v2 personality has its own audit record in
[swd-verification.md](swd-verification.md).  Summary of status:

| Area | Status | Detail |
|---|---|---|
| Independent audit | PASS (two sessions) | STM32F103RBT6 matrix and RP2040 multi-drop matrix on the SWD family probe images |
| Native simulation | PASS | `test_cmsis_dap.py`; see [swd-testing.md](swd-testing.md) |
| SWD / flash / GDB | PASS | [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md) |
| Multi-drop | PASS | [swd-rp2040-e2e.md](swd-rp2040-e2e.md) |
| NRZ SWO | PASS | [swd-swo-e2e.md](swd-swo-e2e.md) |
| Windows / WSL2 | PASS | [swd-verification.md](swd-verification.md) |
| Locked-DP scan | diagnostic only | [swd-locked-dp-scan.md](swd-locked-dp-scan.md) |
| Manchester SWO / WinUSB streaming | not implemented | [swd-verification.md](swd-verification.md) |
| Merged image `3614f611` full bench re-run | not recorded | build/native verified; audit ran on the family images |
| v3 | not available | compile-time refusal |

The module design and the Free-DAP boundary are in
[swd-architecture.md](swd-architecture.md).  The user set is
[programmers/cmsis_dap](../programmers/cmsis_dap/README.md).

## Release-check record

At build head `3614f611` (the documentation record base is `3614f611`; later docs commits are docs-only):

| Check | Result |
|---|---|
| V3/V4 firmware build | build record at `3614f611`; sizes and hashes in [release.md](release.md#current-combined-image) |
| `Firmware/tests` inventory | 50 suite scripts plus the `test_platform.py` helper; the SWD slice is in [swd-testing.md](swd-testing.md) |
| Full 50-suite re-run at `3614f611` | not run in this docs step; the audit ran the SWD, UART and AVRISP sets on the family image |
| Reproducibility | documented condition for the recorded hashes is `VERSION=3614f611`; not re-run in this docs step |
| Loader artifacts | PR #214 production hashes `0e7550c4...`/`14a7925f...`; the ignored `Bootloaders/*/build/` files in this tree are old ds30 fixtures, not the current loaders |
| Loader/migration tests | image, native and host suites at the #214 head; v4 hardware record in PR #214.  `Bootloaders/QUALIFICATION.md` records an earlier intermediate build and is stale for the final head |
| SWD dev pages | the 8 `swd-*.md` pages plus the 7 updated dev pages: 0 missing link targets, 0 bad anchors, 0 tab characters (read-only check) |
| Environment | XC16 2.10, GNU Make 4.4.1, Python 3.13.7, Git for Windows POSIX utilities |

At the bootloader PR head and an earlier combined record (`2c632c52`), the
loader image suites, the migration host suite and the host frontend suite are
recorded as passing.  The PR #214 V4 hardware record covers the loader
replacement, DFU download/upload/leave, two complete
migration/application/restore chains and the corrected restore; it is not a
full application-image bench requalification.  V3 is build-only and
hardware-unverified.

These offline checks are host/native and image-structure checks.  They are not
an electrical or target-qualification result.  The V4 hardware qualification
is separate and is recorded in PR #214; the two AVRISP XC16 gates passed with
the XC16 2.10 compiler.  The SWD bench evidence is separate and is recorded in
[swd-verification.md](swd-verification.md).

## Documentation provenance

The rebuilt `docs/` tree and the documentation edits at `2bd3239b`/`85a80b52`
were produced by a **DeepSeek docs worker without owner authorization**.  The
tree is under owner audit and is **not owner-approved**.  The round-1 audit
fixes in this documentation head were applied by a DeepSeek docs fixer under
the same caveat.  Documentation changes cannot establish firmware behaviour,
electrical safety, target qualification or a hardware pass.

This record separates the documentation-approval status from the image/code
facts: the build head, image hashes and test results in
[release.md](release.md) describe what was built and run, not an owner approval
of this documentation.

## Limits

- The record does not replace an electrical check, a target-specific protocol
  conformance test, or the host-tool caveats owned by the user sets.
- No pass counts, run dates, logs or capture provenance are kept here.
  The source, the native fixtures and the user sets' `unverified` caveats are
  the reproducible basis.
- `unverified` is a statement about coverage, not a defect report.
