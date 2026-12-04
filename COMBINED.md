# Combined V3/V4 firmware composition

This file is the composition record for the rebuilt `flash/combined-final`
branch. It records the exact base, family and integration inputs, the merge
order, the license policy, the build/test state and the deliberately deferred
documentation step.

## Status

- Branch: `flash/combined-final`, rebuilt in place (no new branch, no new PR).
- Base core: `fix/cdc-volatile` at
  `5c1c42642be7b06d651f4cb26c485033dac284f7`.
- Combined head: the commit that contains this file. Use
  `git rev-parse flash/combined-final` for the immutable hash.
- Documentation PR #215 (`docs/combined-sweep`) is **not merged**. This
  composition stops before the documentation unit.
- The V3 and V4 firmware images and both bootloader images were built locally
  at this composition. **No combined image has been pushed or published**, and
  no production/hardware qualification is claimed.
- No GitHub comments or PR-body updates were made by this composition.

## Merge order

### Family branches

| Order | PR | Branch | Source head | Combined merge commit |
| ---: | ---: | --- | --- | --- |
| 1 | #202 | `i2c/software-clock-stretching` | `cff9d2ea3b72b89c45b1874f075a975788863df7` | `db87e7af` |
| 2 | #204 | `fix/spi-deadlock` | `b694270eea313630fd68f726024258e61b579ebd` | `6fca136c` |
| 3 | #212 | `fix/basic-130` | `d808e37d66ef4af27e919c8e6dad3fea83206925` | `278607e3` |
| 4 | #218 | `feat/51-aux-edge-wait` | `2bf0ded37054bbe91a6fdbbc6fe61a2add45e1b6` | `16d46e38` |
| 5 | #226 | `fix/1wire-an126-timings` | `e27cb54bef9e13f1a30a254668727a8029900999` | `d3a22635` |
| 6 | #227 | `fix/oocd-trst-odc` | `9d869fec7da374caa69850940a7da2590dbbba78` | `495f348e` |
| 7 | #229 | `fix/uart-rx-buffering` | `a3d7cacef8ee83051c1ccb71d89b6f1a2077d962` | `92b53738` |
| 8 | #232 | `feat/32-enhanced-logic-analyzer` | `4b6525629cd043a2ab33800cd342e2e503c71ce3` | `a4f0f6ec` |
| 9 | #234 | `fix/pic-read-bits-shift` | `fea90622c006624e37cd61ee9c14dc1a999376c5` | `bc79e4d4` |
| 10 | #235 | `fix/pc-at-keyboard-write-byte` | `6406dde9d3f8aace56f67905c7fb75415dc67050` | `ffa967d1` |
| 11 | #240 | `feat/avrisp-mkii` | `69210fba73bb91098e772e114e4f77c913d5b513` | `05e2f0d4` |
| 12 | #242 | `fix/dio-readback` | `a9ab3c3fa7584ed433b6cdbf0e41f74824bb6713` | `739d593e` |

### Integration branches

The written integration order is #233 -> #245 -> #214 -> #215 (docs last).
#203 and #244 are detailed units included before docs. This rebuild therefore
merged them in the order below.

| Order | PR | Branch / source | Source head | Combined merge commit |
| ---: | ---: | --- | --- | --- |
| 13 | #233 | `cleanup/firmware-alternates` | `528842d9156eb5fa71eb3d5c07c6e1b415956290` | `aef9e54f` |
| 14 | #245 | `host/python-frontend` | `0934e6942ed624cabf44e1820f2f32527689f5ec` | `0d91adec` |
| 15 | #203 | `origin/build/cli-makefile` (PR/remote head) | `e6ffe7c3cbe6f6c8c4edf6f95836e58c01c28d84` | `9f888631` |
| 16 | #214 | `bootloader/bpv4-4.13` | `5714d0812b0d53accc2cb1c710a86e5f24b6d071` | `d578d9a8` |
| 17 | #244 | `hardware/assets` | `981f465ae52fd6533d0a13aa09bba9ed71b84356` | `30920074` |

