# Locked-chip SWD DP scan

**Status:** maintainer-facing diagnostic procedure.  It answers "is the chip
alive on SWD?" without resetting, halting or programming it.  The recorded run
used SWD probe image `6c263e88`; current build head is **`d82945f6`**.  This is
a DP-level read only: the probe performs the SWD line reset and reads DPIDR,
then stops.  No OpenOCD target is created, so there is no target examination,
halt, debug request or system reset.

Use it when a chip is locked, when its state must be preserved, or when a
different probe fails and the chip itself is suspect.  This is a bench
procedure, not a test; the normal SWD procedure is
[swd-stm32f103-e2e.md](swd-stm32f103-e2e.md).

## Safety rules

- Do **not** connect nRESET.  The Bus Pirate `AUX`/`CS` reset line stays
  unconnected.
- Do **not** connect the Bus Pirate `+3V3`.  Power the target separately.
- Common ground is mandatory: target GND, power-source GND and Bus Pirate GND.
- If another probe is also wired to SWDIO/SWCLK, disconnect it or put its pins
  in high impedance.  Only one probe may drive the SWD lines.
- `reset_config none` is set before `init`; the script has no `reset`, `halt`
  or `program` command.

## Wiring

| Bus Pirate v4 | Target |
|---|---|
| `GND` | `GND` |
| `CLK` | `SWCLK` |
| `MOSI` | `SWDIO` |

The target is powered from its own supply.  In the recorded run it was a chip
in a socket powered from a Husky 3.3 V rail, with Husky GND common to the Bus
Pirate GND.  Husky SWDIO/SWCLK were not driving the lines.

## Procedure

1. Flash the Bus Pirate v4 with a default image that includes CMSIS-DAP.
2. Enter CMSIS-DAP from `BBIO1` with `0x0A`; the probe becomes `04D8:FB01`.
3. Run the no-reset scan configuration from the repository root:

```
openocd -f Firmware/tests/swd_no_reset_dp_scan.cfg
```

The configuration is:

```tcl
interface cmsis-dap
transport select swd
adapter speed 100
reset_config none

source [find target/swj-dp.tcl]
swj_newdap chip cpu -expected-id 0
dap create chip.dap -chain-position chip.cpu

init
shutdown
```

## Recorded result

```text
Info : Using CMSIS-DAPv2 interface with VID:PID=0x04d8:0xfb01, serial=00000001
Info : CMSIS-DAP: SWD supported
Info : CMSIS-DAP: Atomic commands supported
Info : CMSIS-DAP: FW Version = 2.1.0
Info : CMSIS-DAP: Interface Initialised (SWD)
Info : SWCLK/TCK = 1 SWDIO/TMS = 1 TDI = 0 TDO = 0 nTRST = 0 nRESET = 1
Info : CMSIS-DAP: Interface ready
Info : clock speed 100 kHz
Info : SWD DPIDR 0x1ba01477
Warn : gdb services need one or more targets defined
shutdown command invoked
```

`DPIDR 0x1ba01477` is the common ARM Cortex-M3 SW-DP value.  The chip answered
at DP level, so its SWD physical interface and power/ground are alive.

A separate generic `cortex_m` target examination on the same locked chip
failed after the DPIDR read.  That is consistent with a locked/protected AP or
a generic target mismatch; it is not evidence that the DP is dead.  No reset
was issued during either attempt.

## Interpretation

- **DPIDR reads:** the chip's SWD PHY responds.  If another probe cannot see
  it, check that probe's wiring, adapter configuration, reset behaviour and
  whether it is trying to reset or examine a protected AP.
- **DPIDR does not read:** check target power, common ground, SWCLK/SWDIO
  continuity, line contention and probe speed.  Try 10 kHz or 100 kHz before
  assuming the chip is dead.
- **DPIDR reads but AP/memory reads fail:** expected on a locked chip.  Do not
  reset or erase it unless that is explicitly intended.

This scan is diagnostic only.  It does not clear readout protection, read
protected memory, or prove that the target can be debugged or programmed.

## Related

- [swd-stm32f103-e2e.md](swd-stm32f103-e2e.md) - the normal single-drop SWD
  procedure.
- [swd-architecture.md](swd-architecture.md) - the DP/sequence path.
- [swd-verification.md](swd-verification.md) - the evidence record.
