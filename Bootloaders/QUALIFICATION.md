<!-- SPDX-License-Identifier: Apache-2.0 -->
# Production Transport Qualification

This record covers the new P24QP/DFU transports, not the retired serial loaders
or size prototypes. No application source or linker partition is changed.

## Clean Build And Fit

XC16 2.10, Windows, free compiler, Makefile builds after `make clean`.
`-Wall -Wextra -Werror` is enabled; V3 also makes assembler warnings fatal.

| Image | Code PC units / fixed budget | Physical code bytes | Map static data bytes | End of code allocation used |
| --- | --- | --- | --- | --- |
| V3 GA002 P24QP | 974 / 1,016 | 1,461 | 272 | `0xABCE` exclusive |
| V4 GB106 DFU | 3,746 / 7,156 | 5,619 | 708 | `0x12A2` exclusive |

V3 leaves 42 PC units; V4 leaves 3,410. These map program totals exclude fixed
reset/vector/version/configuration sections outside the code allocation.
Static-data totals exclude the separately reserved persistent entry flag/
signature window (six addressable bytes) and stack/alignment gaps. V3 links
its own startup without CRT/data-init. V4 includes XC16 startup/data-init and
the linked memcpy/memcmp runtime objects; see NOTICE for binary-license limits.

Linked-image tests assert the unchanged map budgets, reset GOTO opcode `0x04`,
version `0x0500`, configuration words and no application-region loader output.
V3 entry `0xA7FC`/`0xA7FE` and obsolete `0xABF8` are erased in the loader HEX.

Production HEX SHA-256 after this clean build:

```text
V3 c08da0018d7b43719fe47ba11cf9d8629941b8406cc9510317707cb4cd69a9f3
V4 18834de4cf4cd406ecfe9e97d93506e5b7043c9361ce5a830c42bd77c9275a8f
```

Maps/ELFs/HEX files and generated test fixtures stay in ignored `build/`
directories; the committed tests reproduce the range/fit checks.

## Offline Results

All **16 unittest groups pass on Windows and WSL2 Ubuntu/Linux**, using Python
3.13 on Windows and the distro Python on Linux, PyYAML and native GCC.

* Production EP0/DFU: 17,891 checks, including control completion before NVM,
  canceled/partial/oversized control writes, timeouts, descriptor/interface
  validation, bad metadata, wrong target, sequence/CRC/phantom/protected-range
  errors, blank entry rejection, upload termination and reset/ABORT recovery.
* Host-generated capsules through production DFU: 65, 513 and 1,360 rows;
  609, 5,145 and 13,720 checks respectively, including upload-equivalent raw
  flash comparison and both 64 KiB program-address bank crossings.
* Production RTSP code with native table/NVM stand-ins: 5,999 checks, covering
  all allowed rows, erase alignment, protected ranges, bank addressing,
  readback failures, WREN clearing and WRERR rejection.
* V3 assembly interpreter/host integration: seven groups covering identity,
  framing/escaping, range guards, writes/readback/finalization, cached commands,
  NVM faults, oversize/truncation fault paths, staged-entry invalidation, noise
  resynchronization and no-erase host preflight rejection.
* Shared HEX/YAML/image tooling: malformed/overlapping/cross-bank HEX, unsafe
  YAML/duplicate keys/types/geometry, suffix and payload CRC, protected ranges,
  phantom bytes, maximum extent and complete raw-upload verification.

The V3 interpreter does not model UART timing or the complete PIC instruction
set. V4 stand-ins do not simulate USB wiring/SIE timing, NVM silicon behavior,
or electrical power failures. These are not hardware PASS claims.

