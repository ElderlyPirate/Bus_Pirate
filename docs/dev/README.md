# Developer documentation

**Status:** maintainer-facing — build, flash, bootloader, host tooling, test and
release material for the Bus Pirate v3/v4 community firmware.

This folder is **maintainer-facing**.  It names repository files, make targets,
scripts, bootloaders, host commands and symbols, which is its job.  The device
functions live in four groups under `docs/`: `protocol/`, `tools/`,
`capabilities/` and `programmers/`; their index is [docs/SPEC.md](../SPEC.md).
The firmware internals are [docs/core/](../core/README.md).  `docs/dev/` is not
part of that capability matrix — it covers how the image is built, written,
inspected and released.

Content is derived from the tracked sources where the sources can answer.
Where a statement depends on a board, adapter or tool the source cannot answer,
the page says `unverified`; [verification.md](verification.md) records the basis
of each user set and each developer page.

This README is a map, not the manual — the details live in the files below.

The final combined **v9.0** image (V3/V4 with 5.0 bootloaders) is recorded as
image-ready in [release.md](release.md) §Current combined image, with the build
head `3614f611`, image sizes and SHA-256 hashes.  The default v4 image includes
the native CMSIS-DAP v2 **SWD/SWO** personality; its developer set starts at
[swd-architecture.md](swd-architecture.md).  The composition, merge order,
sizes and per-component licensing are in [COMBINED.md](../../COMBINED.md).  The
documentation tree was produced by a DeepSeek docs worker without owner
authorization and is under owner audit; see
[release.md](release.md#documentation-provenance).

| File | Covers |
|---|---|
| [building.md](building.md) | toolchain; `make` builds; feature sets and a custom build; MPLAB-X; artifacts; strings; build errors |
| [flashing.md](flashing.md) | bootloader entry; port; `pirate-loader`; Pickit2; verification; drivers |
| [bootloaders.md](bootloaders.md) | v3 ds30 and v4 USB; entry rules; host frames and a worked exchange; updates |
| [tooling.md](tooling.md) | generators; `bp` host frontend; removed legacy tools |
| [tests.md](tests.md) | native-test inventory for `Firmware/tests/` |
| [release.md](release.md) | release contents; firmware, bootloader and host frontend; artifacts and versions |
| [shared-machinery.md](shared-machinery.md) | descriptor accessors, parser and decimal helpers |
| [code-map.md](code-map.md) | maintainer code map (files + symbols) |
| [avrisp-design-notes.md](avrisp-design-notes.md) | AVRISP-MKII design notes, AVR053, custom-build omission |
| [swd-architecture.md](swd-architecture.md) | CMSIS-DAP v2 SWD/SWO personality: Free-DAP absorption, modules, lifecycle, build and licence boundary |
| [swd-testing.md](swd-testing.md) | SWD native simulation, host batteries, SWO/UART/AVRISP regression sets, target helpers |
| [swd-verification.md](swd-verification.md) | independent SWD audit result, bench evidence, verified/unverified limits |
| [swd-rp2040-e2e.md](swd-rp2040-e2e.md) | RP2040 multi-drop bench procedure and results |
| [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md) | STM32F103RBT6 flash/boot and source-level GDB bench |
| [swd-swo-e2e.md](swd-swo-e2e.md) | NRZ SWO/ITM capture bench at 1 and 2 Mbaud |
| [swd-locked-dp-scan.md](swd-locked-dp-scan.md) | no-reset locked-chip DPIDR scan |
| [swd-cmsis-dap-investigation.md](swd-cmsis-dap-investigation.md) | SWD design decisions, alternatives and closed open questions |
| [verification.md](verification.md) | documentation basis and `unverified` areas |

## Version and name map

The firmware's displayed strings and the repository files use several
independent revisions.  They are not interchangeable.

| Item | Name / value | Where it appears |
|---|---|---|
| Application | **v9.0**, banner `ElderlyPirate Firmware v9.0` | `i`, banner |
| Bootloader | **5.0** on v3 and v4 | stored version word; v4 hello |
| v3 ds30 hello protocol | **1.0.2** | `pirate-loader` `Bootloader version: 1,02` |
| Host flasher | `pirate-loader` **1.0.7** | loader banner/help |
| Host frontend | package `bus-pirate-host`, command `bp`, version **0.1.0** | `scripts/bp/` |

The v3 stored loader version is **5.0**; the `1,02` that the host prints after
the device ID is the ds30 hello protocol, not the loader revision.  The v4
hello is `F1 05 00 4B`: device ID `F1` (241), loader version `05 00` (5.0), `K`.

## The five-minute version

- **Toolchain:** Microchip **XC16** from the auto-detected installer default
  or `PATH` (`XC16_DIR` overrides a non-default root); the tracked
  `Firmware/Makefile` builds both boards without MPLAB-X.  On Windows, put
  Git's `usr\bin` on `PATH` for the Makefile's shell tools.
- **Build v4:** `make -C Firmware BP_VERSION=V4` → `Firmware/bpv4.hex`.
- **Build v3:** `make -C Firmware BP_VERSION=V3` → `Firmware/bpv3.hex`.
- **Flash:** enter the bootloader (`$` then `y`; v3 also accepts the PGC/PGD
  jumper, v4 the NORMAL button or the PGC/PGD jumper as a fallback), close the
  terminal, then run `pirate-loader` with `Firmware/bpv3.hex` or
  `Firmware/bpv4.hex`; the exact order and the v4 port rule are in
  [flashing.md](flashing.md).
- **Host work:** install the frontend from `scripts/bp/`, then `bp ports`,
  `bp version` and the mode subcommands; see [tooling.md](tooling.md).
- **Verify:** power-cycle, open the port **115200 8N1**, press Enter, type `i`.
  On v4 the firmware port may differ from the bootloader port.
- **SWD probe:** the default v4 image includes the CMSIS-DAP v2 SWD/SWO
  personality.  Enter it from `BBIO1` with `0x0A`; the user set is
  [docs/programmers/cmsis_dap/](../programmers/cmsis_dap/README.md).  It is not
  a separate hex and there is no v3 build.  Developer start point:
  [swd-architecture.md](swd-architecture.md) → [swd-testing.md](swd-testing.md)
  → [swd-verification.md](swd-verification.md) → the four `swd-*-e2e.md` bench
  pages.

## Shortest path: clean checkout to a flashed board

1. Install XC16 — the installer default is auto-detected, and a `PATH`
   installation also works (download from Microchip; see
   [building.md](building.md) §Prerequisites).  On Windows, put Git's
   `usr\bin` on `PATH` — see
   [building.md §Command-line build](building.md#command-line-build).
2. Build the image: `make -C Firmware BP_VERSION=V4` (or `V3`).
3. Build the loader (Unix; on Windows use the MinGW Makefiles or Visual
   Studio route — see
   [flashing.md §Building pirate-loader](flashing.md#building-pirate-loader)):

   ```
   cd Bootloaders/pirate-loader
   mkdir build && cd build
   cmake .. && cmake --build .
   ```

   Details and options:
   [flashing.md §Building pirate-loader](flashing.md#building-pirate-loader).
4. Put the board into its bootloader — see
   [flashing.md §Entering the bootloader](flashing.md#entering-the-bootloader).
5. Find the port: on v4 the bootloader enumerates as a new device, so use
   `pirate-loader --dev=<port> --hello` to confirm — see
   [flashing.md §Find the port after entry](flashing.md#find-the-port-after-entry).
   On v4 `--hello` sends the restart byte and leaves the bootloader; re-enter it
   before step 6 if you used `--hello`.
6. Flash: `pirate-loader --dev=<port> --hex=Firmware/bpv4.hex` (use
   `Firmware/bpv3.hex` on v3).  Run it directly after entering the bootloader;
   do not put `--hello` between the entry and this step.
7. Power-cycle and confirm with `i`.

## Availability (summary)

| | v3 | v4 |
|---|---|---|
| CLI `make` build | yes → `bpv3.hex` | yes → `bpv4.hex` |
| MPLAB-X project configuration | `BusPirate_v3` | `BusPirate_v4` |
| bootloader source | `Bootloaders/v3/` | `Bootloaders/v4/` |
| bootloader entry `$` | requires the 5.0 loader | present in the 5.0 loader |
| serial link | FTDI cable (`0403:6001`) | USB CDC (`04D8:FB00`; bootloader `04D8:FAFF`) |
| all-features custom build | no — the SMPS guard stops the build | yes — LCD and SPI link together |
| host frontend `bp` | yes (host side) | yes (host side) |

## Limits & out of scope

- **Not a device-function reference.**  Per-mode behaviour is in the
  `protocol/`, `tools/`, `capabilities/` and `programmers/` sets; the
  capability matrix is [docs/SPEC.md](../SPEC.md).
- **Board design files** are in [`hardware/`](../../hardware/README.md)
  (Eagle schematics/boards and previews).  The LCD and SMPS pages cite them
  only where the board revision, connector or supply path matters.
- **Host driver installation** is not documented in this repository (see
  [flashing.md §Drivers and permissions](flashing.md#drivers-and-permissions)).
- **v3 hardware is unverified.**  v3 builds are supported; the v3 hardware
  behaviour in this set is source-derived and not verified on v3 hardware.
- **Third-party host programs** (avrdude, OpenOCD, picprog, sigrok/PulseView,
  flashrom) are covered with the function they serve, not here.

## Related docs

- [docs/generic/README.md](../generic/README.md) — using the terminal prompt.
- [docs/core/README.md](../core/README.md) — firmware architecture and the
  module map.
- [docs/SPEC.md](../SPEC.md) — function and capability index.
- [docs/programmers/avrisp/README.md](../programmers/avrisp/README.md) — the
  AVRISP-MKII personality.
- [docs/protocol/jtag/xsvf.md](../protocol/jtag/xsvf.md) — the firmware XSVF
  player; the host side is `bp xsvf` in [tooling.md](tooling.md).
