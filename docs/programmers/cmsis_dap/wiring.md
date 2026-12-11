# CMSIS-DAP — wiring and electrical requirements

Part of the CMSIS-DAP documentation set.  This page owns the signal map, the
v4 header pin numbers, the pull-up and supply statement, and the SWO input.
The entry state is in [entry.md](entry.md).

## Bus Pirate v4 I/O header

Shrouded 2×6 header, key = pin 1.  Pins are numbered in pairs from the key
(1/2, 3/4, …); the key marks pin 1:

| Pin | Name |
|---|---|
| 1 | MOSI |
| 2 | CLK |
| 3 | MISO |
| 4 | CS |
| 5 | AUX |
| 6 | AUX1 |
| 7 | AUX2 |
| 8 | ADC |
| 9 | `Vpu` (external pull-up reference) |
| 10 | `+3V3` (switched 3.3 V rail) |
| 11 | `+5V` (switched 5 V rail) |
| 12 | GND |

The names are the board labels.  The terminal displays `+3V3` and `+5V` as
`3.3V` and `5.0V`.  `AUX` is the pin the terminal calls `A0`; `AUX1` and
`AUX2` are `A1` and `A2`.

## Signals

| Bus Pirate | Header pin | Target signal | Direction | Required |
|---|---:|---|---|---|
| `CLK` | 2 | `SWCLK` | out | yes |
| `MOSI` | 1 | `SWDIO` | bidirectional | yes |
| `AUX` | 5 | `nRESET` | out | optional, recommended |
| `MISO` | 3 | `SWO` / `TRACESWO` | in | optional, SWO only |
| `GND` | 12 | `GND` | — | yes |
| `+3V3` | 10 | — (not used) | — | no — leave unconnected |

- **Common ground is mandatory.**  Connect `GND` pin 12 to the target ground
  before any signal.
- `SWCLK` and `SWDIO` are push-pull 3.3 V outputs; `SWDIO` becomes an input
  during the read turnaround.  `nRESET` is a push-pull output, idle high.
- `SWO` is input-only.  The probe never drives `MISO` in this personality.
- `CS`, `AUX1`, `AUX2`, `ADC` and the 5 V rail are not used by this
  personality.

## Pull-ups

The probe supplies **neither** SWD line bias.  The binary entry reset turns the
v4 `Vpu` source off, and the personality never turns it back on.  `SWCLK` and
`SWDIO` are driven push-pull, so the probe needs no pull-up to drive them; the
released `SWDIO` level during a read turnaround is held by the target's own
line bias.

The **target** needs a `SWDIO` pull-up and a `SWCLK` pull-down.  Most target
boards already carry the Arm debug-port network; a bare SoC needs both added.
Take the values from the target datasheet; common values are about
**10–100 kΩ** — a `SWDIO` pull-up to the target's VDD and a `SWCLK` pull-down
to GND.  This is a target-side requirement, not a probe-side one
(**unverified** for a specific bare target).

## Supply

- The probe does **not** power the target.  It drives the signal pins only.
- The personality never switches a target supply on.  The binary entry reset
  turns the v4 `Vpu` source off and releases the header pins; it does not
  enable the target rails either.
- **Do not connect `+3V3` (pin 10).**  It is the board's **switched** 3.3 V
  rail, not an input reference, and this personality never enables it, so it is
  off in DAP mode.  It must not power the target, and the link does not need it.
- Power the target from its own supply and share ground.  If an earlier
  terminal mode switched a rail on, turn it off (or reset the board) before
  entering DAP.
- All probe I/O is **3.3 V logic**.  Do not drive 5 V into `SWDIO` or `SWO`.
  A target that needs a 5 V logic high must be level-shifted.

## nRESET

- `AUX` (pin 5) is the reset output, idle high after `DAP_Connect`.
- `DAP_ResetTarget` (`0x0A`) drives `AUX` low for 10 ms, then high and waits
  10 ms before replying.
- `DAP_SWJ_Pins` (`0x10`) can drive or release `nRESET` for a host-controlled
  reset; the pin state is returned on the same request.
- The probe has no TRST; JTAG is not part of this personality.
- `AUX` is push-pull.  A target that requires an open-drain reset or the
  opposite polarity is outside this personality.

## SWO input

- `MISO` (pin 3) is the SWO/TRACESWO input when SWO is enabled.  It is
  input-only and 3.3 V.
- The target must route its trace output to that pin and enable trace.  On
  many parts the trace pin is shared with JTAG and is freed only when JTAG is
  disabled; on an STM32F103 it is `PB3`/`TRACESWO`.
- Keep `SWCLK`, `SWDIO` and `GND` connected while capturing SWO; the trace
  stream does not replace the debug link.
- If the target drives SWO at a level above 3.3 V, level-shift it.

## Multi-drop wiring

Multi-drop SWD uses the same two wires.  The debug port is selected by a
TARGETSEL sequence on `SWDIO`, not by an extra wire.  The probe shifts the
host's sequence; it does not choose the DP.  See
[swd-operations.md](swd-operations.md) §Multi-drop and dormant.

## Related docs

- [entry.md](entry.md) — entry state and deadlines.
- [swd-operations.md](swd-operations.md) — the operations these wires carry.
- [swo.md](swo.md) — the `MISO` capture path.
- [ADC wiring](../../capabilities/adc/wiring.md) — the `ADC` pin (not used
  here).
- [AVRISP wiring](../avrisp/wiring.md) — the same v4 header numbering.
