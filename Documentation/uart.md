<!--
SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#229 original contributions)
SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
Original new #229 contributions are licensed under Apache-2.0. Inherited
material retains its existing CC0 terms; see ../NOTICE and
../LICENSES/Apache-2.0.txt. Existing grants are not withdrawn.
-->

# UART

## Programming

The UART programming application uses the core resource lease, checked CDC
data plane, exact baud/format profiles and ordered line-coding/control callbacks.
It is the ONLY UART programming path in this build. See
[the integration and qualification instructions](../Firmware/protocol_uart/PROGRAMMING.md).

On a qualified V4 build, UART macro 5 enters the full-duplex programming owner,
macro 6 enters its single-wire variant, and macro 7 reports the last result.
Selecting programming first retires the manual terminal to HiZ. Missing
qualification or failed attachment does not fall back to another transport.
Default builds have no qualified programming profiles until a real board and
transport qualification record exists. Do not invent a clock-uncertainty budget.

460800 and 921600 are not advertised as accurate at the fixed 16MHz clock.
115200 is nominally 114285.714 on wire; 250000/500000/1000000 are exact-divider
candidates, not automatic claims about an oscillator or target.

## What Was Removed

- Binary UART ART1, including its raw BRG configuration and word-command extensions.
- Legacy raw byte bridges, raw monitor and CTS/RTS relay bridge.
- UART2 custom-baud/raw-BRG entry and automatic programming fallback.
- Legacy macro 1/2/3 behavior: these now report removal and leave the board in HiZ.

The old binary UART entry command NACKs without changing UART or pin state.
There is no ART1 identifier, hidden raw tunnel or old-path fallback. Core's
V3 UART1 host-console divisor table is unrelated to UART2 target programming
and remains because core is fixed; this is not a target-programming feature.

## Separate Manual Terminal Feature

The general UART terminal remains for manual inspection, not programming:

| Preset | Nominal Baud |
| --- | ---: |
| 1 | 300 |
| 2 | 1200 |
| 3 | 2400 |
| 4 | 4800 |
| 5 | 9600 |
| 6 | 19200 |
| 7 | 38400 |
| 8 | 57600 |
| 9 | 115200 |
| 10 | 31250 |

It supports manual formatted word reads/writes, 8N/8E/8O and manual 9N words,
one/two stops, polarity, output type, duplex, error display and passive baud
measurement (macro 4). Macro 4 restores the same fixed terminal preset; it does
not choose a programming rate. No custom/raw-BRG menu is present.

The nominal terminal solver check is not a board clock qualification. Nine-bit
manual terminal I/O is not a nine-bit CDC programming capability: pinned core
fa96f28d accepts only eight-data-bit CDC profiles, and no legacy route is used
to disguise that limitation.

## Signals

MOSI is target TX; MISO is target RX in full duplex. Single-wire uses MOSI with
open-drain operation and a compatible external pull-up. TTL-level UART is not
RS232-voltage compatible. The new owner's logical DTR/RTS map to active-low,
open-drain CS/CLK; verify target voltage, pull-ups and reset/boot interpretation
before connecting target controls. Core abort releases the leased pins safely.

The measurement image is a separate, non-production boot entry. It tests all
four rates through the new owner, never this manual terminal. With the current
TX-only scope fixture it retires the unconnected receive input explicitly;
passing TX frequency does not qualify RX, throughput, single-wire or a target.
