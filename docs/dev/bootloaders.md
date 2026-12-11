# Bootloaders

**Status:** maintainer-facing.  Sources: `Bootloaders/v3/p24qp.s` and
`config.c` with `v3/host/p24qp.py` and `devices.yaml` (AN1157/P24QP);
`Bootloaders/v4/dfu.c`, `usb_stack.c`, `flash.c`, `main.c` and
`descriptors.h` (USB DFU 1.1); `Bootloaders/host/dfu_image.py`;
`Bootloaders/firmware-upgrade/`; and `Bootloaders/tests/`.

The maintained transports are **v3 AN1157/P24QP serial** and **v4 USB DFU
1.1 on EP0**.  The retired ds30/CDC loaders, `pirate-loader` and the old
GUI/update bundles are not in the tree.  Flashing an application is
[flashing.md](flashing.md); loader installation, migration and recovery are
below.

## Scope

- **In:** the loader tree and source authority, loader identity, the v3 and
  v4 address maps and entry rules, the P24QP and DFU wire formats, the host
  commands, the one-time ds30 migration package, ICSP installation and
  recovery, and the build/test route.
- **Out:** the application build ([building.md](building.md)) and the normal
  application flash procedure ([flashing.md](flashing.md)).

## Which loader do I have?

| Board / loader | Physical link | Entry | Identity | Host tool | Migration |
|---|---|---|---|---|---|
| v3, old ds30 | UART1 through FTDI, 115200 | PGC/PGD jumper; `$` only on 5.0 | `bp-bootloader-migrate detect`; ds30 device 212 | `bp-bootloader-migrate` only | supported source |
| v3, v5 P24QP | UART1 through FTDI, 115200 | `$` or PGC/PGD jumper | `p24qp.py --info`; `RD_VER` = `00 02 00 05` | `p24qp.py` | current |
| v4, old ds30 CDC | USB CDC, `04D8:FAFF` | NORMAL or PGC/PGD strap; `$` from old app | `bp-bootloader-migrate detect`; ds30 device 241 | `bp-bootloader-migrate` only | supported source |
| v4, v5 DFU | USB DFU 1.1, EP0 | `$`, NORMAL, or PGC/PGD strap | `dfu-util -l`; DFU `0x0500`, serial `BP4DFU50` | `dfu_image.py` + `dfu-util` | current |

`04D8:FAFF` is shared by the retired v4 serial loader and the current v4 DFU
loader.  The USB class is different: the old loader was a CDC serial device;
the current loader is a DFU device with no COM/ttyACM port.  Identity, not
VID:PID alone, decides which one is present.  `bp ports` lists serial ports
only and cannot see the current DFU device; use `dfu-util -l`.

## Versions and source authority

The application revision is **v9.0** on both boards.  The bootloader revision
is **5.0** on both boards; it is independent of the application version.

| Component | Value | Source |
|---|---|---|
| v3 P24QP loader | 5.0 | `0xABFA` = `0x0500`; `RD_VER` = `00 02 00 05` |
| v4 DFU loader | 5.0 | `0x1FF6` = `0x0500`; `LOADER_VERSION` in `dfu.h` |
| v3 host | `p24qp.py`, package `buspirate-p24qp` 5.0.0 | `Bootloaders/pyproject.toml` |
| v4 host | `dfu_image.py` + external `dfu-util` 0.11 | `Bootloaders/host/dfu_image.py` |
| Migration host | `bp-bootloader-migrate` 0.1.0 | `firmware-upgrade/host/pyproject.toml` |
| Host frontend | `bp` 0.1.0 | `scripts/bp/pyproject.toml` |

The P24QP host refuses any `RD_VER` other than `00 02 00 05`.  The v3 DEVID
is read from `0xFF0000` and is `0x0447` for the official PIC24FJ64GA002
profile.  The v4 DFU device reports bcdDevice `0x0500`, bcdDFU `0x0110` and
serial `BP4DFU50`; the DFU interface is DFU mode (`FE/01/02`), not a runtime
DFU interface.

The authoritative component records live beside the sources:

