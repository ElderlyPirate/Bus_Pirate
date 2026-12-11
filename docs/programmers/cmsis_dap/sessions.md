# CMSIS-DAP — worked sessions

Part of the CMSIS-DAP documentation set.  These are short examples of the
byte exchanges the probe produces.  The full command catalogue is in
[commands.md](commands.md); the host tool commands are in
[host-setup.md](host-setup.md).

## How to read the examples

- `host ->` is one request: one 64-byte-maximum USB OUT packet.
- `host <-` is the reply: one 64-byte-maximum USB IN packet.
- All values are hexadecimal.  Target-dependent bytes are marked `NN` or
  called out in the text.
- The examples assume `DAP_Connect` has selected SWD where the operation needs
  an active port.

## Enter and leave

The entry is from `BBIO1`:

```
host -> 00 00 ... (20 × 00)
host <- "BBIO1"

host -> 0A
# the CDC port disappears; 04D8:FB01 appears

host -> 80 00
host <- 80 00
# the CDC port returns; "BBIO1" is printed

host -> 0F
host <- 01
# banner and HiZ>
```

`0F` is sent on the restored CDC binary port, not on the DAP bulk interface.

## Identity

```
host -> 00 F0
host <- 00 01 15
```

Capabilities `15` = SWD + SWO UART + atomic commands.

```
host -> 00 02
host <- 00 15 42 75 73 20 50 69 72 61 74 65 20 43 4D 53 49 53 2D 44 41 50 00
```

The product string is `Bus Pirate CMSIS-DAP`; the length `15` (21) includes
the terminating NUL.  The USB product string is longer
(`Bus Pirate v4 CMSIS-DAP`); see [usb.md](usb.md).

```
host -> 00 03
host <- 00 09 30 30 30 30 30 30 30 31 00

host -> 00 04
host <- 00 06 32 2E 31 2E 30 00
```

Serial `00000001`; CMSIS-DAP version `2.1.0`.

```
host -> 00 FF
host <- 00 02 40 00

host -> 00 FD
host <- 00 04 00 02 00 00
```

Packet size 64; SWO ring 512.

## Attach and IDCODE

```
host -> 02 01
host <- 02 01
```

Connect selected SWD.  A line reset is 56 clocks with `SWDIO` high:

```
host -> 12 38 FF FF FF FF FF FF FF
host <- 12 00
```

Switch a target that may be in JTAG mode to SWD (`0xE79E`, LSB first):

```
host -> 12 10 9E E7
host <- 12 00
```

A second line reset, then read `IDCODE` from DP register 0:

```
host -> 12 38 FF FF FF FF FF FF FF
host <- 12 00

host -> 05 00 01 02
host <- 05 01 01 77 14 A0 2B
```

`77 14 A0 2B` is an example IDCODE (`0x2BA01477`); the real value is the
target's.  A no-ACK status means the target did not answer.

## Memory read

Read one word from the AP data register (`DRW`) with a block transfer:

```
host -> 06 00 01 00 0F
host <- 06 01 00 01 78 56 34 12
```

`78 56 34 12` is example data (`0x12345678`); the address and value are
target-specific.  For a larger block, raise the count; the probe accepts up to
15 words in one read packet.

## Atomic block

Two commands in one packet: set `nRESET` high and delay 1 µs (the delay field
is in microseconds, so `01 00` is one).

```
host -> 7F 02 10 80 80 00 00 00 00 09 01 00
host <- 7F 02 10 83 09 00
```

The reply count is 2.  `10 83` is the pin reply (bit 7 is `nRESET`; the low
bits are the other SWD pins); `09 00` is the delay reply.  The same block with
`7E` as the first byte has the same reply shape.

## SWO

Announce the ring and select the transport and mode:

```
host -> 00 FD
host <- 00 04 00 02 00 00

host -> 17 01
host <- 17 00

host -> 18 01
host <- 18 00
```

Set 1 Mbaud and start capture:

```
host -> 19 40 42 0F 00
host <- 19 40 42 0F 00

host -> 1A 01
host <- 1A 00
```

Poll and read.  The counts below are examples:

```
host -> 1B
host <- 1B 01 00 00 00 00

host -> 1C 10 00
host <- 1C 01 04 00 42 50 2D 53
```

`1B` reports status `01` (active) and a pending count.  `1C` requests 16 bytes
and returns 4; `42 50 2D 53` is `BP-S` in this example.  Stop:

```
host -> 1A 00
host <- 1A 00
```

A request for more than 60 bytes returns at most 60 in one packet.  The
status bits and the ring rules are in [swo.md](swo.md).

## Rejected requests

```
host -> 11 00 00 00 00
host <- 11 FF

host -> 05
host <- FF

host -> 06 00 FE 7F 0F
host <- FF

host -> FE
host <- FF
```

Zero clock is refused; a truncated command, an oversized block read and an
unknown command all return the one-byte error reply.  `DAP_TransferAbort`
(`07`) has no reply:

```
host -> 07
# no reply; the next request is served normally
host -> 00 F0
host <- 00 01 15
```

## Host tool session

After entry, let the host tool do the enumeration.  OpenOCD discovery:

```
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -c "adapter speed 100" \
  -c "init" -c "shutdown"
```

The run reports a CMSIS-DAP device with serial `00000001`; with no target the
DP/IDCODE error is expected.  `pyocd list` shows the probe by its USB strings
(`Dangerous Prototypes` / `Bus Pirate v4 CMSIS-DAP`, serial `00000001`).  A
target session is in [host-setup.md](host-setup.md).

A target program run through the same OpenOCD path ends with its success
messages:

```
** Programming Started **
** Programming Finished **
** Verify Started **
** Verified OK **
```

Success is the programming and verify completion; a failure stops before
`** Verified OK **`, and the exact wording follows the OpenOCD version.

## Related docs

- [commands.md](commands.md) — every command and reply shape.
- [usb.md](usb.md) — the packet and error rules used above.
- [swd-operations.md](swd-operations.md) — what the SWD exchanges do.
- [swo.md](swo.md) — the SWO capture path.