The local `build/cli-makefile` branch was stale at `36cc3051`; this composition
used the PR/remote head `e6ffe7c3` as required. The merge history is linear on
the first parent after the core reset, so the order above is the actual
composition order.

## Conflict resolution summary

Every merge was resolved in place and verified by re-reading the source list
and the resulting notices.

- **#204, #212, #218, #226, #227, #229, #234, #235, #240, #242:** conflicts in
  the shared binary/core dispatch and project files were mostly
  contribution-notice unions. Code conflicts were resolved in favour of the
  later family's complete behavior (for example #218's expiry-priority wait
  loop, #242's latch-preserving `IOLAT` writes and #229's UART entry
  retirement) while retaining earlier scopes.
- **#212 vs #202/#204 source grouping:** the later grouped paths won
  (`protocol_binary/`, `protocol_i2c/`, `protocol_spi/`, `capability_*`,
  `tool_basic/`). The project file's `itemPath` entries were checked against
  the working tree (all paths resolve).
- **#218 test/source split:** #212's native capability tests and #218's added
  LCD-setup/wait tests were combined into the single
  `Firmware/tests/test_binary_capabilities.py`.
- **#226/#227 grouping:** wire, JTAG, OpenOCD and XSVF sources were moved to
  `protocol_wire/`, `protocol_jtag/`, `tool_openocd/` and `tool_xsvf/`;
  inherited XAPP058 and Maxim provenance statements were retained.
- **#229:** the old root `Firmware/uart.c` was retired in favour of
  `protocol_uart/uart.c`; the binary UART personality and AUX wait dispatch
  now live in `protocol_binary/binary_io.c`. The #212/#218 notices and their
  outcome are recorded in the new file.
- **#232:** the old root `Firmware/sump.c` was retired in favour of
  `protocol_sump/sump.c`; the #229 UART-overflow recovery is retained in that
  grouped file and credited in its notice.
- **#245:** the legacy C XSVF hosts and `I2CEEPROMWIN.c` were removed as part
  of the Python `bp` frontend replacement. Their obsolete native tests were
  removed with them; the equivalent behavior is covered by the `bp` XSVF and
  I2C/EEPROM tests. `Firmware/tests/test_raw_wire_configuration.py` was updated
  to validate the replacement `bp` raw-wire constants.
- **#203:** the CLI Makefile was adapted to the grouped source tree, the four
  core programming/UART objects were added, and V3 uses function/data sections
  so the combined image fits the PIC24FJ64GA002. V4 keeps the conventional
  layout because section movement pushes fixed-range calls out of range.
- **#214:** the pirate-loader POSIX/MSVC warning blocks were unioned; the
  bootloader image tests were rebuilt from the new V3/V4 loader sources.
- **#244:** the hardware asset reorganisation merged cleanly; no firmware
  source behavior changed.
- **License/NOTICE:** the repeated family conflicts were consolidated into one
  root `LICENSE`/`NOTICE` plus the per-component `NOTICE` files. The full
  Apache-2.0 text exists once in `LICENSES/Apache-2.0.txt`; component notices
  refer to it instead of duplicating it. No personal email address was added.

## Apache-2.0 per-component policy

The combined tree is **not uniformly Apache-2.0**. The policy is:

- Original new contributions from the #209 core and the #202, #203, #204,
  #212, #214, #218, #226, #227, #229, #232, #234, #235, #240 and #242 families
  are Apache-2.0 only where identified by their scoped notices.
- Inherited CC0 Dangerous Prototypes material remains CC0. The V4 USB/CDC
  stack remains CC BY 3.0. The ds30 V3 bootloader remains GPL-3.0-or-later;
  the retired STK500 alternate remains in history under GPL but is not
  distributed. LUFA-derived AVRISP-MKII material remains under its MIT-style
  terms; XAPP058- and Maxim-derived code retains its stated provenance limits.
