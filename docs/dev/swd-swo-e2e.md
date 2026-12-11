# CMSIS-DAP SWO / TRACESWO end-to-end

**Status:** maintainer-facing bench procedure and recorded result.  SWO NRZ was
added on SWD probe image `9c1e9ddc` (author); the independent audit ran on the
audit-fixed image `0a2ee79c`.  Current build head is **`3614f611`**; a full
re-run on the merged image is **not recorded**.  The image identifiers are
mapped in
[swd-verification.md §Family-image provenance](swd-verification.md#family-image-provenance).

The v4 CMSIS-DAP personality captures **SWO NRZ** (ITM trace) on `MISO`/`RD3`
and exposes the CMSIS-DAP `DAP_SWO_*` command surface.  A bare-metal
STM32F103RBT6 image emits ITM text on PB3/TRACESWO; OpenOCD captures it at
**1 Mbaud** and **2 Mbaud**.  The raw packets decode to repeated
`BP-SWO-OK\r\n`.  Architecture is [swd-architecture.md](swd-architecture.md);
the command bytes are in
[../programmers/cmsis_dap/swo.md](../programmers/cmsis_dap/swo.md).

## Wiring

| STM32F103RBT6 | LQFP-64 pin | Bus Pirate v4 | Header pin |
|---|---:|---|---:|
| `PB3` / `TRACESWO` | 55 | `MISO` / `RD3` | 3 |
| `PA13` / `SWDIO` | 46 | `MOSI` | 1 |
| `PA14` / `SWCLK` | 49 | `CLK` | 2 |
| `GND` | - | `GND` | 12 |

- SWO is **target to Bus Pirate only**; the probe never drives `MISO`.
- Common ground and the normal SWD wires are mandatory.
- The target is powered separately; the probe does not power it.
- Both sides are 3.3 V logic.  Do not drive more than 3.3 V into `MISO`.
- nRESET is not needed for the SWO test.

PB3 is JTDO after reset.  The target image must set `AFIO_MAPR.SWJ_CFG = 010`
(JTAG disabled, SWD enabled) and `DBGMCU_CR.TRACE_IOEN = 1` with asynchronous
trace before ITM output reaches PB3.  `DBGMCU_CR` is writable only while a
debugger has set `DHCSR.C_DEBUGEN`; OpenOCD does that when it attaches.

## Probe implementation

| Layer | Location | Behaviour |
|---|---|---|
| Command surface | `Firmware/programmer_cmsis_dap/dap_swo.c` | `DAP_SWO_Transport`, `Mode`, `Baudrate`, `Control`, `Status`, `Data`, `ExtendedStatus`, `DAP_Info(SWO_BUF_SIZE)` |
| Capture hardware | `Firmware/programmer_cmsis_dap/dap_swo_hw.c` | UART2 receiver on `MISO`/`RD3`, 8N1 NRZ |
| UART2 takeover | `Firmware/protocol_uart/uart2.c` | `uart2_swo_start()` / `uart2_swo_stop()`: RX-only, leaves UART2 TX and the SWDIO/MOSI PPS output alone |
| Ring | `dap_swo.c` | 512 usable bytes, 16-bit read/write cursors, sticky stream-error and overrun flags |

`DAP_Info(Capabilities)` reports `DAP_CAP_SWD` (`0x01`), `DAP_CAP_SWO_UART`
(`0x04`) and the atomic-command bit (`0x10`): `0x15`.  `DAP_Info(SWO_BUF_SIZE)`
returns 512.

Status bits follow CMSIS-DAP:

| Bit | Meaning |
|---|---|
| `0x01` | capture active |
| `0x40` | trace stream error (UART framing or parity) |
| `0x80` | trace buffer overrun (ring full or UART OERR) |

`DAP_SWO_Baudrate` returns the actual rate from the 16 MHz UART clock; 1,000,000
and 2,000,000 are exact.  Only the synchronous `DAP_SWO_Data` transport is
implemented.  Manchester mode and the WinUSB streaming transport are rejected
with `DAP_ERROR`.

## Target test image

`Firmware/tests/stm32f103_swo/` builds a 576-byte bare-metal image:

- initial SP `0x20005000`, reset vector at `0x08000100`;
- releases PB3 with `SWJ_CFG = 010`;
- sets `DBGMCU_CR.TRACE_IOEN` and asynchronous trace;
- unlocks ITM, enables stimulus port 0 and writes `BP-SWO-OK\r\n` forever;
- programs TPIU NRZ and a 1 Mbaud divisor from the 8 MHz HSI clock.

Build it with an ARM GNU toolchain:

```
cd Firmware/tests/stm32f103_swo
make ARM_PREFIX=arm-none-eabi-
# -> stm32f103_swo.bin
```

OpenOCD configures the same TPIU/ITM registers through SWD, so the
host-selected baud rate wins.

## Flash and capture

```
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -f target/stm32f1x.cfg \
  -c "adapter speed 100" -c "reset_config none" \
  -c "init" -c "halt" \
  -c "flash probe 0" \
  -c "flash write_image erase stm32f103_swo.bin 0x08000000 bin" \
  -c "verify_image stm32f103_swo.bin 0x08000000 bin" \
  -c "reset run" -c "sleep 200" -c "halt" \
  -c "mww 0xE0042004 0x00000020" \
  -c "tpiu config internal trace.bin uart 0 8000000 1000000" \
  -c "itm port 0 on" \
  -c "resume" -c "sleep 2000" -c "halt" \
  -c "shutdown"
```

The `mww 0xE0042004 0x20` line is a belt-and-braces `DBGMCU_CR` write.  The
target image already sets it when `C_DEBUGEN` is present; writing it from
OpenOCD makes the test independent of how the image was started.

`tpiu config` is the deprecated OpenOCD spelling; 0.12.0 and dev `eda6152`
both accept it.  Use `2000000` instead of `1000000` for the 2 Mbaud capture.

## Decode the capture

The capture file is raw SWO data.  Decode the one-byte ITM packets with:

```python
from pathlib import Path
data = Path("trace.bin").read_bytes()
out = bytearray()
i = 0
while i < len(data):
    header = data[i]
    i += 1
    if header == 0x01:          # one-byte ITM stimulus packet
        out.append(data[i])
        i += 1
    elif header == 0x00:        # sync packet
        i += 6
print(bytes(out).decode("ascii", "replace"))
```

## Recorded result

| Test | Result |
|---|---|
| `DAP_Info(SWO_BUF_SIZE)` | PASS - 512 bytes |
| `DAP_Info(Capabilities)` SWO-UART bit | PASS - `0x15` |
| Transport / mode / 1 Mbaud / start | PASS |
| ITM capture at 1 Mbaud | PASS - author: 176 raw / 88 decoded; audit: 198 raw / 99 decoded |
| ITM capture at 2 Mbaud | PASS - same stream |
| Decoded stream | PASS - repeated `BP-SWO-OK\r\n` |
| Status count and data reads | PASS - the 512-byte buffer is polled |
| Stop / restart / flush | PASS |
| Raw overflow and full drain | PASS - status `1b8100020000`, 512 bytes drained in order |
| ExtendedStatus field selection | PASS - `1e`, `1e80`, `1e00020000`, `1e`, `1e8000020000` for masks `00/01/02/04/07` |
| Host command script | PASS - `Firmware/tests/cmsis_dap_swo_test.py` |
| Restore blank | PASS - 131,072 bytes all `0xFF` |

`DAP_SWO_Status` is `[0x1B, status, count32]`.  `DAP_SWO_ExtendedStatus` returns
only the selected fields: status for control bit `0x01`, a little-endian 32-bit
count for bit `0x02`.  Timestamp support is not advertised, so the optional
index/timestamp pair is omitted; control bit `0x04` adds nothing.

## Host command check

The check does not need a target:

```
python Firmware/tests/cmsis_dap_swo_test.py \
  --libusb-dir <libusb-1.0 directory> --enter --exit
```

It verifies the buffer size, capability bit, transport/mode/baud/start, status
(active and inactive), extended-status field selection, a data request, stop,
and rejection of streaming and Manchester.  With `--exit` it also verifies the
vendor exit reply.

## Limits

- **NRZ only.**  Manchester needs an edge decoder; the UART receiver cannot do
  it.
- **Synchronous data transport only.**  The WinUSB streaming endpoint is not
  implemented.
- **512-byte ring.**  Sustained trace above the host's USB drain rate sets the
  overrun bit; the ring is not a multi-megabyte trace buffer.
- **`MISO` is input only.**  The probe never drives it.
- Boards without a SWO pad (for example the bench RP2040) cannot use this path;
  that is a target-board limit, not a probe limit.

## Related

- [STM32F103RBT6 SWD end-to-end](swd-stm32f103-e2e.md).
- [RP2040 SWD end-to-end](swd-rp2040-e2e.md).
- [SWD architecture](swd-architecture.md).
- [SWD testing](swd-testing.md).
- [SWD verification](swd-verification.md).
- User SWO page: [../programmers/cmsis_dap/swo.md](../programmers/cmsis_dap/swo.md).
