<!-- SPDX-License-Identifier: Apache-2.0 -->
# Hardware status — 2026-12-11

## V4 migration run — 2026-12-11 (migration PASS; final boot pending physical ICSP removal)

### Preflight

- XM64 `COM9` present; `ping` Pong; `id` `0x001019`/rev `0x00000004`;
  `read-config` CW1/CW2 `0x3E7F/0x239E`.
- BPv4 application `COM6` / `04d8:fb00` present before the ICSP cycle.
- Owner confirmed no PGC/PGD jumper.

### Old ds30 loader ICSP install

- Image `dbfe7d0d808b2c6d357eacb69e44f5e6d24ea9a7a94bb5620c2e88c55c5f725c`.
- `picprog erase --include-config`: OK.
- `picprog write ... --no-erase --verify`: **Verify OK** (31 chunks).
- Post-install `id`/`read-config`: `0x001019`/rev4, CW1/CW2
  `0x3E7F/0x239E`.
- Old ds30 loader enumerated as **COM11 / 04d8:FAFF** (Not shared).

### Gated migration

- `bp-bootloader-migrate v4 --port COM11 --yes ...` (no `--enter`).
- Source gate accepted: device `241`, version `5.00`, status `K`, old-loader
  partition; 18 pages / 144 rows uploaded.
- Restart ACK: true.
- New DFU enumerated: **`04d8:faff`, `ver=0500`, serial `BP4DFU50`**.
- The original CLI log `v4-migration-20261211.json` records `fail` only
  because the host verifier wrongly required a flat byte array of `0xFF`.
  The actual DFU upload is canonical PIC24 rows (`FF FF FF 00`). The verifier
  was fixed and the captured/fresh readbacks pass:
  - fresh readback `v4-migration-20261211-readback-fixed.bin`
    SHA-256 `b722f456f3575ef3be3028bd42365a6e8e3e4ab1334173913924fc1468bdd724`
  - reset word `0x0400`; loader window `FF FF FF 00`; application entry
    `FF FF FF 00`; `verify_app_region == (True, True)`.
- **Migration result: PASS** after corrected readback verification.

### Test application

- Application-only v9.0 image `bpv4-v9.0-app-only.hex`
  SHA-256 `eaba00dce9e9ea1f5438753a168a50898ff19fc8e40aace3c3492dedb3a49c8b`.
- DFU image `bpv4-v9.0-app-only.dfu`
  SHA-256 `cabaa16fbc401cfc291648b8be8e29b706b935c729e7f71724b144533b748c7c`.
- `dfu-util -D ... -R`: manifest/idle then USB reset.
- Application verified: **Bus Pirate v4, ElderlyPirate v9.0 / 14256fd5,
  DEVID 0x1019 REVID 0x0004, HiZ prompt** on `COM6`.

### Known-good restore

- Restore image `7f11417919a3d1d331fd20d370d9cd21f01461726a50bd3424186e92f1ec3056`.
- `picprog erase --include-config`: OK.
- The write command's shell invocation timed out after the erase, but a
  read-only full-image `picprog verify` returned **Verify OK**, and post-restore
  `id`/`read-config` remain `0x001019`/rev4, `0x3E7F/0x239E`.
- `linecheck`: PGD floating/hi-Z, MCLR held HIGH externally.
- After the ICSP cycle no `COM6`/DFU is enumerated; the target is held/reset
  by the ICSP setup. **Physical ICSP removal and a power-cycle are required**
  to confirm the restored application boots. No further writes were run.

## Precondition correction — new DFU is a valid current state

The current BPv4 image is the **new v5 DFU bootloader**, not the old
application. The tool has been corrected accordingly:

- `new_dfu` (`04d8:faff` / `BP4DFU50`) is a **valid current board state**; it
  returns exit 4 with “install the old ds30 loader by ICSP” and **does not
  require `COM6`**.
- The ICSP install of the old ds30 loader requires only the XM64 and a powered
  target with the expected ID/config.
