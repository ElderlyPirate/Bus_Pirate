# UART — edge cases & failure modes

Part of the UART documentation set (`docs/protocol/uart/`).  Each entry is a
concrete trigger, the observable symptom, and the behaviour or recovery.

## Wiring and electrical

| Trigger | Observable symptom | Behaviour / recovery |
|---|---|---|
| HDUART with no pull-up | the shared line idles low; no words cross | fit a 1 kΩ–10 kΩ pull-up to the target's logic voltage (3.3 V typical), or use `P` with a Vpullup source |
| HDUART peer is push-pull | the two ends drive against each other; the line is stuck or corrupt | use a peer that runs its USART open drain / wired-AND |
| Full duplex TX and RX not crossed | nothing is received; a loopback only works when TX and RX are tied | cross TX→target RX and target TX→BP RX; share ground; for a loopback use normal output or a pull-up |
| Open drain chosen, no pull-up on TX | the target sees no idle-high; no data | fit a pull-up, or choose `2. Normal` |
| Normal output on a shared/open-drain bus | contention when the target drives | use open drain |
| `P` with no VPU voltage | `Pull-up resistors ON`, then `Warning: no voltage on Vpullup pin` | select `e2`/`e3` first (v4), or feed Vpullup (v3); the resistors are still on but pull to nothing |
| `P` or `e` in Normal output | `WARNING: pins not open drain (HiZ)`; `e` is refused | choose open drain at setup, or do not use the on-board pull-ups |
| Target is an RS-232 port (±13 V) | damage risk | use a level converter; the Bus Pirate is logic-level |
| More than 5 V on a data line | damage risk | stay within 5 V logic; the 5.5 V working ceiling is not a verified absolute maximum (unverified) |

## On the bus

| Trigger | Observable symptom | Behaviour / recovery |
|---|---|---|
| Speed or frame mismatch | `-f` and/or `-p` flags on received words | match speed, data bits, parity and stop bits at both ends; see [errors.md](errors.md) |
| Sustained traffic faster than the host drains | the 127-word ring fills; words are dropped and the counter increments | pace the sender; the drop is silent — there is no bridge or monitor macro |
| `r` with nothing waiting | `READ: FAILED, NO DATA0x00` | not a bus error; wait and read again; the trailing zero is the returned value |
| `r:N` with fewer than N words | values, then `FAILED, NO DATA0x00` for each missing word | send N words, or read as they arrive |
| Expected a `*Bytes dropped*` message | it never appears | overruns are silent; the missing words are simply absent |
| Expected `[` to discard and `{` to display | both start the same display | on this firmware `[` and `{` are the same; `]`/`}` stop only the display |
| Value wider than the frame | the display and the wire carry only the low bits | use `0`–`255` in 8-bit frames, `0`–`511` in 9-bit frames |
| 9-bit data in the v4 programming owner | not supported | the owner is eight-bit; use the terminal for 9-bit inspection |
| `r;N` wider than 9 | only the display widens | UART frames 8 or 9 data bits |
| `W` was skipped | `WRITE:` still echoes, but nothing is transmitted; `r` fails; `v` shows `TxD` as `I` | run `W` |
| `W` prints `VREG too low, is there a short?` | `POWER SUPPLIES OFF` follows; the setup did not run | clear the fault, then `W` again; the new settings were not applied |
| `w` was used | the port is off and the rails are down | `W` re-engages with the stored settings; the `w` cleanup already cleared the receive ring |
| `r` before `W` (after entry or after `w`) | `READ: FAILED, NO DATA0x00`; the disable cleared the ring | run `W`; the overrun counter survives until then |
| `W`, `(4)`, or a disable (`w`, a mode change) | words queued before the step are lost | read the queue before changing settings, or expect the loss |

## Half duplex (HDUART)

| Trigger | Observable symptom | Behaviour / recovery |
|---|---|---|
| Self-echo expected after a transmit | `r` prints `FAILED, NO DATA0x00`, not your own word | correct: the self-echo is suppressed; see [hduart.md](hduart.md) |
| Peer transmits while the Bus Pirate is transmitting | the peer's words are lost | there is **no collision detection**; serialise the two ends |
| Auto-baud used in HDUART | it measures the shared MOSI line, not MISO | it works if the peer transmits during the wait; otherwise set the speed manually |
| 115200 with a 16 MHz peer | `-f` framing errors | the peer's divider truncates (about 9 % mismatch); use a matched peer |
| MOSI and MISO jumpered "for one wire" | unnecessary wiring; the receiver already listens on MOSI | wire MOSI, GND and the pull-up only; MISO is unused |
| `v` in HDUART | the row still shows `RxD` on MISO | the row is static; the receiver is actually on MOSI |

