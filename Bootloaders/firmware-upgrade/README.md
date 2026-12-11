<!-- SPDX-License-Identifier: Apache-2.0 -->
# ds30 → v5 bootloader migration (`bp-bootloader-migrate`)

One-time, owner-authorized conversion of a Bus Pirate still running the old
upstream **ds30** loader to **our new v5** loader:

| Board | Source (ds30) | Target (our new v5) |
| --- | --- | --- |
| V3, PIC24FJ64GA002 | UART ds30 | AN1157 / P24QP |
| V4, PIC24FJ256GB106 | USB CDC ds30 | USB DFU 1.1 |

The tool is deliberately **not** called “v4 to V9” or “ds30/v5 update”. It is
a **protocol migration from ds30 to our new v5**, not a ds30 version update.
The historical v2→v4 was a ds30 version update; this is different. Both the
old source and the new target can report a `5.0` version word, so this
document uses **ds30 5.0** for the old upstream loader and **new v5** for our
replacement (`0x0500`).

> **Status:** V3 is build-only and hardware-unverified (no V3 board). V4 is
> hardware-gated on an explicit owner authorization, a no-jumper confirmation
> and ICSP recovery. No hardware PASS is claimed in this package.

## What existed historically

- The historical `upgrader-v2tov4` is **V3-only** and was a **ds30 version
  update**. Its `main.c` is CC0, but `flash.s` is ds30-derived GPL and
  `firmware.h` embeds a ds30/GPL image. The `upgrader-v4tov4` in the same tree
  is also V3-only (“v4” means ds30 loader v4.x, not Bus Pirate v4 hardware).
- **No V4 `PIC24FJ256GB106` bootloader-update-via-bootloader tool existed.**
  The V4 ds30 CDC loader was installed at manufacture/ICSP.
- The new V4 path in this package is a new design. It is feasible because the
  old ds30 CDC loader and our new v5 DFU loader use the **same partition**:
  loader `0x0400..0x1FFF`, application entry `0x2000`, configuration page
  `0x2A800..0x2ABFF`, reset GOTO `0x0000 -> 0x0400`. Only the loader code is
  replaced; the reset vector and configuration are preserved.
- The old V3 ds30 loader and our new v5 P24QP loader both live in the last
  page at `0xA800`, so that path is a one-page replacement plus reset/entry
  work.

The historical files are preserved under `legacy/v2_to_v4/` for reference
only. None of their code or embedded images is imported into the new host or
updater sources.

## Migration flow

### V3

1. Enter the old ds30 source loader without a PGC/PGD jumper. If the old
   application is running, send `$` and confirm. (A fitted strap also enters
   the loader, but it must be removed before the 500 ms timeout or the loader
   re-enters itself instead of starting the updater.)
2. The host (`bp-bootloader-migrate v3`) handshakes, uploads
   `updaters/v3/build/bp3-updater.hex` into application flash at
   `0x8000..0x9FFF`, and writes the relocated reset GOTO to `0xA7FC` in the
   `0xA400` page **last**. The reset/IVT page at `0x0000` is not uploaded.
3. The old ds30 loader times out and jumps through `0xA7FC` into the updater. The
   updater prints `BP3-MIGRATE 1 image=<CRC32>`. The host compares that CRC
   with the build manifest **before** sending the GO frame.
4. The updater:
   - verifies its embedded loader image CRC;
   - erases and writes the whole `0xA800..0xABFF` page (loader code,
     version `0xABFA = 0x0500`, CONFIG2/CONFIG1 `0xABFC/0xABFE`), verifying
     every row;
   - erases the `0xA400..0xA7FF` page so `0xA7FC` is blank;
   - erases page `0x0000` and writes `GOTO 0xA800`, verifying the row;
   - resets.
5. The host sends a P24QP `RD_VER` (`00 02 00 05`) and `RD_FLASH` readbacks of
   `0xA800..0xABFF`, the version, the two configuration words and the blank
   application entry. A PASS requires all of them to match.

### V4

The current board may be the **new v5 DFU loader** (`04d8:faff` / `BP4DFU50`).
That is a **valid current state**, not a missing-COM6 error. The ICSP install
of the old ds30 loader needs only the XM64 and a powered target with the
expected ID/config; it never needs an application COM port. After ICSP, remove
all ICSP wiring, boot, and the old ds30 loader enumerates as a **serial**
`04d8:faff` port. Run the tool against that port directly (no `--enter`).

