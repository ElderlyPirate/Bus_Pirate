# Release assembly

**Status:** maintainer-facing.  There is **no packaging script for the
firmware or bootloaders**; a release is assembled by hand from clean
production builds and the tracked host frontend.

This page answers what ships, where each artifact comes from, and how the
independent versions relate.  Building the firmware is
[building.md](building.md); flashing it is [flashing.md](flashing.md).

## Current combined image

**Status:** image-ready at the recorded build head. The combined V3/V4
application is **v9.0** with the **5.0** bootloaders, built with the #203
command-line `Firmware/Makefile` at the head shown below. This is a local
build result; no hardware, USB or bench qualification is claimed.  The default
v4 image includes the native CMSIS-DAP v2 SWD/SWO personality; the v3 image
does not.

| Item | V3 | V4 |
|---|---|---|
| Build head (`-DVERSION`) | `3614f611` | `3614f611` |
| Intel HEX | `Firmware/bpv3.hex` | `Firmware/bpv4.hex` |
| HEX size | 266,078 bytes | 497,665 bytes |
| HEX SHA-256 | `1f2042b13997638517dfc51e62509c156e20b290b3d0c35a5ff820fe0fe4a8ee` | `e6b706677cf4e1f2fec3bc83e9f0a3ac8d526a316b90b50a35c243206b8d9d26` |
| Program memory | 63,384 bytes (`0xF798`, 99%) | 127,587 bytes (`0x1F263`, 51%) |
| Data memory | 4,512 bytes (`0x11A0`, 55%) | 15,312 bytes (`0x3BD0`, 93%) |
| Maximum dynamic memory (stack capacity) | 3,674 bytes (`0xE5A`) | 1,066 bytes (`0x42A`) |
| State | near the program-flash limit | fits; data at 93% |

These are the values from a clean `Firmware/Makefile` build with
`VERSION=3614f611`; the `i` banner of each image carries `3614f611`.  The earlier
no-version build (empty `VERSION`) produced different sizes and hashes and is
not the recorded image.  This table is the single full size/hash source for the
developer set; the other pages link here.

The bootloaders remain **5.0** on both boards and were **not rebuilt** at
`3614f611`; the loader images are unchanged from the 5.0 build:

| Item | v3 loader | v4 loader |
|---|---|---|
| Intel HEX | `Bootloaders/v3/build/bpv3-bootloader.hex` | `Bootloaders/v4/build/bpv4-bootloader.hex` |
| HEX size | 10,391 bytes | 26,042 bytes |
| HEX SHA-256 | `637c6656b512f2276a87f6c988e4678322a42b7cce9f4073e9ebc0c1294a8b30` | `dbfe7d0d808b2c6d357eacb69e44f5e6d24ea9a7a94bb5620c2e88c55c5f725c` |

**Release artifact check.** Before calling an image image-ready, hash the four
files named in the two tables above and compare each size and SHA-256 with the
recorded value.  The two application HEX files must match the
`VERSION=3614f611` build; the two bootloader HEX files must match the carried
**5.0** images.  A file whose size or hash differs is not the recorded artifact.

The `-DVERSION` value embedded by the Makefile is the Git short head at build
time.  The documentation head that contains this record is a later docs-only
commit; it changes no firmware source.  The exact relationship is recorded
under §Build provenance below.

The required PR merge order and the local composition history are recorded
separately in [COMBINED.md](../../COMBINED.md).  The required order is core,
then every family branch (including the **CMSIS-DAP SWD/SWO family**, in the
family block), then the integration steps `#233 -> #245 -> #214`, with #245 at
its final head `a49b5e63` (including the raw-wire bit-3 and legacy-UART-removal
follow-ups), and the **#215 documentation publication last**; #203 (build) and
#244 (hardware) are build/hardware units, not PR-order rows.  The combined
build head is `3614f611`; later docs-only commits do not change the image.
The SWD firmware adds `Firmware/programmer_cmsis_dap/`, the `0x0A` entry in
`protocol_binary/binary_io.c`, the UART2 SWO receive takeover in
`protocol_uart/uart2.c`, and a small CDC dispatch touch, plus the Makefile and
project wiring.  The round-1 documentation audit fixes follow as docs-only
commits.

The stack figures are the linker's maximum dynamic-memory capacity, not a
measured worst-case stack depth; no high-water or runtime-load measurement is
claimed. The V3 image is at 99% of its linker region, so further V3 growth
needs a deliberate feature or optimization decision.

## Build provenance

- **Code/build head:** `3614f611`.  The firmware sources at this head are the
  ones compiled into the images above.  This head supersedes the earlier
  `2c632c52` record; the bootloaders are still the 5.0 images and were not
  rebuilt.
