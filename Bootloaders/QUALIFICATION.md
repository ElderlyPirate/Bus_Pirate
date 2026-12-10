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

### V4 Preflight PASS; Backup Timeout Stops Flashing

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

**STOP:** no further target commands, erase, write, flash or DFU transfers are
issued after the timeout. No target flash contents are modified by this attempt.
This is a host execution-limit failure, not evidence that the production DFU
firmware fails. Windows binding/enumeration, DFU download/upload, application
return, physical entry paths, recovery and repeat cycles remain untested.

Fresh logs, the exact read-only helper and machine-readable stop record are
retained locally under ignored
`tests/build/dfu-hardware-20261210-132547/`. Do not treat this partial attempt
as a recoverable full-image backup. A complete, independently re-read backup,
hash and recovery material remain mandatory before any destructive operation.
Resume only with owner authorization; use a suitably long-lived, incrementally
persisted backup operation rather than repeating the timed-out foreground job.
