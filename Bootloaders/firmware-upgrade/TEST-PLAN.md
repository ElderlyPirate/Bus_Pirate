<!-- SPDX-License-Identifier: Apache-2.0 -->
# Test plan — legacy bootloader migration

## Offline evidence (already run)

- XC16 2.10 builds the V3 and V4 updaters warning-clean with
  `-Wall -Wextra -Werror`.
- Fresh loader hashes:
  - V3 `0e7550c46c24f300a4344316980a7fe76beda9be243237ee153b6e7571091e56`
  - V4 `14a7925fda1b67642a84c0b2b384a7297a293aaf9e019dbb8c19d41f976f4ce3`
- 46 host tests pass: framing/checksums, strict HEX, manifest binding, plan
  ordering/entry relocation, P24QP escaping/readback, DFU listing/readback,
  CLI dry-run/log, a word-addressed flash model of both end states, and the
  real updater manifests against the current loader hashes.
- `pip wheel` builds the host package; the CLI dry-run opens no port.
- No hardware run and no hardware PASS claim.

## V3 hardware plan (when a board exists)

Bench: PIC24FJ64GA002 V3, 3.3 V UART adapter at 115200 8N1, ICSP recovery
programmer, known-good full image. **No PGC/PGD jumper fitted**; use `$`.

1. Read/backup the current full image and configuration with ICSP; record
   hashes. Confirm the recovery programmer works before touching the loader.
2. Boot the old application to `HiZ>`, run
   `bp-bootloader-migrate v3 --port COMx --enter --yes --updater ...
   --manifest ... --log v3.json`. The log must show the ds30 hello, each
   page/row `K`, the updater banner with the manifest CRC, GO, and PASS.
3. The host then sends P24QP `RD_VER`/`RD_FLASH`. Pass requires
   `00 02 00 05`, the full `0xA800..0xABFF` page match, version `0x0500`,
   CONFIG2/CONFIG1 `0x799F/0x3F7F`, and a blank `0xA7FC`.
4. Power-cycle; confirm the new v5 loader stays resident (blank application
   entry). Install a test application with the P24QP host and confirm it runs.
5. Interruption tests:
   - Stop the host during the updater upload. Reset: the old ds30 loader must
     still answer and the host must be able to retry.
   - Interrupt power during the `0xA800` replacement. Expect ICSP recovery;
     record the failure and do not claim a pass.
   - Interrupt power between the loader-page write and the reset-GOTO
     commit. Expect ICSP recovery; document the window.
6. Restore the original image with ICSP and confirm the board is unchanged.

V3 remains **hardware-unverified** until this plan runs.

## V4 hardware plan (explicit owner authorization required)

Bench: BPv4 PIC24FJ256GB106, XM64 ICSP programmer wired to the header, USB
cable, Windows or Linux host with `dfu-util` 0.11, a current-limited supply,
and the known-good images (no full 256 KB target dump). The current board may
be the new v5 DFU loader (`04d8:faff`/`BP4DFU50`); that is a **valid current
state** and does not require `COM6`. The ICSP install of the old loader needs
only the XM64 and a powered target with the expected ID/config.

| Image | SHA-256 |
| --- | --- |
| new v5 DFU loader | `14a7925fda1b67642a84c0b2b384a7297a293aaf9e019dbb8c19d41f976f4ce3` |
| combined v9.0 application | `f15412b85a9c059e1c2d231c2316cb6fb8b5e4dfa59c0d8b2a1370f530e606d0` |
| old ds30 5.0 CDC loader (built from `5714d081`) | `dbfe7d0d808b2c6d357eacb69e44f5e6d24ea9a7a94bb5620c2e88c55c5f725c` |
| merged restore (new v5 loader + v9.0 app) | `7f11417919a3d1d331fd20d370d9cd21f01461726a50bd3424186e92f1ec3056` |

The merged restore image preserves reset GOTO `0x0400`, the new loader window
`0x0400..0x1FFF`, the v9.0 application at `0x2000+` and CONFIG1/CONFIG2
`0x3E7F/0x239E`. **Never run ICSP with a PGC/PGD jumper fitted.**

### Preflight / authorization checklist

- [ ] Owner authorizes restoring the old ds30 loader by ICSP, running the migration,
      installing a test application and restoring the known-good images.
- [ ] Photo of the ICSP header shows pin-1 orientation and the exact wiring.
- [ ] Explicit written confirmation that no PGC/PGD jumper is fitted (and the
      header/photo is understood).
