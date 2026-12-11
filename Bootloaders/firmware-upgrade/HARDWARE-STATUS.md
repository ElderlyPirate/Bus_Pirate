<!-- SPDX-License-Identifier: Apache-2.0 -->
# Hardware status — 2026-12-11

## V4 preflight attempt (blocked)

Requested preflight: XM64 `ping`/`id`/`read-config`, confirm no PGC/PGD
jumper, install the old ds30 5.0 CDC loader, run the migration, verify DFU,
install a test application, restore the known-good images.

Observed host state:

- `bp-bootloader-migrate detect`: serial ports listed only
  `COM1: Communications Port (COM1)`.
- The expected XM64 port (`COM9`, previously `USB\VID_1209&PID_0002`) is not
  present.
- The BPv4 application CDC port (`COM6`, `04d8:fb00`) is not present.
- `dfu-util -l` lists no DFU device.
- The board is therefore not powered/connected to this host, or its USB
  cables are not attached to this host.

**No ICSP command was run. No `ping`, `id`, `read-config`, erase, write or
verify was issued. No jumper state was assumed.** The explicit pin-1 and
no-PGC/PGD-jumper confirmation has not been received for this session.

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