`--enter` is only for a board still running the **old application**
(`04d8:fb00`): it sends `$`, keeps the port open while the firmware resets,
then waits for the old loader `04d8:faff`.

1. If the board is in the new v5 DFU state, ICSP-install the old ds30 loader
   first (no COM6 required). If the old application is running instead, enter
   the old ds30 loader with `$`/`--enter` as above.
2. The host (`bp-bootloader-migrate v4`) blanks the `0x2000` page first,
   uploads the updater code/data at `0x2400..0x7BFF`, and writes the
   `0x2000` entry trampoline (`GOTO 0x2400`) **last**. The reset/IVT page and
   the configuration page are never uploaded.
3. The host sends the ds30 restart command. The old ds30 loader resets and
   enters `0x2000`, which jumps to the updater at `0x2400`.
4. The updater:
   - checks its embedded image CRC before the first erase;
   - checks CONFIG1/CONFIG2 (`0x3E7F/0x239E`) and the CONFIG3 write-protect
     disable bit; a mismatch aborts before touching the loader and returns to
     the old ds30 loader;
   - replaces `0x0400..0x1FFF` with the embedded new v5 DFU loader, verifying
     every row and the `0x1FF6 = 0x0500` version word;
   - erases the `0x2000` page so the new v5 loader stays in DFU;
   - resets.
5. The host waits for the DFU device (`04d8:faff`, `bcdDevice 0x0500`,
   serial `BP4DFU50`) and, unless disabled, performs the read-only raw
   `dfu-util -U` readback. A full PASS requires the loader window to read as
   canonical erased words (`FF FF FF 00`, not a flat byte array) and the
   `0x2000` application entry to be the same canonical blank word. Without the
   readback the CLI reports “DFU enumeration pass”, not a full integrity pass.

## Source safety gate (before any flash write)

The host probes the old ds30 loader and refuses to continue unless the source
is the supported board/loader and the generated plan cannot touch source
loader/configuration space:

| Target | Required HELLO identity | Required partition/plan |
| --- | --- | --- |
| V3 | device `212`/`213`/`2`, ds30 `4.x`/`5.x`, status `K` or clone `0x13` | source `0xA800..0xABFF`, entry `0xA7FC`; plan only `0x8000..0x9FFF` plus the `0xA400` entry page |
| V4 | device `241`, ds30 `5.0`, status `K`; port `04d8:faff` when metadata is available | source `0x0400..0x1FFF`, entry `0x2000`, config `0x2A800..0x2ABFF`; plan only `0x2000..0x7BFF` |

A missing/invalid HELLO, wrong device ID or version, clone status on V4, wrong
V4 port identity, or a plan page outside the allowed windows is a hard refusal
with the reason in the console and JSON log. The gate is read-only: it sends
only the ds30 HELLO (and a V3 P24QP `RD_VER` probe to detect an already-
migrated board).

**Limitation:** neither old source loader implements a general flash-read
command. The gate therefore uses HELLO identity/version, the fixed partition
for that identity, and the plan's write-window validation; it cannot
independently read the old loader window. The post-migration target readback
(P24QP on V3; DFU/ICSP on V4) is the independent verification.

## Single-source configuration

The V3 CONFIG2/CONFIG1 values are **not** maintained as a second hard-coded
copy in the host or updater sources:

1. Authoritative source: the freshly built
   `Bootloaders/v3/build/bpv3-bootloader.hex` (V4:
   `Bootloaders/v4/build/bpv4-bootloader.hex`).
2. `updaters/tools/make_image.py` extracts the configuration words from that
   HEX, generates `updaters/<target>/build/image_meta.h`
   (`LOADER_CONFIG1/2`, plus `CONFIG3` for V4) and `build/manifest.json`.
3. The updater embeds the loader page/arrays generated from the same HEX; the
   V4 updater compares CONFIG1/CONFIG2 using the generated `LOADER_CONFIG*`
   macros. The host reads the expected values from the manifest and verifies
   the readback against it.

`V3-CONFIG.md` is a descriptive bit-level explanation only; it is not a
runtime definition.

## Memory maps used by the migration

