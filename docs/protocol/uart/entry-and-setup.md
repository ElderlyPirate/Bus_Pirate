# UART — entry & setup

Part of the UART documentation set (`docs/protocol/uart/`).  This page owns
how the terminal mode is entered, the six setup questions and their defaults,
the settings header, and the one-line settings form.  Wiring is in
[wiring.md](wiring.md); the half-duplex behaviour is in
[hduart.md](hduart.md); the separate v4 programming owner is in
[programming-owner.md](programming-owner.md); bring-up with `W` is below.

## Entering UART

`UART` is mode number **3** (HiZ is 1).  The menu is built from the enabled
protocols, so the exact list depends on the build; `UART` is 3 in the default
v3 and v4 menus.  The shared menu grammar is in
[docs/generic/](../../generic/navigation.md).

| Option | Mode |
|---|---|
| `1` | HiZ |
| `2` | 1WIRE |
| `3` | UART |
| `4` | I2C |
| `5` | SPI |
| `6` | 2WIRE |
| `7` | 3WIRE |
| `8` | KEYB |
| `9` | PIC |
| `10` | DIO |
| `x` | `exit(without change)` |

That is the default v4 image; take the numbers from the `m` output of the
build in front of you.  The firmware spells the 1-Wire mode `1WIRE`; prose
may write `1-Wire`.

Three forms enter the mode:

| Form | What happens |
|---|---|
| `m` [Enter], then `3` at `(1)>` | menu form; the setup prompts run |
| `m3` or `m 3` | direct form; the setup prompts run |
| `m3 <values>` or `m 3 <values>` | direct form with settings on one line; the settings header prints |

The menu form and the direct form differ in what they print after the setup:

| Form | After the settings are stored |
|---|---|
| `m` then `3` | `Clutch disengaged!!!`, then the `W` reminder, then `Ready` |
| `m3` | `Ready` only |
| `m3 <values>` | the settings header, then `Ready` |

All three end at the `UART>` prompt with the terminal port **not yet
configured**.  The prompts and the one-line form only store the settings;
`W` applies them (see §Bring-up with `W`).

The six questions are asked in this order: **speed**, **data bits and
parity**, **stop bits**, **receive polarity**, **output type**, **duplex**.
Each prompt shows its default in `(1)>`, so pressing Enter through the chain
selects 300 bps, 8/NONE, one stop bit, idle 1, open drain, full duplex.  The
speed prompt defaults to `1` = 300 bps, not 9600 — pick the speed explicitly.

### Menu-form example

The default v4 menu is shown; the setup chain is complete.  The answers pick
9600 bps, 8/NONE, one stop, idle 1, open drain, and **half duplex**.  The
blank line before each `(1)>` is printed by the prompt reader:

```
HiZ>m
1. HiZ
2. 1WIRE
3. UART
4. I2C
5. SPI
6. 2WIRE
7. 3WIRE
8. KEYB
9. PIC
10. DIO
x. exit(without change)

(1)>3
Set serial port speed: (bps)
 1. 300
 2. 1200
 3. 2400
 4. 4800
 5. 9600
 6. 19200
 7. 38400
 8. 57600
 9. 115200
 10. 31250

(1)>5
Data bits and parity:
 1. 8, NONE *default
 2. 8, EVEN
 3. 8, ODD
 4. 9, NONE

(1)>1
Stop bits:
 1. 1 *default
 2. 2

(1)>1
Receive polarity:
 1. Idle 1 *default
 2. Idle 0

(1)>1
Select output type:
 1. Open drain (H=Hi-Z, L=GND)
 2. Normal (H=3.3V, L=GND)

(1)>1
Duplex:
 1. Full (TX+RX) *default
 2. Half (single wire)

(1)>2
Clutch disengaged!!!
To finish setup, start up the power supplies with command 'W'
Ready
UART>
```

A full-duplex session differs only in the last answer (`1`).  The menu form
prints `Clutch disengaged!!!` and the `W` reminder **once**, at the mode
change; the direct `m3` form prints neither.

## The speed menu

Both builds offer the **same ten fixed presets**.  The prompt is
`Set serial port speed: (bps)`:

| Prompt | Option | Rate |
|---|---|---|
| `Set serial port speed: (bps)` | `1` | 300 bps |
| | `2` | 1200 bps |
| | `3` | 2400 bps |
| | `4` | 4800 bps |
| | `5` | 9600 bps |
| | `6` | 19200 bps |
| | `7` | 38400 bps |
| | `8` | 57600 bps |
| | `9` | 115200 bps |
| | `10` | 31250 bps (MIDI) |

