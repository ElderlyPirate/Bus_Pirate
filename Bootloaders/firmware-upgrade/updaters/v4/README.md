# V4 updater — ds30 → new v5 USB DFU

XC16 2.10 application loaded through the old ds30 USB CDC loader. It does not
use CDC, USB or the old ds30 loader's flash routines; it is a headless
application that blinks the two safe LEDs and resets into DFU.

## Build

```sh
make -C Bootloaders v4 XC16="/path/to/xc16-/"
make -C Bootloaders/firmware-upgrade/updaters/v4 XC16="/path/to/xc16-/"
```

The build extracts `Bootloaders/v4/build/bpv4-bootloader.hex` at
`0x0400..0x1FFF`, fills the seven pages with `0xFFFF` outside the actual
loader code, computes the image CRC32 and writes `build/manifest.json`.

## Layout

| Item | Address |
| --- | --- |
| Entry trampoline (`goto __reset`) | `0x2000..0x2003` |
| Updater code/data | `0x2400..0x5FFF` |
| Embedded low-word array | `0x4000..0x5BFF` |
| Embedded upper-byte array | `0x6000..0x7BFF` |
| Loader window written | `0x0400..0x1FFF` (7 pages) |
| Configuration page | `0x2A800..0x2ABFF` — never written |
| Reset GOTO | `0x0000 -> 0x0400` — preserved |

The host blanks the `0x2000` page, uploads the code pages, and writes the
`0x2000` entry trampoline last. A reset during the upload leaves the old
loader resident rather than a half-written updater.

## Runtime sequence

1. Mask interrupts, set the clock/table page, keep RB9 (target supply enable)
   low, and set up RB8/RB10 as the only LEDs.
2. Verify the embedded image CRC. On failure, set the persistent RAM
   signature/flag and reset; the reset vector enters the intact old ds30
   loader, which sees the request and stays resident. Nothing is written.
3. Read CONFIG1/CONFIG2/CONFIG3. Require `0x3E7F`/`0x239E` and the CONFIG3
   write-protect-disable bit. A mismatch sets the persistent RAM request and
   resets to the old ds30 loader before any erase.
4. Check the reset GOTO is `0x0400`; write it only if it is not.
5. Erase and write all seven pages of `0x0400..0x1FFF`, verifying every row;
   retry a page once. Verify the version word at `0x1FF6 = 0x0500`.
6. Erase the `0x2000` page and verify it is blank, then reset. The new DFU
   loader sees a blank entry and stays resident.

The seven-page replacement is the irreversible window; a power loss there
needs ICSP. The configuration page is never touched.

## Licensing

The new updater code is Apache-2.0. The embedded DFU loader retains its
inherited terms:

- board initialization: CC0-1.0;
- USB stack: CC-BY-3.0 (Honken/JTR), see `../../../v4/COPYING-USB.txt`;
- DFU/flash/RTSP and the board-entry changes: Apache-2.0 contributions.

Distribute the combined updater with those notices. The XC16 runtime objects
linked into the image carry their own vendor terms as well.

## Hardware status

**Hardware-gated.** The owner board currently has our new v5 DFU loader. An
end-to-end migration test needs the old ds30 CDC loader (5.0) restored by ICSP
first, then this updater, then DFU verification, then restore. Do not run ICSP
with a PGC/PGD jumper fitted; the owner must authorize the wiring and
sequence.
