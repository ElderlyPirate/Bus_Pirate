<!-- SPDX-License-Identifier: Apache-2.0 -->
# License mapping for `firmware-upgrade`

This package is **not uniformly Apache-2.0**. Each part keeps the terms of
what it contains or embeds.

## New host code — Apache-2.0

`host/src/bp_bootloader_migrate/*` and `host/tests/*` are original
contributions licensed Apache-2.0. They do not import the GPL
`Bootloaders/host/ihex.py`, the GPL P24QP host, or the historical
`pirate-loader`. The ds30 wire protocol is implemented from its functional
facts; P24QP is implemented from the published AN1157 framing.

## V3 updater — GPL-3.0-or-later as a combined work

`updaters/v3/*` embeds the freshly built V3 P24QP loader image. The loader's
inherited board-entry/RTSP portions remain GPL-3.0-or-later (see
`../../../v3/COPYING.txt` and `../../NOTICE`). The updater's own new code is
offered under GPL-3.0-or-later so the combined distribution is coherent. Do
not describe the V3 updater as Apache-only.

## V4 updater — Apache-2.0 plus embedded CC0/CC-BY-3.0

`updaters/v4/*` embeds the V4 DFU loader image. The new updater and new DFU
code are Apache-2.0; the inherited board initialization is CC0-1.0; the
inherited Honken/JTR USB stack is CC-BY-3.0 (see
`../../../v4/COPYING-USB.txt`). Keep the JTR attribution and the CC BY notice
with the binary. The XC16 runtime objects linked by the compiler also carry
their own vendor terms.

## Generated loader images

The embedded arrays are build products of
`Bootloaders/v3/build/bpv3-bootloader.hex` and
`Bootloaders/v4/build/bpv4-bootloader.hex`. They are not independently
relicensed by this package. The manifests record the source SHA-256 and image
CRC32; the Apache-2.0 headers do not override the loader trees' notices.

## Legacy reference — mixed, not built

`legacy/v2_to_v4/main.c` is CC0-1.0. `legacy/v2_to_v4/flash.s`,
`flash.h` and `firmware.h` are ds30-derived GPL material (the last embeds a
GPL loader image). `hardware*.h` are CC0/project material. These files are
reference only; nothing in the new host or updaters compiles, imports or
links them. The new flash routines are independent PIC24F RTSP
implementations.

## No GPL import into Apache-only code

The Apache-2.0 host and the Apache-2.0 portions of the V4 updater contain no
GPL source or GPL loader image. The only GPL combination is the V3 updater,
which is itself GPL-3.0-or-later and is kept in its own directory with the
loader's GPL notice.

## ICSP and application images

The migrated application (P24QP/DFU) and any owner-supplied firmware remain
under their own terms. This package does not change the application partition
or relicense application code.
