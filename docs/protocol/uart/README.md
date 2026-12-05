# UART

**Status:** documented for v3 and v4; v3 hardware behaviour is unverified.

UART is asynchronous serial: start/stop-framed data on a data line.  This
set covers two separate uses that share the same pins:

- the **terminal UART** — a manual inspection tool with ten fixed presets,
  formatted word reads/writes, a live display and passive baud measurement;
- the **v4 programming owner** — a gated CDC personality for host-driven
  target programming, with logical DTR/RTS on CS/CLK and BREAK.

The terminal UART is **not** a programming transport.  The old `ART1` binary
UART sub-protocol and the raw-BRG/transparent-bridge paths were removed.  A
`0x03` sent to `BBIO1` is refused with `0x00`, the layer stays in `BBIO1`, and
there is no binary UART route.  There is no custom/raw baud entry, no
entry-time auto-baud option, and no raw byte tunnel.

This README is a map, not the manual — the details live in the files below.

| File | Covers |
|---|---|
| [entry-and-setup.md](entry-and-setup.md) | entering UART, the ten-preset speed menu, frame/polarity/output/duplex, the settings header, the one-line form, `W` |
| [wiring.md](wiring.md) | full-duplex pins, the HDUART single wire and its **required** pull-up, open drain, VPU feeding, `v` pin names, voltage limit, v3/v4 |
| [terminal-usage.md](terminal-usage.md) | sending, `r` / `r:N` / `r;bits`, the live display `[`/`{` and `]`/`}`, the 127-word receive ring, examples |
| [hduart.md](hduart.md) | half-duplex single wire: selection, forced open drain, idle-high, no self-echo, speeds |
| [macros.md](macros.md) | the `(0)` list, the removed `(1)`–`(3)` paths, passive baud measurement `(4)`, v4 programming macros `(5)`–`(7)` |
| [programming-owner.md](programming-owner.md) | v4 only: gated CDC programming, supported rates, DTR/RTS, BREAK, abort and status |
| [errors.md](errors.md) | parity, framing and overrun reporting, failed reads |
| [edge-cases.md](edge-cases.md) | failure modes and known quirks |

## Reference index

