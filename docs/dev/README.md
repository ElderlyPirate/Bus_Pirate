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

The final combined **v9.0** image (V3/V4 with 5.0 bootloaders) is recorded at
build head `3614f611` in [release.md](release.md) §Current combined image, with
its sizes; application hashes are not release-qualified until a clean rebuild.
The default v4 image includes
the native CMSIS-DAP v2 **SWD/SWO** personality; its developer set starts at
[swd-architecture.md](swd-architecture.md).  The composition, merge order,
sizes and per-component licensing are in [COMBINED.md](../../COMBINED.md).  The
documentation tree was produced by a DeepSeek docs worker without owner
authorization and is under owner audit; see
[release.md](release.md#documentation-provenance).

| File | Covers |
|---|---|
| [building.md](building.md) | toolchain; `make` builds; feature sets and a custom build; MPLAB-X; artifacts; strings; build errors |
| [flashing.md](flashing.md) | loader entry; device identification; `p24qp.py`; `dfu_image.py` + `dfu-util`; ICSP/recovery pointers; verification; drivers |
| [bootloaders.md](bootloaders.md) | v3 P24QP and v4 DFU; identity; address maps; wire formats; host commands; ds30 migration and restore |
| [tooling.md](tooling.md) | generators; `bp` host frontend; bootloader host tools; removed legacy tools |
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
| v3 P24QP loader | **5.0** | `0xABFA` = `0x0500`; `RD_VER` = `00 02 00 05` |
| v4 DFU loader | **5.0** | `0x1FF6` = `0x0500`; DFU bcdDevice `0x0500`, serial `BP4DFU50` |
| v3 host | `p24qp.py`, package `buspirate-p24qp` **5.0.0** | `Bootloaders/v3/host/` |
| v4 host | `dfu_image.py` + external `dfu-util` **0.11** | `Bootloaders/host/` |
| Migration host | `bp-bootloader-migrate` **0.1.0** | `Bootloaders/firmware-upgrade/host/` |
| Host frontend | package `bus-pirate-host`, command `bp`, version **0.1.0** | `scripts/bp/` |

The v3 loader identity is the P24QP `RD_VER` reply `00 02 00 05`; the v4
identity is DFU version `0x0500` and serial `BP4DFU50`.  `04D8:FAFF` is shared
with the retired ds30 serial loader, so class and identity, not VID:PID alone,
decide which loader is present.

## The five-minute version

- **Toolchain:** Microchip **XC16** from the auto-detected installer default
  or `PATH` (`XC16_DIR` overrides a non-default root); the tracked
  `Firmware/Makefile` builds both boards without MPLAB-X.  On Windows, put
  Git's `usr\bin` on `PATH` for the Makefile's shell tools.
- **Build v4:** `make -C Firmware BP_VERSION=V4` → `Firmware/bpv4.hex`.
- **Build v3:** `make -C Firmware BP_VERSION=V3` → `Firmware/bpv3.hex`.
- **Flash:** enter the loader (`$` then `y`; v3 also accepts the PGC/PGD
  jumper, v4 the NORMAL button or a PGC/PGD strap), close the terminal.  On v3
  run `python Bootloaders/v3/host/p24qp.py --serial COMx --auto Firmware/bpv3.hex`.
  On v4 build `Firmware/bpv4.dfu` with `dfu_image.py`, then run
  `dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -D Firmware/bpv4.dfu`; the DFU
  loader has no COM port.  The exact order is in [flashing.md](flashing.md).
- **Host work:** install the frontend from `scripts/bp/`, then `bp ports`,
  `bp version` and the mode subcommands; see [tooling.md](tooling.md).
- **Verify:** power-cycle, open the serial port **115200 8N1**, press Enter,
  type `i`.  On v4 the application CDC port returns after reset; it is not the
  DFU device.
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
3. Install the flash host.  On v3:
   `python -m pip install -r Bootloaders/v3/host/requirements.txt`.  On v4
   install **`dfu-util` 0.11** (with `dfu-suffix`) and run
   `Bootloaders/host/dfu_image.py` from the tree.  You do **not** build a
   loader to flash an application; loader install/migration is separate.
4. Put the board into its loader — see
   [flashing.md §Entering the bootloader](flashing.md#entering-the-bootloader).
5. Identify the device.  On v3 the FTDI port is the same one the terminal
   used.  On v4 the loader is a USB **DFU** device, not a COM/ttyACM port:
   `bp ports` cannot list it; use `dfu-util -l` and match `04d8:faff` and
   serial `BP4DFU50`.  See
   [flashing.md §Find the device after entry](flashing.md#find-the-device-after-entry).
6. Flash.  v3:
   `python Bootloaders/v3/host/p24qp.py --serial COMx --auto Firmware/bpv3.hex`.
   v4: `python Bootloaders/host/dfu_image.py Firmware/bpv4.hex --output Firmware/bpv4.dfu`,
   then `dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -D Firmware/bpv4.dfu`.
   Use `Firmware/bpv3.hex` on v3.  See [flashing.md](flashing.md).
7. Power-cycle and confirm with `i`.

## Availability (summary)

| | v3 | v4 |
|---|---|---|
| CLI `make` build | yes → `bpv3.hex` | yes → `bpv4.hex` |
| MPLAB-X project configuration | `BusPirate_v3` | `BusPirate_v4` |
| loader source | `Bootloaders/v3/` P24QP | `Bootloaders/v4/` DFU |
| loader entry `$` | current 5.0 loader | current 5.0 loader |
| flash link | UART1/FTDI, `0403:6001`, 115200 8N1 | USB DFU 1.1, `04D8:FAFF`; no COM port |
| host flasher | `p24qp.py` | `dfu_image.py` + `dfu-util` 0.11 |
| hardware qualification | build-only / unverified | hardware-qualified on the tested board |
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
- **V4 is hardware-qualified on the tested board; v3 is not.**  The v4
  loader path has the PR #214 qualification, including Windows WinUSB and two
  complete migration/restore chains.  v3 builds are supported, but the v3
  hardware behaviour in this set is source-derived and not verified on v3
  hardware.  Neither board claims power-loss atomicity in the loader windows.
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