The presets are **nominal**.  The firmware solves the divider for the fixed
16 MHz clock and applies a 1 % default policy; it does not rename a rejected
rate.  At 16 MHz, 115200 is not exact: the closest plan is BRGH=1, BRG=34,
about 114285.7 bps.  The 31250 preset is also a solved divider, not a raw
BRG entry.  See [docs/core/uart-baud.md](../../core/uart-baud.md) for the
solver and the rejection policy.

There is **no custom or raw-BRG entry**.  A speed above 10, or a request that
sets the old custom field (`speed 10` with a data/parity value above 4), is
rejected with:

```
Custom/raw UART setup removed; board left in HiZ. No programming fallback.
```

and the board returns to HiZ without re-asking.  Other invalid fields print:

```
Terminal UART presets only: 1=300 2=1200 3=2400 4=4800 5=9600
6=19200 7=38400 8=57600 9=115200 10=31250. No custom/raw BRG or programming fallback.
```

and re-ask at `(1)>`.  There is also **no entry-time auto-baud option**; the
`(4)` macro measures a rate passively (see [macros.md](macros.md)).

## Frame and line settings

| Prompt | Option | Text | Meaning |
|---|---|---|---|
| `Data bits and parity:` | `1` | `8, NONE *default` | 8 data bits, no parity |
| | `2` | `8, EVEN` | 8 data bits, even parity |
| | `3` | `8, ODD` | 8 data bits, odd parity |
| | `4` | `9, NONE` | 9 data bits, no parity |
| `Stop bits:` | `1` | `1 *default` | one stop bit |
| | `2` | `2` | two stop bits |
| `Receive polarity:` | `1` | `Idle 1 *default` | standard idle-high (mark) |
| | `2` | `Idle 0` | inverted idle |
| `Select output type:` | `1` | `Open drain (H=Hi-Z, L=GND)` | the line is only pulled low; a pull-up makes the high |
| | `2` | `Normal (H=3.3V, L=GND)` | push-pull 3.3 V output |
| `Duplex:` | `1` | `Full (TX+RX) *default` | separate TX and RX pins |
| | `2` | `Half (single wire)` | one shared wire — see [hduart.md](hduart.md) |

UART **does** ask for an output type, unlike I2C.  The default is **open
drain**, so the TX line needs a pull-up unless you choose Normal.  Selecting
`1` makes the pull-up a wiring requirement; selecting `2` drives the line
push-pull at 3.3 V.  See [wiring.md](wiring.md).

**Half duplex overrides the output answer.**  Selecting `2` at `Duplex:`
stores the output type as **open drain** whatever was chosen; the settings
header's `hiz` field and the `e`/`P` pull-up controls use that effective
type.  Half duplex also requires **idle-high** receive polarity.  With
`Idle 0` selected, the `Duplex:` prompt accepts only `1. Full`; typing `2`
prints `Invalid choice, try again` and re-asks.  A one-line entry that combines
idle 0 with half duplex falls back to the full prompt chain.

The 9-bit choice sets the frame to nine data bits.  Values are then written
and read as 0–511; the generic `;N` width changes the displayed width, not
the frame.  Nine-bit operation is terminal I/O only; the v4 programming owner
is eight-bit.

## The settings header

The header appears only on a complete one-line entry and in the `i` status
block.  The prompt chain and `v` do not print it:

| Trigger | Does the header print? |
|---|---|
| a complete one-line entry (`m3 …`) | yes, before `Ready` |
| the info command `i` | yes, as the last content line of the status block, after the `Pinstates:` pin table |
| the interactive prompt chain (`m` then `3`, or `m3` with no values) | no |
| `v` | no — it prints the pin table only |

A complete one-line entry:

```
HiZ>m3 5 1 1 1 2 1
UART (spd brg dbp sb rxp hiz dup)=( 4 416 0 0 0 0 0 )
Ready
UART>
```

The header is a settings echo, not a live status: it prints before `W`, and
after `W` it still reports the stored values.  The fields are:

| Field | Meaning | Values |
|---|---|---|
| `spd` | speed index | **zero-based** — `0` is the first menu entry (300 bps), `4` is 9600, `8` is 115200, `9` is 31250 |
| `brg` | the divider produced by the baud solver | divider, for example `416` at 9600 or `34` at 115200 |
| `dbp` | data bits / parity | `0`=8/NONE, `1`=8/EVEN, `2`=8/ODD, `3`=9/NONE |
| `sb` | stop bits | `0`=1, `1`=2 |
| `rxp` | receive polarity | `0`=idle 1, `1`=idle 0 |
| `hiz` | effective output type | `0`=normal, `1`=open drain; half duplex shows `1` |
| `dup` | duplex | `0`=full, `1`=half (single wire) |

