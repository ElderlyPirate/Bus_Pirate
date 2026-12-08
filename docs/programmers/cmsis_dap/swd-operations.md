# CMSIS-DAP — SWD operations

Part of the CMSIS-DAP documentation set.  This page covers what the probe does
for the host on the SWD wires: attach, halt and resume, memory, flash,
multi-drop/dormant and nRESET.  The byte tables are in
[commands.md](commands.md); the host setup is in [host-setup.md](host-setup.md).

## Where the work sits

The probe is a **transport**, not a debugger.  It shifts the SWD frames the
host gives it and returns the ACK and data.  The host decides what to read or
write, how to halt the core, which flash algorithm to run and when to reset.

| Operation | Probe's part | Host's part |
|---|---|---|
| attach | line reset and IDCODE transfer | select DP, check IDCODE |
| halt / resume | transfer the halt-register write | choose the core and the bit |
| memory | AP/DP reads and writes | address map, size, posted reads |
| flash | memory writes and status reads | flash algorithm, erase/program/verify |
| multi-drop | shift line reset, alert and TARGETSEL | choose the DP and its target |
| nRESET | drive `AUX` | reset policy and timing |

## Attach

A normal SWD attach is:

1. `DAP_Connect(1)` to select SWD and arm the pins.
2. A line reset: at least 50 clocks with `SWDIO` high.
3. The JTAG-to-SWD sequence (`0xE79E`) if the target may be in JTAG mode.
4. A second line reset.
5. Read `IDCODE` from DP register 0.

The probe implements the sequences as `DAP_SWJ_Sequence` (`0x12`) and
`DAP_SWD_Sequence` (`0x1D`); the host chooses the order.  A worked exchange is
in [sessions.md](sessions.md) §Attach and IDCODE.

If `IDCODE` reads back as all zeros or the ACK is not OK, the target is not
responding.  Check power, ground, `SWDIO`/`SWCLK`, and whether the target is
held in reset.

## Halt and resume

Halt and resume are core debug operations, not probe commands.  The host
writes the core's debug halt register (for Cortex-M, `DHCSR`) through the AP
and reads back the status.  The probe only shifts those transfers.

`DAP_Transfer` and `DAP_TransferBlock` are the two transfer forms; see
[commands.md](commands.md) §Transfer.  A posted read is handled as the SWD
protocol requires: the read of an AP register returns the previous value and a
following `RDBUFF` read returns the current one.

## Memory

Use `DAP_Transfer` or `DAP_TransferBlock` with the AP register the host needs
(for example `DRW` for memory access).  The probe does not know the target's
memory map; the host does.

A 64-byte packet limits one block transfer: up to **14 words written** or
**15 words read**.  The host splits larger transfers.  A block request that
does not fit is rejected with `0xFF`.

## Flash

Flash programming is the host's target algorithm.  OpenOCD and pyOCD load a
flash driver into the target's RAM (or use the target's ROM loader), then use
memory writes, status polls and resets.  The probe supplies those transfers.

The probe does not contain a flash database and does not identify the flash
chip.  If the host does not recognize the target or its flash, attach and
memory access can still work while programming fails; that is a host/target
support question, not a probe failure.  See the host tool's target support.

## Multi-drop and dormant

A multi-drop SWD bus has several debug ports on the same `SWDIO`/`SWCLK`
pair.  The host selects one with a TARGETSEL sequence after a line reset; no
extra wire is used.

The probe implements the bit sequences, not the selection policy:

- line reset: `DAP_SWJ_Sequence` or `DAP_SWD_Sequence` with `SWDIO` high;
- JTAG-to-SWD: the 16-bit `0xE79E` sequence;
- dormant-to-SWD: the 16-bit `0xE3BC` sequence;
- TARGETSEL: the host's 32-bit DP ID plus parity.

The host tool's multi-drop support chooses the DP.  The probe does not scan
for DPs or keep a target table.

## nRESET

`AUX` (header pin 5) is the reset output.  It is idle high after
`DAP_Connect`.

| Request | Effect |
|---|---|
| `0x0A` `DAP_ResetTarget` | `AUX` low for 10 ms, then high and 10 ms settle; reply `0A 00 01` |
| `0x10` `DAP_SWJ_Pins` with bit 7 | drive `AUX` to the requested level; reply returns the pin state |

The host's reset policy decides whether to use `nRESET`, a software reset
(`SYSRESETREQ`) or no reset.  For OpenOCD, set `reset_config` in the target
file or on the command line; `reset_config none` leaves the reset line alone.
The probe has no TRST and no open-drain reset; `AUX` is push-pull.

## Clock

`DAP_SWJ_Clock` (`0x11`) sets the SWD clock request.  The accepted request
range is about **512 Hz to 1 MHz**; a request outside it is clamped to the
nearest bound and a request of `0` is rejected with `11 FF`.  The default
request is 1 MHz.

The delivered `SWCLK` is lower than the request because the bit loop
dominates; treat the rate and the pulse widths as **unverified** and
calibrate them for the target setup.

## Related docs

- [commands.md](commands.md) — the transfer and sequence bytes.
- [sessions.md](sessions.md) — worked attach, memory and flash sessions.
- [host-setup.md](host-setup.md) — OpenOCD, pyOCD and GDB.
- [JTAG](../../protocol/jtag/README.md) — the separate JTAG paths.
