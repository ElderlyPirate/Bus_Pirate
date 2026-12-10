<!-- SPDX-License-Identifier: Apache-2.0 -->
# Bus Pirate v4 DFU Loader 5.0

PIC24FJ256GB106, USB DFU 1.1 on EP0 only, `04D8:FAFF`. This is a DFU-mode
interface (`FE/01/02`), not a runtime DFU interface or a serial device.
There is no CDC, ds30, old-host fallback, DfuSe address command or self-upgrader.
Install the production loader once through ICSP; retain ICSP recovery.

## Fixed Layout

All addresses are PIC program/table addresses; Intel HEX byte offsets are twice
these values. PC units are not physical flash bytes (two PC units = three bytes).

| Item | Address |
| --- | --- |
| Reset GOTO | `0x0000` -> `0x0400`, opcode `0x04` |
| IVT / AIVT | `0x0004` / `0x0104` |
| Loader code budget | `0x0400`..`0x1FF3`, 7,156 PC units |
| Version word | `0x1FF6` = `0x0500` |
| Application entry | `0x2000` |
| Protected configuration erase page | `0x2A800`..`0x2ABFF` |
| CONFIG3 / CONFIG2 / CONFIG1 | `0x2ABFA` / `0x2ABFC` / `0x2ABFE` |
| Persistent request flag / signature | RAM `0x47FA` / `0x47FC` |

CONFIG1/2 remain `0x3E7F` / `0x239E`. The 12 MHz primary crystal and DIV3 PLL
settings yield USB 48 MHz and FCY=16 MHz. There is no application repartition
or application-side change. NORMAL held, a PGC/PGD strap at reset, or the
existing signature/flag request forces residency. Otherwise a nonblank first
instruction at `0x2000` permits handoff. This presence guard is not a full-image
checksum at every boot. Handoff releases loader pull-ups, outputs and Timer1;
RB9 is the target supply enable, never an activity LED, and stays off.

## Standard DFU Host

Use `dfu-util` 0.11 on Windows or Linux, not a custom transport host. The DFU
serial is `BP4DFU50`, distinct from the old serial loader instance. Microsoft
OS 1.0 WCID descriptors advertise WinUSB; automatic Microsoft WinUSB binding
passes on the tested Windows 10 Home build 19045 host. If Windows caches an
old driver for this VID/PID,
bind **only the DFU instance**, not the application CDC device or XM64, to
WinUSB. Linux needs libusb and appropriate device permissions. No Windows
fwupd dependency exists. See ../README.md for qualification status.

From the repository root, with the loader resident:

```sh
python Bootloaders/host/dfu_image.py application.hex --output application.dfu
dfu-suffix -c application.dfu
dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -D application.dfu
dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -U readback.bin
python Bootloaders/host/dfu_image.py application.hex --verify-upload readback.bin
```

The download is destructive to application flash. Do not send an arbitrary
binary/HEX file directly to DFU. After verified manifestation, remove any
entry strap/release NORMAL. The intended software exit requests a USB reset
with `dfu-util ... -R`, appended to the final upload command. A USB bus reset
detected after successful manifestation requests PIC reset after a 100 ms
detach; a retained strap stays resident.

**Windows software DFU exit is not qualified:** the hardware test uploads
and verifies the complete application successfully, but `-R` prints
`can't detach` and no application appears within 15 s, despite process exit 0.
Do not equate a successful transfer/exit code with successful application
return. The original sequence stops at that failure without a fallback reset
or repair. A subsequently authorized owner-performed power cycle with the
XM64 signal leads disconnected boots the application on COM6 `04D8:FB00`,
firmware v9.0/build `cb650e1c`, with two responsive information queries and
`HiZ>` prompts. Normal cold-boot entry and a bootable manifested image are
therefore verified; the remaining issue is the earlier DFU leave/reset
transition, whose exact host/device/fixture cause is not yet isolated.
See ../QUALIFICATION.md for exact results, installed-image and recovery
details. No DfuSe-only `-s ...:leave`
workaround is used. **Never run ICSP with a PGC/PGD jumper fitted.** Ask the
owner explicitly for physical reset/replug/wiring changes.

## Download File Format

The standard DFU payload is an opaque sequence of 256-byte blocks; no DFU
protocol extension is used. `dfu_image.py` validates application HEX and emits:

| Block | Contents |
| --- | --- |
| 0 | `BP4D`, little-endian u16 row count at 4, u16 transfer size 256 at 6, CRC32 at 8, u16 target `0x1019` at 12, `FF` padding through 255 |
| 1..N | Canonical 64-instruction rows: low/high/upper/zero-phantom bytes; block 1 maps program address zero |
| File suffix | Standard 16-byte DFU 1.1 suffix, VID/PID/release and suffix CRC; stripped by dfu-util before transfer |

CRC32 is the standard reflected/zlib CRC of all N raw rows. N is 65..1,360.
The physical reset is normalized to GOTO `0x0400`; loader rows are canonical
erased placeholders, never writable. The configuration erase page is excluded;
config records in an application HEX are not programmed. Nonblank loader data,
other protected-page data, out-of-range addresses, invalid phantom bytes,
conflicting records, malformed checksums and blank application entry fail closed.

UPLOAD is deliberately **raw canonical flash, not the download file format**:
1,360 rows (348,160 bytes), loader region masked as erased, no metadata/suffix.
It ends with a standard short transfer. The verifier requires a complete upload
and compares vectors plus the input's declared/padded extent. It does not claim
that undeclared trailing flash was erased or substitute for an independent ICSP
dump. Convert the original application HEX for a new download; do not download
the raw upload as though it were a capsule.

## Write And Recovery Invariants

The metadata target, geometry and padding are checked before the first erase.
The entry page at `0x2000` is erased first; its first row is staged in RAM and
programmed/read back only after all blocks and CRC pass and manifestation
completes. Interrupted/error/aborted transfers cannot commit that entry. NVM
starts only after the GETSTATUS transfer's status ACK. Each row is checked
against loader/configuration windows and read back after programming. USB
reset/reconfiguration/ABORT discard pending jobs and partial control writes.
The OUT data stage has a 1 s deadline independent of USB SOF.

Page zero contains reset/IVT. Power loss during its erase/reset rewrite still
requires ICSP recovery; the fixed partition cannot make this window atomic.
There is no authenticity/signature check: CRC and readback detect corruption,
not an untrusted firmware publisher. Full USB suspend-current compliance is
not claimed; board-wide low-power sleep is not implemented.

Native tests execute production DFU, EP0 and RTSP code with hardware stand-ins,
including complete host-generated capsules across program-address banks. They
are not an electrical model or evidence of Windows driver/USB timing behavior.
The inherited USB stack retains CC BY 3.0 and board initialization retains CC0;
new DFU code/tables are Apache-2.0. See COPYING-USB.txt and ../NOTICE.