The header `spd` is **not** the one-line input number:

| Menu number (prompt) | One-line `spd` | Header `spd` |
|---|---|---|
| `1` (300 bps) | `1` | `0` |
| `5` (9600 bps) | `5` | `4` |
| `9` (115200 bps) | `9` | `8` |
| `10` (31250 bps) | `10` | `9` |

In particular, header `spd 4` is 9600 bps, but one-line `4` is menu entry 4
= 4800 bps, and the header `brg` is always the solved divider.  Do not paste
a header line back as a settings line; the `brg` field shifts the rest and
the entry falls back to the prompts.

## The one-line settings form

```
m3 spd dbp sb rxp output duplex
```

Spaces are allowed between `m`, the mode number and the values; `m 3` works
too.  The fields are one integer each, in this order:

| Field | Accepted | Notes |
|---|---|---|
| `spd` | `1`–`10` | menu number; 1–9 are 300–115200, 10 is 31250 |
| `dbp` | `1`–`4` | `1` 8/NONE, `2` 8/EVEN, `3` 8/ODD, `4` 9/NONE |
| `sb` | `1`–`2` | `1` one stop, `2` two |
| `rxp` | `1`–`2` | `1` idle 1, `2` idle 0 |
| `output` | `1`–`2` | `1` open drain, `2` normal |
| `duplex` | `1`–`2`, or omitted | `1` full, `2` half; omitted means full |

The fields through `output` are required; `duplex` may be omitted (full
duplex).  An explicit `duplex` of `0` is out of range, not a synonym for
full.  If any **required** field (through `output`) is missing or out of
range, the firmware falls back to the full prompt chain and asks everything
again; the typed values are discarded.

`m3 5 1 1 1 2 1` selects 9600 bps, 8/NONE, one stop, idle 1, normal output,
full duplex.  On v3 and v4 alike, `m3 10 1 1 1 1 1` selects 31250 bps.

## Bring-up with `W`

Mode entry only stores the settings.  Run `W` before the first bus operation
— it starts the on-board rails **and** runs the UART pin and module setup:

```
UART>W
POWER SUPPLIES ON
Clutch engaged!!!
UART>
```

- `W` is required even when the target has its own supply; leave the 3.3 V
  and 5.0 V pins disconnected from a self-powered target.  The success check
  reads the Bus Pirate's own rails, not the target's VCC.
- After mode entry, the UART port is not configured until a `W` succeeds:
  writes are not transmitted and no new words are received.  The disable that
  ended the previous session cleared the queued receive words and last-word
  flags, so `r` before `W` reports `READ: FAILED, NO DATA0x00`; the overrun
  counter survives until the next `W`.  Before `W`, `v` shows `TxD` as an
  input; after `W`, `TxD` is an output.
- `W` re-runs the setup and enables the port.  Enabling resets the receive
  ring and the overrun counter.
- If the rails do not come up, `W` prints the failure pair and does **not**
  run the setup:

```
UART>W
VREG too low, is there a short?
POWER SUPPLIES OFF
UART>
```

  Clear the fault and run `W` again.  The setup did not run, so this `W` did
  not (re)configure the port.
- `w` does the reverse: it runs the mode cleanup, switches the rails off and
  disables the port.  The cleanup also clears the queued receive words and
  last-word flags; the overrun counter survives until the next `W`.  The
  stored settings remain; `W` re-engages with them.

```
UART>w
Clutch disengaged!!!
POWER SUPPLIES OFF
UART>
```

BASIC's `MODE 3` applies the UART defaults and runs the setup without the
terminal `W`; see [BASIC bus access](../../tools/basic/bus-access.md).

## v3 / v4

| Item | v3 | v4 |
|---|---|---|
| mode number 3 | yes | yes |
| speed menu | 10 presets | 10 presets |
| custom/raw baud | — | — |
| entry-time auto-baud | — | — |
| data bits / parity / stop / polarity | same | same |
| output-type prompt | asked | asked |
| duplex prompt | asked; idle 0 allows full only | same |
| half duplex | idle 1 required; output forced open drain | same |
| terminal output buffer | 2048 bytes | 4096 bytes |
| `W` required to configure | yes | yes |

## Related docs

- [wiring.md](wiring.md) — full-duplex and HDUART wiring, pull-ups, VPU.
- [terminal-usage.md](terminal-usage.md) — sending, reading and the live
  display.
- [hduart.md](hduart.md) — the half-duplex single-wire mode.
- [macros.md](macros.md) — the `(4)` baud macro and the v4 programming macros.
- [programming-owner.md](programming-owner.md) — the gated v4 transport.