- **Documentation head:** the docs-only branch tip after the build.  The base
  for this record is `af014198`; later documentation-only commits change no
  firmware source.  A rebuild at the documentation head changes only the
  short `-DVERSION` string embedded by the Makefile, because the docs tree is
  not compiled.
- **Reproducibility:** clean `Firmware/Makefile` builds at `3614f611` with
  `VERSION=3614f611` reproduce the recorded sizes and SHA-256 values above.
  The banner and HEX embed that short version string (`3614f611`), so a build
  at a different head produces a different hash by design; compare hashes only
  at the same source head and `VERSION`.  A docs-tip build without `VERSION`
  embeds the docs commit hash and differs only in the banner and hash.
- **Image status:** the two application HEX files were produced by the
  documented command-line build at `3614f611`; the two **5.0** bootloader HEX
  files are carried from the earlier build and were **not** rebuilt at this
  head.  The SWD/UART/AVRISP native slice was run on the family image; the
  bootloader and host checks are carried from `2c632c52`.  The merged image is
  build/native verified, not fully bench-requalified.  It does **not** mean
  hardware-qualified, USB-qualified or target-qualified.  The SWD personality
  has separate bench evidence on its family probe images; see
  [swd-verification.md](swd-verification.md).

## Documentation provenance

The rebuilt `docs/` tree and the edits at `2bd3239b`/`85a80b52` were produced by
a **DeepSeek docs worker without owner authorization**.  They are under owner
audit and are **not owner-approved**.  The round-1 audit fixes in this
documentation head were applied by a DeepSeek docs fixer under the same caveat.
The image/code facts above are separate from that documentation-approval
status; see
[verification.md §Documentation provenance](verification.md#documentation-provenance).

## Licensing

The combined tree is **not uniformly Apache-2.0**. Original contributions are
Apache-2.0 only where a scoped notice identifies them; inherited Dangerous
Prototypes material remains CC0 where dedicated, the V4 USB/CDC stack remains
CC BY 3.0, the V3 ds30 bootloader remains GPL-3.0-or-later, and LUFA-derived
AVRISP-MKII material remains under its MIT-style terms.  The CMSIS-DAP v2
SWD/SWO personality adds two more scoped layers: the Bus Pirate SWD port, USB
and build integration are **Apache-2.0**, and the imported Free-DAP core is
**BSD-3-Clause** (Copyright Alex Taradov).  The scoped notices are
`Firmware/programmer_cmsis_dap/LICENSE`, `NOTICE`, `README.licensing.md` and
`Firmware/programmer_cmsis_dap/dap/LICENSE`; the design boundary is
[swd-architecture.md](swd-architecture.md) §Licensing boundary.  The complete
policy and component list are in [COMBINED.md](../../COMBINED.md) and the root
[NOTICE](../../NOTICE).  Original documentation text is covered by the scoped
grant in [docs/NOTICE](../NOTICE); inherited documentation material keeps its
own terms, and no personal email address is added.

## Scope

- **In:** the build products that make up a release; firmware, bootloader,
  host-frontend and hardware components; artifact names; version
  relationships.
- **Out:** signing, installers, distribution channels and a bill of materials
  for third-party tools.

## Version map

| Component | Version | Source of the version |
|---|---|---|
| Combined firmware image | **v9.0** application with **5.0** bootloaders | `BP_FIRMWARE_STRING` in `Firmware/core_system/base.h`; bootloader version words and hello |
| Application firmware | **v9.0** | `BP_FIRMWARE_STRING` in `Firmware/core_system/base.h` |
| Bootloader | **5.0** | v3 `0xABFA`; v4 `0x1FF6` and hello |
| `pirate-loader` host flasher | **1.0.7** | `PIRATE_LOADER_VERSION` in `pirate-loader.c` |
| `bp` host frontend | **0.1.0** | `[project] version` in `scripts/bp/pyproject.toml` |

These are independent.  The application revision is v9.0 on both boards, the
bootloader revision is 5.0 on both boards, and the host tools have their own
versions.  The v3 `1,02` printed by `pirate-loader` is the ds30 hello protocol,
not the loader revision; see [README.md](README.md) §Version and name map.

## Release contents

| Component | Source | Build product |
|---|---|---|
| v3 firmware (make) | `Firmware/` with `BP_VERSION=V3` | `Firmware/bpv3.hex` |
| v4 firmware (make) | `Firmware/` with `BP_VERSION=V4` | `Firmware/bpv4.hex` |
| v3/v4 firmware (MPLAB-X) | `BusPirate_v3` / `BusPirate_v4` production build | `dist/<config>/production/…` (IDE path; see [building.md](building.md)) |
| v3 bootloader | `Bootloaders/v3/` | `Bootloaders/v3/build/bpv3-bootloader.hex` |
| v4 bootloader | `Bootloaders/v4/` | `Bootloaders/v4/build/bpv4-bootloader.hex` |
| Host frontend | `scripts/bp/` | source tree, or a wheel/sdist built from `pyproject.toml` |
| Hardware design files | `hardware/` | Eagle `.sch`/`.brd`, PNG previews, 3D models |

The firmware is an Intel HEX image; the bootloader images are separate Intel
HEX images.  They are not interchangeable: `pirate-loader` writes only the
application, while a bootloader write needs a hardware programmer.  See
[bootloaders.md](bootloaders.md) §Updating the bootloader.

## Firmware artifacts

The command-line build writes into `Firmware/`:

| Artifact | v4 | v3 |
|---|---|---|
| Intel HEX (ship this) | `Firmware/bpv4.hex` | `Firmware/bpv3.hex` |
| ELF | `Firmware/bpv4.elf` | `Firmware/bpv3.elf` |
| Linker map | `Firmware/bpv4.map` | `Firmware/bpv3.map` |
| Objects | `Firmware/build/bpv4/` | `Firmware/build/bpv3/` |

The MPLAB-X route writes
`Firmware/busPirate.X/dist/<config>/production/busPirate.X.production.hex`.
That directory name is the IDE convention and is **unverified** as a tracked
path; the command-line Makefile is the reproducible route.  See
[building.md](building.md) §MPLAB-X route.

Older release notes name the artifacts `bpv3-firmware.hex`,
`bpv3-bootloader.hex`, `bpv4-firmware.hex` and `bpv4-bootloader.hex`.  Those
names came from a manual clean-build-and-rename step, not a tracked script.
The current names are the Makefile outputs above.

## Host frontend

`scripts/bp/` is a separately versioned Python package:

```bash
cd scripts/bp
python -m pip install -e .
bp --help
```

A wheel can be built with the usual PEP 517 frontend, for example:

```bash
cd scripts/bp
python -m pip wheel . --no-deps -w dist
```

The package requires Python 3.12 or newer.  Its console entry point is `bp`;
installing from source is enough for a release that ships the source tree.
The host frontend version is independent of the firmware and bootloader
versions.  Its [README.md](../../scripts/bp/README.md) records the command
surface and the known firmware-side quirks; check that file when pairing a newer
frontend with an older image.

A smoke check on a machine with a board:

```
bp ports
bp version --port <firmware port>
```

`bp ports` needs no device; `bp version` needs the firmware port at its
terminal prompt.  Neither is a substitute for the flashing check in
[flashing.md](flashing.md).

## Bootloader artifacts

```
make -C Bootloaders XC16=/path/to/xc16/bin/xc16-
```

Images and maps are `Bootloaders/v3/build/bpv3-bootloader.{hex,map}` and
`Bootloaders/v4/build/bpv4-bootloader.{hex,map}`.  The build treats compiler
warnings as errors.  No prebuilt loader binary is tracked; build from source.
The image tests check the reset/version/config words and the loader /
application windows.  See [bootloaders.md](bootloaders.md) §Build and test.

## Release procedure

1. Start from a clean checkout at the release commit.
2. Build the v3 and v4 firmware with the command-line Makefile (or a production
   MPLAB-X build) and keep the HEX, ELF and map.
3. Build both bootloaders with `make -C Bootloaders` and keep the HEX and map.
4. Run the native suites in [tests.md](tests.md) and the bootloader test tree.
5. Install the host frontend from `scripts/bp/` in a clean virtual
   environment; run `bp --help` and, if a board is present, `bp ports` and
   `bp version`.
6. Record the hashes of the shipped files if the release channel needs them.
   There is no in-tree signing or checksum manifest.
7. Assemble the release notes from the artifact names and the version map
   above.  Do not rename a HEX after the fact: the loader and the documented
   commands expect the Makefile names.

## Verification

The artifact names and paths are taken from the Makefile, the bootloader
Makefiles and the package metadata.  The MPLAB-X output directory is IDE
generated and is marked unverified.  The per-set documentation basis is in
[verification.md](verification.md); the CMSIS-DAP/SWD audit and bench evidence
is in [swd-verification.md](swd-verification.md).

## Limits & out of scope

- No signed images, installers or distribution channel are defined here.
- No scripted release assembly for the firmware or bootloaders; the steps above
  are manual on purpose.
- A release that ships only the HEX files omits the host frontend and the
  hardware sources; state the intended contents explicitly.
- Bootloader updates are not part of a routine application release; see
  [bootloaders.md](bootloaders.md) §Updating the bootloader.
