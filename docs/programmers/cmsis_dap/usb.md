# CMSIS-DAP — USB identity and framing

Part of the CMSIS-DAP documentation set.  This page owns the USB descriptors,
the endpoint pair, the one-packet request/response rule and the reply shapes
for a bad request.  The command bytes are in [commands.md](commands.md); the
entry and deadlines are in [entry.md](entry.md).

## USB identity

The personality is a vendor-class USB **bulk** device, not a HID CMSIS-DAP
device.

| Item | Value |
|---|---|
| VID:PID | `04D8:FB01` |
| `bcdUSB` / `bcdDevice` | 2.00 / 0.02 (`0x0002`; the same value as the CDC image) |
| device class | `0x00` (defined at the interface) |
| configuration | 1 |
| interface | 1 (interface number 0), vendor specific: class `0xFF`, subclass `0`, protocol `0` |
| interface string | `CMSIS-DAP` |
| endpoints | bulk OUT `0x02`, bulk IN `0x82` |
| packet size | 64 bytes in each direction |
| control endpoint | EP0, 8-byte maximum packet |
| power | bus powered, 200 mA requested |

The VID is the Bus Pirate's registered Dangerous Prototypes VID.  `0xFB01` is
the CMSIS-DAP personality PID; the normal CDC image uses `0xFB00`.

## Strings

Two identity layers exist.  The USB descriptors and the CMSIS-DAP `DAP_Info`
replies are not the same strings; hosts may show either.

| Layer | Field | Value |
|---|---|---|
| USB | manufacturer | `Dangerous Prototypes` |
| USB | product | `Bus Pirate v4 CMSIS-DAP` |
| USB | serial | `00000001` |
| USB | interface | `CMSIS-DAP` |
| DAP | vendor | `Bus Pirate` |
| DAP | product | `Bus Pirate CMSIS-DAP` |
| DAP | serial | `00000001` |
| DAP | CMSIS-DAP version | `2.1.0` |
| DAP | firmware version | `9.0` |

The serial is the same in both layers.  The DAP product string is shorter than
the USB product string because it is the host protocol's own product field.
The DAP version strings are compile-time values reported to the host; they are
not a read-back of the running image.  The `DAP_Info` string reply length
includes the terminating NUL byte; see [commands.md](commands.md) §DAP_Info.

## Endpoints and packets

- Endpoint 2 OUT and endpoint 2 IN are both bulk, 64-byte maximum packets.
- **One OUT packet is one complete request.**  A full 64-byte packet is a
  complete request, not a fragment; a shorter packet is also complete.  There
  is no length header and no ZLP terminator.
- **One IN packet is one complete response.**  The host reads at most one
  64-byte packet per request.
- A bare zero-length OUT packet (ZLP) is ignored.  It is not dispatched to the
  DAP layer and does not extend the startup or idle budget.
- A normal command whose response cannot fit in one 64-byte packet is rejected
  with the one-byte error reply `0xFF`; the firmware never fragments that
  response.  An atomic block is the exception: its reply is truncated at the
  packet boundary and its count reports only the complete sub-replies; see
  [commands.md](commands.md) §Atomic commands.
- A normal command that is truncated or cannot be delimited is rejected with
  `0xFF` before the command handler runs.  An atomic block with a truncated
  sub-command stops at its last complete sub-command and reports that count;
  see [commands.md](commands.md) §Atomic commands.
- A request with extra trailing bytes after a complete command is accepted;
  the handler ignores the trailing bytes.

The 64-byte packet size and a packet count of 1 are reported through
`DAP_Info`; a host that sizes transfers from those values sees the same
limits.

## Error replies

| Condition | Reply |
|---|---|
| truncated command or missing operand | `FF` |
| unknown command | `FF` |
| normal command response too large for one packet | `FF` |
| atomic block replies do not all fit | truncated reply, reduced count |
| `07` `DAP_TransferAbort` | no reply |
| `80 00` vendor exit | `80 00` |
| `80` with a different second byte | `FF` |
| other vendor command, `81`–`9F` | command byte followed by `FF` |
| other unknown byte, `A0`–`FF` | `FF` |

`0xFF` as a whole response is an error reply, not a status byte inside a
normal reply.  The host must read it as the entire response to that request.

`DAP_TransferAbort` (`0x07`) is accepted with no reply because the personality
processes one request at a time; there is no in-flight transfer to cancel.  A
host that waits for a reply to `0x07` blocks until its own timeout; the next
request is then served normally.

## Bus reset and deconfiguration

A USB bus reset or interface deconfiguration keeps the same identity and
restarts the startup budget; the full behaviour is in [entry.md](entry.md)
§Host deconfiguration and bus reset.

## Related docs

- [entry.md](entry.md) — entry, deadlines and exit.
- [commands.md](commands.md) — the request/reply tables.
- [host-setup.md](host-setup.md) — the drivers that open the interface.
