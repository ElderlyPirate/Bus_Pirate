# V3 updater — ds30 → new v5 P24QP

XC16 2.10 application loaded through the old ds30 source loader. It is **not**
a P24QP host and it does not use the old ds30 loader's flash routines.

## Build

```sh
make -C Bootloaders v3 XC16="/path/to/xc16-/"
make -C Bootloaders/firmware-upgrade/updaters/v3 XC16="/path/to/xc16-/"
```

The build extracts the freshly built `Bootloaders/v3/build/bpv3-bootloader.hex`
into `build/image_data.c` and `build/image_meta.h`, computes the image CRC32,
and writes `build/manifest.json`. The embedded image retains the loader's
GPL-3.0-or-later provenance; the updater as a whole is therefore distributed
under GPL-3.0-or-later.

## Layout

| Item | Address |
| --- | --- |
| Updater code/data | `0x8000..0x9FFF` |
| Embedded low-word array | `0x9000..0x93FF` |
| Embedded upper-byte array | `0x9800..0x9BFF` |
| Loader page written | `0xA800..0xABFF` |
| Relocated entry blanked | `0xA400..0xA7FF` (`0xA7FC`) |
| Reset page committed | `0x0000..0x007F` |
| New reset GOTO | `0x04A800` at `0x0000` |

The old ds30 loader upload writes the code pages first and the `0xA400` page
last. The reset/IVT page is not uploaded; the old ds30 loader already owns it
and the updater does not need the IVT.

## Runtime sequence

1. Disable interrupts, wait for the PLL, set up UART1 (`RP5` RX, `RP4` TX,
   115200) and the MODE LED.
2. Read the two embedded arrays with table reads and compute the CRC32. A
   mismatch prints `BP3-MIGRATE FAIL 00000001` and jumps to the old ds30
   loader's `0xABF8` bljump entry; no flash is written.
3. Print `BP3-MIGRATE 1 image=<CRC32>` and wait up to 60 s for the host's
   `A5 5A 42 50 01 EC` GO frame.
4. Erase the `0xA800` page once, write all eight rows from the embedded image
   (including version and configuration), verify every row, and retry the
   whole page once if needed.
5. Erase the `0xA400` page and verify `0xA7FC/0xA7FE` are blank.
6. Erase page `0x0000`, write the `GOTO 0xA800` row, verify it, print PASS and
   reset.

The final page write is the irreversible step; a power loss there needs ICSP
recovery. The updater never erases its own running code at `0x8000..0x9FFF`.

## Configuration

The embedded page includes CONFIG2/CONFIG1 = `0x799F/0x3F7F`. The old ds30
5.0 build at `5714d081` fuses the same words; see
[`../../V3-CONFIG.md`](../../V3-CONFIG.md) for the bit-level evidence and the
non-stock-board caveat.

## Hardware status

**Build-only, hardware-unverified.** No V3 board is available. The host-side
protocol/plan/readback logic is tested offline; the updater's electrical and
power-loss behavior has not been measured.