- After ICSP wiring is removed, the migration stage requires the old loader
  **serial** `04d8:faff` port, not the previous application `04d8:fb00`.
- `--enter` is only for a board still running the old application.

No destructive action was taken for this correction. The host currently has
only phantom `VID_04D8` records; no real BPv4 USB device is present, so no
hardware retry was attempted. State-machine tests: 64 pass.

## V4 preflight — XM64 passes, COM6 is a stale phantom

After the owner fixed the XM64, the read-only ICSP preflight passes again:

- `picprog --port COM9 ping`: `Pong — programmer alive.`
- `id`: `0x001019`, revision `0x00000004`, PIC24FJ256GB106.
- `read-config`: `CW1 = 0x3E7F`, `CW2 = 0x239E`.
- XM64 `COM9` `/ 1209:0002` is present.
- Owner confirms reset and no PGC/PGD jumper.

The BPv4 `COM6` is only a stale persisted name on this host:

- pyserial lists `COM6|VID=1240|PID=64256`, but opening it fails with
  `FileNotFoundError` and `mode COM6` reports `Illegal device name`.
- PnP status for `USB\VID_04D8&PID_FB00\00000001` is **Unknown** (not
  present); all 04D8 records are stale.
- `usbipd list` shows no bus `2-3`/`04d8:fb00`; only persisted GUIDs.
- `dfu-util -l` shows no DFU device.

**No ICSP erase, write or verify was run. The old ds30 loader was not
installed.** Stopped because the required BPv4 app `COM6 / 04d8:fb00` is not
actually present/openable on this host. Connect/reattach the BPv4 USB to
Windows (not WSL) so `COM6` opens and returns the application identity, then
repeat the read-only preflight.

## Earlier V4 preflight — XM64 passes, BPv4 app USB absent

After the owner's XM64 fix, the read-only ICSP checks pass:

- `picprog --port COM9 ping`: `Pong — programmer alive.`
- `linecheck`: PGD pull-up=1/pull-down=0, `PGD floating/hi-Z`;
  MCLR pull-up=1/pull-down=1, `MCLR held HIGH externally`.
- `id`: **`0x001019`**, revision **`0x00000004`**, PIC24FJ256GB106.
- `read-config`: **CW1 = 0x3E7F**, **CW2 = 0x239E**.
- XM64 `COM9` `/ 1209:0002` is present.
- Owner confirms reset and no PGC/PGD jumper.

The BPv4 application USB is **not present** on this host:

- serial ports are only `COM1` and `COM9`; no `COM6`.
- no PnP device with `VID_04D8`.
- `usbipd list` has no bus `2-3`/`04d8:fb00`; only the persisted DFU GUID.
- no DFU device in `dfu-util -l`.

**No ICSP erase, write or verify was run. The old ds30 loader was not
installed.** Stopped because the required BPv4 app `COM6 / 04d8:fb00` check
failed; connect the BPv4 USB to this host and repeat the read-only checks.

## Earlier V4 preflight failure — target ICSP read all ones

Both USB devices are visible on Windows:

- XM64 `COM9` `/ 1209:0002`; BPv4 application `COM6` `/ 04d8:fb00`
  (usbipd bus 2-3, Shared, not attached to WSL).
- `dfu-util -l`: no DFU device (application is running, as expected).
- Owner confirms reset and no PGC/PGD jumper.

Read-only preflight result:

- `picprog --port COM9 ping`: `Pong — programmer alive.`
- `picprog --port COM9 id`: **device ID `0xFFFFFF`, revision `0x00FFFFFF`,
  unknown ID** (not `0x001019`/rev 4).
- `picprog --port COM9 read-config`: **CW1 = 0xFFFF, CW2 = 0xFFFF** (not
  `0x3E7F/0x239E`).

This is a **target ICSP read/link failure**, not a valid PIC24FJ256GB106
identity. The earlier preflight in this same session returned the correct
`0x001019` / `0x00000004` / `0x3E7F` / `0x239E`; the link has changed or
failed. Possible causes include ICSP header contact, MCLR/PGC/PGD wiring,
target power, or the target not being in a programmable state.

