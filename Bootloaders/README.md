<!-- SPDX-License-Identifier: Apache-2.0 -->
# Bus Pirate Bootloaders 5.0

The maintained transports are V3 AN1157/P24QP serial and V4 USB DFU 1.1.
The old production loaders, host executable/source path, compatibility
handshakes and self-upgraders are removed, not retained as a fallback.
Install once through ICSP; there is no software cutover path.

| Component | Target | Host |
| --- | --- | --- |
| [v3](v3/README.md) | PIC24FJ64GA002, UART1 115200 | Historical P24QP Python 3 port, official GA002 YAML profile |
| [v4](v4/README.md) | PIC24FJ256GB106, DFU-mode EP0 | dfu-util 0.11, Windows/Linux |
| `host/` | Shared strict PIC24 HEX layer and V4 DFU image conversion | Python 3.10+ |
| `tests/` | Native/protocol/linked-image tests, no target access | Python, PyYAML, native GCC |

The application partitions, reset GOTO opcode `0x04`, entry signatures and
version words `0x0500` are unchanged. V3's obsolete `0xABF8` entry is erased.
No application-side edits or region enlargement accompany these transports.
YAML is host metadata, not P24QP's native INI format or a firmware geometry DB.

## Build And Offline Tests

Install XC16 2.10, Make, CMake, Python and a native GCC-compatible C compiler.
The Makefile builds are the tested entry point; MPLAB X project source lists
are retained. From the repository root:

```sh
python -m pip install -r Bootloaders/v3/host/requirements.txt
make -C Bootloaders "XC16=/path/to/xc16-"
make -C Bootloaders test
```

On Windows use `mingw32-make` and, for example,
`"XC16=C:/Program Files (x86)/Microchip/MPLABXC16/v2.10/bin/xc16-"`.
Build outputs/maps are `v3/build/bpv3-bootloader.{hex,elf,map}` and
`v4/build/bpv4-bootloader.{hex,elf,map}`. Compiler warnings are errors. Native
tests use `HOST_CC` if set, otherwise GCC, and never open ports/programmers.
Tests require fresh builds of both linked images.

Fit gates are **1,016 PC units for V3 and 7,156 for V4**, not that many
physical bytes. Two PC units hold one 24-bit instruction (three physical
bytes). Map tests enforce the existing allocation and version/config words.
Do not silently expand a region to make a build fit.

## Qualification Status

Production source, native/protocol tests and image tooling replace the size
prototypes. Prototypes and prior serial-loader bench results do not qualify
these new transports. **V3 is build-only and hardware-unverified.**

V4 preflight, complete twice-read backup, production install/independent
readback, Windows WinUSB enumeration and standard DFU download/upload pass.
**Application return after `dfu-util -R` fails** (`can't detach`, no application
device within 15 s). A subsequent owner-performed isolated cold boot succeeds:
COM6 `04D8:FB00`, firmware v9.0/build `cb650e1c`, responsive `HiZ>` CLI. This
demonstrates a bootable manifested image and normal cold-boot handoff, while
the earlier software DFU leave/reset failure remains unresolved. Further
entry/recovery/cycle and Linux hardware tests remain unqualified; this is not
a full release PASS.
Windows/Linux dfu-util 0.11 both validate the generated DFU suffix offline;
that is not a device interoperability result. See [QUALIFICATION.md](QUALIFICATION.md)
for the production fit/test record and the per-board READMEs for
protocol, entry, update, readback and recovery limitations.

Hardware gate, in order:

1. Clean-build production images, prove fixed-region fit and pass offline tests.
2. With the owner-confirmed XM64 wiring and **no PGC/PGD jumper**, run only
   `picprog.py ping`, `id` (expect `0x001019`), `linecheck`, `read-config`.
3. If linecheck fails or physical pin-1 orientation is ambiguous, stop and ask
   for a header photo. Required wiring: PA4->5/PGC, PA5->4/PGD, PA6->1/MCLR,
   GND->3/VSS; 2/VDD and 6 open. Both boards use their own USB supply.
4. Preserve a fresh full target image, hash, configuration and a verified
   recovery recipe before any erase/flash. Never substitute an old application
   HEX/hash or archived bench transcript for current target evidence.
5. Install only the production V4 loader; exercise standard DFU download,
   complete raw upload comparison, application return, interrupted/error
   recovery, repeated cycles and physical entry paths. Ask explicitly for
   physical reset/replug/wiring actions; never run ICSP with a strap fitted.

Page-zero erase/rewrite is not power-fail atomic on either fixed layout.
Retain an ICSP recovery programmer and known-good full image. If application
changes or repartitioning become necessary, stop and report rather than
changing the application under this workstream.

## Licenses

The combined components are not uniformly Apache-2.0. V3 retains inherited
GPLv3-or-later board/RTSP provenance; the historical Joseph Jezak P24QP host
and its shared HEX port retain GPLv2-or-later. The inherited V4 USB stack
retains Honken/JTR CC BY 3.0, board initialization retains CC0, and linker
scripts retain Microchip terms. New scoped contributions are Apache-2.0
where marked. See [NOTICE](NOTICE), `host/COPYING`, `v3/COPYING.txt`,
`v4/COPYING-USB.txt` and `../LICENSES/Apache-2.0.txt`.
