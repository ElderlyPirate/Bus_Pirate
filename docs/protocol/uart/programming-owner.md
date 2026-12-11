# UART — v4 programming owner

Part of the UART documentation set (`docs/protocol/uart/`).  This page covers
the gated CDC programming transport behind macros `(5)` and `(6)`.  It is
**v4 only**.  The terminal UART is a separate manual tool and is documented in
[entry-and-setup.md](entry-and-setup.md).

## What it is

The programming owner turns the Bus Pirate into a **raw, checked serial
transport** for a host-side target programmer.  It is not a flash algorithm and
it is not a bridge for general terminal use:

- the host writes and reads raw CDC bytes at a negotiated profile;
- the owner applies the line coding, logical DTR/RTS and BREAK to UART2;
- the owner aborts safely on overrun, framing/parity, USB loss, a five-second
  stuck wait or a BREAK/payload conflict.

The owner **does not** contain MSP430 BSL, STM32/ESP bootloader, SerialUPDI or
any other target protocol.  Those run on the host over the raw transport.

## Availability and the profile gate

The v4 build ships **no production qualification record**.  The profile table
is filtered by the core clock policy; with no record, the list is empty and
macros `(5)`/`(6)` print:

```
UART programming unavailable: no qualified V4 clock/transport profile record.
```

and leave the board in HiZ.  This is deliberate: selecting programming never
falls back to a legacy path, and no production rate is enabled without a
board/environment/transport qualification record plus a nonzero clock
uncertainty.  A build that defines `BP_UART_V4_QUALIFICATION_RECORD` and
`BP_UART_V4_CLOCK_TOLERANCE_PPM` gets the filtered table.

The candidate tuples before filtering are:

| Nominal rate | 8N1 | 8O1 | 8E1 | 8E2 |
|---|---|---|---|---|
| 9600 | yes | yes | yes | — |
| 19200 | — | — | yes | — |
| 57600 | yes | — | yes | — |
| 115200 | yes | yes | yes | yes |
| 250000 | yes | — | — | yes |
| 500000 | yes | — | — | yes |
| 1000000 | yes | — | — | yes |

- **460800 and 921600 are not claimed** and are not substituted by a nearby
  rate.
- 250000, 500000 and 1000000 use exact dividers (BRGH=0, BRG=3/1/0).
- 115200 is **not exact** at 16 MHz: BRGH=1, BRG=34, about 114285.7 bps.  A
  115200 tuple can pass or fail the 1 % policy depending on the clock budget.
- The table has at most 16 entries; it is not a Cartesian product.  A rejected
  tuple does not remove the other tuples.

## Entry

1. Enter UART at the terminal (`m3`), then select `(5)` (full duplex) or `(6)`
   (single wire).
2. The terminal is retired to HiZ and the board is reset before any attempt.
3. A build without a qualified profile ends with the refusal above.
4. A qualified build prints:

   ```
   UART programming: reconnect COM after enumeration; NORMAL cancels to HiZ.
   CS=DTR#, CLK=RTS# (open drain); verify target voltage/pull-ups first.
   ```

   and asks for confirmation.  Answer `y`/`Y` to continue; any other byte
   cancels.
5. The firmware drains console output, re-enumerates with the
   BREAK-capable ACM descriptor, and waits up to **ten seconds** for the host
   to reopen and attach.  The host must send no payload before `APPLIED` is
   valid.
6. The owner runs until the **NORMAL button** is pressed.  The button cancels;
   it is not a successful-delivery signal.  The terminal comes back and `(7)`
   reports the result.

There is no `0x03`/`ART1` fallback and no terminal bridge during ownership.
The ordinary terminal UART is not available while the owner is active.

## Pins and controls

| Function | Pin | Behaviour |
|---|---|---|
| UART TX | MOSI | push-pull in full duplex; forced open drain in single wire |
| UART RX | MISO in full duplex; MOSI in single wire | receive only |
| Logical DTR | CS | active-low open drain: asserted = LOW, deasserted = released |
| Logical RTS | CLK | active-low open drain: asserted = LOW, deasserted = released |
| BREAK | MOSI | continuous LOW after the TX/echo drain |

These are **logical controls**, not an automatic ESP/STM32 reset circuit.
Verify the target's polarity and meaning before connecting CS/CLK to reset or
boot pins.  The safe state is input/released; target fail-safe pull-ups and
voltage compatibility are the fixture's responsibility.

`DTR#`/`RTS#` notation means active-low.  DTR is **not** on AUX1 and RTS is not
on AUX2; both are on the header's CS/CLK pins.

## Rates and line changes

- Supported requests are the qualified tuples above.  An OS that accepts
  `115200` in its COM settings has not proved that the owner applied it.
- A speed/frame change is applied only at a host SET_LINE_CODING boundary,
  after the previous payload is drained.  The owner returns `PENDING` while
  data is in flight, TRMT is false, RX is queued, the CDC ACK fence is
  incomplete, or the turnaround guard has not elapsed.
- The normal personality uses a **100 µs** turnaround guard.  This is a
  declared policy, not a target ACK deadline.
- On a host profile rejection, retain the old host profile; do not assume the
  target retained its rate.  If the target has already changed rate, reset or
  re-enter the target's documented startup state before trying another
  qualified tuple.
- Nine-bit operation is **not** part of the owner; it is terminal-only.

## Data path and faults

- Host staging is bounded to 128 bytes and target staging to 64 bytes; the
  UART TX/RX rings are finite.
- Overrun, parity, framing, USB failure, a five-second stuck TX/echo wait or a
  BREAK/payload conflict abort the lease.  The status API keeps the fault and
  abort reason.
- A finite ring cannot absorb an unbounded unsolicited stream; host/target
  pacing is mandatory.
- A payload byte sent while BREAK is asserted is an explicit
  `UART_BRIDGE_BREAK_DATA` fault; it is not transmitted late.
- In single-wire mode the owner retires its own echo precisely; a missing echo
  is a bounded failure, not permission to discard a peer word.

`(7)` returns the last result plus `UART fault=<n> abort=<n>`; the numbers are
the core enums, not a text diagnosis.

## No legacy fallback

- `ART1` and the raw-BRG/byte bridges are removed.
- The terminal UART has ten fixed presets only; there is no custom/raw entry,
  no raw tunnel and no programming fallback.
- If the owner is refused or aborted, the board is left in HiZ.  Re-enter the
  terminal or re-select the owner deliberately.

## v3 / v4

| Item | v3 | v4 |
|---|---|---|
| programming owner | — | gated |
| default build | — | refuses (no qualification record) |
| full duplex `(5)` | — | yes, when qualified |
| single wire `(6)` | — | yes, when qualified |
| last status `(7)` | — | yes |
| DTR/RTS on CS/CLK | — | yes |
| BREAK | — | yes |
| 460800 / 921600 | — | not claimed |

## Related docs

- [macros.md](macros.md) — the macro menu and `(7)`.
- [wiring.md](wiring.md) — the full-duplex and single-wire pins.
- [hduart.md](hduart.md) — the terminal single-wire mode.
- [docs/core/programming.md](../../core/programming.md) — the core lease and
  safe-pin contract.
- [docs/core/uart-baud.md](../../core/uart-baud.md) — the solver and policy.
