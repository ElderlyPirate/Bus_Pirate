# CMSIS-DAP — SWO trace

Part of the CMSIS-DAP documentation set.  This page owns the NRZ SWO capture
on `MISO`: the command surface, the baud path, the 512-byte ring and the
status bits.  The general command tables are in [commands.md](commands.md).

## What is implemented

SWO is captured as **NRZ UART** on `MISO` (header pin 3) by the PIC24 UART2
receiver.  The format is 8 data bits, no parity, one stop bit, LSB first.

| Item | Value |
|---|---|
| transport | synchronous `DAP_SWO_Data` only |
| encoding | NRZ UART only |
| pin | `MISO` / header pin 3 |
| ring | 512 bytes |
| direction | target → probe only |
| timestamp | not supported |

Manchester encoding and the WinUSB streaming transport are **not
implemented**.  `DAP_SWO_Transport` rejects the streaming value and
`DAP_SWO_Mode` rejects Manchester, both with `DAP_ERROR` (`0xFF`).

## Wiring

- Wire the target's trace output to `MISO` (pin 3).  On an STM32F103 the pin
  is `PB3`/`TRACESWO`.
- Keep `SWCLK`, `SWDIO` and `GND` connected.  SWO does not replace the debug
  link.
- The target must enable trace and route it to that pin.  On parts where the
  trace pin is shared with JTAG, disable JTAG first.
- `MISO` is input-only and 3.3 V.  Do not drive it from the probe side, and
  level-shift a target that drives more than 3.3 V.

## Host order

The command order matters:

1. `DAP_SWO_Transport(1)` — select the Data transport.
2. `DAP_SWO_Mode(1)` — select UART (NRZ).
3. `DAP_SWO_Baudrate(baud)` — select the baud.
4. `DAP_SWO_Control(1)` — start capture; this clears the ring.
5. `DAP_SWO_Status` / `DAP_SWO_Data` — poll and read.
6. `DAP_SWO_Control(0)` — stop.

`DAP_SWO_Control(1)` fails with `DAP_ERROR` unless the transport is Data, the
mode is UART and a nonzero baud was accepted.  Changing the baud stops a
running capture; restart it with `DAP_SWO_Control(1)`.

## Baud rates

- The request is a 32-bit baud value.
- The probe returns the baud the UART solver selected.  Read it back rather
  than assuming it equals the request; the solver may choose a nearby value.
- A request of `0` returns `0`.
- A baud the UART cannot generate returns `0`; starting capture then fails.
- The host and target must agree on the rate; the probe does not measure the
  target's actual bit clock.

## The 512-byte ring

- The ring holds 512 bytes and is advertised in `DAP_Info(SWO_BUF_SIZE)`.
- Starting capture clears the ring and the sticky error bits.
- `DAP_SWO_Status` returns the pending byte count.
- `DAP_SWO_Data` returns up to the requested count, but at most **60 bytes**
  per 64-byte USB packet.
- If the ring fills before the host drains it, new bytes are dropped and the
  overrun bit is set.  The old bytes already in the ring remain readable.

## Status bits

| Bit | Meaning |
|---|---|
| `0x01` | capture active |
| `0x40` | stream error: a framing or parity error was seen |
| `0x80` | overrun: the ring or the UART was overrun |

The error bits are sticky until the next start.  A stream error usually means
the target's baud and the selected baud do not match, or the signal is
disturbed.

## Extended status

`DAP_SWO_ExtendedStatus` returns the selected fields:

| Control bit | Field |
|---|---|
| `0x01` | status byte |
| `0x02` | pending count (32-bit) |

There is no timestamp field; the timestamp bit is not supported and adds
nothing to the reply.  With control `0x00` the reply is only the command byte.

## Host tool use

OpenOCD and pyOCD use the standard SWO commands; no probe-specific patch is
needed.  The probe carries the bytes only; the host configures the target's
trace pin and ITM channels.

- **OpenOCD:** the target or config script sets up the TPIU and enables the
  ITM channels (`tpiu config`, `itm port`).
- **pyOCD:** use its SWO support in `pyocd commander` or the GDB server.

The worked capture in [sessions.md](sessions.md) §SWO shows the probe-side
`DAP_SWO_*` order above; the host commands are in
[host-setup.md](host-setup.md) §pyOCD and the
[OpenOCD tool set](../../tools/openocd/README.md).

## Limits

- NRZ only; no Manchester.
- Synchronous `DAP_SWO_Data` only; no WinUSB streaming.
- 512-byte ring; sustained trace above the USB drain rate loses bytes and
  sets the overrun bit.
- No timestamp; no SWO pin output.
- The probe does not decode ITM; the host does.

## Related docs

- [commands.md](commands.md) — the exact SWO request/reply bytes.
- [wiring.md](wiring.md) — the `MISO` input and levels.
- [sessions.md](sessions.md) — a worked SWO command sequence.
