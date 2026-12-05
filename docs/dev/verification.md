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

## Developer pages

| Page | Basis |
|---|---|
| [building.md](building.md) | Makefile, `configuration.h`, the MPLAB-X project, `tools/packstrings/` and `Firmware/tests/`; the combined default v3/v4 link results are reproducible build results |
| [flashing.md](flashing.md) | the firmware `$` path, the two bootloader sources and `pirate-loader`; the `pk2cmd` switch set and per-OS driver installation are unverified |
| [bootloaders.md](bootloaders.md) | the v3 ds30 and v4 USB bootloader sources, their image/native tests and the directory Makefiles; v3 is build/host-evidence only; the v4 5.0 NORMAL/PGC-PGD entry is supported and confirmed |
| [tooling.md](tooling.md) | the tracked host tree, `scripts/bp/` package metadata and command source; the removed legacy tools are mapped to their `bp` replacements |
| [tests.md](tests.md) | the current `Firmware/tests/test_*.py` set and each suite's source/docstring; no aggregate runner exists |
| [release.md](release.md) | the combined default image state from §Current combined image, the Makefile, bootloader Makefiles and `scripts/bp/pyproject.toml`; the MPLAB-X `dist/` output directory is IDE-generated and unverified |
| [shared-machinery.md](shared-machinery.md) | the shipped core helpers named in its table |
| [code-map.md](code-map.md) | file + symbol locations; no line numbers |
| [avrisp-design-notes.md](avrisp-design-notes.md) | the AVRISP sources and the user set; AVR053 and the custom-build omission are recorded there |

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

## Release-check record

At build head `2c632c52` (the documentation record began at `bf5b0cb8`):

| Check | Result |
|---|---|
| V3/V4 firmware build | clean; sizes and hashes in [release.md](release.md#current-combined-image) |
| v3/v4 bootloader build | clean; sizes and hashes in [release.md](release.md#current-combined-image) |
| `Firmware/tests` | 49 suite scripts passed; `test_platform.py` is the shared helper, not a suite |
| `Bootloaders/tests` | 8 tests passed |
| `scripts/bp/tests` | 460 passed |
| Reproducibility | clean V3/V4 rebuilds at `2c632c52` with `VERSION=2c632c52` matched the recorded SHA-256 |
| Markdown link/anchor check | 206 pages, 0 broken targets/anchors |
| Environment | XC16 2.10, GNU Make 4.4.1, Python 3.13.7, Git for Windows POSIX utilities |

These are host/native and image-structure checks.  They are not a hardware,
USB, electrical or target-qualification result.  The two AVRISP XC16 gates
passed with the XC16 2.10 compiler.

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
