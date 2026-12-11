# RP2040 multi-drop SWD end-to-end

**Status:** maintainer-facing bench procedure and recorded result for the v4
CMSIS-DAP v2 personality on a Dollatek RP2040.  The bench runs used SWD probe
images `6c263e88` (author) and `0a2ee79c` (audit-fixed image; Session 2 ran on
branch `80e9c1cb`).  Current build head is **`3614f611`**; a full re-run on the
merged image is **not recorded**.  The image identifiers are mapped in
[swd-verification.md §Family-image provenance](swd-verification.md#family-image-provenance).

This page covers the RP2040 multi-drop matrix: attach, both Cortex-M0+ cores,
halt/resume, CPUID, SRAM, hardware breakpoint, `SYSRESETREQ`, QSPI flash
dump/write/verify, a MicroPython boot, and the blank-bank restore.  SWO and
electrical nRESET were not wired on this board; they are proven on the
STM32F103RBT6 in [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md) and
[swd-swo-e2e.md](swd-swo-e2e.md).  Architecture is
[swd-architecture.md](swd-architecture.md).

## Hardware

| Item | Value |
|---|---|
| Probe | Bus Pirate v4, PIC24FJ256GB106 |
| Target | Dollatek RP2040, USB-powered, left in BOOTSEL |
| Wiring | BP `GND`-target `GND`, BP `CLK`-`SWCLK`, BP `MOSI`-`SWDIO` |
| Target power | target USB; the probe does not power it |
| nRESET | not wired; the RP2040 config uses `SYSRESETREQ` |
| SWO | not exposed on this board |

`+3V3` is left unconnected.  The RP2040 has its own regulator.  Only the Bus
Pirate drives SWDIO/SWCLK.

## Host tools

| Tool | Version | Use |
|---|---|---|
| OpenOCD 0.12.0 | 2023-01-14 build | discovery, debug, negative flash test |
| OpenOCD dev `eda6152` | `0.12.0+dev-snapshot (2026-12-05-15:10)` | flash probe, dump, write, verify |
| pyOCD | 0.46.1 | discovery, debug, flash dump/write/read-back |

OpenOCD dev must be built with `--enable-cmsis-dap` and, on MinGW,
`--disable-buspirate` (the Bus Pirate serial driver needs `termios.h`).  Run
it with its own `-s <tcl dir>`.

## Entry

1. Flash `Firmware/bpv4.hex` with the v4 DFU host path in
   [flashing.md](flashing.md); the board returns as CDC `04D8:FB00`.
2. Send 20 x `0x00` for `BBIO1`, then `0x0A`; the board becomes `04D8:FB01`
   (`Bus Pirate v4 CMSIS-DAP`).
3. On Windows bind `04D8:FB01` to WinUSB before the host tool opens it.

The entry sequence is the same one `cmsis_dap_battery.py --enter` performs.

## Test image and conversion

The target image was MicroPython v1.29.0 for the Raspberry Pi Pico.  Convert
the UF2 to a flat binary with the test helper:

```
python Firmware/tests/cmsis_dap_uf2.py \
  RPI_PICO-20260824-v1.29.0.uf2 RPI_PICO-20260824-v1.29.0.bin
```

Expected helper output:

```
base=0x10000000 size=340480 sha256=7ddec240b08086c06f35cafef3268bf36ab9102091aee6aa23fa1b1eeeeaa8bc
```

The helper validates the UF2 magic, family ID and payload bounds.  It is a test
program, not a production flasher.  Verify the SHA-256 before flashing.

## Procedure

### OpenOCD 0.12 discovery and debug

```
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" -c "adapter speed 1000" \
  -f target/rp2040.cfg \
  -c "init" -c "halt" -c "reg pc" -c "mdw 0xE000ED00 4" \
  -c "resume" -c "shutdown"
```

Both Cortex-M0+ cores are detected and halt/resume and CPUID reads pass.
`flash probe 0` fails on this board:

```
Error: Unknown flash device (ID 0x00184068)
```

OpenOCD 0.12 also rejects hardware breakpoints in SRAM (its FPB path caps the
address at `0x1FFFFFFE`).  Put the breakpoint in boot ROM instead: resume at
`0xEA` and break at `0xEC`, as the independent audit did.

### pyOCD dump, write, read-back and boot

```
python -m pyocd commander -t rp2040 -M halt \
  -c "savemem 0x10000000 0x200000 current.bin"
python -m pyocd commander -t rp2040 -M halt \
  -c "loadmem 0x10000000 RPI_PICO-20260824-v1.29.0.bin" -c "reset"
python -m pyocd commander -t rp2040 -M halt \
  -c "savemem 0x10000000 0x53200 readback.bin"
```

- Initial 2 MiB dump: all `0xFF` (blank).
- Write: 340,480 bytes.
- Source and read-back SHA-256 match the value above.
- After reset, OpenOCD reads PC inside the written image.
- Target USB CDC enumerates as `2E8A:0005`; a REPL command answers.

### OpenOCD dev flash probe, dump, write and verify

```
openocd -s <openocd-dev>/tcl \
  -f interface/cmsis-dap.cfg \
  -c "transport select swd" -c "adapter speed 1000" \
  -f target/rp2040.cfg \
  -c "init" -c "halt" \
  -c "flash probe 0" \
  -c "dump_image dump.bin 0x10000000 0x53200" \
  -c "flash write_image erase image.bin 0x10000000 bin" \
  -c "verify_image image.bin 0x10000000 bin" \
  -c "reset" -c "shutdown"
```

The flash is identified as **Boya BY25Q128AS**, ID `0x184068`, 16 MiB in 4,096
4 KiB sectors.  `flash write_image erase` and `verify_image` pass, and an
independent pyOCD read-back matches the source.

`dump_image` immediately after `flash probe 0` can return corrupted data on this
target.  Run the dump before `flash probe`, or after a normal boot.  For a
halted target in BOOTSEL, restore the XIP mapping with the ROM call below
before dumping.

## Restore the blank bank

Do not treat a BOOTSEL enumeration or a short-span verify as proof that the
whole bank is blank.  MicroPython can create LittleFS metadata outside the
image; the independent audit found sectors 160 and 161 nonblank on a board that
started in BOOTSEL, each with a `littlefs` signature.

With OpenOCD dev `eda6152`, confirm the intended board is attached, probe the
bank, enable command XIP through the RP2040 ROM API, and inventory the whole
bank **before** any erase:

```
openocd -s <openocd-dev>/tcl \
  -f interface/cmsis-dap.cfg \
  -c "transport select swd" -c "adapter speed 1000" \
  -f target/rp2040.cfg \
  -c "init" -c "halt" \
  -c "flash probe 0" \
  -c "rp2xxx rom_api_call CX" \
  -c "flash erase_check 0" -c "shutdown"
```

Erase the nonblank ranges with `flash erase_sector 0 FIRST LAST` (inclusive),
re-establish XIP with `rp2xxx rom_api_call CX`, and repeat `flash erase_check 0`
while halted.  Confirm it reports no `not erased` or `erase state unknown`
sectors.  Then `reset run` and verify USB returns as `2E8A:0003` (`RPI-RP2`).

A post-reset XIP dump is not a valid blank check: with blank flash the boot ROM
leaves XIP unavailable and `savemem` can read `0x00`.

## Recorded results

| Test | OpenOCD 0.12 | OpenOCD dev `eda6152` | pyOCD 0.46.1 |
|---|---|---|---|
| Probe discovery | PASS | PASS | PASS |
| Multi-drop RP2040 (DPIDR `0x0BC12477`, DLPIDR `0x00000001` / `0x10000001`) | PASS | PASS | PASS |
| Both cores / CPUID `0x410CC601` | PASS | PASS | PASS |
| Halt / resume | PASS | PASS | PASS |
| SRAM read/write | PASS | PASS | PASS |
| Hardware breakpoint | PASS (boot ROM) | PASS (boot ROM) | PASS |
| `SYSRESETREQ` to ROM `0xEA` | PASS | PASS | PASS |
| QSPI flash identify | FAIL (unknown ID) | PASS (Boya BY25Q128AS) | PASS |
| Flash dump | n/a | PASS (before probe) | PASS |
| Flash write/verify | FAIL | PASS | PASS |
| Boot written image | n/a | PASS (PC in image) | PASS |
| Target USB CDC / REPL | n/a | n/a | PASS (`2E8A:0005`) |
| Restore blank bank | n/a | PASS | PASS |

## Limits

- OpenOCD 0.12 can debug this board but cannot program its QSPI flash; use
  OpenOCD dev or pyOCD.
- No nRESET wire; reset is `SYSRESETREQ`.
- No SWO pad on the board; SWO is proven on the STM32F103RBT6.
- This board is a multi-drop reference, not a QFP64 socket target.  Rows in the
  result table are from the author run and the independent audit, not a rerun
  on the merged image.

## Reuse

- UF2 converter: `Firmware/tests/cmsis_dap_uf2.py`.
- No-target USB battery: `Firmware/tests/cmsis_dap_battery.py`.
- Native core test: `python Firmware/tests/test_cmsis_dap.py`.
- Scope helpers: `Firmware/tests/cmsis_dap_scope_*.py`,
  `Firmware/tests/cmsis_dap_pattern_gen.py`.
- STM32 counterpart: [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md).
- Audit record: [swd-verification.md](swd-verification.md).
