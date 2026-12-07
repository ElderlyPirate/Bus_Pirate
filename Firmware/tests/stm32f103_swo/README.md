# STM32F103RBT6 SWO / ITM test image

This directory builds a minimal bare-metal STM32F103RBT6 image that emits
`BP-SWO-OK\r\n` on **ITM stimulus port 0** forever.  It is the target side of
the Bus Pirate CMSIS-DAP SWO end-to-end test.

It does not use a vendor HAL or libc.  At reset it:

- enables the AFIO clock and sets `SWJ_CFG = 010` (JTAG disabled, SWD enabled),
  which releases **PB3 / TRACESWO**;
- puts PB3 in floating-input mode;
- sets `DBGMCU_CR.TRACE_IOEN` and asynchronous trace mode;
- unlocks and enables ITM, enables stimulus port 0, and configures the TPIU
  for NRZ at 1 Mbaud from the 8 MHz HSI clock.

OpenOCD or pyOCD configures the same TPIU/ITM registers again through SWD, so
the debugger's selected baud rate wins.

## Build

The ARM GNU toolchain must be on `PATH`, or pass its prefix:

```sh
cd Firmware/tests/stm32f103_swo
make ARM_PREFIX=arm-none-eabi-
# -> stm32f103_swo.bin (576 bytes)
```

Windows/MSYS2 example:

```sh
export PATH="/c/msys64/ucrt64/bin:$PATH"
make ARM_PREFIX=arm-none-eabi-
```

## Wiring

| STM32F103RBT6 | LQFP-64 pin | Bus Pirate v4 |
|---|---:|---|
| `PB3` / `TRACESWO` | 55 | `MISO` / header pin 3 |
| `PA13` / `SWDIO` | 46 | `MOSI` / header pin 1 |
| `PA14` / `SWCLK` | 49 | `CLK` / header pin 2 |
| `GND` | — | `GND` / header pin 12 |

SWO is target → Bus Pirate only.  Keep the common ground and the SWD wiring.

## Flash and capture

```sh
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -f target/stm32f1x.cfg \
  -c "adapter speed 100" -c "reset_config none" \
  -c "init" -c "halt" \
  -c "flash write_image erase stm32f103_swo.bin 0x08000000 bin" \
  -c "verify_image stm32f103_swo.bin 0x08000000 bin" \
  -c "reset run" -c "sleep 200" -c "halt" \
  -c "mww 0xE0042004 0x00000020" \
  -c "tpiu config internal trace.bin uart 0 8000000 1000000" \
  -c "itm port 0 on" \
  -c "resume" -c "sleep 2000" -c "halt" -c "shutdown"
```

`trace.bin` then contains raw ITM 1-byte packets: `01 'B' 01 'P' ...`, which
decode to repeated `BP-SWO-OK\r\n` lines.  Use `2000000` instead of `1000000`
for the 2 Mbaud check.

## Restore

```sh
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -f target/stm32f1x.cfg \
  -c "adapter speed 100" -c "reset_config none" \
  -c "init" -c "halt" -c "flash probe 0" \
  -c "stm32f1x mass_erase 0" \
  -c "shutdown"
```

The full procedure and recorded results are in
[`docs/dev/swd-swo-e2e.md`](../../../docs/dev/swd-swo-e2e.md).
