# CMSIS-DAP — command reference

Part of the CMSIS-DAP documentation set.  This page is the byte reference for
the DAP commands the probe accepts.  A standard host generates these; the
tables are for a custom host and for reading an error reply.  Framing is in
[usb.md](usb.md); the operations are in
[swd-operations.md](swd-operations.md) and [swo.md](swo.md).

## Conventions

- All values are hexadecimal.
- Multi-byte values in a request are little-endian unless a table says
  otherwise.
- A request is one 64-byte-maximum OUT packet; a reply is one 64-byte-maximum
  IN packet.
- `NN` is a target-dependent value.
- In the simple status replies, `00` is success (`DAP_OK`) and `FF` is an
  error (`DAP_ERROR`).  A transfer status is a different field: `01` is OK;
  see §Transfer.

## Command groups

| Range | Group | Commands |
|---|---|---|
| `00`–`0A` | core | Info, HostStatus, Connect, Disconnect, TransferConfigure, Transfer, TransferBlock, TransferAbort, WriteABORT, Delay, ResetTarget |
| `10`–`13` | SWJ / SWD | SWJ_Pins, SWJ_Clock, SWJ_Sequence, SWD_Configure |
| `14`–`16` | JTAG | not implemented in this SWD-only personality |
| `17`–`1E` | SWO | Transport, Mode, Baudrate, Control, Status, Data, ExtendedStatus |
| `1D` | SWD | SWD_Sequence (inside the SWO range) |
| `7E`, `7F` | atomic | QueueCommands, ExecuteCommands |
| `80` | vendor | Bus Pirate exit `[80 00]` |

## DAP_Info (`00`)

Request `[00, index]`; reply `[00, length, data...]`.  For a string, the
length includes the terminating NUL.

| Index | Reply data | Value |
|---|---|---|
| `01` | string + NUL | `Bus Pirate` |
| `02` | string + NUL | `Bus Pirate CMSIS-DAP` |
| `03` | string + NUL | `00000001` |
| `04` | string + NUL | `2.1.0` (CMSIS-DAP version) |
| `09` | string + NUL | `9.0` (firmware version) |
| `F0` | 1 byte | capabilities: `15` |
| `FD` | 4 bytes | SWO ring size: `512` |
| `FE` | 1 byte | packet count: `01` |
| `FF` | 2 bytes | packet size: `40 00` (64) |
| other | none | empty reply `[00, 00]` |

Capabilities `0x15` = SWD (`0x01`) + SWO UART (`0x04`) + atomic commands
(`0x10`).  JTAG, Manchester SWO, streaming and the COM-port capability are
not advertised.

Example:

```
host -> 00 F0
host <- 00 01 15
```

## Connect, disconnect and configure

| Request | Reply | Meaning |
|---|---|---|
| `02 port` | `[02, selected]` | `port` 0 = autodetect, 1 = SWD; reply 1 means SWD is selected |
| `03` | `[03, 00]` | disconnect; pins released |
| `04 idle retry_lo retry_hi match_lo match_hi` | `[04, 00]` | transfer settings; retry and match-retry are little-endian 16-bit |
| `09 delay_lo delay_hi` | `[09, 00]` | delay in microseconds |
| `0A` | `[0A, 00, 01]` | reset target: `AUX` low 10 ms, high and 10 ms settle |

`DAP_Connect(2)` (JTAG) replies selected `00`: the port stays disabled because
this personality has no JTAG path.

## Host status

| Request | Reply |
|---|---|
| `01 type state` | `[01, 00]` |

The LED state is accepted and ignored; the probe has no host-controlled LED
for this personality.

## Transfer (`05`)

Request `[05, index, count, request..., data...]`; reply
`[05, count, status, data...]`.

The `request` byte selects the transfer:

