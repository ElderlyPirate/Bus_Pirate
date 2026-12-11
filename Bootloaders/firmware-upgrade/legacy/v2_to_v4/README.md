# Legacy v2 -> v4 updater (reference only)

This directory preserves the historical Dangerous Prototypes **V3-only**
“DS30 Loader installer” that migrated a Bus Pirate v2 bootloader to the v4
ds30 loader. It is kept as a design reference and is **not built, imported or
linked** by the new migration package.

## What existed

- Historical path:
  `Bootloaders/BPv3-bootloader/old/upgrader-v2tov4/` in
  `bpv4-ledgers` (source of the files copied here).
- The historical v2→v4 updater was a **ds30 version update**. The new
  package in `../../` is a **ds30 → new v5 protocol migration** (P24QP on V3,
  USB DFU on V4); do not describe the new tool as a “ds30/v5 update”.
- Target: PIC24FJ64GA002 (Bus Pirate v3) only. It writes a ds30 loader page
  at `0xA800`, blanks/restores entries and commits `GOTO 0xA800` at `0x0000`.
- A second historical installer, `upgrader-v4tov4`, is also V3-only. Its
  “v4” means ds30 loader v4.x, not Bus Pirate v4 hardware.
- **No V4 (PIC24FJ256GB106) bootloader-update-via-bootloader tool existed.**
  The V4 CDC/ds30 loader was a factory/ICSP install. The new V4 path in this
  package is a new design based on the shared `0x0400..0x1FFF` loader window
  and `0x2000` application entry.

## Licensing

| File | Terms | Use |
| --- | --- | --- |
| `main.c` | CC0-1.0 (original header) | Historical reference only |
| `flash.s`, `flash.h` | ds30-derived, GPL (see file comments) | **Do not reuse** |
| `firmware.h` | embeds a ds30-derived GPL loader image | **Do not reuse** |
| `hardware*.h` | CC0-1.0 / Bus Pirate project | Historical reference only |

The new `updaters/v3/flash.c` and `updaters/v4/flash.c` are independent
implementations of the PIC24F RTSP sequence. The new updaters embed only the
freshly built loader images from `Bootloaders/v3` and `Bootloaders/v4`; they
do not embed `firmware.h` or reuse `flash.s`.

The V3 updater as a whole is distributed under **GPL-3.0-or-later** because it
embeds the GPL-3.0-or-later P24QP loader. The V4 updater retains the embedded
DFU loader's CC0, Apache-2.0 and CC-BY-3.0 portions; see `../../NOTICE` and
`../../../v4/COPYING-USB.txt`.

## Why the old design was not copied

- `flash.s` writes the ds30 byte order `upper, low, high` and relies on the
  old ds30 page/row model. The new updater has an explicit, tested
  `nvm_program_row` that writes low/high/upper from canonical data.
- The old updater erased the loader page before each row in some revisions;
  the new V3 updater erases the page once and writes all eight rows.
- `firmware.h` is a fixed 512-word GPL image. The new build regenerates the
  embedded image from the current `Bootloaders/v3/build/bpv3-bootloader.hex`
  and verifies its SHA-256/CRC against a manifest.
- The old protocol host (pirate-loader) was a C implementation with GPL
  provenance. The new host is a clean-room Python implementation of the
  documented wire facts.
