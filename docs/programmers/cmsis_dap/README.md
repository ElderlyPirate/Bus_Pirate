# CMSIS-DAP v2 SWD/SWO probe

**Status:** current · the v4 runtime CMSIS-DAP v2 personality, an SWD debug
probe with NRZ SWO capture.

CMSIS-DAP is a **runtime personality** in the default Bus Pirate v4 image.  It
is not a separate firmware and there is no terminal mode.  From the binary
bitbang layer (`BBIO1`) the entry byte `0x0A` detaches the CDC device, the v4
re-enumerates as a vendor-class USB bulk device (`04D8:FB01`), and OpenOCD or
pyOCD drive it through their standard CMSIS-DAP support; GDB connects through
their GDB server.  When the personality ends it releases the SWD pins and
restores the CDC device.

The v4 is the only board with a USB device port; a v3 build that forces the
feature stops at compile time.  The personality is included in the default v4
image; the v4 all-features custom set leaves it out (add the feature switch to
keep it).

**Who it is for:** an operator debugging, inspecting memory or programming an
ARM SWD target with a standard CMSIS-DAP host tool.

This README is a map, not the manual; the details live in the files below.

| File | Covers |
|---|---|
| [entry.md](entry.md) | build availability, `0x0A`, CDC detach, budgets, exit and CDC restore |
| [usb.md](usb.md) | USB identity, descriptors, packet framing, ZLPs, error replies |
| [wiring.md](wiring.md) | signals, v4 pin numbers, pull-ups, supply, levels, SWO input |
| [host-setup.md](host-setup.md) | OpenOCD, pyOCD, GDB, Windows/Linux/WSL drivers |
| [swd-operations.md](swd-operations.md) | attach, halt/resume, memory, flash, multi-drop, nRESET |
| [swo.md](swo.md) | NRZ capture on `MISO`, baud, `DAP_SWO_*`, ring and status |
| [commands.md](commands.md) | DAP command groups and request/reply tables |
| [sessions.md](sessions.md) | worked byte exchanges and host sessions |
| [edge-cases.md](edge-cases.md) | no target, locked DP, malformed requests, USB reset |
| [licensing.md](licensing.md) | Apache-2.0 port, BSD-3-Clause Free-DAP, existing terms |

## The five-minute version

- **Build:** included in the default v4 image; v3 cannot enable it.  No
  separate hex, no menu entry.
- **Enter:** reach `BBIO1` with 20 × `0x00`, then send byte `0x0A`.  A normal
  terminal cannot send NUL bytes, so use a host program or script (see
  [entry.md](entry.md)); CDC disappears and `04D8:FB01` appears.
- **Host:** use the standard `cmsis-dap` support in OpenOCD or pyOCD.  There is
  no Bus Pirate-specific host tool.
- **Deadlines:** about 120 s from attach to the first complete request, then
  about five minutes of idle.  The vendor exit is `[0x80, 0x00]`.
- **Wiring:** `CLK`→`SWCLK`, `MOSI`→`SWDIO`, `AUX`→`nRESET`, `MISO`←`SWO`,
  `GND`→`GND`.  No probe-side pull-up; most target boards carry the `SWDIO`
  pull-up and `SWCLK` pull-down — a bare SoC needs both added; see
  [wiring.md](wiring.md) §Pull-ups.  The target is powered externally.
- **Limits:** SWD and NRZ SWO only.  No JTAG, no Manchester SWO, no WinUSB
  streaming.

## Availability (summary)

| Feature | v3 | v4 |
|---|---|---|
| build | not available (compile-time refusal) | included in the default image |
| entry `0x0A` | answers `0x00`, then `BBIO1` | enters the personality |
| USB personality (`04D8:FB01`) | — | yes |
| SWD transport | — | yes |
| SWO NRZ capture | — | yes |
| JTAG transport | — | no — SWD only |
| target power from the Bus Pirate | — | no — the target is powered externally |
| custom v4 feature set | — | add the switch to keep it |

A prebuilt v3 image answers `0x0A` with `0x00` and reprints `BBIO1`; no wiring
or host change fixes that.  The build route is
[dev/building.md](../../dev/building.md).

## Wiring headline

| Bus Pirate | Header pin | Target | Required |
|---|---:|---|---|
| `CLK` | 2 | `SWCLK` | yes |
| `MOSI` | 1 | `SWDIO` | yes |
| `AUX` | 5 | `nRESET` | optional, recommended |
| `MISO` | 3 | `SWO` / `TRACESWO` | optional, SWO only |
| `GND` | 12 | `GND` | yes |
| `+3V3` | 10 | — | no — leave unconnected |

The probe drives `SWCLK` and `SWDIO` push-pull and supplies neither SWD line
bias; the target needs its own `SWDIO` pull-up and `SWCLK` pull-down.  Power
the target externally and share ground.  Do not connect `+3V3` (pin 10): it is
the board's switched rail, off in DAP mode, not a target supply.  Details are
in [wiring.md](wiring.md) §Pull-ups and §Supply.

## Names used in this set

The firmware's own strings are the authority.  The USB product string is
`Bus Pirate v4 CMSIS-DAP`; the DAP product string is `Bus Pirate CMSIS-DAP`.
The full identity table is in [usb.md](usb.md) §Strings.

## Limits & out of scope

- **v4 only.**  The v3 has no USB device port and the build refuses the
  feature.
- **SWD only.**  The imported core has no JTAG path in this build; JTAG
  commands are not supported.  Use the Bus Pirate's JTAG/OpenOCD set for a
  JTAG target.
- **NRZ SWO only.**  Manchester encoding and the WinUSB streaming transport
  are not implemented.
- **No target power.**  The probe drives the signal pins; the target must be
  externally powered with a common ground.
- **No target database.**  The probe shifts SWD; the host owns the target
  type, flash algorithm, breakpoints and reset policy.
- **No Bus Pirate-specific host software.**  The personality exists to be
  driven by the standard CMSIS-DAP path.

## Related docs

- Entry layer and shared framing:
  [docs/protocol/binary/](../../protocol/binary/README.md) and
  [entering-and-framing.md](../../protocol/binary/entering-and-framing.md).
  The `0x0A` entry and the personality are owned by this set.
- Shared terminal grammar: [docs/generic/](../../generic/README.md).
- The sibling v4 programmer personality:
  [AVRISP-MKII](../avrisp/README.md).
- The Bus Pirate JTAG paths: [JTAG](../../protocol/jtag/README.md) and
  [OpenOCD](../../tools/openocd/README.md).
- Capability index: [docs/SPEC.md](../../SPEC.md).
- Build and flash: [dev/building.md](../../dev/building.md),
  [dev/flashing.md](../../dev/flashing.md).