**No ICSP erase, write or verify was run. The old ds30 loader was not
installed.** Stopped per the no-blind-retry rule. Re-check the ICSP wiring and
target power, then repeat only the read-only `ping`/`id`/`read-config`
preflight; do not proceed until `id` returns `0x001019` and config returns
`0x3E7F/0x239E`.

## Earlier read-only preflight (XM64 passes; BPv4 USB still absent)

Requested preflight: XM64 `ping`/`id`/`read-config`, confirm no PGC/PGD
jumper, install the old ds30 5.0 CDC loader, run the migration, verify DFU,
install a test application, restore the known-good images.

Observed host state (latest run):

- XM64 `COM9` present as `USB\VID_1209&PID_0002`.
- `picprog --port COM9 ping`: `Pong — programmer alive.`
- `picprog --port COM9 id`: device ID `0x001019`, revision `0x00000004`,
  PIC24FJ256GB106 detected.
- `picprog --port COM9 read-config`: `CW1 = 0x3E7F`, `CW2 = 0x239E`.
- The BPv4 application CDC port `COM6` (`04d8:fb00`) is **not present**.
- The BPv4 DFU device `04d8:faff` is **not present**: `dfu-util -l` lists no
  device, no PnP device with `VID_04D8` is present, and `usbipd list` shows no
  bus `2-3` or `04d8:faff`. Only a persisted DFU GUID remains in usbipd.
- WSL is stopped; there is no attached usbipd client visible to this host.

**No ICSP erase, write or verify was run. The old ds30 loader was not
installed.** The owner's update states the unit has no PGC/PGD jumper; that
confirmation is recorded. Preflight stopped because the BPv4 USB is still not
visible on this host, per the owner's stop rule.

The missing item is the BPv4 USB connection **to this Windows host**: connect
or attach the BPv4 (application `04d8:fb00` or DFU `04d8:faff`) so Windows
`dfu-util`/pyserial can see it, then re-run the preflight. The XM64 `read-config`
command exposes CW1/CW2 only; CONFIG3 is not read by it and remains covered by
the updater's pre-write WPDIS check.

## Ready-to-run images

| Role | File | SHA-256 |
| --- | --- | --- |
| new v5 DFU loader | `Bootloaders/v4/build/bpv4-bootloader.hex` | `14a7925fda1b67642a84c0b2b384a7297a293aaf9e019dbb8c19d41f976f4ce3` |
| combined v9.0 application | `build_pipeline/images/bpv4-v9.0-14256fd5.hex` | `f15412b85a9c059e1c2d231c2316cb6fb8b5e4dfa59c0d8b2a1370f530e606d0` |
| old ds30 5.0 CDC loader (`5714d081`) | `build_pipeline/images/bpv4-bootloader-5.0.hex` | `dbfe7d0d808b2c6d357eacb69e44f5e6d24ea9a7a94bb5620c2e88c55c5f725c` |
| merged restore (new v5 loader + v9.0 app) | `build_pipeline/images/bpv4-dfu-v5-v9.0-restore.hex` | `7f11417919a3d1d331fd20d370d9cd21f01461726a50bd3424186e92f1ec3056` |

The merged restore image was checked: reset GOTO `0x0400`, loader window
`0x0400..0x1FFF` byte-identical to `14a792...`, v9.0 application entry at
`0x2000` nonblank, CONFIG1/CONFIG2 `0x3E7F/0x239E`.

## To proceed

1. Attach the XM64 USB and the BPv4 to this host; confirm the XM64 COM port
   (previously COM9) and the BPv4 application port (`04d8:fb00`) enumerate.
2. Confirm pin-1 orientation and that **no PGC/PGD jumper is fitted**.
3. Run the preflight `ping`/`id`/`read-config`; then follow
   [`TEST-PLAN.md`](TEST-PLAN.md).
