<!-- SPDX-License-Identifier: Apache-2.0 -->
# Bootloader Migration Tool

One-time, explicitly authorized migration through a working ds30 source loader:

| Board | Source | Destination | Temporary updater |
| --- | --- | --- | --- |
| V3 / PIC24FJ64GA002 | UART ds30 | v5 AN1157/P24QP | `0x8000` onward |
| V4 / PIC24FJ256GB106 | USB CDC ds30 | v5 USB DFU 1.1 | `0x2400` onward, entry at `0x2000` |

The Python host is a clean-room protocol implementation. The updater replaces
the installed loader and occupies application flash. Install a fresh application
after migration. Loader replacement is not power-fail atomic: keep an ICSP
programmer and checked recovery images available. V3 hardware is unverified.

## Build And Test

From the repository root, using XC16 2.10, Make, CMake, Python 3.10+ and a native
GCC-compatible compiler (`HOST_CC` may select it):

```sh
make -C Bootloaders v3 v4 "XC16=/path/to/xc16-"
make -C Bootloaders/firmware-upgrade all "XC16=/path/to/xc16-"
make -C Bootloaders/firmware-upgrade test
python -m pip install -e Bootloaders/firmware-upgrade/host
```

Use `mingw32-make` on Windows if needed. Build artifacts stay in each updater's
`build/` directory. `make_image.py` extracts the embedded loader, configuration
words and CRC from the current production HEX; `make_updater_manifest.py` binds
the updater HEX, embedded image and entry in `manifest.json`. Do not edit
generated arrays or maintain another configuration-word copy.

## Run

Validate the matching updater/manifest before opening a port:

```sh
bp-bootloader-migrate v3 --updater PATH/bp3-updater.hex \
  --manifest PATH/manifest.json --dry-run
bp-bootloader-migrate v4 --updater PATH/bp4-updater.hex \
  --manifest PATH/manifest.json --dry-run
```

For an already resident ds30 loader, pass its serial port and explicitly confirm:

```sh
bp-bootloader-migrate v3 --port COMx --yes --updater PATH/bp3-updater.hex \
  --manifest PATH/manifest.json --log v3-migration.json
bp-bootloader-migrate v4 --port COMx --yes --updater PATH/bp4-updater.hex \
  --manifest PATH/manifest.json --log v4-migration.json
```

Only use `--enter` when the old application is running: it sends and confirms
the application's `$` request. Do not send it to an already resident loader.
A V4 device already in DFU (`04D8:FAFF`, `BP4DFU50`) needs no migration; the
serial ds30 source is a different interface despite sharing a VID/PID.

## Safety And Verification

- `--dry-run` opens no hardware. Actual writes require `--yes`, a matching
  image/manifest, accepted ds30 identity/version/status and a protected-range
  write plan. The source loader has no general flash-read command; HELLO is
  not independent proof of its binary or flash contents. Before erasing, the
  updater also checks the actual silicon ID (GA002 for V3, GB106 for V4).
- V3 uploads updater code first and its relocated entry last, checks the
  updater banner CRC before GO, then compares the new P24QP loader/configuration
  page and blank entry by readback. The updater rewrites the final configuration
  page to the values generated from the production loader.
- V4 blanks the application entry before upload, writes the trampoline last,
  and checks configuration before replacing the loader. Configuration is not
  erased. DFU raw uploads are canonical `FF FF FF 00` for erased instructions;
  the loader window is masked, so DFU upload cannot prove its actual code bytes.
  An independent ICSP comparison is required for that claim.
- Do not migrate with a PGC/PGD jumper fitted; release NORMAL/entry straps
  before restart. Never use ICSP with a PGC/PGD jumper fitted.
- A combined ICSP restore must retain application IVT/AIVT entries and loader
  reset/code/configuration. Overlaying the whole loader HEX onto an application
  can replace its interrupt handlers and prevent USB operation.

The file-only V4 restore checker/composer does not access hardware:

```sh
python -m bp_bootloader_migrate.restore --loader LOADER.hex \
  --application APPLICATION.hex --verify RESTORE.hex
python -m bp_bootloader_migrate.restore --loader LOADER.hex \
  --application APPLICATION.hex --output NEW-RESTORE.hex
```

See [the test plan](TEST-PLAN.md), [host commands](host/README.md), per-updater
build notes and [required licensing](LICENSES.md). No hardware PASS is implied
by an offline build or test.