- [ ] Current target identity, configuration and image hashes are recorded;
      no full 256 KB dump is performed.
- [ ] The current board state is accepted as either new v5 DFU or the old
      loader/application; a new v5 DFU board does not require `COM6`.
- [ ] XM64 is enumerated and its `ping` succeeds.
- [ ] The known-good images above and the recovery programmer are on the bench.
- [ ] The host has `dfu-util` 0.11 and the old CDC driver situation is known.

Stop immediately if any box is unchecked.

### Sequence

1. `picprog.py --port COM9 ping`, then `id`, then `read-config`. Record the
   device ID, revision and `CONFIG1/CONFIG2/CONFIG3` values; confirm
   `CONFIG1=0x3E7F`, `CONFIG2=0x239E` and the CONFIG3 write-protect-disable
   bit. Do **not** perform a full 256 KB dump. If the config or ID is
   unexpected, stop and report; the updater will refuse to replace the loader.
2. ICSP-install the old ds30 5.0 CDC loader (`dbfe...`) with
   `picprog.py write ... --verify`; verify the image and config.
   **Disconnect all ICSP wiring and remove any jumper before powering the
   application.**
3. Remove all ICSP wiring and boot. The old ds30 loader should enumerate as
   a **serial** `04d8:faff` port. No old-application `04d8:fb00`/`COM6` port
   is required. Do not fit a PGC/PGD jumper. If instead the old application
   is running (`04d8:fb00`), use `--enter` or `$`.
4. Run the gated migration against the old loader serial port:
   `bp-bootloader-migrate v4 --port COMx --yes --updater ...
   --manifest ... --log v4.json`.
   (Do **not** use `--enter` for the ICSP/old-loader path.) The tool first
   classifies the USB state: a new-v5 DFU device is accepted as a valid state
   but reports that the old loader must be installed by ICSP; a serial
   `04d8:faff` is the migration-ready old loader. The read-only source gate
   then requires the ds30 HELLO device `241`, version `5.0`, status `K`, and a
   plan inside `0x2000..0x7BFF`; it refuses before any write otherwise. The
   log must show each page/row `K`, the restart ACK, DFU enumeration
   (`ver=0500`, serial `BP4DFU50`) and, with readback, a 348,160-byte raw
   upload whose `0x0400..0x1FFF` window is canonical erased words
   `FF FF FF 00` and whose `0x2000` entry is the same canonical blank word.
5. Independent check (recommended): ICSP-read `0x0400..0x1FFF` and compare it
   with the new v5 loader image/hash. This is the strongest proof; DFU readback
   deliberately masks the loader window.
6. Install a test application with
   `Bootloaders/host/dfu_image.py app.hex --output app.dfu`, `dfu-suffix -c`,
   and `dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -D app.dfu`. Confirm it runs.
7. Restore the known-good merged image (`7f114...`) with ICSP; verify reset
   GOTO `0x0400`, the new v5 loader window, the v9.0 application entry at
   `0x2000` and CONFIG1/CONFIG2 `0x3E7F/0x239E`. Confirm the application runs.
8. Interruption tests (only after a successful restore path is proven):
   - Stop the host during the updater upload. Reset: the old CDC loader must
     still appear (the entry page was blanked first), and the host must retry.
   - Interrupt power during the `0x0400..0x1FFF` replacement. Expect ICSP
     recovery with `dbfe...` or `7f114...`; record the exact failure.
   - Interrupt power after the loader is written but before the `0x2000`
     entry is blanked. On reset the new v5 loader should hand off to the updater,
     which must finish and stay in DFU; verify.

### Pass criteria

- DFU enumerates as `04d8:faff`, `bcdDevice 0x0500`, serial `BP4DFU50`.
- Raw readback is complete, the loader window is canonical `FF FF FF 00` and
  the application entry is the same canonical blank word.
- ICSP readback (if performed) matches the new v5 loader image/hash.
- A test application installs and runs; the known-good merged image restores
  the new v5 loader + v9.0 application.
- No claim is made for a step that was skipped; the JSON log records every
  command and the verification that actually ran.

### Do not do

- Do not run ICSP with a PGC/PGD jumper fitted.
- Do not hold the NORMAL button or a strap through the restart step.
- Do not flash an arbitrary binary/HEX directly to DFU; use
  `dfu_image.py`.
- Do not call the migration a pass if only the upload completed and DFU
  verification was skipped.
