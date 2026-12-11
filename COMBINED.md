# Combined V3/V4 firmware composition

This file is the composition record for the rebuilt `flash/combined-final`
branch and the final documentation head of PR #215 (`docs/flashing-firmware`).
It records the exact base, family and integration inputs, the merge order, the
license policy, the build/test state and the image-ready documentation step.

## Status

- Branch: `flash/combined-final`; the documentation branch
  `docs/flashing-firmware` follows it with documentation-only commits (no new
  branch, no new PR; both existing branches were updated in place).
- Base core: `fix/cdc-volatile` at
  `5c1c42642be7b06d651f4cb26c485033dac284f7`.
- Combined build head: **`3614f611`**.  The documentation head is a later
  docs-only tip; it changes no firmware source.  The image sizes and SHA-256
  hashes are in [docs/dev/release.md](docs/dev/release.md#current-combined-image).
- Documentation PR #215 (`docs/flashing-firmware`) is the **single
  documentation publication and merges last** in the required order. Its
  rebuilt `docs/` tree is preserved, `Documentation/` is removed, and no old
  combined code commit was replayed.  The **CMSIS-DAP v2 SWD/SWO family** is
  part of the family block and merges before `#233` in the required order; the
  combined build head `3614f611` and its commit chain are recorded separately
  as local composition history, not as a PR merge order.  Later docs-only
  commits do not change the image.  See
  [Merge order](#merge-order).  The round-1 documentation audit fixes are
  applied on top as docs-only changes.
- The V3 and V4 application images were built locally at **`3614f611`**.  Both
  bootloader images remain the **5.0** images and were not rebuilt at this
  head.  **The combined image is ready**; the HEX files are local build
  products, not committed or published binaries.  Sizes, SHA-256 hashes and
  the documentation-head relationship are in
  [docs/dev/release.md](docs/dev/release.md#current-combined-image).
  No production or hardware qualification is claimed for the merged image.
- No GitHub comments or PR-body updates were made by this composition.

## Documentation provenance

The rebuilt `docs/` tree and the documentation edits at `2bd3239b`/`85a80b52`
were produced by a **DeepSeek docs worker without owner authorization**.  They
are under owner audit and are **not owner-approved**.  The round-1 audit fixes
in this tree were applied by a DeepSeek docs fixer under the same caveat; they
are documentation changes only, and no firmware code or target qualification is
derived from them.  The image/code facts in this file and in
[docs/dev/release.md](docs/dev/release.md) are kept separate from the
documentation-approval status.  See
[docs/dev/verification.md](docs/dev/verification.md#documentation-provenance)
for the maintainer record.

## Merge order

This section separates the **required PR merge order** from the **local
composition history** of the combined-branch commits.  They are different
records and must not be conflated.

### Required PR merge order

Core first, then every family (including the CMSIS-DAP SWD/SWO family), then
the integration steps, with the documentation publication **last**:

| Order | Unit | Branch / source | Source head | Notes |
| ---: | --- | --- | --- | --- |
| 0 | core (PR #209) | `fix/cdc-volatile` | `5c1c42642be7b06d651f4cb26c485033dac284f7` | base for every family |
| 1 | #202 | `i2c/software-clock-stretching` | `cff9d2ea3b72b89c45b1874f075a975788863df7` | family block |
| 2 | #204 | `fix/spi-deadlock` | `b694270eea313630fd68f726024258e61b579ebd` | family block |
| 3 | #212 | `fix/basic-130` | `d808e37d66ef4af27e919c8e6dad3fea83206925` | family block |
| 4 | #218 | `feat/51-aux-edge-wait` | `2bf0ded37054bbe91a6fdbbc6fe61a2add45e1b6` | family block |
| 5 | #226 | `fix/1wire-an126-timings` | `e27cb54bef9e13f1a30a254668727a8029900999` | family block |
| 6 | #227 | `fix/oocd-trst-odc` | `9d869fec7da374caa69850940a7da2590dbbba78` | family block |
| 7 | #229 | `fix/uart-rx-buffering` | `a3d7cacef8ee83051c1ccb71d89b6f1a2077d962` | family block |
| 8 | #232 | `feat/32-enhanced-logic-analyzer` | `4b6525629cd043a2ab33800cd342e2e503c71ce3` | family block |
| 9 | #234 | `fix/pic-read-bits-shift` | `fea90622c006624e37cd61ee9c14dc1a999376c5` | family block |
| 10 | #235 | `fix/pc-at-keyboard-write-byte` | `6406dde9d3f8aace56f67905c7fb75415dc67050` | family block |
| 11 | #240 | `feat/avrisp-mkii` | `69210fba73bb91098e772e114e4f77c913d5b513` | family block |
| 12 | #242 | `fix/dio-readback` | `a9ab3c3fa7584ed433b6cdbf0e41f74824bb6713` | family block |
| 13 | CMSIS-DAP v2 SWD/SWO family | `feat/cmsis-dap-swd-family` | `caf9d957` (family head; branch based on `0d5469e7` = base core + UART #229) | family block, **before** the integration steps |
| 14 | #233 | `cleanup/firmware-alternates` | `528842d9156eb5fa71eb3d5c07c6e1b415956290` | integration |
| 15 | #245 | `host/python-frontend` | `a49b5e63beeb20c858015d4bf18b31e37cf4ad98` | integration; final head includes the raw-wire bit-3 and legacy-UART-removal follow-ups |
| 16 | #214 | `bootloader/bpv4-4.13` | `5714d0812b0d53accc2cb1c710a86e5f24b6d071` | integration |
| 17 | #215 (docs) | `docs/flashing-firmware` | `dfaad58ed290c2c8463a1886ec3a3f8572b2387f` (replay base) | **docs last; the single documentation publication** |

**Build and hardware units.** PR #203 (the command-line `Firmware/Makefile`
build root; the local branch was stale at `36cc3051`, so the PR/remote head
`e6ffe7c3` is used) and PR #244 (the `hardware/` asset reorganisation,
`981f465a`) are applied when the composed tree is built and packaged.  They are
not functional PR merge steps, so they are not rows in the required order and
do not change the docs-last rule.

### Local composition history

This is the actual first-parent commit chain of the local `flash/combined-final`
worktree that produced the build head `3614f611`.  It is a **local commit
record, not the PR merge order**: these commits landed in this order in this
worktree, and that ordering does not move the documentation out of last place
in the required order above.

| Local step | Unit | Source head | Local merge commit |
| ---: | --- | --- | --- |
| 1 | #202 | `cff9d2ea` | `db87e7af` |
| 2 | #204 | `b694270e` | `6fca136c` |
| 3 | #212 | `d808e37d` | `278607e3` |
| 4 | #218 | `2bf0ded3` | `16d46e38` |
| 5 | #226 | `e27cb54b` | `d3a22635` |
| 6 | #227 | `9d869fec` | `495f348e` |
| 7 | #229 | `a3d7cace` | `92b53738` |
| 8 | #232 | `4b652562` | `a4f0f6ec` |
| 9 | #234 | `fea90622` | `bc79e4d4` |
| 10 | #235 | `6406dde9` | `ffa967d1` |
| 11 | #240 | `69210fba` | `05e2f0d4` |
| 12 | #242 | `a9ab3c3f` | `739d593e` |
| 13 | #233 | `528842d9` | `aef9e54f` |
| 14 | #245 | `0934e694` | `0d91adec` |
| 15 | #203 | `e6ffe7c3` | `9f888631` |
| 16 | #214 | `5714d081` | `d578d9a8` |
| 17 | #244 | `981f465a` | `30920074` |
| 18 | #215 docs | `dfaad58e` | `2bd3239b` |
| 19 | #245 raw-wire follow-up | `66696965` | `85a80b52` |
| 20 | #245 legacy UART removal | `a49b5e63` | `90eab9a0` |
| 21 | CMSIS-DAP v2 SWD/SWO family | `8f187dad` | `d82945f6` |
| 22 | SWD build-reference follow-up | `caf9d957` | `3614f611` |

#215 contributes the rebuilt `docs/` tree, the root `README.md` and
`scripts/bp/README.md`; the new combined code is retained unchanged.  The #245
final head `a49b5e63` includes the raw-wire bit-3 follow-up (`635aae5b`/
`66696965`) and the legacy UART removal; those are part of #245 and sit before
#214 in the required order.  The local composition history above records where
those commits landed in this worktree; that local order does not change the
required PR order.

The CMSIS-DAP family contributes `Firmware/programmer_cmsis_dap/`, the `0x0A`
dispatch in `protocol_binary/binary_io.c`, the UART2 SWO receive takeover in
`protocol_uart/uart2.c`, the CDC personality hook and the Makefile/project
wiring.  Its family branch is based on the base core plus the UART #229 work
(`0d5469e7`); the merge onto the combined image resolves the family's
pre-grouping file names (`Firmware/binary_io.c`, `Firmware/uart.c`) onto the
grouped `protocol_binary/` and `protocol_uart/` paths.  The merged tree is the
one built at `3614f611`.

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
- **#215 docs replay:** only the documentation commits were replayed onto the
  new combined tree. The rebuilt `docs/` tree and the new root `README.md` were
  kept, `Documentation/` was removed, and the inherited LUFA licence copy was
  preserved under `docs/programmers/avrisp/lufa-license.txt`. No old combined
  code commit from the earlier docs history was replayed; the new combined
  code, notices and build files are the #244/#214/#203/#245/#233 result.
- **License/NOTICE:** the repeated family conflicts were consolidated into one
  root `LICENSE`/`NOTICE` plus the per-component `NOTICE` files. The full
  Apache-2.0 text exists once in `LICENSES/Apache-2.0.txt`; component notices
  refer to it instead of duplicating it. The documentation scope is recorded in
  `docs/NOTICE`. No personal email address was added to the code or doc
  notices; vendor contact addresses are omitted from the preserved LUFA copy.

## Apache-2.0 per-component policy

The combined tree is **not uniformly Apache-2.0**. The policy is:

- Original new contributions from the #209 core, the #202, #203, #204, #212,
  #214, #218, #226, #227, #229, #232, #234, #235, #240 and #242 families, the
  CMSIS-DAP v2 SWD/SWO family, and the #215 documentation rebuild are
  Apache-2.0 only where identified by their scoped notices. This is a
  per-component policy, not a claim that the combined firmware or the whole
  repository is uniformly Apache-2.0.
- Inherited CC0 Dangerous Prototypes material remains CC0. The V4 USB/CDC
  stack remains CC BY 3.0. The ds30 V3 bootloader remains GPL-3.0-or-later;
  the retired STK500 alternate remains in history under GPL but is not
  distributed. LUFA-derived AVRISP-MKII material remains under its MIT-style
  terms; XAPP058- and Maxim-derived code retains its stated provenance limits.
- The **CMSIS-DAP v2 SWD/SWO personality** is not one licence. The Bus Pirate
  SWD port, USB/build integration and tests are Apache-2.0; the imported
  Free-DAP core is BSD-3-Clause. The scoped files are
  `Firmware/programmer_cmsis_dap/LICENSE`, `NOTICE`, `README.licensing.md`
  and `Firmware/programmer_cmsis_dap/dap/LICENSE`.
- The component records are:
  `Firmware/protocol_i2c/NOTICE`, `Firmware/protocol_spi/NOTICE`,
  `Firmware/tool_basic/NOTICE`, `Firmware/protocol_binary/NOTICE`,
  `Firmware/protocol_wire/NOTICE`, `Firmware/protocol_jtag/NOTICE`,
  `Firmware/programmer_cmsis_dap/NOTICE`, `Firmware/NOTICE`,
  `Bootloaders/NOTICE`, `scripts/bp/NOTICE` and `docs/NOTICE`. The #229,
  #232, #234, #235, #240, #242 and CMSIS-DAP v2 SWD/SWO scopes are in the root
  `NOTICE`.
- `docs/programmers/avrisp/lufa-license.txt` is the inherited LUFA license copy
  (vendor contact addresses omitted; copyright and permission terms unchanged),
  and `hardware/COPYING.TXT` covers the imported hardware design files.

### CMSIS-DAP v2 SWD/SWO licence layers

| Layer | Licence | Notice / licence |
|---|---|---|
| Bus Pirate SWD port, USB/build integration, tests | Apache-2.0 | [LICENSE](Firmware/programmer_cmsis_dap/LICENSE), [NOTICE](Firmware/programmer_cmsis_dap/NOTICE), [README.licensing.md](Firmware/programmer_cmsis_dap/README.licensing.md) |
| Imported Free-DAP core (`dap/dap.c`, `dap/dap.h`) | BSD-3-Clause, Copyright Alex Taradov | [dap/LICENSE](Firmware/programmer_cmsis_dap/dap/LICENSE), [dap/README.md](Firmware/programmer_cmsis_dap/dap/README.md) |

Free-DAP is imported unmodified from <https://github.com/ataradov/free-dap> at
commit `49a30aa350828b6ce16c09620c8d65985a7fdda8`.  `usb_cmsis_dap.c` adapts
the AVRISP-MKII/LUFA re-enumeration and descriptor pattern (MIT-style), and the
personality links the CC BY 3.0 v4 USB stack; the module `NOTICE` records both.
Those components keep their own terms and are not relicensed by the Apache-2.0
grant.

## Builds at this head

Toolchain: Microchip XC16 2.10, GNU Make, Python 3.13. Builds were clean
(`make ... clean` first) and used the #203 `Firmware/Makefile` with
`XC16_DIR` pointing at the installed XC16 v2.10 tree.

The stack figures below are the linker's **maximum dynamic memory capacity**,
not a measured worst-case stack depth. The image has not been instrumented for
stack high-water marks or runtime load.

### Current application images

- Build head: **`3614f611`**, with `VERSION=3614f611`.
- V4: 127,587 program bytes (`0x1F263`, 51%) and 15,312 data bytes (`0x3BD0`,
  93%); `bpv4.hex` is 497,665 bytes.
- V3: 63,384 program bytes (`0xF798`, 99%) and 4,512 data bytes (`0x11A0`,
  55%); `bpv3.hex` is 266,078 bytes.
- Maximum dynamic memory (stack capacity): 1,066 bytes on V4 and 3,674 bytes
  on V3.
- V3 is intentionally built with `-ffunction-sections -fdata-sections` so
  `--gc-sections` can discard unreferenced helpers. This is required for the
  combined feature set; **V3 is at 99 % of its program-flash limit**, so
  further growth needs a deliberate feature or optimization decision.
- V4 uses `-mlarge-code` because the CMSIS-DAP personality pushes the image
  past the small-code reach.

The authoritative HEX sizes, SHA-256 values and dynamic-memory figures are the
table in
[docs/dev/release.md](docs/dev/release.md#current-combined-image); this page
does not duplicate the hashes.  Both application images are reproducible from
`3614f611` with `VERSION=3614f611`.  The `bpv3`/`bpv4` objects and images are
ignored build products and are not committed.  The built HEX files are the
image-ready V3/V4 artifacts; no image binary is pushed to the repository.

### Bootloaders

The bootloaders remain **5.0** on both boards and were **not rebuilt** at
`3614f611`.  The loader images are
`Bootloaders/v3/build/bpv3-bootloader.hex` and
`Bootloaders/v4/build/bpv4-bootloader.hex`; these and their sizes/hashes are
local build products recorded in
[docs/dev/release.md](docs/dev/release.md#current-combined-image), not a
published release.

## Tests and documentation check at this head

The merged image is build- and native-verified; the release-check record in
[docs/dev/verification.md](docs/dev/verification.md) holds the exact basis,
environment and any pass counts.  The bootloader and host-frontend suites were
run on the earlier combined record `2c632c52`.  Those artifacts did not change
at `3614f611` (the bootloaders were not rebuilt and the SWD family did not
touch `scripts/bp/`), so the earlier results carry to the same images.  The
SWD slice, including the native simulation, is in
[docs/dev/swd-testing.md](docs/dev/swd-testing.md) and
[docs/dev/swd-verification.md](docs/dev/swd-verification.md).  The Markdown
link/anchor check covers `docs/`, the root README, `COMBINED.md` and the `bp`
README.

A full hardware bench on the merged image is not recorded; the SWD audit and
bench results were taken on the family probe images mapped in
[docs/dev/swd-verification.md](docs/dev/swd-verification.md).

These are host/native and image-structure tests. They do not perform electrical
validation, USB enumeration, target-device programming or bench qualification
of the merged image.

## Deferred and unresolved

- **The final image is built and ready** at build head `3614f611`:
  V3 and V4 application images (v9.0) with the 5.0 bootloader images. The
  merged image is build/native-verified; it is not hardware-qualified, and no
  full bench or electrical claim is made.  The SWD bench evidence is on the
  family probe images.
- The V3 image is at 99% of program flash. Further V3-only growth is likely to
  require a deliberate feature/optimisation decision rather than another
  source merge.
- The remaining provenance limits (XAPP058, Maxim-derived 1-Wire search code,
  vendor XC16 runtime terms, LUFA/XM64 peer) are documented in `NOTICE`.
- No new branch, no new PR, no GitHub comment and no PR-body update was made.
