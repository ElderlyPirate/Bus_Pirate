# Combined V3/V4 firmware composition

This file is the composition record for the rebuilt `flash/combined-final`
branch and the final documentation head of PR #215 (`docs/flashing-firmware`).
It records the exact base, family and integration inputs, the merge order, the
license policy, the build/test state and the image-ready documentation step.

## Status

- Branch: `flash/combined-final` and `docs/flashing-firmware` at the same final
  head (no new branch, no new PR; both existing branches were updated in place).
- Base core: `fix/cdc-volatile` at
  `5c1c42642be7b06d651f4cb26c485033dac284f7`.
- Combined head: the commit that contains this file. Use
  `git rev-parse flash/combined-final` for the immutable hash.  The build head
  and image hashes are in [docs/dev/release.md](docs/dev/release.md#current-combined-image).
- Documentation PR #215 (`docs/flashing-firmware`) is **merged into this
  combined head**. Its rebuilt `docs/` tree is preserved, `Documentation/` is
  removed, and no old combined code commit was replayed.  After the #215 docs
  merge, the #245 raw-wire bit-3 host follow-up was merged; the round-1
  documentation audit fixes are then applied on top as docs-only changes.
- The V3 and V4 firmware images and both bootloader images were built locally
  at **`2c632c52`**, the head with the round-1 documentation fixes before the
  record-only release commit.  **The combined image is ready**; the HEX files
  are local build products, not committed or published binaries.  Sizes,
  SHA-256 hashes and the documentation-head relationship are in
  [docs/dev/release.md](docs/dev/release.md#current-combined-image).
  No production or hardware qualification is claimed.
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

### Integration branches and documentation

The final composition order is **core -> family branches -> #233 -> #245 ->
#203 -> #214 -> #244 -> #215 (docs), then the #245 raw-wire bit-3 follow-up and
the #245 legacy UART removal**.  The round-1 documentation audit fixes are
applied after that as docs-only commits; they do not change the firmware
source.

| Order | PR | Branch / source | Source head | Combined merge commit |
| ---: | ---: | --- | --- | --- |
| 13 | #233 | `cleanup/firmware-alternates` | `528842d9156eb5fa71eb3d5c07c6e1b415956290` | `aef9e54f` |
| 14 | #245 | `host/python-frontend` | `0934e6942ed624cabf44e1820f2f32527689f5ec` | `0d91adec` |
| 15 | #203 | `origin/build/cli-makefile` (PR/remote head) | `e6ffe7c3cbe6f6c8c4edf6f95836e58c01c28d84` | `9f888631` |
| 16 | #214 | `bootloader/bpv4-4.13` | `5714d0812b0d53accc2cb1c710a86e5f24b6d071` | `d578d9a8` |
| 17 | #244 | `hardware/assets` | `981f465ae52fd6533d0a13aa09bba9ed71b84356` | `30920074` |
| 18 | #215 | `docs/flashing-firmware` | `dfaad58ed290c2c8463a1886ec3a3f8572b2387f` (replay base) | `2bd3239b` |
| 19 | #245 follow-up | `host/python-frontend` | `66696965a06e61fed0c6589aff808b2d1345192f` | `85a80b52` |
| 20 | #245 UART removal | `host/python-frontend` | `a49b5e63beeb20c858015d4bf18b31e37cf4ad98` | `90eab9a0` |

The local `build/cli-makefile` branch was stale at `36cc3051`; this composition
used the PR/remote head `e6ffe7c3` as required. The merge history is linear on
the first parent after the core reset, so the order above is the actual
composition order. #215 contributes the rebuilt `docs/` tree, the root
`README.md` and `scripts/bp/README.md`; the new combined code is retained
unchanged.  The #245 follow-up (`635aae5b`/`66696965`) corrects the host
raw-wire bit-3 polarity and its documentation after the docs merge.  The second
#245 follow-up (`a49b5e63`, merged at `90eab9a0`) removes the obsolete binary
UART host command after #229 retired the `0x03`/`ART1` entry.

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
  #214, #218, #226, #227, #229, #232, #234, #235, #240 and #242 families, and
  the #215 documentation rebuild are Apache-2.0 only where identified by their
  scoped notices. This is a per-component policy, not a claim that the combined
  firmware or the whole repository is uniformly Apache-2.0.
- Inherited CC0 Dangerous Prototypes material remains CC0. The V4 USB/CDC
  stack remains CC BY 3.0. The ds30 V3 bootloader remains GPL-3.0-or-later;
  the retired STK500 alternate remains in history under GPL but is not
  distributed. LUFA-derived AVRISP-MKII material remains under its MIT-style
  terms; XAPP058- and Maxim-derived code retains its stated provenance limits.
- The component records are:
  `Firmware/protocol_i2c/NOTICE`, `Firmware/protocol_spi/NOTICE`,
  `Firmware/tool_basic/NOTICE`, `Firmware/protocol_binary/NOTICE`,
  `Firmware/protocol_wire/NOTICE`, `Firmware/protocol_jtag/NOTICE`,
  `Firmware/NOTICE`, `Bootloaders/NOTICE`, `scripts/bp/NOTICE` and
  `docs/NOTICE`. The #229, #232, #234, #235, #240 and #242 scopes are in the
  root `NOTICE`.
- `docs/programmers/avrisp/lufa-license.txt` is the inherited LUFA license copy
  (vendor contact addresses omitted; copyright and permission terms unchanged),
  and `hardware/COPYING.TXT` covers the imported hardware design files.

## Builds at this head

Toolchain: Microchip XC16 2.10, GNU Make, Python 3.13. Builds were clean
(`make ... clean` first) and used the #203 `Firmware/Makefile` with
`XC16_DIR` pointing at the installed XC16 v2.10 tree.

The stack figures below are the linker's **maximum dynamic memory capacity**,
not a measured worst-case stack depth. The image has not been instrumented for
stack high-water marks or runtime load.

### V3 (`BP_VERSION=V3`)

- Result: **success**, `Firmware/bpv3.hex` produced.
- Program memory: `0xF789` = 63,369 bytes (99% of the linker region).
- Data memory: `0x11A0` = 4,512 bytes (55%).
- Maximum dynamic memory (stack capacity): `0xE5A` = 3,674 bytes.
- V3 is intentionally built with `-ffunction-sections -fdata-sections` so
  `--gc-sections` can discard unreferenced helpers. This is required for the
  combined feature set; **V3 is near its program-flash limit**, so further
  growth needs a deliberate feature or optimization decision.
- Output: `bpv3.hex` 266,008 bytes; the ELF and map are local build products
  whose debug-metadata size depends on the build path.

### V4 (`BP_VERSION=V4`)

- Result: **success**, `Firmware/bpv4.hex` produced.
- Program memory: `0x1AF1F` = 110,367 bytes (44%).
- Data memory: `0x384C` = 14,412 bytes (87%).
- Maximum dynamic memory (stack capacity): `0x7AC` = 1,964 bytes.
- Output: `bpv4.hex` 433,103 bytes; the ELF and map are local build products
  whose debug-metadata size depends on the build path.

Both builds are reproducible from build head `2c632c52`; the
`bpv3`/`bpv4` objects and images are ignored build products and are not
committed. The built HEX files are the image-ready V3/V4 artifacts; no image
binary is pushed to the repository.

### Bootloaders

`make -C Bootloaders` succeeded for both loaders using the same XC16 2.10
toolchain. It produced `Bootloaders/v3/build/bpv3-bootloader.hex` and
`Bootloaders/v4/build/bpv4-bootloader.hex`; these are local build products,
not a published release.

## Tests and documentation check at this head

The native firmware suites, the bootloader tests and the host `bp` suite were
run at the build head recorded in
[docs/dev/release.md](docs/dev/release.md#current-combined-image).  The
maintainer record in [docs/dev/verification.md](docs/dev/verification.md) holds
the basis, the environment and any pass counts; this composition page does not
duplicate them.  The Markdown link/anchor check covers `docs/`, the root
README, `COMBINED.md` and the `bp` README.

These are host/native and image-structure tests. They do not perform electrical
validation, USB enumeration, target-device programming or bench qualification.

## Deferred and unresolved

- **The final image is built and ready** at build head `2c632c52`:
  V3 and V4 application images (v9.0) and both 5.0 bootloader images. The
  images are not hardware-qualified, and no bench or electrical claim is made.
- The V3 image is at 99% of program flash. Further V3-only growth is likely to
  require a deliberate feature/optimisation decision rather than another
  source merge.
- The remaining provenance limits (XAPP058, Maxim-derived 1-Wire search code,
  vendor XC16 runtime terms, LUFA/XM64 peer) are documented in `NOTICE`.
- No new branch, no new PR, no GitHub comment and no PR-body update was made.