| Source | Owns |
|---|---|
| `Bootloaders/README.md` | transport summary, fit gates, hardware gate, licenses |
| `Bootloaders/v3/README.md` | v3 layout, protocol, safety, hardware limit |
| `Bootloaders/v3/host/README.md` | P24QP host CLI and YAML metadata |
| `Bootloaders/v4/README.md` | v4 layout, DFU host, block format, recovery |
| `Bootloaders/QUALIFICATION.md` | earlier production fit/offline record; see §Status |
| `Bootloaders/firmware-upgrade/README.md` | migration package and safety |
| `Bootloaders/firmware-upgrade/host/README.md` | `bp-bootloader-migrate` CLI and exit codes |
| `Bootloaders/firmware-upgrade/TEST-PLAN.md` | migration test plan |
| `Bootloaders/host/dfu_image.py` | V4 DFU capsule and upload verifier |
| `firmware-upgrade/host/src/bp_bootloader_migrate/restore.py` | file-only V4 restore composer |
| `Bootloaders/tests/` | native, image and host tests |

Bootloader images are built from source, not downloaded.  No prebuilt loader
binary is shipped.

## Address contract

An address in a loader command is a PIC program/table address, not an
instruction index, packed byte offset or Intel HEX byte offset.  A 24-bit
instruction occupies two program addresses and four Intel HEX bytes
(including a phantom byte).  A row is 64 instructions = 128 program addresses
= 256 payload bytes including phantom bytes.  An erase page is 1024 program
addresses.

### v3 P24QP map

| Item | Address |
|---|---|
| Hardware reset GOTO | `0x0000` -> `0xA800` |
| Application IVT / AIVT | `0x0004` / `0x0104` (application-owned) |
| Relocated application entry | `0xA7FC`, `0xA7FE` (blank while loader-resident) |
| Loader budget | `0xA800` through `0xABF7`, 1,016 PC units |
| Version | `0xABFA` = `0x0500` |
| CONFIG2 / CONFIG1 | `0xABFC` / `0xABFE` = `0x799F` / `0x3F7F` |
| Persistent entry flag / signature | RAM `0x27FA` / `0x27FC` |
| Obsolete firmware entry | `0xABF8`; erased in the current loader image |

The last safe aligned application row starts at `0xA780` and covers
`0xA780`-`0xA7FF`, so it contains the relocated GOTO at `0xA7FC`.
Application writes require `TBLPAG=0`; the DEVID read uses
the `0xFF0000` table page.  The loader never erases its own page or the
configuration words.  ICSP, not this loader, installs or updates the loader.

### v4 DFU map

| Item | Address |
|---|---|
| Hardware reset GOTO | `0x0000` -> `0x0400`, opcode `0x04` |
| IVT / AIVT | `0x0004` / `0x0104` (application-owned) |
| Loader code budget | `0x0400` through `0x1FF3`, 7,156 PC units |
| Version | `0x1FF6` = `0x0500` |
| Application entry | `0x2000` |
| Protected configuration erase page | `0x2A800` through `0x2ABFF` |
| CONFIG3 / CONFIG2 / CONFIG1 | `0x2ABFA` / `0x2ABFC` / `0x2ABFE` |
| Persistent request flag / signature | RAM `0x47FA` / `0x47FC` |

CONFIG1/2 remain `0x3E7F` / `0x239E`; the configuration page is not
programmed by an application download.  The 12 MHz primary crystal and DIV3
PLL settings yield USB 48 MHz and FCY = 16 MHz.

## v3 P24QP loader

Source: `Bootloaders/v3/p24qp.s` plus `config.c` and the device linker script.
The directory Makefile builds it.  The loader is the only maintained v3
transport; there is no ds30 compatibility layer and no `0xABF8` entry.

### Entry

1. If the application signature at `0x27FC` is `0x31415926`, copy the
   persistent flag at `0x27FA` into the residency decision.  The flag is
   always cleared.
2. Otherwise drive PGD low, hold PGC as an input with an internal pull-up, and
   sample it.  A **PGC/PGD jumper** pulls PGC low and selects the loader; with
   no jumper PGC reads high and the loader selects the application.  **No
   external pull-up is required.**
3. Residency waits for host commands at **115200 8N1** on UART1 (RP5 RX,
   RP4 TX).  The baud divisor is a build constant; there is no autobaud.

The current 5.0 loader understands the `$` flag.  Older v3 4.1/4.3 loaders do
not; use the PGC/PGD jumper with those.  A blank application entry keeps the
loader resident.  Remove the entry strap before expecting reset to start an
application.

### Protocol