| Item | V3 | V4 |
| --- | --- | --- |
| Source ds30 loader | `0xA800..0xABFF` (last page) | `0x0400..0x1FFF` |
| Target new v5 loader | `0xA800..0xABF7` | `0x0400..0x1FF3` |
| Loader version | `0xABFA = 0x0500` | `0x1FF6 = 0x0500` |
| Configuration | `0xABFC/0xABFE = 0x799F/0x3F7F` | `0x2ABFA/FC/FE = preserved` |
| Application entry | `0xA7FC` relocated GOTO | `0x2000` |
| Reset GOTO | `0x0000 -> 0xA800` | `0x0000 -> 0x0400` (preserved) |
| Updater code window | `0x8000..0x9FFF` | `0x2400..0x7BFF` |

All addresses are PIC program/table addresses. Intel HEX byte offsets are
twice these values. The ds30 wire row is 64 instructions × 3 bytes in
`upper, low, high` order; the new P24QP/DFU canonical row is
`low, high, upper, phantom`.

## Risks and recovery

- **Irreversible windows.** V3 must erase the only loader/config page at
  `0xA800`; V4 must replace the only loader window at `0x0400..0x1FFF`.
  A power loss during those writes requires ICSP recovery. The updater
  verifies its embedded image and every row, and the host verifies the upload
  first, but the fixed partition cannot make the final replacement atomic.
- **V3 configuration is rewritten** to the new v5 loader's documented values
  as part of the same page. On a stock V3 the old ds30 build already fuses
  exactly the same `0x799F/0x3F7F` words; the rewrite is a same-value write.
  A non-stock board would be normalized to these values. See
  [`V3-CONFIG.md`](V3-CONFIG.md) for the bit-level breakdown.
- **V4 configuration is preserved.** The updater refuses to start the
  replacement if CONFIG1/CONFIG2 are not the expected profile or CONFIG3 says
  write protection is enabled. If it aborts, the old ds30 loader is still
  intact; the board is recoverable without ICSP. If the owner board's
  configuration differs, stop and use ICSP.
- **The application is replaced.** The updater occupies application flash.
  After migration the board is in the new v5 loader with a blank application
  entry. Install a matching application with the P24QP host (V3) or
  `Bootloaders/host/dfu_image.py` + `dfu-util` (V4). This is expected, not a
  failure.
- **Entry straps.** Do not migrate with a PGC/PGD jumper fitted on V3: after
  the upload the old ds30 loader checks the strap at its timeout and would
  re-enter itself. Use `$`. V4 `$` is preferred; a held button/strap must be
  released before the restart step.
- **No hardware PASS yet.** V3 has no board. V4 has a board but the current
  loader is already our new v5 DFU; an end-to-end migration test requires
  restoring the old ds30 CDC loader (5.0) by ICSP first. See the hardware
  request below.

## Hardware request (V4, owner authorization required)

The exact sequence, pass criteria and interruption tests are in
[`TEST-PLAN.md`](TEST-PLAN.md). Before any target-side action, the owner must
provide:

1. A photo of the BPv4 ICSP header showing pin-1 orientation and the exact
   wiring, plus explicit confirmation that **no PGC/PGD jumper is fitted**
   during ICSP.
2. Authorization to: record the current target identity/config/hashes
   **without a full 256 KB dump**; install the old ds30 CDC loader (5.0) with
   ICSP; remove the ICSP wiring; boot the old loader; run
   `bp-bootloader-migrate v4 --port COMx` **without `--enter`** (the tool
   rejects a non-old-loader source and refuses unless the HELLO
   identity/version/partition and write plan pass the safety gate); verify the
   new v5 DFU loader; install a test application with `dfu-util`; and restore
   the known-good images. The new v5 DFU image is a valid starting state and
   does not require `COM6`.
3. The known-good images and a recovery programmer on the bench:
   - new v5 DFU loader `14a7925fda1b67642a84c0b2b384a7297a293aaf9e019dbb8c19d41f976f4ce3`;
   - combined v9.0 application image `f15412b85a9c059e1c2d231c2316cb6fb8b5e4dfa59c0d8b2a1370f530e606d0`;
   - old ds30 5.0 CDC loader built from `5714d081`
     `dbfe7d0d808b2c6d357eacb69e44f5e6d24ea9a7a94bb5620c2e88c55c5f725c`;
   - merged restore image (new v5 loader + v9.0 application)
     `7f11417919a3d1d331fd20d370d9cd21f01461726a50bd3424186e92f1ec3056`.

