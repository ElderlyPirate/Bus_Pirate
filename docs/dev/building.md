# Building the firmware

**Status:** maintainer-facing.  Derived from the tracked `Firmware/Makefile`,
`Firmware/configuration.h`, the MPLAB-X project files, the message tooling and
the native suites.  The combined default v3/v4 link results are recorded below
at build head `3614f611`; the default v4 image includes the CMSIS-DAP v2
SWD/SWO personality.

This page covers how to compile the Bus Pirate v3 / v4 community firmware,
which feature set goes into the image, and which artifacts are produced.
Flashing the result is [flashing.md](flashing.md); the test inventory is
[tests.md](tests.md); the SWD personality's build wiring is
[swd-architecture.md](swd-architecture.md).

## Scope

- **In:** toolchain prerequisites, the command-line `make` build, the feature
  sets in `Firmware/configuration.h`, the MPLAB-X route, artifact locations,
  message-string generation, and the common build errors that follow from
  these files.
- **Out:** what each function does with its feature switch (the per-function
  pages), the test inventory (see [tests.md](tests.md)), and release assembly
  (see [release.md](release.md)).

## Prerequisites

| Requirement | Detail |
|---|---|
| Microchip **XC16** | The PIC24 C compiler and linker.  The Makefile auto-detects the installer defaults `/opt/microchip/xc16/v2.10` and `C:/Program Files (x86)/Microchip/MPLABXC16/v2.10`, then falls back to `PATH`.  Set `XC16_DIR` only for a non-default install root. |
| GNU **make** + POSIX shell utilities | The Makefile is a standard GNU makefile; its recipes call `sh`, `date`, `mkdir`, `rm`, `cmp` and `printf`.  On Windows, use a native MinGW GNU make (for example the scoop `mingw` package) and put Git for Windows' `usr\bin` first on `PATH`.  A command-line `SHELL=` assignment is not honoured by that make; `sh.exe` on `PATH` is what it uses. |
| **Git** | The Makefile bakes `git rev-parse --short HEAD` into the banner as `VERSION`.  A non-git source copy builds with an empty version component. |
| (optional) **MPLAB-X** | The graphical IDE route; requires MPLAB-X and the XC16 plugin.  Download from Microchip's [MPLAB-X page](http://www.microchip.com/mplab/mplab-x-ide). |
| (optional) **Python 3 + host GCC** | Only for regenerating message strings and for the hardware-free native tests. |

Obtaining XC16 is the one step that happens outside this repository:

1. Download **XC16** (not XC8 or XC32) for your platform from Microchip's
   [compiler page](http://www.microchip.com/mplab/compilers).
2. On Linux, make the installer executable and run it:
   `chmod +x xc16-*.run && ./xc16-*.run`.
3. At the edition prompt select the **free** edition.
4. The Makefile auto-detects the installer default.  For a different install
   root, either select it in MPLAB-X (Embedded → Build Tools → Scan for Build
   Tools, or Add → the XC16 install root) or pass `XC16_DIR` to the make
   command below.

The tree's defaults name **v2.10** in both the MPLAB-X project
(`Firmware/busPirate.X/nbproject/configurations.xml`, both configurations) and
the Makefile's auto-detected installer defaults.  The release notes
(`CHANGELOG.md`) still state the minimum as XC16 **1.35 or later** and
MPLAB-X **5.00 or later**.

## Command-line build

The Makefile lives at `Firmware/Makefile` and is the primary, IDE-free build.
Run it from the repository root with `-C Firmware`, or from inside `Firmware/`.

```
# v4 image
make -C Firmware BP_VERSION=V4          # -> Firmware/bpv4.hex

# v3 image
make -C Firmware BP_VERSION=V3          # -> Firmware/bpv3.hex

# clean: remove the whole build/ tree (both targets) plus this target's
# .elf/.hex/.map
make -C Firmware BP_VERSION=V4 clean
```

`BP_VERSION` defaults to `V4`.  Any value other than `V3` / `V4` stops the
build with `BP_VERSION must be V3 or V4`.  `clean` removes `build/` entirely
(so a later build of the other board recompiles everything) and deletes only
the selected target's `bpvN.elf`, `bpvN.hex` and `bpvN.map`; `distclean` is
defined as the same recipe.

A default combined v4 build from this tree links as:

```
$ make -C Firmware BP_VERSION=V4 VERSION=3614f611
...
                 Total "program" memory used (bytes):        0x1F263  (127587) 51%
                 Total "data" memory used (bytes):         0x3BD0  (15312) 93%
```

The default v3 image is much closer to the part limit: `0xF798` (63,384)
program bytes (**99%**) and `0x11A0` (4,512) data bytes (55%). The linker also
reports a maximum dynamic memory (stack) capacity of `0xE5A` (3,674) on v3 and
`0x42A` (1,066) on v4; those are capacity figures, not measured worst-case
stack depths. V3 is near its program-flash limit. The composition and exact
merge order behind these figures are in [COMBINED.md](../../COMBINED.md), and
the CMSIS-DAP personality's build wiring is in
[swd-architecture.md](swd-architecture.md).

These figures are at build head **`3614f611`**; the HEX sizes and SHA-256
values for both boards are in
[release.md §Current combined image](release.md#current-combined-image).

The Makefile embeds `git rev-parse --short HEAD` as `VERSION`.  A build from
the documentation tip without `VERSION=3614f611` embeds the docs commit hash
and differs only in the banner and the resulting HEX hash.  Use
`VERSION=3614f611` for a reproducible image at the recorded head; that build's
banner carries `3614f611`.  The loaders are the separate **5.0** P24QP/DFU
images from PR #214; this application build does not rebuild them.

### Selecting the toolchain and options

| Variable | Meaning | Default |
|---|---|---|
| `BP_VERSION` | `V3` or `V4` board build | `V4` |
| `XC16_DIR` | XC16 install root; used as `$(XC16_DIR)/bin/xc16-` | auto-detected `/opt/microchip/xc16/v2.10` or the Windows installer default, else `PATH`; override for a non-default install |
| `OPT` | optimisation level | `-O1` |
| `EXTRA_CFLAGS` | extra compiler flags (also the way to pass a preprocessor define) | empty |
| `SAVE_TEMPS` | when set, add `-save-temps=obj` (keeps `.i`/`.s` under `build/`) | unset |
| `HEAP_SIZE` / `STACK_SIZE` | override the linker heap/stack | unset |

Windows example (native MinGW `make`; Git for Windows `usr\bin` supplies the
POSIX utilities; the installer-default XC16 is found automatically):

```powershell
$env:Path = 'C:\Program Files\Git\usr\bin;' + $env:Path
make -C Firmware BP_VERSION=V4
make -C Firmware BP_VERSION=V3
```

Add `'XC16_DIR=C:/path/to/xc16'` only if XC16 is installed outside the
installer default.  Use the native MinGW GNU make (for example the scoop
`mingw` package); a Cygwin or MSYS make uses a different path model.  Do not
add a `SHELL=` assignment: this make ignores it, and `sh.exe` on `PATH` is
what the recipes use.

## Feature sets

Which functions are compiled in is decided in `Firmware/configuration.h`, not
by a make variable.  The chain is: `BP_VERSION` picks the device, `-mcpu`
defines the PIC macro, `configuration.h` turns that into `BUSPIRATEV3` or
`BUSPIRATEV4`, and one of three macro blocks then selects the feature switches.

| Block | Selected when | Effect |
|---|---|---|
| `BUSPIRATEV4` default | v4 build, `BP_CUSTOM_FEATURE_SET` not defined | the shipped v4 set (see table) |
| `BUSPIRATEV3` default | v3 build, `BP_CUSTOM_FEATURE_SET` not defined | the shipped v3 set: no AVRISP, no keyboard, smaller buffers |
| `BP_CUSTOM_FEATURE_SET` | that macro is defined | one all-features list, written for v4 |

The custom block is not a menu — it is a single fixed list that enables the
listed `BP_ENABLE_*` modules, including HD44780 and SMPS, but **not**
AVRISP-MKII or CMSIS-DAP.  It is only usable on v4: the SMPS module raises a
compile-time error on v3, so a v3 build with the custom block stops at the
`#error` in `configuration.h`.

The omission of AVRISP and CMSIS-DAP is deliberate in the current tree: the
custom list has neither switch.  To include the programmer, add
`BP_ENABLE_AVRISP_MKII_SUPPORT`; to keep the SWD personality, add
`BP_ENABLE_CMSIS_DAP_SUPPORT`.  The custom all-features build is a local
experiment, not part of the recorded default combined image.  See
[avrisp-design-notes.md](avrisp-design-notes.md) §Build selection.

Per-module switches and their default state:

| Switch | v3 default | v4 default |
|---|---|---|
| `BP_ENABLE_1WIRE_SUPPORT` | on | on |
| `BP_ENABLE_BASIC_SUPPORT` | on | on |
| `BP_ENABLE_DIO_SUPPORT` | on | on |
| `BP_ENABLE_HD44780_SUPPORT` | off (optional) | off (optional) |
| `BP_ENABLE_I2C_SUPPORT` | on | on (and `BP_I2C_USE_HW_BUS`) |
| `BP_ENABLE_JTAG_SUPPORT` | on | on (XSVF sub-mode on v4 only) |
| `BP_ENABLE_PIC_SUPPORT` | on | on |
| `BP_ENABLE_PC_AT_KEYBOARD_SUPPORT` | off (optional) | on |
| `BP_ENABLE_RAW_2WIRE_SUPPORT` | on | on |
| `BP_ENABLE_RAW_3WIRE_SUPPORT` | on | on |
| `BP_ENABLE_SMPS_SUPPORT` | off (not available) | off (optional) |
| `BP_ENABLE_SPI_SUPPORT` | on | on |
| `BP_ENABLE_SUMP_SUPPORT` | on | on |
| `BP_ENABLE_UART_SUPPORT` | on | on |
| `BP_ENABLE_AVRISP_MKII_SUPPORT` | not available | on |
| `BP_ENABLE_CMSIS_DAP_SUPPORT` | not available | on |

Guards that reject a wrong-board combination:

- AVRISP-MKII: `#error` unless the build is v4.
- CMSIS-DAP: `#error` unless the build is v4.
- SMPS: `#error` on v3 — two guards exist, one in the module block and one
  after the feature-set blocks; the first one that is reached stops the build.
- The XSVF sub-mode is enabled with JTAG on v4 only (memory); the OpenOCD
  adapter is enabled on both builds.

### Worked custom build: an all-features v4 image

1. Build with the custom feature set; no header edit is needed because the
   Makefile appends `EXTRA_CFLAGS` to the compiler flags:

   ```
   make -C Firmware BP_VERSION=V4 EXTRA_CFLAGS=-DBP_CUSTOM_FEATURE_SET
   ```

2. The per-target `build/<target>/.build-flags` stamp records the effective
   flag set: a flag-only change (`EXTRA_CFLAGS`, `OPT`, `SAVE_TEMPS`) rewrites
   the stamp and recompiles every object, while a rebuild with unchanged flags
   does not recompile or relink.  No `clean` is needed.
3. The all-features v4 list enables both the HD44780 adapter and SPI.  That
   combination links: the LCD driver uses its own bounded byte helper
   (`hd44780_spi_write_byte()` in `capability_hd44780/hd44780.c`) and the SPI
   family exports `spi_write_byte()`.
4. The custom set is a local experiment, not part of the image-ready default
   combined image. Its exact size depends on the feature list; read the live
   linker report rather than assuming the default-image figures above.
5. To confirm the feature set took effect, the compile lines show
   `-DBP_CUSTOM_FEATURE_SET` and `Firmware/bpv4.map` contains `_LCDsetup` and
   `_smps_start`; the default v4 map contains neither.
6. On v3 the custom set still stops at the SMPS `#error`; a v3 LCD image needs
   the LCD switch added to the v3 default set instead.  See
   [the LCD set](../capabilities/lcd/README.md).  The adapter revisions and
   the connector/supply path there come from the tracked hardware design
   files; the on-glass glyph and timing behaviour is code-derived.
7. A custom build changes the mode numbering in the `m` menu.  The firmware's
   own menu is authoritative, not the default table.

For a single optional module instead of the whole list, edit the matching
`#undef` / `#define` in the `BUSPIRATEV4` default block and rebuild.  For
example, `BP_ENABLE_SMPS_SUPPORT` turns on the SMPS binary group; flash
`Firmware/bpv4.hex` afterwards as usual.

## What the build does

1. Selects the device, target name and linker script from `BP_VERSION`:
   v4 → `24FJ256GB106` / `bpv4` / `p24FJ256GB106.gld`; v3 → `24FJ64GA002` /
   `bpv3` / `p24FJ64GA002.gld`.
2. Compiles the shared source list plus the per-board set.  The v4 set is
   `core_usb/cdc.c` + `core_usb/usb_stack.c` + `core_eeprom/onboard_eeprom.c`,
   the seven `programmer_cmsis_dap/` sources listed in
   [swd-architecture.md](swd-architecture.md) §Build integration, and
   `core_messages/messages_v4.s`.  The v3 set is `core_messages/messages_v3.s`
   + `tool_openocd/openocd_asm.s`; it does not include CMSIS-DAP.
3. Uses `-mlarge-code` on v4 (the CMSIS-DAP personality pushes the image past
   the small-code reach) and `-ffunction-sections -fdata-sections` on v3 (so
   `--gc-sections` can drop unreferenced helpers on the 64 KB part).
4. Archives objects under `build/<target>/` so v3 and v4 objects never mix.
5. Links with `--gc-sections` (unused sections and strings are dropped) and
   `--report-mem`, writing the map file.
6. Converts the ELF to Intel HEX with `xc16-bin2hex -a`.

## Artifacts

All paths are relative to the repository root; the Makefile runs in
`Firmware/`, so its products land there.

| Artifact | v4 | v3 |
|---|---|---|
| Intel HEX (flash this) | `Firmware/bpv4.hex` | `Firmware/bpv3.hex` |
| ELF | `Firmware/bpv4.elf` | `Firmware/bpv3.elf` |
| Linker map | `Firmware/bpv4.map` | `Firmware/bpv3.map` |
| Objects / intermediates | `Firmware/build/bpv4/` | `Firmware/build/bpv3/` |

A clean checkout has none of these present.  `Firmware/.gitignore` ignores the
command-line products (`build/`, `bpv3.*`, `bpv4.*`), so they stay out of
`git status`; the repository `.gitignore` also covers the MPLAB-X generated
directories.

## MPLAB-X route

The IDE project is `Firmware/busPirate.X/` (NetBeans-style project `busPirate`
with two configurations).

1. File → Open Project → `Firmware/busPirate.X`.
2. Pick `BusPirate_v3` or `BusPirate_v4` in the configuration selector.
3. Build (the hammer).  A *production* (clean build) is what release artifacts
   come from.

The IDE writes its products under the project's distribution directory, by the
MPLAB-X / NetBeans convention
`Firmware/busPirate.X/dist/<config>/production/busPirate.X.production.hex`.
The project requests `output-file-format = elf`, so an `.elf` and map are
produced alongside.

- The project files do not override the IDE's `dist/` default, but the exact
  directory name is generated by MPLAB-X, not tracked here — **unverified**
  on a build.  The command-line Makefile is the path tracked in the
  repository.

The Makefile deliberately mirrors the compiler and linker options stored in
`Firmware/busPirate.X/nbproject/configurations.xml` (`-finline`, `-std=gnu99`,
the small scalar model, `--gc-sections`, memory report); `SAVE_TEMPS` adds the
project's `-save-temps`.

## Message strings

User-visible terminal strings are authored as tab-separated rows in
`tools/packstrings/`:

| Source | Content |
|---|---|
| `bus_pirate_common_strings.txt` | strings shared by v3 and v4 |
| `bus_pirate_v3_strings.txt` | v3-only strings (includes the common file) |
| `bus_pirate_v4_strings.txt` | v4-only strings (includes the common file) |

`packstrings.py` turns a source file into a generated `.s` (the packed data)
and `.h` (one `void <id>_str(void)` plus a `<id>` macro per string).  The
generated files live in `Firmware/core_messages/` and are checked in;
regeneration is only needed after editing a `*_strings.txt`.  The Makefile
compiles `core_messages/messages_v3.s` or `core_messages/messages_v4.s`
(one per board) and `core_messages/messages.h` includes the matching header.

From the repository root:

```
python tools/packstrings/packstrings.py tools/packstrings/bus_pirate_v3_strings.txt Firmware/core_messages/messages_v3 v3
python tools/packstrings/packstrings.py tools/packstrings/bus_pirate_v4_strings.txt Firmware/core_messages/messages_v4 v4
python Firmware/tests/test_message_catalog.py
```

The third argument is the header include-guard tag (`v3` →
`BP_MESSAGES_V3_H`).  The `#include bus_pirate_common_strings.txt` line inside
the version files is resolved relative to the including input file (not the
process working directory), so the version file itself may be given by any
path.  The generator writes UTF-8 without a BOM and LF line endings.

- If the output base names the wrong directory, the generator writes copies
  that the Makefile never compiles: the edit appears to succeed and the image
  does not change.  Keep the `core_messages/` prefix.
- The build consumes the committed `.s`/`.h`; it does not regenerate them.
  Commit the string input and both regenerated files together.
- `Firmware/tests/test_message_catalog.py` re-generates both boards and checks
  ordering, flags and payload bytes.  See [tests.md](tests.md).

## Native (hardware-free) tests

`Firmware/tests/` compiles real production functions against small mocks with
a host compiler; nothing here touches a board or emulates USB/timing.  Every
suite is a standalone script run from the repository root — there is **no
aggregate runner**, so a pass in one says nothing about the others.  For
example:

```
python Firmware/tests/test_core_system.py
```

Most suites need Python 3 and `gcc` on `PATH`; the two AVRISP XC16 gates
(`test_avrisp_board_gate.py`, `test_avrisp_cdc_gate.py`) need `xc16-gcc`.
They resolve `XC16_GCC`, then `XC16_DIR/bin`, then `xc16-gcc` on `PATH`, and
accept an explicit compiler path as the first argument.  Several suites accept
an optional `--revision <commit>` to compare against an older source revision;
the default is the current working tree.  Generated test files stay under
`Firmware/build/` or a temporary directory and are never linked into the
image.

The authoritative table, with coverage and runner per suite, is
[tests.md](tests.md).

## Common build errors

| Symptom | Cause | Fix |
|---|---|---|
| `BP_VERSION must be V3 or V4 (got '...')` | misspelled `BP_VERSION` | use `V3` or `V4` |
| `xc16-gcc: command not found` (or `.../bin/xc16-gcc` missing) | XC16 not on `PATH` and not at the installer default | install XC16, put it on `PATH`, or pass `XC16_DIR=/path/to/xc16/vX.Y` if installed elsewhere |
| `process_begin: CreateProcess(NULL, date ...) failed` or `mkdir ... failed` (Windows) | make cannot find the POSIX utilities the recipes call | put `C:\Program Files\Git\usr\bin` first on `PATH`; keep `SHELL` unset (see §Command-line build) |
| `The AVRISP-MKII personality requires Bus Pirate v4 hardware.` | AVRISP enabled in a v3 build | remove `BP_ENABLE_AVRISP_MKII_SUPPORT` for v3 |
| `The CMSIS-DAP v2 personality requires Bus Pirate v4 hardware.` | CMSIS-DAP enabled in a v3 build | remove `BP_ENABLE_CMSIS_DAP_SUPPORT`; the personality has no v3 path |
| `SMPS support is not available on Bus Pirate v3 boards.` | SMPS enabled in a v3 build (the custom block does this) | use a v4 build for SMPS |
| `SMPS support is not available on Bus Pirate v3` (without `boards.`) | the second SMPS guard was reached | use a v4 build for SMPS |
| Empty `<VERSION>` in the `i` banner | built from a non-git copy | build from a git checkout, or accept an empty hash |
| v3 link fails to fit / region overflow | v3 is a 64 KB part | build v3 at the default `-O1`; the default feature set is chosen to fit |

A flag-only change no longer relinks an old image: the `.build-flags` stamp
forces a recompile.  If a build still looks stale, check that the command used
the same `BP_VERSION` target directory and inspect the stamp.

## Verification

The combined default v3/v4 link results above are at build head `3614f611`
and are reproducible from the Makefile with XC16 2.10 and
`VERSION=3614f611`.  A build from the documentation tip embeds the docs commit
hash in the banner and HEX, so the hash differs by design.  The per-set
documentation basis, including the areas that remain `unverified`, is in
[verification.md](verification.md).

## Limits & out of scope

- The build produces no signed or packaged release; see
  [release.md](release.md) §Release assembly.
- The exact MPLAB-X output directory is IDE-generated (see above); only the
  command-line artifacts are tracked.
- The v3 part is at **99%** of its program-flash limit in the combined image;
  adding features may require dropping another module or a deliberate
  optimization change.