AN1157 Table A-1: two `55` start bytes, DLE `05` escaping, ETX `04`, and an
additive zero-sum checksum.  The checksum is the two's-complement of the sum
of the payload bytes.  Any `55`, `04` or `05` inside the payload or checksum
is prefixed with `05`.

| Operation | Payload after the two `55` bytes |
|---|---|
| `RD_VER` | `00 02`; reply `00 02 00 05` |
| `RESET` | `00 00`; no reply |
| `RD_FLASH` | `01 <count> <addr low> <addr mid> <addr high>` |
| `WT_FLASH` | `02 01 <addr low> <addr mid> <addr high> <256 bytes>` |
| `ER_FLASH` | `03 <page count> <addr low> <addr mid> <addr high>` |
| `VERIFY_OK` | `08`; reply `08` |

`RD_FLASH` returns the five-byte request header followed by four bytes per
instruction.  `WT_FLASH` and `ER_FLASH` reply with the command byte
(`02`/`03`).  Repeat/replicate forms reuse the previous successful write or
erase under strict history checks.  A rejected command, bad length, bad
checksum, protected address or NVM failure returns **`0xFF`** and invalidates
cached commands; there is no `P` status byte.

Writes accept one aligned 64-instruction row (256 bytes including phantom
bytes).  Erases accept aligned 1024-instruction pages and never the
loader/configuration page.  NVM uses `DISI`, the key sequence, `WR`, two
NOPs, `WREN` clearing, `WRERR` checks and row readback.  The physical reset
GOTO is restored after a page-zero erase.  The original application GOTO is
staged and committed at `0xA7FC` only on `VERIFY_OK`, after host readback.
Page zero contains reset and IVT: power loss during its erase/restoration can
still require ICSP recovery.  This is not an atomic update scheme.

### Worked exchanges

Read the loader version:

```
host -> 55 55 00 02 FE 04
host <- 55 55 00 02 00 05 F9 04      RD_VER: 00 02 00 05
```

Erase the 42 application pages (`0x0000..0xA7FF`):

```
host -> 55 55 03 2A 00 00 00 D3 04
host <- 55 55 03 FD 04                command 03 accepted
```

Write one row; the header is shown and the 256-byte payload is elided:

```
host -> 55 55 02 01 <addr lo> <addr mid> <addr hi> <256 bytes> <sum> 04
host <- 55 55 02 FE 04                command 02 accepted
```

### Host

```sh
python -m pip install -r Bootloaders/v3/host/requirements.txt
python Bootloaders/v3/host/p24qp.py --serial COMx --info
python Bootloaders/v3/host/p24qp.py --serial COMx --auto Firmware/bpv3.hex
python Bootloaders/v3/host/p24qp.py --serial COMx --write Firmware/bpv3.hex
python Bootloaders/v3/host/p24qp.py --serial COMx --read backup.hex
python Bootloaders/v3/host/p24qp.py --serial COMx --erase
python Bootloaders/v3/host/p24qp.py --serial COMx --reset
```

`--auto` validates the complete HEX, erases application pages, writes rows,
reads each row back, commits the relocated entry, then requests reset.
`--write` performs the same verified update but stays resident.  `--info`
prints the loader revision and DEVID.  `--read` reconstructs an application
HEX with the application GOTO at offset zero.  `--erase` excludes the
loader/configuration page.  `--config PATH` selects another host YAML profile;
the YAML is host metadata, not a P24QP wire format.  Configuration changes
require ICSP.  The host does not retry NVM writes.

## v4 DFU loader

Source: `Bootloaders/v4/` (`dfu.c`, `usb_stack.c`, `flash.c`, `main.c`,
`descriptors.h`).  The loader is a standard DFU 1.1 device on EP0 only.  There
is no CDC, ds30 or DfuSe addressing.  The loader does not replace itself; use
ICSP or the gated ds30 migration package below.

### Entry and presence guard

NORMAL held, a PGC/PGD strap at reset, or the application signature plus the
persistent flag forces residency.  Otherwise the loader reads the first
application instruction at **`0x2000`, not `0x4000`**, and remains resident if
it is erased.  Both its low 16 bits and high byte are checked.  This is a
presence guard, not an image checksum or a guarantee against interrupted
programming.  The flag is consumed once.  Application handoff releases the
button/jumper pull-ups, outputs and Timer1.  RB9 is the target supply enable,
never an activity LED, and is held off throughout loader execution.

