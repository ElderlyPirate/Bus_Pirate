# UART — parity, framing and overrun

Part of the UART documentation set (`docs/protocol/uart/`).  How the receive
faults are detected and reported, how the buffer behaves, and how to recover.
The buffer is introduced in [terminal-usage.md](terminal-usage.md).

## Parity and framing flags

The receiver records a parity error and/or a framing error for each word.
When such a word is read, the firmware prints a flag:

| Flag | Meaning | Typical cause |
|---|---|---|
| `-p ` | parity error on the word | parity mode mismatched, or a corrupted bit |
| `-f ` | framing error on the word | baud-rate mismatch, wrong stop bits, a break, or a glitch |

Where the flag appears depends on how the word is read:

- with `r`, the flag comes **before** the value:
  `READ: -p 0x40`; with both flags `READ: -p -f 0x40`.
- in the live display (`[`/`{`), the flag comes **after** the value and is
  printed hard against it: `READ: 0x40-f`; with both flags
  `READ: 0x41-p -f`.  The flag strings end with a space, but there is no space
  between the value and the first flag.

Both flags can appear together.  A word is still delivered — the flags mark
it, they do not stop the mode.

**Recovery:** a framing error almost always means the two ends disagree on
speed (or frame format).  Check the selected speed and the data
bits/parity/stop settings against the sender.  A parity error with a correct
frame means the parity mode is mismatched, or one bit was corrupted.  One
stray `-f` at link start-up or reset is normal line noise.

## Overruns

The [receive ring](terminal-usage.md#receive-buffer-and-overruns) stores each
word with its ninth data bit and its parity/framing flags.  Two events
increment the same overrun counter:

- **Hardware FIFO overrun** — the FIFO was full before the interrupt could
  drain it.  The interrupt clears it and increments the counter.
- **Full software ring** — the ring cannot accept the word; the word is read
  and discarded, and the counter is incremented.

The counter counts **events** since the port was last enabled.  It is **not a
lost-character count**: one hardware-overrun event can correspond to more
than one missing character.  The counter resets whenever the port is enabled
— after `W`, and when `(4)` re-runs the setup.  A `w` disable leaves it intact.  **The count is internal: no command
or status field prints it.**

No overrun message is printed and no LED changes; no `*Bytes dropped*`
message is produced.  The removed bridge/monitor macros are not an alternative
read path.  The only visible effect is that words are missing from `r` or the
live display.

On **v3** the firmware prints `WARNING: Possible buffer overflow` at setup
when the target baud is above the terminal link rate (and again after `(4)`);
slow the target or raise the terminal rate.

**Recovery / avoidance:**

- Reduce the host-side polling interval, or slow the sender.
- After an overrun, the link is still alive.  Read out what is queued and
  continue; nothing needs to be reset.

## Failed reads

`r` (or `r:N`) with nothing waiting prints:

```
UART>r
READ: FAILED, NO DATA0x00
```

This is not a bus error — the receive buffer was empty when asked.  The
no-data token has no trailing newline, and the prompt then prints the zero
the read returns; the result is the glued `0x00`.  With `o2` (DEC) the tail is
`0`; with `o3` (BIN) it is `0b00000000`; with `o4` (RAW) it is an invisible NUL
byte.  In 9-bit mode the tail follows the width, for example `0x0000;9`.

A counted read that runs out of words mixes values and tokens:

```
UART>r:4
READ: 0x41 FAILED, NO DATA0x00 FAILED, NO DATA0x00 FAILED, NO DATA0x00
```

Wait for the sender and read again, or open the live display so words are
shown as they arrive.

## Auto-baud messages

These appear while measuring a rate with the `(4)` macro, not as data errors:

| Message | Meaning |
|---|---|
| `Waiting activity...` | listening for edges on the active receive input (MISO in full duplex, MOSI in half duplex) |
| `Estimated:  <n> bps` | measured rate |
| `Calculated: <n> bps` | nearest common rate from the measurement |
| `** Baud>150k: The BP cannot measure above 150000, Done.` | the measured rate exceeded the 150 kbaud check |
| `** Early Exit!` | a key was pressed, the five-second window expired, or the measurement timer was busy; aborted |

See [macros.md](macros.md).

## Flag cautions

- Clean traffic at a matched speed shows **no** flags.
- A rate mismatch between the two ends produces `-f` framing errors; this is
  not a firmware fault.  At 115200 a 16 MHz-derived peer divider truncates:
  it lands at about 125 kbaud against the preset's about 114.3 kbaud, an
  about 9 % mismatch — use a matched peer (see [hduart.md](hduart.md)
  §Speeds).
- The flag wording and the before/after position rule are per the firmware
  wording; the `-p` (parity) case is **not verified**.
- Flags are per word and survive the ring: the flag belongs to the word that
  was queued with it, not to the one read after it.

## v3 / v4

| Item | v3 | v4 |
|---|---|---|
| `-f` / `-p` reporting | same | same |
| overrun message | none | none |
| receiving buffer | 127 usable words | 127 usable words |
| rate above the terminal link | `WARNING: Possible buffer overflow` | — |
| terminal output buffer | 2048 bytes | 4096 bytes |

## Related docs

- [terminal-usage.md](terminal-usage.md) — the receive ring and examples.
- [macros.md](macros.md) — passive baud `(4)` and the removed paths.
- [edge-cases.md](edge-cases.md) — concrete failure modes.