| Topic | Where |
|---|---|
| speed menu, MIDI preset | [entry-and-setup.md §The speed menu](entry-and-setup.md#the-speed-menu) |
| one-line form, settings header | [entry-and-setup.md §The one-line settings form](entry-and-setup.md#the-one-line-settings-form), [§The settings header](entry-and-setup.md#the-settings-header) |
| frame, polarity, output, duplex | [entry-and-setup.md §Frame and line settings](entry-and-setup.md#frame-and-line-settings) |
| failed reads | [errors.md §Failed reads](errors.md#failed-reads) |
| overruns and the MODE LED | [errors.md §Overruns](errors.md#overruns) |
| v4 programming owner | [programming-owner.md](programming-owner.md) |
| removed bridge and binary paths | [macros.md §Removed paths](macros.md#removed-paths) |

## Worked sessions

| Session | Where |
|---|---|
| menu entry and setup prompts | [entry-and-setup.md §Menu-form example](entry-and-setup.md#menu-form-example) |
| full-duplex loopback read/write | [terminal-usage.md §Example session](terminal-usage.md#example-session) |
| live display | [terminal-usage.md §The live display](terminal-usage.md#the-live-display) |
| HDUART selection and no self-echo | [hduart.md §No self-echo](hduart.md#no-self-echo--what-is-sent-vs-what-comes-back) |
| programming-owner entry | [programming-owner.md §Entry](programming-owner.md#entry) |

## The five-minute version

- Enter: `m` then `3`, or `m3`; answer the six prompts (speed, data
  bits/parity, stop bits, receive polarity, output type, duplex).  The speed
  prompt defaults to `1` = 300 bps — pick the speed explicitly.  `W` applies
  the settings and starts the supplies; the terminal port is off until a `W`
  succeeds.
- Wiring: **full duplex — TX on MOSI, RX on MISO, plus ground; cross the two
  data lines.**  The default output is **open drain**, so the TX line needs a
  pull-up unless you choose `2. Normal`.  For **half-duplex single wire** use
  **MOSI only plus a 1 kΩ–10 kΩ pull-up to the target's logic voltage
  (3.3 V typical) — the pull-up is required**; MISO is unused (see
  [hduart.md](hduart.md)).
- `P` enables the on-board pull-ups and needs a voltage on Vpullup (`e2` on
  v4); `p` disables them.  `w` turns the supplies off, disables the port and
  clears the queued receive words; the overrun counter is kept until the next
  `W`.
- Send with `0xNN`, `0b…`, a decimal (`0`–`255`, or `0`–`511` in 9-bit
  mode), or `"text"`; `r` reads one value; `r:N` reads N.  `[`/`{` open the
  live display, `]`/`}` stop it; the receive ring keeps filling while UART is
  engaged.
- `(0)` opens the macro menu — see [macros.md](macros.md).  `(1)`–`(3)` are
  removed and leave the board in HiZ; `(4)` measures a baud rate passively.
  On v4, `(5)` and `(6)` enter the full-duplex and single-wire programming
  owner and `(7)` reports its last status.
- Failures are reported inline: `-f ` (framing), `-p ` (parity), and
  `FAILED, NO DATA` (nothing to read) — see [errors.md](errors.md).

## Availability (summary)

| Feature | v3 | v4 |
|---|---|---|
| build | present | present (default image) |
| full duplex | yes | yes |
| half-duplex single wire (HDUART) | yes | yes |
| terminal presets | 10: 300–115200, plus 31250 | same |
| custom/raw baud | — | — |
| entry-time auto-baud | — | — |
| passive baud macro `(4)` | yes | yes |
| transparent bridge `(1)` / monitor `(2)` | — (removed) | — (removed) |
| flow-control bridge `(3)` | — (removed) | — (removed) |
| programming owner `(5)`–`(7)` | — | gated; no production profile enabled by default |
| host link | FTDI; `b` sets the terminal rate | CDC; host-controlled (`b` is a no-op) |
| binary `ART1` | — (refused) | — (refused) |
| 9-bit frames (terminal only) | yes | yes |

## Names used in this set

| Firmware form | Meaning |
|---|---|
| `UART` / `UART>` | terminal mode name / prompt |
| `ART1` | removed binary sub-protocol identifier; `0x03` is refused in `BBIO1` |
| `TxD` / `RxD` | the `v` column labels for MOSI / MISO |
| `Half (single wire)` | the duplex option called **HDUART** in this set |
| `spd` `brg` `dbp` `sb` `rxp` `hiz` `dup` | settings-header fields |
| `programming owner` | the gated v4 CDC transport behind macros 5/6/7 |
| `Vpullup` (`Vpu`, `VPU`) | the pull-up reference pin: `Vpullup` in messages, `Vpu` in the `e` menu, `VPU` in `v` |

## Limits & out of scope

- No protocol above the byte layer: no MODBUS/AT command parsing, no
  address/checksum handling.
- The half-duplex variant has **no collision detection**: words the peer
  sends while the Bus Pirate is transmitting are not kept.
- The terminal UART has **no custom/raw baud, no raw tunnel and no binary
  sub-protocol**.  The v4 programming owner is the only programming path.
- The v4 programming owner requires a qualification record before a
  production profile is enabled; the default build rejects entry.  The owner
  transports a host implementation; it does not contain target flash
  algorithms.
- The receive path is a **127-usable-word ring**.  Sustained traffic faster
  than the host drains it fills the ring and drops words; the drop is silent
  (the counter is not printed) — see [errors.md](errors.md).
- Shared prompt grammar (`r`, `W`, `P`, `(n)`, wrappers, bit ops, safe reset
  `#`, bootloader `$`) lives in
  [docs/generic/](../../generic/README.md) and is not repeated here.

## Related docs

- [generic/](../../generic/README.md) — prompt grammar, mode menu, `W`/`w`,
  `P`/`p`, `e`, `v`, value forms and display formats.
- [generic/usage.md](../../generic/usage.md) — a default UART entry session
  (setup, `W`, `P`, `v`; no bus traffic).
- [binary/](../binary/README.md) — BBIO1 entry, framing and the shared
  command groups.
- [SPEC.md](../../SPEC.md) — the function and capability index.
