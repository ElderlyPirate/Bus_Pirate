# UART — macros

Part of the UART documentation set (`docs/protocol/uart/`).  This page owns
the mode macro list, the removed legacy paths, passive baud measurement `(4)`,
and the v4 programming macros `(5)`–`(7)`.  The programming transport itself
is in [programming-owner.md](programming-owner.md).

## The `(0)` list

`(0)` prints the macro menu.  On v4 it lists the programming owner; on v3 only
the terminal line appears:

```
UART>(0)
Terminal UART: 4=passive baud estimate. Raw bridge/monitor and ART1 removed.
Programming owner: 5=full duplex, 6=single wire, 7=last status.
UART>
```

The v3 build omits the second line.  Any number other than `0`–`4` (v3) or
`0`–`7` (v4) prints `Unknown macro, try ? or (0) for help`.

| Macro | v3 | v4 |
|---|---|---|
| `0` | macro menu | macro menu |
| `1`, `2`, `3` | removed; reports and leaves HiZ | removed; reports and leaves HiZ |
| `4` | passive baud estimate | passive baud estimate |
| `5` | — | full-duplex programming owner |
| `6` | — | single-wire programming owner |
| `7` | — | last programming status |

## Removed paths

The transparent bridge `(1)`, live monitor `(2)` and flow-control bridge `(3)`
are **removed**.  Selecting any of them:

1. disables the terminal UART,
2. runs the board reset (pins to inputs, supplies and pull-ups off), and
3. prints `Legacy UART programming path removed; board left in HiZ. Use the
   programming owner.`

No bytes are forwarded, and the mode does not return to `UART>`.  There is no
raw byte tunnel in the terminal engine.  Use a normal terminal or a host
program for a byte stream; use the v4 programming owner for target
programming.

The binary `ART1` sub-protocol is removed as well.  `0x03` sent to `BBIO1` is
refused with `0x00`, and the layer stays in `BBIO1`.  See
[the binary entry table](../binary/commands.md#core-command-table).

## `(4)` — passive baud detection

`(4)` measures the rate of incoming traffic and reports it:

```
UART>(4)
Waiting activity...

Estimated:  9615 bps
Calculated: 9600 bps
UART>
```

- It waits on the **active receive input** — MISO in full duplex, the shared
  MOSI line in half duplex — measures the bit period across several samples,
  and prints both the estimated rate and the nearest common rate.
- **It only reports; it does not change the configured speed.**  There is no
  entry-time auto-baud option and no automatic application of the result.
- `Calculated:` is picked from a wider table than the menu and can report
  rates the menu does not offer: 600, 14400, 28800, 56000, 128000, and
  31250 bps.
- A key press during the wait aborts with `** Early Exit!`; so does a
  five-second window with no usable activity, or a measurement timer that is
  already in use.
- Above about 150000 bps neither line is printed; the firmware prints
  `** Baud>150k: The BP cannot measure above 150000, Done.`
- It follows the **active receive path**, so it also works in half-duplex
  single-wire mode — have the peer transmit during the wait.  See
  [hduart.md](hduart.md).
- If the port was already engaged, `(4)` re-runs the mode setup at the
  current speed afterwards.  That clears any words already queued in the
  receive ring.

## `(5)` and `(6)` — v4 programming owner

`(5)` selects the qualified full-duplex CDC programming personality; `(6)`
selects the qualified single-wire personality.  Both refuse safely when the
build has no qualification record:

```
UART>(5)
UART programming unavailable: no qualified V4 clock/transport profile record.
```

The terminal is retired to HiZ first, in every case.  A qualified build prints
the reconnect and DTR/RTS warning, asks for confirmation, re-enumerates, and
opens the owner.  The complete behaviour, supported rates and exit rules are
in [programming-owner.md](programming-owner.md).

## `(7)` — last programming status

`(7)` prints the last result after the host has reopened the terminal:

```
UART>(7)
<result text>
UART fault=<n> abort=<n>
UART>
```

The fault and abort values are the core enums.  The result text distinguishes
the normal cases, for example `UART tuple not in qualified profile set`,
`UART clock/error budget rejected`, `UART cancelled; inspect fault and
reconnect` and `UART invalid configuration or transport failure`.

## v3 / v4

| Item | v3 | v4 |
|---|---|---|
| `(1)`–`(3)` removed paths | yes | yes |
| `(4)` passive baud | yes | yes |
| `(5)` full-duplex owner | — | gated |
| `(6)` single-wire owner | — | gated |
| `(7)` status | — | yes |
| monitor/bridge exit | n/a | n/a |

## Related docs

- [programming-owner.md](programming-owner.md) — the v4 transport.
- [entry-and-setup.md](entry-and-setup.md) — the ten terminal presets.
- [terminal-usage.md](terminal-usage.md) — the formatted display and `r`.
- [hduart.md](hduart.md) — the half-duplex terminal mode.