**Never run ICSP with a PGC/PGD jumper fitted.** Stop if the header photo or
the no-jumper confirmation is missing.

## Licensing

- `host/` is Apache-2.0. It is a clean-room implementation of the observed
  ds30 wire facts and the published AN1157 framing. It does not import the
  GPL `pirate-loader` or the GPL P24QP host.
- `updaters/v3/` is **GPL-3.0-or-later** as a combined work because it embeds
  the V3 P24QP loader image, whose inherited board-entry/RTSP portions remain
  GPL-3.0-or-later. See `../../../v3/COPYING.txt` and `../../NOTICE`.
- `updaters/v4/` is Apache-2.0 for the new updater code and embeds the V4 DFU
  loader, which retains CC0 (board init), Apache-2.0 (DFU/flash/RTSP) and
  CC-BY-3.0 (inherited USB stack) portions. See `../../../v4/COPYING-USB.txt`
  and the attribution in `updaters/v4/README.md`.
- The legacy folder preserves the historical CC0 `main.c` and the
  ds30-derived GPL `flash.s`/`firmware.h` as reference. They are not compiled
  or imported.
- The embedded image is generated at build time from the freshly built
  `Bootloaders/v3/build/bpv3-bootloader.hex` and
  `Bootloaders/v4/build/bpv4-bootloader.hex`, with SHA-256 and CRC recorded in
  `build/manifest.json`. Build outputs are not re-licensed by the Apache
  headers; a distributor must check the linked XC16 runtime terms too.

## Build

From the repository root:

```sh
# Current loaders (fresh hashes are checked in the host tests)
make -C Bootloaders v3 v4 XC16="/path/to/xc16-/"
make -C Bootloaders/firmware-upgrade all XC16="/path/to/xc16-/"

# Host unit tests (no serial hardware)
make -C Bootloaders/firmware-upgrade test
```

The V3 loader reference hash is
`0e7550c46c24f300a4344316980a7fe76beda9be243237ee153b6e7571091e56`; the V4
loader reference is
`14a7925fda1b67642a84c0b2b384a7297a293aaf9e019dbb8c19d41f976f4ce3`.
The host tests fail if the manifest points at a different image.

## Use

```sh
# Inspect only; no port is opened.
python -m bp_bootloader_migrate v3 \
  --updater Bootloaders/firmware-upgrade/updaters/v3/build/bp3-updater.hex \
  --manifest Bootloaders/firmware-upgrade/updaters/v3/build/manifest.json \
  --dry-run

# V3: enter the old ds30 loader with '$' first, then:
python -m bp_bootloader_migrate v3 --port COM5 --enter --yes \
  --updater .../bp3-updater.hex --manifest .../manifest.json \
  --log v3-migration.json

# V4: automate the '$' entry and verify DFU + raw readback:
python -m bp_bootloader_migrate v4 --enter --yes \
  --updater .../bp4-updater.hex --manifest .../manifest.json \
  --log v4-migration.json
```

Install the package with `pip install -e Bootloaders/firmware-upgrade/host` to
get the `bp-bootloader-migrate` command. `pyserial` is only needed for
hardware; the offline tests use a fake transport.

## File layout

```
firmware-upgrade/
  README.md
  TEST-PLAN.md
  HARDWARE-STATUS.md     current preflight/blocker record
  V3-CONFIG.md           bit-level old-ds30 vs new-v5 configuration evidence
  LICENSES.md
  Makefile
  host/                  Apache-2.0 Python 3 package, tests, manifest checks
  updaters/
    tools/               image extraction, CRC, manifest generation
    v3/                  XC16 2.10 updater; GPL-3.0-or-later combined work
    v4/                  XC16 2.10 updater; Apache-2.0 + embedded CC-BY/CC0
  legacy/v2_to_v4/       historical V3-only reference, not built
```

## Boundaries

This is an isolated package on `bootloader/upgrade-tool`. It does not edit
PR #214, its text or its branch, does not repartition the application, and
does not run ICSP or flash hardware without the owner's explicit authorization.