Restart waits for the control transfer to become idle (bounded to 250 ms),
detaches for 100 ms, then resets.  A blank application returns to the loader.
The DFU OUT data stage has a 1 s deadline independent of USB SOF.  USB reset,
reconfiguration and ABORT discard pending jobs and partial control writes; no
stale packet may program NVM.

### USB implementation

The stack is deliberately polled: no fast path drops EP0 transactions and no
ISR shares C state with the parser.  Hardware-updated BDs are volatile,
512-byte aligned and use the PIC24 count/status/address layout.  The control
endpoint uses 64-byte packets; the DFU logical transfer is 256 bytes,
assembled across packets.  Descriptor termination, deferred `SET_ADDRESS`,
stalls, SETUP cancellation and unsupported standard selectors are handled in
the polled path.  Invalid descriptors or endpoints stall before any
array traversal.

`GET_STATUS` does not modify a BD.  Configuration zero disables non-control
endpoints.  Timer1 supplies protocol deadlines independently of USB SOF, so
unplug/suspend cannot freeze the timeout.  Idle enumeration is indefinite but never blocks USB servicing.
Full USB suspend-current compliance is not claimed: the loader does not
implement board-wide low-power sleep.

### DFU identity and descriptor set

| Item | Value |
|---|---|
| VID:PID | `04D8:FAFF` |
| bcdDevice | `0x0500` |
| Serial string | `BP4DFU50` |
| Interface class | DFU mode, `FE/01/02` |
| bcdDFU | `0x0110` |
| Transfer size | 256 bytes |
| Microsoft OS descriptor | WinUSB WCID |

The serial string is distinct from the retired serial loader instance.  The
VID:PID is shared with that loader; use the DFU class, version and serial to
identify the current device.  `dfu-util -l` must show `04d8:faff`, `ver=0500`
and serial `BP4DFU50`; match all three and do not select a `04d8:fb00`
application device.  The `Found DFU:` path/devnum may vary.

### Download file format

`dfu_image.py` validates an application HEX and emits an opaque sequence of
256-byte blocks:

| Block | Contents |
|---|---|
| 0 | `BP4D`, u16 row count at 4, u16 transfer size 256 at 6, CRC32 at 8, u16 target `0x1019` at 12, `FF` padding through 255 |
| 1..N | Canonical 64-instruction rows: low/high/upper/zero-phantom bytes; block 1 maps program address zero |
| File suffix | Standard 16-byte DFU 1.1 suffix (VID/PID/release and suffix CRC), stripped by `dfu-util` before transfer |

CRC32 is the standard reflected/zlib CRC of all N raw rows.  N is 65..1,360.
The physical reset is normalized to GOTO `0x0400`; loader rows are canonical
erased placeholders and are never writable.  The configuration erase page is
excluded; configuration records in an application HEX are not programmed.
Nonblank loader data, other protected-page data, out-of-range addresses,
invalid phantom bytes, conflicting records, malformed checksums and a blank
application entry fail closed.

UPLOAD is deliberately **raw canonical flash, not the download file format**:
1,360 rows (348,160 bytes), loader region masked as erased, no metadata or
suffix.  It ends with a standard short transfer.  The verifier requires a
complete upload and compares vectors plus the input's declared/padded extent.
It does not claim that undeclared trailing flash was erased or substitute for
an independent ICSP dump.  Convert the original application HEX for a new
download; do not download the raw upload as a capsule.

### Host

Use `dfu-util` 0.11 on Windows or Linux, not a custom transport host.  The
converter and verifier are `Bootloaders/host/dfu_image.py`.

```sh
python Bootloaders/host/dfu_image.py Firmware/bpv4.hex --output Firmware/bpv4.dfu
dfu-suffix -c Firmware/bpv4.dfu
dfu-util -l
dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -D Firmware/bpv4.dfu
dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -U readback.bin
python Bootloaders/host/dfu_image.py Firmware/bpv4.hex --verify-upload readback.bin
```

`dfu-util -l` should show `04d8:faff`, `ver=0500` and serial `BP4DFU50`.
The download is destructive to application flash.  Do not send an arbitrary
binary or HEX file directly to DFU.  After verified manifestation, remove any
entry strap or NORMAL press and append `-R` to the final command (or run a
separate `-R`) to request a USB reset.  A reset after successful
manifestation detaches for 100 ms and resets the PIC; a retained strap stays
resident.  No DfuSe-only `-s ...:leave` is used.