| Bit | Name | Meaning |
|---|---|---|
| 0 | APnDP | 0 = DP, 1 = AP |
| 1 | RnW | 1 = read, 0 = write |
| 2 | A2 | register address bit 2 |
| 3 | A3 | register address bit 3 |
| 4 | MATCH_VALUE | read only; a 32-bit match value follows the request |
| 5 | MATCH_MASK | write only; the 32-bit data word is the match mask |

A write carries one 32-bit data word after the request byte.  A read carries
no data word unless `MATCH_VALUE` is set.  The reply count is the number of
transfers executed; `status` is the final ACK.

| Status bit | Meaning |
|---|---|
| `01` | OK |
| `02` | WAIT |
| `04` | FAULT |
| `08` | ERROR |
| `10` | MISMATCH |

The status is a bit field: a match failure is reported with the OK and
MISMATCH bits (`11`).  A no-ACK or invalid ACK is not one of the defined bits;
treat any status other than `01` as a failure.
A posted AP read is handled by the probe: the first read returns the previous
value and a following `RDBUFF` read returns the current one.  Worked examples
are in [sessions.md](sessions.md).

The 64-byte packet bounds one `DAP_Transfer`: in practice up to **12 write
transfers** (5 request bytes each) or **15 read words** (4 response bytes
each) fit.  A write list that does not fit is rejected with `FF` before it
starts; a read list whose response would overflow is rejected with `FF` after
the reads that fit.  Split it.  `DAP_TransferBlock` is pre-checked and gives
the same `FF` without starting the block.

## TransferBlock (`06`)

Request `[06, index, count_lo, count_hi, request, data...]`; reply
`[06, count_lo, count_hi, status, data...]`.

- `request` uses the same APnDP/RnW/A2/A3 bits as `DAP_Transfer`.
- A read request carries no data words; a write request carries `count`
  words.
- The 64-byte packet limits one block: up to **14 words written** or
  **15 words read**.  A request that does not fit is rejected with `FF`.
- The reply count is the number of words actually transferred.

## Abort and WriteABORT

| Request | Reply | Meaning |
|---|---|---|
| `07` | none | `DAP_TransferAbort`; no in-flight transfer to cancel |
| `08 index data32` | `[08, status]` | write the DP ABORT register; `00` on SWD, `FF` if not connected |

Do not wait for a reply to `07`.  The next request is served normally.

## SWJ_Pins (`10`)

Request `[10, value, select, wait32]`; reply `[10, pin_state]`.  `wait32` is
little-endian microseconds and is clamped to 3,000,000.

| Bit | Signal | Writable here |
|---|---|---|
| `01` | SWCLK | yes |
| `02` | SWDIO | yes |
| `04` | TDI | no (no-op) |
| `08` | TDO | read only |
| `20` | nTRST | no (no-op) |
| `80` | nRESET | yes |

The reply is the actual pin level.  A selected bit is driven to the requested
level; an unselected bit keeps its state.  Only `SWCLK`, `SWDIO` and `nRESET`
are meaningful on this personality; the JTAG bits read as zero.

## SWJ_Clock (`11`)

Request `[11, freq32]`; reply `[11, 00]` or `[11, FF]`.

- `freq32` is little-endian hertz.
- A request of `0` is rejected with `11 FF`.
- The accepted range is about 512 Hz to 1 MHz; outside it the value is
  clamped to the nearest bound.
- The default request is 1 MHz.
- The delivered clock is lower than the request; see
  [swd-operations.md](swd-operations.md) §Clock.

## SWJ_Sequence (`12`)

Request `[12, count, data...]`; reply `[12, 00]`.

- `count` is the number of clocks, 1–255; `00` means **256 clocks**.
- Each data byte is shifted **LSB first**.
- The 256-clock form is accepted as 32 data bytes.
- The sequence runs at the configured SWD clock and bit order.

This is the command for a line reset, a JTAG-to-SWD switch and a
dormant-to-SWD switch; the host chooses the bytes.

## SWD_Configure (`13`)

Request `[13, config]`; reply `[13, 00]`.

