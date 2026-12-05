# Programming leases and safe pins (`core_system/programming.c`)

**Status:** current · maintainer-facing.  Source: `Firmware/core_system/programming.c/h`;
the integrated contract is `Firmware/core_system/UART_INTEGRATION.md`.
This page covers the exclusive foreground lease, the mandatory safe-pin policy,
the Timer1 contract and the reset/abort interaction.

## Scope

`programming.c/h` lets one foreground protocol own a defined set of MCU
resources and target pins while it drives a target.  It does not implement a
target algorithm.

| API | Purpose |
|---|---|
| `bp_program_claim(pins, resources, safe, abort, context, lease)` | take an exclusive lease; quiesce only the requested resources/pins |
| `bp_program_valid(lease)` | is this lease still live? |
| `bp_program_active()` / `bp_program_foreground()` | is any lease active / is the caller in foreground context? |
| `bp_program_prepare(lease, state)` | apply a complete safe/active pin state |
| `bp_program_prepare_pins(lease, pins, state)` | prepare only a leased GPIO subset (for example reset/boot pins) |
| `bp_program_release(lease)` | normal release back to the safe policy |
| `bp_program_abort(reason)` | force retirement and notify the owner |
| `bp_program_has(lease, resources)` | does the lease include a resource mask? |
| `bp_program_buffer(lease, &length)` | the leased shared buffer |
| `bp_program_critical_enter/_remaining/_leave` | bounded critical window |
| `bp_program_clock_ready()` | shared Timer1 readiness |

## Resources and pins

`BP_RES_*` covers `UART2`, `SPI1`, `I2C1`, `TIMER23`, `TIMER45`, `OC5`, `ADC`,
`BUFFER`, `PULLUPS` and `POWER`.

- **Timer1, USB and the Bus Pirate's own ICSP pins are never leasable.**
- The owner must leave a legacy mode through its normal cleanup to HiZ first.
- A claim is foreground/IPL0 only and returns false without mutation on an
  invalid or conflicting request.
- The `safe` policy is mandatory, including for a buffer-only lease.  A safe
  output is an explicit latch intent, not a PORT readback.  Other leased pins
  are inputs.
- Claim, full prepare and abort turn the listed resources **off** when they are
  explicitly leased.  With `POWER`, safe/full-prepare push-pull HIGH outputs are
  rejected to avoid back-powering an unpowered target.
- VPP/power switches need external fail-safe bias and must themselves be leased
  pins.  `PULLUPS` includes the v4 VPU selection.
- `bp_program_prepare_pins` releases/detaches that GPIO subset first; a caller
  changing peripheral data pins must stop that peripheral itself.
- The abort callback must not block or reconfigure pins; its context must stay
  alive through release/abort notification.
- Many owners already treat the UART pins, reset/boot pins and only the
  peripherals they actually use as the leased set.  Do not take USB, Timer1 or
  ICSP.

## Critical window and Timer1

`bp_program_critical_enter(lease, window, budget_us)` defers priority 1–6
interrupts, including USB, for at most **`BP_PROGRAM_CRITICAL_MAX_US` = 1000 µs**.
Priority-7 interrupts/traps are not masked.

- The budget starts inside `enter`; setup and return consume it, so a 1 µs
  budget may already have expired before return.
- `DISICNT` expires in hardware even if the caller misses its budget.  Loading
  it adds a fixed two-instruction bootstrap interval to the XC16 masking bound.
- Check `bp_program_critical_remaining` and **always** `leave`.
- `leave` restores interrupt service and, on overrun, revokes the lease to its
  safe policy and reports false.
- Nesting, ISR entry, DISI and a stopped Timer1 are rejected.
- Timer1 must keep running at FCY/8 with `PR1=FFFF` and `T1IE` enabled.  Owners
  may not alter this shared clock.  The absolute Timer1 masked-service bound
  remains below 32768 µs.
- DISI expiry restores IRQ service, **not** safe pins: always leave, then service
  CDC promptly.
- The window is **not** a UART-safe blackout budget.  Four 8N1 bytes at 1 Mbaud
  take about 40 µs; a 1000 µs mask can lose UART data even though the CPU/Timer1
  bound is met.  The owner must also ensure target silence or enough RX
  FIFO/latency margin.  No software API can make pins safe after a wedged or
  powered-off CPU; external fail-safe circuitry remains mandatory.

## Reset and abort interaction

`bp_reset_board_state()` and `bp_timer_reset()` are no longer unconditional
while a programming lease is active:

- A reset request from a **non-foreground** context while a program is active
  returns without parking.
- A foreground reset first aborts the active programming lease
  (`bp_program_abort(BP_ABORT_BOARD_RESET)`); the board then parks in `BP_HIZ`
  with the mode configuration cleared.
- `bp_timer_reset()` likewise returns early while a program is active.

The reset order table in [system.md §Board-state reset](system.md#board-state-reset-bp_reset_board_state)
shows the abort handoff in place.  A USB reset/deconfiguration does not resume a
target session automatically.

## Native coverage

The core suites named in [system.md §Native test coverage](system.md#native-test-coverage)
cover the lease/reset seams; the UART owner tests cover its own abort and drain
paths.  These are host models, not electrical or target conformance tests.

## v3 / v4

The lease API is shared.  The v4 UART programming owner is the first production
consumer; v3 has no equivalent CDC owner.  No hardware qualification is claimed
by this page.

## Related docs

- [uart-baud.md](uart-baud.md) — the fixed-clock solver and policy.
- [usb.md](usb.md) — the CDC owner.
- [system.md](system.md) — reset ordering and the dispatcher.
- [`docs/protocol/uart/programming-owner.md`](../protocol/uart/programming-owner.md)
  — the user-facing owner.