On Windows, the Microsoft OS descriptors advertise WinUSB; the qualified
Windows test auto-bound the DFU instance.  If Windows caches an old driver for
this VID:PID, bind **only the DFU instance**, not the application CDC device
or XM64, to WinUSB.  Linux needs libusb and appropriate device permissions.
There is no Windows fwupd dependency.

### Write and recovery invariants

The metadata target, geometry and padding are checked before the first erase.
The entry page at `0x2000` is erased first; its first row is staged in RAM and
programmed/read back only after all blocks and CRC pass and manifestation
completes.  Interrupted, error or aborted transfers cannot commit that entry.
NVM starts only after the GETSTATUS transfer's status ACK.  Each row is
checked against loader/configuration windows and read back after programming.
USB reset, reconfiguration and ABORT discard pending jobs and partial control
writes.

Page zero contains reset and IVT.  Power loss during its erase/reset rewrite
still requires ICSP recovery; the fixed partition cannot make this window
atomic.  There is no authenticity/signature check: CRC and readback detect
corruption, not an untrusted firmware publisher.

## Updating, migrating and recovering a loader

Application flashes are routine; loader writes are rare.  The running v5
loader protects its own page, so **it cannot replace itself**.  Install or
replace a loader through ICSP, and keep a recovery programmer and checked
images available.  The one-time software path below starts from a working old
ds30 source loader; it is not self-upgrade for the current loader.

### ICSP installation and recovery

Use a hardware programmer (for example the XM64 ICSP programmer or a
Pickit2) with the target unpowered from USB if the programmer supplies VDD.
The header needs MCLR, PGC, PGD and a common ground.  **Never run ICSP with a
PGC/PGD jumper fitted.**  No external pull-up is needed on PGC/PGD; the
programmer drives them.

The current qualification/recovery route uses the XM64 `picprog.py` commands:

```sh
picprog.py --port COMx ping
picprog.py --port COMx id          # expect 0x001019 on the v4 fixture
picprog.py --port COMx linecheck
picprog.py --port COMx read-config
```

The `Bootloaders/README.md` hardware gate records the wiring and order:
confirm the programmer is alive, confirm the target ID and line check, and
preserve a fresh full image and hash before any erase.  A Pickit2 `pk2cmd`
route is an alternative; its exact switch set is **unverified** here.

A combined V4 ICSP restore obeys one ownership rule: **the loader owns reset,
code and configuration; the application owns IVT, AIVT and application
code.**  A whole-loader overlay on top of an application can replace the
application's interrupt vectors and prevent USB operation.  A live restore
diagnosed in PR #214 had 102 IVT and 102 AIVT entries pointing at `0x04C8`
(where the live instruction was `0xFE0000`, RESET); the loader itself matched
the qualified image, so the bad merge, not the loader, broke the application
vectors.

Compose and check a restore without touching hardware:

```sh
python -m bp_bootloader_migrate.restore --loader LOADER.hex \
  --application APPLICATION.hex --verify RESTORE.hex
python -m bp_bootloader_migrate.restore --loader LOADER.hex \
  --application APPLICATION.hex --output NEW-RESTORE.hex
```

The composer checks the loader reset GOTO, version, configuration words, the
application reset GOTO, both interrupt tables, and complete region ownership.
The corrected restore from PR #214 is
`486171f0e2413df5d54145bf265553aef823bcf74bc0b7ac66f91e907cf82295`;
it changes only the 204 bad vector words.

### ds30 -> v5 migration

`Bootloaders/firmware-upgrade/` is the supported one-time migration package.
It runs through a working old ds30 source loader and replaces it with the v5
loader.  It deliberately consumes application flash temporarily; install a
fresh application after migration.  Loader replacement is not power-fail
atomic.  The component `Bootloaders/README.md` still carries an earlier
"no software cutover path" sentence; this package supersedes that statement
for the accepted ds30 source boards.  The current v5 loader still cannot
replace itself.

| Board | Accepted source | Destination | Temporary updater |
|---|---|---|---|
| V3 / PIC24FJ64GA002 | ds30 4.x or 5.x, device 212 | v5 AN1157/P24QP | `0x8000` onward |
| V4 / PIC24FJ256GB106 | ds30 5.0, device 241 | v5 USB DFU 1.1 | `0x2400` onward, entry at `0x2000` |