| Field | Meaning |
|---|---|
| bits 0–1 | turnaround: value + 1 clock cycles |
| bit 2 | data phase: 1 = always generate the data phase |
| other bits | ignored |

## SWD_Sequence (`1D`)

Request `[1D, count, sequence...]`; reply `[1D, 00, input-data...]`.

Each sequence starts with an info byte:

| Field | Meaning |
|---|---|
| bits 0–5 | number of clocks, 1–63; `00` means 64 |
| bit 7 | `DIN`: 1 = input sequence, 0 = output sequence |

An output sequence carries the data bytes to shift after its info byte.  An
input sequence carries no data and returns one byte per chunk of up to 8
clocks in the reply.  This is the command for a line reset, a switch sequence
and TARGETSEL.

## JTAG commands (`14`–`16`)

The personality is SWD-only.  `DAP_JTAG_Sequence` (`14`) and
`DAP_JTAG_Configure` (`15`) answer the error byte; `DAP_JTAG_IDCODE` (`16`)
has no JTAG device to scan and returns no IDCODE.  Use the Bus Pirate's
JTAG/OpenOCD set for a JTAG target; see
[JTAG](../../protocol/jtag/README.md).

## SWO commands

| Command | Request | Reply |
|---|---|---|
| `17` Transport | `[17, transport]` | `[17, status]`; 0 none, 1 data; other → `FF` |
| `18` Mode | `[18, mode]` | `[18, status]`; 0 off, 1 UART; other → `FF` |
| `19` Baudrate | `[19, baud32]` | `[19, actual32]`; a 0 request returns 0 |
| `1A` Control | `[1A, control]` | `[1A, status]`; 0 stop, 1 start; other → `FF` |
| `1B` Status | `[1B]` | `[1B, status, count32]` |
| `1C` Data | `[1C, count16]` | `[1C, status, count16, data...]` |
| `1E` ExtendedStatus | `[1E, control]` | `[1E]` + selected fields |

- `DAP_SWO_Data` returns at most 60 bytes in one packet, even if a larger
  count is requested.
- `DAP_SWO_Control(1)` requires transport Data, mode UART and a nonzero baud.
- `DAP_SWO_ExtendedStatus` returns a status byte for control bit `01` and a
  32-bit count for bit `02`; the timestamp bit is not supported.
- The status bits are in [swo.md](swo.md) §Status bits.

## Atomic commands (`7E`, `7F`)

Request `[7E or 7F, NumCmd, command requests...]`; reply
`[7F, NumCmd, command responses...]`.

- Both commands carry a **complete** block in one packet; there is no command
  state between packets.
- `7F` is the strict atomic form; `7E` has the same packet layout and is
  executed in order.  The reply always starts with `7F`.
- `7E` is not allowed inside a block.  A nested `7F` is accepted to a bounded
  depth.
- The reply is assembled in the one 64-byte response packet.  A block whose
  replies do not all fit, or whose next sub-command is truncated, stops at the
  last complete sub-command; the reply count is the number executed, so split
  a large or uncertain block.

Example:

```
host -> 7F 02 10 80 80 00 00 00 00 09 01 00
host <- 7F 02 10 83 09 00
```

`10 83` is the `SWJ_Pins` reply (bit 7 is `nRESET`; the low bits are the other
pin levels) and `09 00` is the `Delay` reply.

## Vendor exit (`80`)

| Request | Reply | Meaning |
|---|---|---|
| `80 00` | `[80, 00]` | leave the personality; CDC is restored |
| `80 xx` (other `xx`) | `FF` | rejected |

Read the reply before closing the handle.  The exit path is in
[entry.md](entry.md) §Getting out.

## Related docs

- [usb.md](usb.md) — packet framing and error replies.
- [swd-operations.md](swd-operations.md) — attach, memory, flash and reset.
- [swo.md](swo.md) — the capture path behind the SWO commands.
- [sessions.md](sessions.md) — worked exchanges.
