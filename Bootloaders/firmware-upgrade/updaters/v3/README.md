# V3 Updater

Build with XC16 2.10 after building the production V3 loader:

```sh
make -C Bootloaders v3 "XC16=/path/to/xc16-"
make -C Bootloaders/firmware-upgrade/updaters/v3 "XC16=/path/to/xc16-"
```

The generator takes loader code, version and configuration from the production
HEX and emits arrays, metadata and `build/manifest.json`. Do not edit them.

| Region | Purpose |
| --- | --- |
| `0x8000` onward | Temporary updater; must not overlap destination/entry pages |
| `0x9000` / `0x9800` | Embedded low-word / upper-byte arrays |
| `0xA800..0xABFF` | Loader/version/configuration replacement page |
| `0xA400..0xA7FF` | Relocated entry page, erased after loader verification |
| Page zero | Reset GOTO repair, committed last |

The host uploads code first and the relocated entry last. The updater masks
interrupts, checks its image CRC and waits for the matching host GO frame before
erasing. It verifies every programmed row and resets into P24QP with a blank
application entry. Loss of power during replacement/reset repair needs ICSP.

This combined updater is GPL-3.0-or-later; retain the production loader's
`../../../v3/COPYING.txt` and `../../../NOTICE`. See the package test plan for
hardware authorization and verification requirements; offline results are not
a V3 hardware qualification.