The V4 host classifies the current USB state without opening a port:

| State | USB evidence | Meaning |
|---|---|---|
| `new_dfu` | DFU `04D8:FAFF`, `BP4DFU50`, version `0500` | valid destination; nothing to migrate; exit 4 |
| `old_loader` | serial `04D8:FAFF` | old ds30 CDC loader resident; run directly, no `--enter` |
| `old_app` | serial `04D8:FB00` | old application running; use `--enter` or `$` |
| `unknown` | neither | report the evidence and stop |

Install the host and inspect the plan:

```sh
python -m pip install -e Bootloaders/firmware-upgrade/host
bp-bootloader-migrate --version
bp-bootloader-migrate detect --port COMx
bp-bootloader-migrate v3 --updater PATH/bp3-updater.hex \
  --manifest PATH/manifest.json --dry-run
bp-bootloader-migrate v4 --updater PATH/bp4-updater.hex \
  --manifest PATH/manifest.json --dry-run
```

A real write requires `--yes` and the matching updater/manifest pair:

```sh
bp-bootloader-migrate v3 --port COMx --yes \
  --updater PATH/bp3-updater.hex --manifest PATH/manifest.json \
  --log v3-migration.json
bp-bootloader-migrate v4 --port COMx --yes \
  --updater PATH/bp4-updater.hex --manifest PATH/manifest.json \
  --log v4-migration.json
```

`--dry-run` opens no hardware.  `--yes` is required for any write.  `--enter`
sends and confirms the old application's `$` request; use it only when the old
application is running, never against an already resident loader.  On V4 it
uses the application CDC port or an explicit `--app-port`.  A V4 board already
in DFU needs no migration.

The updater and manifest are **build products**; the manifest binds the
updater HEX SHA-256 to the embedded loader image SHA-256 and CRC32.  The host
refuses a missing, stale or mismatched manifest, a target mismatch, an entry
that is not a GOTO, a write plan that touches loader/configuration space, or a
V3 updater page in the protected `0xA400..0xABFF` window.

The source gate is read-only.  A ds30 HELLO must show the supported board ID,
version and status; V4 also requires the `04D8:FAFF` port when metadata is
available; the plan may not write the source loader/configuration pages.  V3
also probes P24QP `RD_VER` to detect an already-migrated board; V4 checks for
an already-running DFU device.  The old ds30 loaders have no general
flash-read command, so HELLO is identity, not a flash-byte readback.  The
updater also checks the actual GA002/GB106 silicon ID before erasing loader
flash.

The V3 updater uploads its code first and its relocated entry last, checks the
updater banner CRC before GO, then compares the new P24QP loader/configuration
page and blank entry by readback.  The V4 updater blanks the application entry
before upload, writes its trampoline last, and checks the configuration before
replacing the loader; configuration is not erased.

After the upload, V3 requires `RD_VER` = `00 02 00 05`, the complete
`0xA800..0xABFF` page to match the embedded image, version `0x0500`, the
expected CONFIG2/CONFIG1 values, and a blank `0xA7FC`.  V4 requires DFU
`04D8:FAFF`, version `0x0500`, serial `BP4DFU50`; the raw `dfu-util -U`
readback must be 348,160 bytes with reset GOTO `0x0400`, the loader window
masked as canonical erased words, and a blank `0x2000` entry.  DFU upload
masks the loader window, so an independent ICSP comparison is required to
claim actual loader-code bytes.

Do not migrate with a PGC/PGD jumper fitted.  Release NORMAL and entry straps
before restart.  A power loss in the loader replacement window needs ICSP
recovery.  The migration host exit codes are:

| Code | Meaning |
|---|---|
| 0 | migration and configured verification passed (dry-run also 0) |
| 1 | validation, protocol or verification failure |
| 2 | usage error / missing required option |
| 3 | upload completed but DFU verification was skipped or `dfu-util` is missing |
| 4 | valid board state but not migration-ready (for example `new_dfu`) |
| 130 | interrupted |

For V4, `--no-dfu-readback` still enumerates the DFU device and reports an
enumeration pass, not full loader integrity.  `--no-dfu-verify` returns 3.

## Build and test

