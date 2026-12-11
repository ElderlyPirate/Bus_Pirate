<!-- SPDX-License-Identifier: Apache-2.0 -->
# V3 CONFIG2 / CONFIG1: old ds30 versus new v5 P24QP

No loader change is proposed here. This is the requested evidence for the
owner's decision.

## Single source of truth

The authoritative definition is the freshly built loader HEX
(`Bootloaders/v3/build/bpv3-bootloader.hex` for V3, and
`Bootloaders/v4/build/bpv4-bootloader.hex` for V4). The build step
`updaters/tools/make_image.py` extracts the configuration words from that HEX
and generates `build/image_meta.h` (`LOADER_CONFIG1/2`, plus CONFIG3 for V4)
and `build/manifest.json`. The updater embeds the loader page/arrays from the
same HEX; the V4 updater uses the generated `LOADER_CONFIG*` macros; the host
verifies the readback against the generated manifest. Do not add a second
hand-maintained CONFIG value in the host or updater source. This document is a
descriptive explanation, not a runtime definition.

## Measured words

Both the old ds30 V3 loader built from PR #214 history at `5714d081` and the
new v5 P24QP loader at the current head fuse the **same** words:

| Word | Address | Old ds30 5.0 | New v5 P24QP |
| --- | --- | --- | --- |
| CONFIG2 | `0xABFC` | `0x799F` | `0x799F` |
| CONFIG1 | `0xABFE` | `0x3F7F` | `0x3F7F` |

The old build used `Bootloaders/v3/config.c` with exactly the same pragmas as
the new build (`FNOSC=FRCPLL`, `OSCIOFNC=ON`, `POSCMOD=NONE`,
`I2C1SEL=PRI`, `IESO=OFF`, `FCKSM=CSDCMD`, `JTAGEN=OFF`, `GCP=OFF`,
`GWRP=OFF`, `FWDTEN=OFF`, `ICS=PGx1`). The old `settings.inc` comments list
the same intended fields. The explicit `IESO`/`FCKSM` lines in the current
`config.c` do not change the fused result.

## Bit-level breakdown

Masks are from the XC16 `p24FJ64GA002.h` config definitions.

### CONFIG2 = `0x799F` (`0111 1001 1001 1111`)

| Bits | Field | Value | Meaning |
| --- | --- | --- | --- |
| 15 | IESO | 0 | Two-Speed Start-up disabled |
| 14:11 | reserved | 1 | unimplemented, read as 1 |
| 10:8 | FNOSC | 001 | FRC with PLL (FRCPLL, 8 MHz FRC → 16 MHz FCY) |
| 7:6 | FCKSM | 10 | clock switching and fail-safe clock monitor disabled |
| 5 | OSCIOFNC | 0 | OSC2/CLKO/RC15 is port I/O |
| 4:3 | reserved | 1 | unimplemented |
| 2 | I2C1SEL | 1 | primary SCL1/SDA1 pins |
| 1:0 | POSCMOD | 11 | primary oscillator disabled |

### CONFIG1 = `0x3F7F` (`0011 1111 0111 1111`)

| Bits | Field | Value | Meaning |
| --- | --- | --- | --- |
| 15 | BKBUG/reserved | 0 | operational reset (no debug entry) |
| 14 | JTAGEN | 0 | JTAG disabled |
| 13 | GCP | 1 | code protection off |
| 12 | GWRP | 1 | program-memory writes allowed |
| 11:10 | reserved | 1 | unimplemented |
| 9:8 | ICS | 11 | emulator on PGx1 |
| 7 | FWDTEN | 0 | watchdog disabled |
| 6 | WINDIS | 1 | standard (non-windowed) watchdog; irrelevant with FWDTEN=0 |
| 5 | reserved | 1 | unimplemented |
| 4 | FWPSA | 1 | 1:128 prescaler; irrelevant with FWDTEN=0 |
| 3:0 | WDTPS | 1111 | 1:32768 postscaler; irrelevant with FWDTEN=0 |

## What the migration changes

- **On a stock V3: nothing.** The old ds30 and new v5 words are identical.
  The updater rewrites the `0xA800..0xABFF` page, but the configuration words
  are the same values.
- **On a non-stock V3:** the updater embeds and writes the new v5 loader page
  verbatim, so any different CONFIG2/CONFIG1 would be normalized to
  `0x799F/0x3F7F` (FRC/PLL, no WDT, no code/write protection, ICS PGx1).
  That is a real change and an owner decision.
- The migration does **not** change the loader design or add a config-preserve
  path. If a different V3 config is required, that is a loader/updater change
  outside this package.

## Reproduce

```sh
git worktree add --detach /tmp/bp-5714 5714d081
make -C /tmp/bp-5714/Bootloaders/v3 XC16="/path/to/xc16-/"
python - <<'PY'
# read the words at 0xABFC/0xABFE from the generated HEX
PY
```

The old V3 ds30 loader hash built at `5714d081` in this investigation:
`637c6656b512f2276a87f6c988e4678322a42b7cce9f4073e9ebc0c1294a8b30`.