Windows dfu-util/dfu-suffix 0.11 (Scoop's hash-checked upstream binary archive)
and Linux 0.11 (Ubuntu `0.11-3build1`, locally extracted without a system
install) both accept the converter's generated standard DFU suffix, including
VID `04D8`, PID `FAFF`, bcdDevice `0500`, bcdDFU `0110` and CRC. No target USB
download/upload or Windows driver-binding result is implied by that check.

## Hardware Gate

**V3: hardware-unverified; no V3 board is available.**

### V4 Preflight PASS; Initial Backup Timeout

On 2026-12-10 the owner confirms the previously used wiring, with pins 2/VDD
and 6 open and **no PGC-PGD jumper fitted**. This clears the earlier physical
orientation/no-jumper hold. XM64 enumerates on COM9 as `1209:0002`.

The production DFU HEX is rechecked against the owner-authorized SHA-256
`18834de4cf4cd406ecfe9e97d93506e5b7043c9361ce5a830c42bd77c9275a8f`
before any programmer command. No size prototype is used.

| Preflight command | Observed result | Status |
| --- | --- | --- |
| `picprog.py --port COM9 ping` | Programmer alive | PASS |
| `picprog.py --port COM9 id` | DEVID `0x001019`, revision `0x00000004` | PASS |
| `picprog.py --port COM9 linecheck` | PGD pull-up/down `1/0`; MCLR `1/1` | PASS |
| `picprog.py --port COM9 read-config` | CW1 `0x3E7F`, CW2 `0x239E` | PASS |

The programmer holds the target in reset during the PGD pull test, so PGD
following its weak pulls is the expected high-impedance reading, not by itself
proof of a disconnected wire. The preceding correct device ID establishes
successful ICSP communication; MCLR reads externally high with either pull.
These observations do not constitute production DFU qualification.

A read-only backup helper uses the existing `picprog.Programmer.read_data`
API for the full program/configuration range `0x000000`..`0x02ABFE`, followed
by a planned second complete read comparison. **The host shell's 600,000 ms
execution limit terminates this attempt during its initial full read.** Its
last logged progress address is `0x028000`. No complete backup BIN/HEX or
backup-result/hash record is produced, and the second read is not reached.
No backup reader process remains after the timeout.

That attempt stops before any further target commands, erase, write, flash or
DFU transfers. No target flash contents are modified by the timed-out attempt.
This is a host execution-limit failure, not evidence that the production DFU
firmware fails. Windows binding/enumeration, DFU download/upload, application
return, physical entry paths, recovery and repeat cycles remain untested.

Fresh logs, the exact read-only helper and machine-readable stop record are
retained locally under ignored
`tests/build/dfu-hardware-20261210-132547/`. Do not treat this partial attempt
as a recoverable full-image backup. A complete, independently re-read backup,
hash and recovery material remain mandatory before any destructive operation.
The owner subsequently authorizes the resumable background retry recorded below,
with destructive work still gated on the complete backup and second read.

### Resumable Full Backup And Second Read: PASS

The owner-authorized retry runs on 2026-12-10, from 13:46:03 to 14:10:04
local time (UTC+01:00), using the existing `picprog.Programmer` read API and
the unchanged confirmed wiring/no-jumper state. The helper permits only ping,
read-ID, read-config and read-data commands; it has no permitted erase/write/
DFU operation. Each canonical row is fsynced and atomically saved with its
program address and SHA-256 before the progress manifest is updated.

| Backup gate | Verified result |
| --- | --- |
| Exact program range | `0x000000`..`0x02ABFE`, exclusive end `0x02AC00` |
| Coverage | 1,368 rows, each 128 PC units / 256 canonical bytes |
| Complete BIN | 350,208 bytes, including reset, loader, app and configuration |
| First-read gaps | None |
| Second full read | All 1,368 independently read rows match the first read |
| Comparison gaps | None |
| Identity/config checks | All 32 records retain ID `0x001019`, revision 4, CW1/CW2 `0x3E7F`/`0x239E` |
| Backup HEX validation | Strict parser roundtrip exactly matches every BIN byte |

Fresh original target SHA-256:

```text
BIN 8f2d963a057bde3a9d9fda18eff2609429a5ff787ac5c54ee6930f9b67c25eb9
HEX 489031edc9deda8b00eff8d745eaf2965dd6f7bcc473f390eec53b150df0f945
```

The second-read worker initially stops on a **local Windows metadata error**:
`[WinError 5] Access is denied` replacing `manifest.json.tmp` with
`manifest.json`. At that point all 1,368 first-read rows and 124 matching
comparison rows are durable (the last committed manifest lists 123). No target
read failure, mismatch or identity/config change is reported. The error record
and pending checkpoint are preserved. A bounded retry for local file replacement
is added to the ignored helper; it never retries a target transaction. Offline
tests cover transient and persistent local errors. The owner-requested resume
validates existing row hashes and continues from the 124 saved comparison rows.
The foreground monitor stays attached until the worker exits successfully;
no background reader remains at the successful backup gate.

All 2,736 persisted first/comparison row files are then independently checked
locally against the assembled BIN and their manifest hashes. Complete BIN/HEX,
the row manifest, existing programmer host, reference programmer firmware HEX,
the hash-checked production loader and a recovery recipe are preserved under
ignored `tests/build/dfu-hardware-20261210-132547/recovery-material/`. The source
programmer HEX hash is not claimed to be a dump of the running XM64 firmware.

A separate application HEX/DFU is packaged from this fresh backup, excluding
the old loader and protected configuration page. No application source is
edited, rebuilt, shrunk or repartitioned. Its full 1,360-row capsule passes
13,720 checks through the native production DFU harness and dfu-suffix 0.11
validation before any target download. These are offline checks only.

The mandatory backup/hash/second-read/recovery-material gate now passes.
Only after that gate passes does the authorized production installation below
begin. The original size prototypes are never flashed.

### V4 Production DFU Hardware: Partial PASS; Application Return FAIL

Test host: Microsoft Windows 10 Home `10.0.19045` (build 19045), dfu-util 0.11,
libusb `1.0.24 (11650)`. The installed production HEX is exactly SHA-256
`18834de4cf4cd406ecfe9e97d93506e5b7043c9361ce5a830c42bd77c9275a8f`.
No production firmware or application source is changed for these tests.

The existing XM64 `picprog.py` engine performs full erase including config,
then writes the canonical BIN conversion of that production HEX with
`--no-erase --verify`: **36 programmed chunks**, 1,332 wholly blank chunks
skipped, 13.5 s programming time, host verification PASS. An additional,
independent read compares all **80 rows** in `0x0000`..`0x23FF` and
`0x2A800`..`0x2ABFF` against the installed production image. This includes
reset/IVT, every loader row and unused gap, version `0x0500`, the blank first
application erase page, and the complete configuration page. ID/revision and
CW1/CW2 still match `0x001019`/4 and `0x3E7F`/`0x239E`.

The existing programmer `linecheck` is then used for its MCLR-low/release
pulse, without sending an ICSP entry key afterwards, before USB testing.
Its readings remain PGD `1/0`, MCLR `1/1`. This uses the existing programmer
command; no XM64 firmware or replacement reset engine is installed. No physical
button, jumper, signal-lead or USB-power change is inferred from this step.

| Hardware check | Observed result |
| --- | --- |
| Windows DFU enumeration | PASS: `04D8:FAFF`, bcdDevice `0500`, serial `BP4DFU50`, interface 0 / alternate 0 |
| Automatic Windows binding | PASS: class `USBDevice`, product `DFU`, Microsoft `WINUSB`, problem code 0; no manual driver installation |
| Standard DFU discovery | PASS: dfu-util reports DFU version `0110` and transfer size 256 |
| Blank-app full UPLOAD | PASS: 348,160 bytes exactly match the installed image with loader masking |
| Fresh original application DNLOAD | PASS: 348,416 wire bytes (metadata plus 1,360 raw rows); 84.632 s; status 0, `dfuMANIFEST` -> `dfuIDLE` |
| Full application UPLOAD comparison | PASS: 348,160 bytes / all 1,360 rows match the fresh backup-derived application, vectors and padded extent |
| Repeated UPLOAD with explicit `-R` | UPLOAD still matches all 1,360 rows; command exits 0 but prints `can't detach` |
| Application return after `-R` | **FAIL:** no `04D8:FB00` application serial port appears within the 15 s observation window |

The downloaded application comes only from the fresh complete, twice-read
original target backup, not an archived application HEX or earlier bench hash.
Its packaged HEX/DFU SHA-256 values are:

```text
Application HEX ef641bbcf19d57ec420f481dc4101cecceb62f7691ec7d2b02290973fa1a8256
DFU capsule     43b5ff39dfd0f2e1f8a353fbbeed863f3b7e474a8ad11fdae58b232a9b546d52
Raw UPLOAD      70a684f79df7bb2f2de42476336a25058f1472fc67c1034a23073b3fcb339ba3
```

Only standard `dfu-util -a 0 -D`, `-U`, and explicit `-R` are used; no
DfuSe-only command or custom USB transport host is used. The complete raw
upload is separate from the download capsule and has no metadata/suffix.
Loader bytes are masked by UPLOAD, so that comparison is **not** a post-DFU
independent ICSP verification of the protected loader or configuration page;
the 80-row independent verification above occurs before the DFU downloads.

After the failed application-return check, local Windows PnP metadata still
shows `USB\VID_04D8&PID_FAFF\BP4DFU50`, product `DFU`, status OK. There is no
application banner/CLI result. The exact failing command is:

```sh
dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -U readback.bin -R
```

Its exit code 0 is **not** treated as successful application return. The
hardware observations do not establish whether the remaining fault is in
host reset delivery, device reset/entry behavior, or another handoff condition.
Do not label the verified application contents corrupt or claim a root cause
from the warning alone.

**STOP:** no further target ICSP command, DFU transfer, fallback reset,
power-cycle or repair is attempted after the failure. No background worker
remains running. The production DFU loader and the upload-verified original
application are installed; the complete original full-image recovery bundle
is retained. Application operation, firmware-request entry, physical NORMAL/
PGC-PGD entry, negative-transfer/recovery tests, repeat cycles, Linux USB
hardware transfers and post-DFU independent ICSP reread remain unqualified.

Exact commands, transcripts, saved uploads, installed row readbacks and the
machine-readable stop record `22-hardware-result.json` are under ignored
`tests/build/dfu-hardware-20261210-132547/`. Further reset/handoff investigation
requires owner direction; ask explicitly for any physical wiring/reset/replug
action and never run ICSP with a PGC-PGD jumper fitted.

Per the owner's freeze, no PR title/body edit accompanies these results.
Results are recorded only in this file and same-branch commits. MCC/V3 work
remains separately checkpointed while this V4 hardware stop is reported.

### V4 Isolated Cold Boot: Application PASS

On 2026-12-10 the owner performs the requested physical diagnostic and reports:
XM64 and BPv4 have always used their own separate USB supplies; XM64 PA4/PGC,
PA5/PGD and PA6/MCLR are disconnected from the BPv4 ICSP header; GND remains
connected; and BPv4 has been power-cycled. Separate power is not a new change
introduced by this test. The agent neither reconnects ICSP nor issues a reset,
ICSP, erase, flash or DFU-transfer command during this observation.

USB/serial observations run from 14:35:37 to 14:35:47 local time (UTC+01:00):

| Read-only check | Observed result |
| --- | --- |
| Present USB device before opening serial | Application `04D8:FB00`, serial `00000001`, COM6, status OK |
| Present DFU instance | None: no `04D8:FAFF` / `BP4DFU50` instance in the present-device list |
| Board banner | `Bus Pirate v4` |
| Firmware banner/version/build | `ElderlyPirate Firmware v9.0 - goo.gl/gCzQnW - cb650e1c` |
| Application-reported device/revision | `DEVID:0x1019 REVID:0x0004 (24FJ256GB106 A6)` |
| CLI prompt | `HiZ>` |
| Continued response | Two separate `i` information queries both return the banner and `HiZ>`, with a three-second idle interval after the first response read |
| Present USB device after closing serial | Same application instance on COM6; no present DFU instance |

The serial port is opened at 115200 baud. The only transmitted CLI bytes are
an empty carriage-return line and two `i\r` read-only information requests.
The application is already enumerated **before** the serial port is opened.
COM9/XM64 is merely listed by USB/COM enumeration and is never opened.
This verifies basic application startup/CLI responsiveness, not all firmware
features or operating modes. The observed `cb650e1c` build comes from this
live transcript, not the earlier archived application-upload claims.

**Conclusion:** the successfully manifested image is persistent and bootable,
and the bootloader's normal cold-boot application-entry path works under the
owner-confirmed isolated fixture. The remaining observed failure is the prior
software DFU detach/leave/reset transition, **not a persistent application-entry
or successful-update manifestation failure**. The earlier `dfu-util -R`
application-return failure is not relabeled PASS and no firmware fix is made.
Because signal disconnection and power cycling occur together, this observation
does not distinguish host reset delivery from device leave/reset handling or
the previously connected programmer/entry-pin conditions. That finer root
cause remains unresolved; negative-manifestation/recovery cases, software
entry/leave cycles and Linux hardware transfers remain unqualified.

Raw serial bytes, decoded transcript, USB snapshot and machine-readable result
are preserved under ignored
`tests/build/dfu-hardware-20261210-132547/cold-boot-20261210-143537/`.
Raw transcript SHA-256:

```text
56022793d33ac3921371cac5bcdeb51a765512feeea7d70d14968a1682712c48
```

No repair, reflash, DFU re-entry, ICSP reconnection or additional physical
action follows this observation. The board remains observed as the application.
Production/application sources and the frozen PR title/body are unchanged.