- The component records are:
  `Firmware/protocol_i2c/NOTICE`, `Firmware/protocol_spi/NOTICE`,
  `Firmware/tool_basic/NOTICE`, `Firmware/protocol_binary/NOTICE`,
  `Firmware/protocol_wire/NOTICE`, `Firmware/protocol_jtag/NOTICE`,
  `Firmware/NOTICE`, `Bootloaders/NOTICE` and `scripts/bp/NOTICE`. The #229,
  #232, #234, #235, #240 and #242 scopes are in the root `NOTICE`.
- `Documentation/avrisp-mkii-license.txt` is the inherited LUFA license copy,
  and `hardware/COPYING.TXT` covers the imported hardware design files.

## Builds at this composition

Toolchain: Microchip XC16 2.10, GNU Make, Python 3.13. Builds were clean
(`make ... clean` first) and used the #203 `Firmware/Makefile` with
`XC16_DIR` pointing at the installed XC16 v2.10 tree.

### V3 (`BP_VERSION=V3`)

- Result: **success**, `Firmware/bpv3.hex` produced.
- Program memory: `0xF789` = 63,369 bytes (99% of the linker region).
- Data memory: `0x11A0` = 4,512 bytes (55%).
- Maximum dynamic memory (stack): `0xE5A` = 3,674 bytes.
- V3 is intentionally built with `-ffunction-sections -fdata-sections` so
  `--gc-sections` can discard unreferenced helpers. This is required for the
  combined feature set; the resulting image is tight on program flash.
- Output size: `bpv3.hex` 266,008 bytes, `bpv3.elf` 317,901 bytes.

### V4 (`BP_VERSION=V4`)

- Result: **success**, `Firmware/bpv4.hex` produced.
- Program memory: `0x1AF1F` = 110,367 bytes (44%).
- Data memory: `0x384C` = 14,412 bytes (87%).
- Maximum dynamic memory (stack): `0x7AC` = 1,964 bytes.
- Output size: `bpv4.hex` 433,103 bytes, `bpv4.elf` 381,375 bytes.

Both builds are reproducible from the source commit containing this file; the
`bpv3`/`bpv4` objects and images are ignored build products and are not
committed. No combined image is pushed.

### Bootloaders

`make -C Bootloaders` succeeded for both loaders using the same XC16 2.10
toolchain. It produced `Bootloaders/v3/build/bpv3-bootloader.hex` and
`Bootloaders/v4/build/bpv4-bootloader.hex`; these are local build products,
not a published release.

## Native tests at this composition

- `Firmware/tests`: **50/50 scripts passed**. This includes the core, binary,
  I2C, SPI, 1-Wire/raw-wire, JTAG/XSVF/OpenOCD, UART/HDUART, SUMP, DIO,
  BASIC, AVRISP-MKII, PIC, keyboard and message-catalog native harnesses.
- `Bootloaders/tests`: **8/8 tests passed** after building both loader images
  (`python -m unittest discover -s Bootloaders/tests -p 'test_*.py'`).
- `scripts/bp/tests`: **491 passed** under the project's pytest configuration
  (temporary venv with `scripts/bp/requirements-dev.txt`).

These are host/native and image-structure tests. They do not perform electrical
validation, USB enumeration, target-device programming or bench qualification.

## Deferred and unresolved

- **Docs #215 (`docs/combined-sweep`) is deliberately not merged.** It is the
  next unit after this composition.
- The V3 image is at 99% of program flash. Further V3-only growth is likely to
  require a deliberate feature/optimisation decision rather than another
  source merge.
- The combined image is not pushed, released or hardware-qualified. The
  remaining provenance limits (XAPP058, Maxim-derived 1-Wire search code,
  vendor XC16 runtime terms, LUFA/XM64 peer) are documented in `NOTICE`.
- No new branch, no new PR, no GitHub comment and no PR-body update was made.