Requires Microchip XC16 (the tree's defaults name 2.10), GNU Make, CMake,
Python 3.10+ and a native GCC-compatible C compiler.  The Makefile builds are
the tested entry point; retained MPLAB X project source lists are not
independently qualified.  No build/test target opens a serial port, USB
device or programmer.

```sh
python -m pip install -r Bootloaders/v3/host/requirements.txt
python -m pip install -e Bootloaders/firmware-upgrade/host
make -C Bootloaders "XC16=/path/to/xc16/bin/xc16-"
make -C Bootloaders test
make -C Bootloaders/firmware-upgrade all "XC16=/path/to/xc16/bin/xc16-"
make -C Bootloaders/firmware-upgrade test
```

On Windows use `mingw32-make` and, for example,
`"XC16=C:/Program Files (x86)/Microchip/MPLABXC16/v2.10/bin/xc16-"`.

Images and maps are `v3/build/bpv3-bootloader.{hex,elf,map}` and
`v4/build/bpv4-bootloader.{hex,elf,map}`.  The loaders and hosts treat
compiler warnings as errors.  The linked-image tests check reset/version/
configuration words, the loader/application windows and map bounds.  Tests
require fresh builds of both linked images; generated files stay under the
ignored `build/` directories.  `dfu-util` is external and is not installed by
these commands.

Fit gates are **1,016 PC units for V3 and 7,156 for V4**, not that many
physical bytes.  Two PC units hold one 24-bit instruction (three physical
bytes).  Do not silently expand a region to make a build fit.  PR #214's
final-head record uses 1,000/1,016 PC units on V3 and 3,870/7,156 on V4;
`QUALIFICATION.md` records an earlier 974/3,746 build and is a stale
intermediate snapshot.

| Test | Covers |
|---|---|
| `tests/test_images.py` | linked v3/v4 images: reset/version/config words, loader/application windows, map bounds |
| `tests/test_native.py` | production v4 DFU/EP0/detach state machines and host-generated capsules through production DFU; production flash paths with NVM stand-ins |
| `tests/test_p24qp.py` | production v3 assembly interpreter and host integration: identity, framing/escaping, range guards, write/readback/finalization, NVM faults |
| `tests/test_p24qp_host.py` | P24QP host regressions over in-memory serial fakes |
| `tests/test_p24qp_package.py` | wheel/sdist/installed CLI without the source tree |
| `tests/test_host.py` | strict HEX/YAML/image conversions, DFU suffix/CRC, protected ranges, upload verification |
| `tests/test_mcc_measurement.py` | offline map-unit fixtures for the fit record |
| `tests/test_bench_v4_dfu.py` | offline checks for the opt-in v4 DFU hardware harness |
| `firmware-upgrade/host/tests/` | migration framing, manifests, plans, source gate, P24QP/DFU readback, restore composition |
| `firmware-upgrade/updaters/v3/tests/` | V3 updater image/vector checks |

`tests/bench_v4_dfu.py` is opt-in and never runs under `make test`; it needs a
resident loader and can erase an application page.  It is not a substitute
for the documented flash procedure.

## Status

- **V4:** hardware-qualified on the tested board (PR #214).  The qualified
  scope includes Windows WinUSB binding, `$`/NORMAL/PGC-PGD entry, standard
  DFU download/upload/leave, repeated DFU cycles, two complete ds30 ->
  v5 -> application -> restore chains, and the corrected restore with both
  vector tables.  Limits: no native-Linux test, no power-loss atomicity in
  the loader-replacement or page-zero windows, and no full USB
  suspend-current claim.
- **V3:** build-only and **hardware-unverified**.  No v3 board is available;
  the assembly interpreter and image tests are not an electrical or UART
  timing model.
- Raw malformed EP0 control requests are native-test evidence, not a live
  USB-control-transfer claim.

The in-tree `Bootloaders/QUALIFICATION.md` and `Bootloaders/README.md` still
record the earlier production gate (V4 qualification pending, hashes
`c08da001...`/`18834de4...`).  They predate the final PR #214 head and are
not the current V4 status record; PR #214 is authoritative for the qualified
status and the production loader hashes.  See [release.md](release.md) for
the artifact table.

## Related docs

- [flashing.md](flashing.md) — application flash procedure.
- [building.md](building.md) — build and feature sets.
- [tooling.md](tooling.md) — host frontend and tooling.
- [tests.md](tests.md) — the firmware native-test inventory.
- [hardware/README.md](../../hardware/README.md) — board design files.