## Setup and bring-up

| Trigger | Observable symptom | Behaviour / recovery |
|---|---|---|
| The header's `spd` is used as the one-line number | header `4` is 9600 bps, but one-line `4` selects 4800 bps | use the menu number (`5` for 9600); the header is zero-based |
| The header line is pasted back | the entry falls back to the prompts | type the fields without `brg`; the header is an echo, not an input form |
| An incomplete one-line list | the prompts run and the typed values are discarded | give all fields through `output`; `duplex` may be omitted |
| Setup values separated by commas | the entry falls back to the prompts | use spaces; the setup parser consumes only spaces between fields |
| A speed above 10 or the old custom field was entered | `Custom/raw UART setup removed; board left in HiZ. No programming fallback.` and no re-ask | choose one of the ten presets; there is no custom route |
| Another invalid setup field | `Terminal UART presets only: … No custom/raw BRG or programming fallback.` and a re-ask | correct the field |
| `Idle 0` plus half duplex | `Invalid choice, try again` at `Duplex:`; a one-line combination falls back to the prompts | use `Idle 1` for half duplex |
| MIDI expected as a custom rate | it is a fixed preset | choose speed `10` (31250 bps) |
| Output type left at the default | the open-drain TX line needs a pull-up | choose `2. Normal`, or fit a pull-up |
| A quoted string contains `\r` | the characters `A`, `T`, `\` and `r` are sent, not a carriage return | use `0x0D`; quoted strings have no escape syntax |
| A 9-bit value above 511 | only the low 9 bits are on the wire | use `0`–`511` |

## Macros

| Trigger | Observable symptom | Behaviour / recovery |
|---|---|---|
| `(1)`, `(2)` or `(3)` selected | `Legacy UART programming path removed; board left in HiZ. Use the programming owner.` | the bridge/monitor paths are removed; re-enter UART and use `r`/the live display, or the v4 owner |
| `(5)`/`(6)` on the default build | `UART programming unavailable: no qualified V4 clock/transport profile record.` and HiZ | expected: production profiles are gated; use a qualified build |
| `(5)`/`(6)` on v3 | `Unknown macro, try ? or (0) for help` | the programming owner is v4 only |
| `(7)` before any owner run | a result/fault/abort line for the last attempt | it reports stored state; it does not start a session |
| `(4)` with words already queued | if the port is engaged, the setup re-run clears the receive ring | read the queue before measuring |
| `(4)` while the measurement timer is in use | `** Early Exit!`; no rate is reported | stop the other timer user, then retry |
| `(4)` above about 150 kbaud | `** Baud>150k: The BP cannot measure above 150000, Done.` | no measurement is reported |
| A number other than 0–4 (or 0–7 on v4) | `Unknown macro, try ? or (0) for help` | use `(0)` to list the valid macros |

## Programming owner (v4)

| Trigger | Observable symptom | Behaviour / recovery |
|---|---|---|
| Host opens the port before the owner re-enumerates | no transport; the old handle is gone | reopen the port after enumeration; the owner waits up to ten seconds |
| Payload sent before `APPLIED` is valid | rejected/undefined profile | wait for the applied report before sending data |
| DTR/RTS assumed to be reset/boot | the target does not enter its bootloader | CS=DTR#, CLK=RTS# are logical active-low controls; wire and invert as the target requires |
| Payload sent during BREAK | `UART_BRIDGE_BREAK_DATA` abort | stop BREAK, clear the fault, re-enter the owner |
| Target never completes a TX/echo wait | abort after about five seconds | check target pacing and the selected tuple |
| NORMAL pressed | session cancelled; terminal returns | this is cancellation, not a delivery confirmation; check the target and `(7)` |
| USB reset or disconnect | the owner does not resume automatically | reconnect and re-enter `(5)`/`(6)` |
| 460800 or 921600 requested | not in the qualified tuple set | use a listed rate; there is no silent substitution |
| 115200 reported as exact | it is not: about 114285.7 bps at 16 MHz | the profile only passes if the clock budget allows it |

## Related docs

- [entry-and-setup.md](entry-and-setup.md) — settings, defaults and `W`.
- [terminal-usage.md](terminal-usage.md) — the receive ring and display.
- [errors.md](errors.md) — flags, overruns and failed reads.
- [hduart.md](hduart.md) — the half-duplex failure modes in context.
- [programming-owner.md](programming-owner.md) — the v4 transport.
- [binary/commands.md](../binary/commands.md#core-command-table) — `0x03`
  refusal in `BBIO1`.
