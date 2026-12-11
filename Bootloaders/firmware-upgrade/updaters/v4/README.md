# V4 Updater

Build with XC16 2.10 after building the production V4 loader:

```sh
make -C Bootloaders v4 "XC16=/path/to/xc16-"
make -C Bootloaders/firmware-upgrade/updaters/v4 "XC16=/path/to/xc16-"
```

| Region | Purpose |
| --- | --- |
| `0x2000` | Entry trampoline, uploaded last and erased after replacement |
| `0x2400` onward | Temporary updater, outside the loader replacement window |
| `0x4000` / `0x6000` | Embedded low-word / upper-byte arrays |
| `0x0400..0x1FFF` | Seven-page destination loader window |
| `0x2A800..0x2ABFF` | Configuration page; never erased or programmed |

Configuration/CRC macros are generated from the production loader HEX. The
updater masks interrupts, checks the image CRC and current configuration before
erasing, verifies each destination row, blanks the application entry and resets.
The code is headless; RB8/RB10 are LEDs, RB9 is the target supply enable and must
stay low. Power loss during replacement/reset repair can require ICSP recovery.

New updater code is Apache-2.0. Preserve the embedded loader's Honken/JTR CC BY
3.0 attribution and CC0/Apache notices in `../../../v4/COPYING-USB.txt` and
`../../../NOTICE`, plus applicable XC16 runtime terms. See the package test plan
for hardware authorization, readback and application-return requirements.
