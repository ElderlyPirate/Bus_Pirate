# Host tool — `bp-bootloader-migrate`

Python 3.10+ (tested on 3.13) package for the **ds30 → new v5** migration. It
speaks the ds30 wire protocol to the old source loader, uploads the temporary
updater, performs the target-specific GO/restart sequence, and verifies the
result with P24QP readback (V3) or `dfu-util` (V4).

The protocol code is a clean-room implementation of the observed wire facts:
`0xC1` hello, four reply bytes, three-byte big-endian PC address, command,
size, additive two's-complement checksum, one status byte. No GPL host source
was copied. P24QP framing is implemented from the published AN1157 format.

## Install

```sh
python -m pip install -e Bootloaders/firmware-upgrade/host
bp-bootloader-migrate --version
```

`pyserial` is a runtime dependency for hardware use. The unit tests do not
need it.

## Commands

```sh
# Identify what is on a serial port and list DFU devices.  This sends the
# loader hello, so use it when the board is in a loader (or be ready to reset
# the application afterwards).
bp-bootloader-migrate detect --port COM5

# Validate an updater and print the exact write order. No hardware access.
bp-bootloader-migrate v3 \
  --updater .../updaters/v3/build/bp3-updater.hex \
  --manifest .../updaters/v3/build/manifest.json --dry-run

# V3 migration. Use the running firmware's '$' command first (no jumper).
bp-bootloader-migrate v3 --port COM5 --enter --yes \
  --updater .../bp3-updater.hex --manifest .../manifest.json \
  --log v3-migration.json

# V4 after ICSP-installing the old ds30 loader: the old loader CDC port is
# already resident, so no --enter/application COM port is used.
bp-bootloader-migrate v4 --port COM7 --yes \
  --updater .../bp4-updater.hex --manifest .../manifest.json \
  --log v4-migration.json

# V4 with the *old application* running (04d8:fb00): use --enter to send '$'.
bp-bootloader-migrate v4 --enter --yes \
  --updater .../bp4-updater.hex --manifest .../manifest.json \
  --log v4-migration.json
```

The updater and manifest are **build products**. The manifest binds the
updater HEX SHA-256 to the embedded loader image SHA-256 and CRC32. The host
refuses a missing, stale or mismatched manifest, a target mismatch, an entry
that is not a GOTO, a write plan that touches loader/configuration space, or a
V3 updater page in the protected `0xA400..0xABFF` window.

## What the tool verifies

- **Before upload:** strict Intel HEX, manifest SHA-256, expected device page
  set, entry target, forbidden-region checks, embedded image CRC, and a
  dry-run plan.
- **Source gate (read-only):** a ds30 HELLO must show the supported board ID,
  version and status; V4 also requires the `04d8:faff` port when metadata is
  available; the plan may not write the source loader/configuration pages.
  V3 additionally probes P24QP `RD_VER` to detect an already-migrated board;
  V4 checks for an already-running DFU device. Any mismatch is a hard refusal
  before the first erase. The old ds30 loaders have no flash-read command, so
  the gate uses identity/version/partition plus plan validation; the target
  readback is the independent post-check.
- **Handshake:** ds30 device ID 212 for V3, 241 for V4; V3 accepts 4.x/5.x,
  V4 requires 5.0. V3 accepts status `0x13` only with the supported device ID;
  other parts are refused before uploading the updater. The updater additionally
  checks the actual GA002/GB106 silicon ID before erasing loader flash.
- **Per command:** `K`/clone OK only. `P`, `N`, `V` and `U` are hard failures
  with the address and command in the log.
- **V3:** the updater banner's embedded-image CRC must match the manifest
  before GO. After the updater resets, `RD_VER` must return `00 02 00 05`,
  the full `0xA800..0xABFF` page must match the embedded image, the version
  must be `0x0500`, CONFIG2/CONFIG1 must match and `0xA7FC` must be blank.
- **V4:** the DFU device must enumerate as `04d8:faff`, version `0x0500`,
  serial `BP4DFU50`. An already present DFU board is refused before upload so
  post-migration verification cannot pass against a different board.
  With readback enabled, the raw `dfu-util -U` image must be 348,160 bytes,
  reset must be the complete GOTO `0x0400`, the loader window must be canonical
  erased words (`FF FF FF 00`) and the
  `0x2000` entry must be the same canonical blank word. The phantom byte is
  `00`, not `FF`.

## V4 board states

The tool classifies the current USB state without opening a port:

| State | USB evidence | Meaning |
| --- | --- | --- |
| `new_dfu` | DFU `04d8:faff` / `BP4DFU50` / version `0500` | **Valid destination state; nothing needs migrating.** No COM6/application port is required. Installing a ds30 source by ICSP is only a separately authorized migration test. |
| `old_loader` | serial `04d8:faff` | The old ds30 CDC loader is resident; the migration can run directly. `--enter` is not needed. |
| `old_app` | serial `04d8:fb00` | The old application is running; use `--enter` (or `$`) to enter the old loader. |
| `unknown` | neither | Report the available serial/DFU evidence and stop. |

A `new_dfu` board returns exit code 4, not a missing-application-port error.
An ICSP test install depends on programmer/target preflight and authorization,
not an application COM port. Unexpected DFU identities are not accepted as a
valid destination.

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Migration and the configured verification passed (dry-run also 0) |
| 1 | Validation, protocol or verification failure |
| 2 | argparse usage error / missing required option |
| 3 | Upload completed but DFU verification was skipped or `dfu-util` is missing |
| 4 | Valid current board state but not migration-ready (e.g. new DFU; ICSP install the old loader first, or old app; use `--enter`) |
| 130 | Interrupted |

For V4, `--no-dfu-readback` still performs DFU enumeration and reports
“enumeration pass”, not full loader integrity. `--no-dfu-verify` returns 3.

## Safety

- `--yes` is required for any write. `--dry-run` never opens a port.
- V3: use `$`, not a PGC/PGD jumper. A fitted strap makes the old ds30 loader
  re-enter itself at its timeout instead of starting the updater.
- V4: a board currently in the new DFU image is valid; no application COM6 is
  required. ICSP-install the old loader, remove ICSP wiring, then run against
  the old loader serial port without `--enter`. `--enter` is only for a board
  still running the old application; keep its CDC port open during the `$`
  reset. Release any NORMAL button/strap before the restart command.
- The application is intentionally replaced by the updater. Install a fresh
  application afterwards.
- A power loss in the loader replacement window needs ICSP recovery. The tool
  cannot make that fixed-partition write atomic.

## Tests

```sh
make -C Bootloaders/firmware-upgrade/host test
# or
cd Bootloaders/firmware-upgrade/host
python run_tests.py
```

The suite covers framing/checksums, status mapping, strict HEX parsing,
manifest binding, plan ordering and entry relocation, source-gate acceptance
and refusal (wrong ID/version/status/port, already migrated, forbidden write
windows), P24QP escaping/readback, DFU listing/readback checks, a flash-model
end-state check, CLI dry-run/log behavior and, when the updaters have been
built, the real manifests against the current loader hashes.
