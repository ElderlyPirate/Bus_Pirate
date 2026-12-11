# Flashing the firmware

**Status:** maintainer-facing.  Derived from the firmware `$` entry, the v3
P24QP host (`Bootloaders/v3/host/p24qp.py`), the v4 DFU sources and
descriptors, `Bootloaders/host/dfu_image.py`, and the external `dfu-util`
host.

This page covers getting a built application image onto a real Bus Pirate v3
or v4: entering the loader, identifying the device, running the current host
tool, and checking the result.  How to build the image is
[building.md](building.md); loader installation, migration and recovery are
[bootloaders.md](bootloaders.md).  The combined v9.0 image and its recorded
build head are in [release.md](release.md) §Current combined image.

## Current image

The application images are built at **`3614f611`** with the command-line
Makefile.  The application is **v9.0** and the bootloaders remain **5.0** on
both boards.  The default v4 image includes the CMSIS-DAP v2 SWD/SWO
personality; the v3 image does not.

**Status per board:** the **v4 loader path is hardware-qualified** on the
tested board (PR #214); the **v3 loader is build-only and
hardware-unverified**.  The combined application image at `3614f611` is a
build/native record, not a full bench requalification.  See
[bootloaders.md](bootloaders.md) §Status.

## Scope

- **In:** loader entry on v3 and v4; device identification; the v3 P24QP and
  v4 DFU application-flash commands; the post-flash check; drivers and port
  permissions; recovery pointers.
- **Out:** the loader build, ICSP installation, loader migration and the
  restore composer ([bootloaders.md](bootloaders.md)); the terminal prompt
  ([docs/generic/](../generic/README.md)).

## The flashing model

Both boards run a resident loader.  The application firmware can hand control
to it with the `$` command, and the board also enters the loader by hardware.
The host tools are **not** the retired `pirate-loader`.

| | v3 | v4 |
|---|---|---|
| loader | AN1157/P24QP (`Bootloaders/v3/`) | USB DFU 1.1 (`Bootloaders/v4/`) |
| physical link | UART1 through FTDI, `0403:6001`, 115200 8N1 | USB DFU on EP0, `04D8:FAFF` |
| serial port | yes, the FTDI port | **no** COM/ttyACM port |
| `$` entry | yes, current 5.0 loader | yes, current 5.0 loader |
| hardware entry | PGC/PGD jumper + power-cycle | NORMAL button (PGC/PGD strap as fallback) |
| host | `p24qp.py` | `dfu_image.py` + `dfu-util` 0.11 |
| restart | `--auto` requests reset; otherwise power-cycle | `dfu-util ... -R` |
| line speed | fixed 115200 8N1 | not applicable to DFU control transfers |

The loaders are independent of the application revision.  The current
application is v9.0 on both boards and the current loader is 5.0 on both.

## Entering the bootloader

Use the firmware **`$`** command as the normal route when the application is
running and the prompt is available.  The hardware routes are the recovery
route when the application is blank, corrupt or missing, or when an older v3
loader does not understand `$`.

### Firmware `$` command

At the normal prompt (`HiZ>`), type `$`.  The firmware prints
`Are you sure? `, reads exactly one byte, echoes it, and accepts only `y` or
`Y`; any other byte cancels and the prompt returns.  A `y` prints
`BOOTLOADER`, waits 100 ms, runs the board reset, and resets the CPU.  On the
way in it sets a persistent flag so the loader skips its entry test and stays
resident.

- **v4:** the flag lives at RAM `0x47FA`; the DFU loader reads it in
  `main()`.  The application signature is at RAM `0x47FC`.
- **v3:** the flag lives at RAM `0x27FA`; the P24QP loader reads it at reset.
  The application signature is at RAM `0x27FC`.  The flag exists in the
  current **5.0** loader; older v3 4.1/4.3 loaders do not have it, so `$`
  cannot work there (use the jumper).

`$` is also the way out for a tool that holds the port: a SUMP session that
receives the `$` byte **leaves the analyzer and returns to the terminal in
HiZ** (the same exit as `0x0F` and `#`).  It does **not** enter the loader
from inside SUMP.  To continue into the loader, let the prompt come back and
type `$` there.

### Hardware entry

- **v3 (PGC/PGD jumper):** with the board unpowered, connect the **PGC and
  PGD pins** with a jumper, then apply power.  The P24QP loader drives PGD
  low, holds PGC as an input with its internal pull-up, and samples PGC; the
  jumper pulls PGC low and selects the loader.  **No external pull-up is
  required** — the loader enables the internal one.  Remove the jumper after
  flashing.
- **v4 (NORMAL button):** holding the **NORMAL button** while the board
  powers up enters the loader.  The v4 loader also honours a PGC/PGD strap.
  **No external pull-up is required** for either entry: the loader
  configures the button/strap inputs with internal pull-ups, then releases
  them when it hands control to the application.
- **Blank v4 application:** the loader checks the low 16 bits and high byte of
  the first application instruction at `0x2000`.  An erased instruction keeps
  the board in the loader; a corrupt non-erased instruction still passes that
  presence check and can be jumped into.  Use NORMAL or the PGC/PGD strap on
  a blank or suspect board.

Either way, **close the terminal application before flashing.**  On v3 the
loader and the host share the serial port.  On v4 the application's serial
device disappears when the board re-enumerates as DFU, but close the terminal
first so it does not reopen the port after the application returns.  With
`screen`, for example, detach with `Ctrl+a d`.

**Power:** the Bus Pirate is powered normally over its own USB link.  Do not
power the board from an external supply and the USB cable at the same time,
and never drive the header rails from an external source while the on-board
supply is on.  On v4 the loader keeps the target supply enable (`RB9`) off; it
is not an activity LED.

## Host tools

No in-repo host tool is built with CMake and no `pirate-loader` binary is used
or shipped.

- **v3:** `Bootloaders/v3/host/p24qp.py`, a Python 3.10+ P24QP host.  Install
  its dependencies with
  `python -m pip install -r Bootloaders/v3/host/requirements.txt` (pyserial
  and PyYAML).  The optional package entry point is `p24qp`.
- **v4:** `Bootloaders/host/dfu_image.py` converts an application HEX to the
  DFU 1.1 capsule and verifies a raw upload.  It runs from the repository
  without installation.  The transport is the external **`dfu-util` 0.11**
  (with `dfu-suffix` from the same package).

## v3 flash (P24QP)

```sh
python Bootloaders/v3/host/p24qp.py --serial COMx --info
python Bootloaders/v3/host/p24qp.py --serial COMx --auto Firmware/bpv3.hex
```

`--auto` validates the complete HEX, erases the application pages, writes
each row, reads it back, commits the relocated entry and requests reset.  Use
`--write` instead of `--auto` to perform the same verified update but stay
resident.  `--info` reads `RD_VER` and prints the loader revision and DEVID.
The host refuses anything other than `RD_VER` = `00 02 00 05`, so an old
ds30 loader is not silently written.

The v3 UART is fixed at **115200 8N1**; the host sets that rate.  There is no
autobaud and no host-side speed option.

Other options and modes:

| Option | Effect |
|---|---|
| `--info` | read and print loader revision and DEVID; no write |
| `--auto HEX` | verified update, then request reset |
| `--write HEX` | verified update, stay resident |
| `--read HEX` | reconstruct an application HEX from flash |
| `--erase` | erase application pages, never the loader/config page |
| `--reset` | send the reset command |
| `--config PATH` | alternate host YAML device metadata |

A successful write prints
`Write and independent serial readback passed`.  A configuration change in
the HEX is rejected before erase and requires ICSP.  The host does not retry
NVM writes.

## v4 flash (DFU)

Build the capsule, check the suffix, then download it:

```sh
python Bootloaders/host/dfu_image.py Firmware/bpv4.hex --output Firmware/bpv4.dfu
dfu-suffix -c Firmware/bpv4.dfu
dfu-util -l
dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -D Firmware/bpv4.dfu
```

`dfu-util -l` identifies the loader by `04d8:faff`, `ver=0500` and serial
`BP4DFU50`.  `-a 0` selects the single DFU alt setting.  Do not use the
DfuSe-only `-s ...:leave` option.  The download is destructive to application
flash; do not send an arbitrary binary or HEX file directly to DFU.

Verify manifest and application return:

```sh
dfu-util -d ,04d8:faff -S BP4DFU50 -a 0 -U readback.bin
python Bootloaders/host/dfu_image.py Firmware/bpv4.hex --verify-upload readback.bin
```

The raw upload must be the complete 348,160-byte application region.  The
verifier compares reset/vectors and the declared/padded application extent;
it is not an ICSP dump and cannot prove undeclared trailing flash.

Append `-R` to the download or upload command (or run a separate
`dfu-util ... -R`) to request a USB reset.  A reset after successful
manifestation detaches for 100 ms and resets the PIC; a retained entry strap
stays resident.

## Find the device after entry

| | v3 | v4 |
|---|---|---|
| what appears | the same FTDI serial port | a USB DFU device, **not** a COM/ttyACM port |
| Windows | same `COM<n>` | not under Ports; `dfu-util -l` |
| Linux | same `/dev/ttyUSB*` | libusb device; `dfu-util -l` |
| tool | `p24qp.py --serial ...` | `dfu-util -d ,04d8:faff -S BP4DFU50` |

`bp ports` is a **pyserial** lister.  It cannot see the current v4 DFU device
and must not be used to find it.  The `04D8:FAFF` marker in `bp ports` means
the **retired ds30 CDC loader**, which was a serial device; the current DFU
loader shares the VID:PID but is a different USB class.  When using
`dfu-util -l`, match all three fields `04d8:faff`, `ver=0500` and serial
`BP4DFU50`; do not select a `04d8:fb00` application device.

| `bp ports` marker | Meaning |
|---|---|
| `04D8:FB00` | v4 application (CDC serial) |
| `0403:6001` | FTDI bridge; a v3 may use it, not unique |
| `04D8:FAFF` | old ds30 CDC loader only; not the current DFU device |

## Verify the flash

1. Power-cycle the board (remove any entry jumper or release NORMAL first).
2. Open the serial port at **115200 8N1** and press Enter; the prompt appears
   (default `HiZ>`).  On v4 this is the application's CDC port again and may
   be a different number from any port seen earlier.
3. Type `i`: the banner shows the hardware version, firmware version and the
   build hash (`3614f611` for this image), the mode list, and the device
   ID/rev.  On v3 it also prints the stored bootloader version
   (`Bootloader v5.0`); v4 does not print a loader version in `i`.

A stale or mismatched image shows the wrong firmware version in step 3.  No
separate checksum tool is shipped for the application image.

## ICSP recovery

A loader write, a corrupt loader or a page-zero failure needs a hardware
programmer.  The current qualification route uses the XM64 `picprog.py`
commands (`ping`, `id`, `linecheck`, `read-config`) and the V4 restore
composer.  The ownership rule, the `0x04C8` vector defect and the corrected
restore hash are in [bootloaders.md](bootloaders.md) §Updating, migrating and
recovering a loader.  A Pickit2 `pk2cmd` route is an alternative; its exact
switch set is **unverified** here.

## Drivers and permissions

- **v3** uses its FTDI bridge (`0403:6001`), normally with the FTDI virtual
  COM port driver.
- **v4 application** enumerates as USB CDC (`04D8:FB00`) and is normally
  served by the in-box USB serial driver.
- **v4 DFU loader** is `04D8:FAFF` in DFU mode.  Windows uses WinUSB; the
  qualified test auto-bound the DFU instance.  If Windows caches an old
  driver for this VID:PID, bind **only the DFU instance**, not the
  application CDC device or XM64.  Linux needs libusb and appropriate device
  permissions.
- The project ships `contrib/98-buspirate.rules`, which matches the v3 FTDI
  PID (`0403:6001`) and the v4 application PID (`04D8:FB00`) and creates
  `/dev/buspirate`.  It does **not** match the DFU loader, so no
  `/dev/buspirate` appears while the board is in DFU; use `dfu-util`.
- **Unverified / out of scope:** per-operating-system driver installation
  steps are not documented in this repository.  Confirm against the current
  OS.

## Edge cases and failure modes

### Entry

| Trigger | Symptom | Behaviour / recovery |
|---|---|---|
| `$` answered with anything but `y`/`Y` | prompt returns, no reset | byte is echoed; run `$` again with `y` |
| v3 old 4.1/4.3 loader | `$` returns to the application | old loader lacks the flag; use the jumper |
| v3 loader entered with the jumper fitted | reset returns to the loader | remove the jumper; reset again |

### Device and port

| Trigger | Symptom | Behaviour / recovery |
|---|---|---|
| v4 loader entered from the terminal | application port disappears | DFU device; use `dfu-util -l` |
| `bp ports` used to find the v4 loader | no DFU entry | serial-only lister; use `dfu-util -l` |
| terminal still holds the v3 serial port | open/write failure | close it; detach `screen` with `Ctrl+a d` |
| `dfu-util` not installed | command not found | install dfu-util/dfu-suffix 0.11 |

### Write and verify

| Trigger | Symptom | Behaviour / recovery |
|---|---|---|
| v4 application blank or corrupt | stays in the loader | use NORMAL/strap; write a valid image |
| v4 DFU transfer interrupted | 1 s OUT deadline; DFU error | restart; entry not committed |
| v3 row reaches the running loader | command rejected (`0xFF`) | last safe row `0xA780`; smaller image |
| `dfu-util -U` readback short | verifier rejects | upload must be 348,160 bytes |
| configuration change in a v3 HEX | host rejects before erase | configuration writes need ICSP |
| v4 download without a valid capsule | block header/CRC rejected | regenerate; do not send HEX |

## Verification

The page is derived from the sources named above.  The v4 loader path is
hardware-qualified on the tested board per PR #214; the v3 path is
build/host evidence only.  The `pk2cmd` switch set remains **unverified**.

## Limits & out of scope

- Application flash only; loader update, migration and ICSP recovery are in
  [bootloaders.md](bootloaders.md).
- The current host path is `p24qp.py` for v3 and `dfu_image.py` plus
  `dfu-util` 0.11 for v4.  Other programmers are out of scope except the
  Pickit2 and XM64 ICSP recovery routes named above.
- v3 hardware behaviour is source-derived; v3 is not verified on hardware.

## Credits

The original bootloader-entry correction — quit the terminal before flashing,
and the `$`/bootloader-version caveat — came from Tom Jennings (`tomwj`,
commit `e6eaaf29` on his fork).  The rewritten flashing and bootloader pages
retain that correction.
