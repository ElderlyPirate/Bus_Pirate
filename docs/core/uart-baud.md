# Fixed-clock UART baud solver (`core_system/uart_baud.c`)

**Status:** current · maintainer-facing.  Source: `Firmware/core_system/uart_baud.c/h`;
the integration contract is `Firmware/core_system/UART_INTEGRATION.md`.
This page covers the solver, policy and the exact rate facts.  The CDC owner
data plane is in [usb.md §CDC owner](usb.md#cdc-owner--programming-data-plane);
the resource lease is in [programming.md](programming.md).

## Scope

`uart_baud.c/h` is a pure, reentrant fixed-clock solver.  It performs no
register access and no I/O.  `FCY` and `BP_UART_CLOCK_HZ` remain **16 MHz**.

| API | Purpose |
|---|---|
| `bp_uart_baud_solve(clock_hz, requested, &result)` | find the best reciprocal frequency over both BRGH modes and all legal 16-bit BRGs |
| `bp_uart_baud_check(&result, &policy, &worst_ppm)` | apply the exact-integer error policy |
| `bp_uart_baud_result_t` | `requested_baud`, `clock_hz`, `divisor`, `actual_baud`, `error_ppm`, `brgh`, `brg` |

A request outside the union of the hardware ranges fails; it is never clamped
or renamed.  Ties prefer the slower rate, then 16x sampling.  The caller must
apply **BRGH and BRG together**.  Passing BRG alone is wrong.

## Policy

With F the clock, D the divisor, B the requested baud, T the clock uncertainty
in ppm and M the adapter error budget in ppm, acceptance is:

```
abs(F - B*D)*1000000 + F*T <= B*D*M
```

- `BP_UART_DEFAULT_ERROR_PPM` is 10000 (1 %).
- Both policy fields must be below 1,000,000 ppm.
- `worst_ppm` rounds up.
- Zero clock uncertainty means **nominal mathematics only**, not a measured
  perfect oscillator.
- Reserve the target oscillator, sampling, signal-integrity and other margins
  before choosing the adapter budget.  There is no universal safe UART
  percentage.
- A tighter/looser explicit target policy is visible in the capability report;
  it does not become general high-speed qualification.

## Exact rates at 16 MHz

| Request | Plan | Nominal actual | Result |
|---|---|---|---|
| 115200 | BRGH=1, BRG=34 | 114285.714… bps | **not exact**; −7937 rounded ppm; passes only within the 1 % policy and an adequate clock budget |
| 9600 | BRGH=1, BRG=416 | 9592.3… bps | passes the default policy |
| 31250 | BRGH=1, BRG=127 | 31250 bps | exact divider |
| 250000 | BRGH=0, BRG=3 | 250000 bps | exact divider |
| 500000 | BRGH=0, BRG=1 | 500000 bps | exact divider |
| 1000000 | BRGH=0, BRG=0 | 1000000 bps | exact divider |
| 460800 | — | — | −35494 rounded ppm; **fails the 1 % policy**; do not relabel as 500000 |
| 921600 | — | — | +85069 ppm; **fails the 1 % policy**; do not relabel as 1000000 |

The production programming-owner tuple set is in
[`docs/protocol/uart/programming-owner.md`](../protocol/uart/programming-owner.md).
No production profile is enabled without a board/environment/transport
qualification record and a nonzero clock-uncertainty bound.  The core fixture's
500 ppm value is not production clock data.

## UART mode use

The UART mode uses the solver for its ten fixed presets and a nominal policy;
it does not expose a raw BRG field.  A failed solve marks a command error and
does not silently select another rate.  The v3 console `b` command is separate:
its menu still has the legacy raw-BRG entry documented in
[generic/navigation.md](../generic/navigation.md#terminal-baud--b).

## v3 / v4

The solver is shared.  v3's terminal console is UART1/FTDI; the v4 CDC owner uses
UART2.  No oscillator tolerance or production qualification is claimed for
either board by this page.

## Related docs

- [programming.md](programming.md) — leases, safe pins and Timer1.
- [usb.md](usb.md) — the CDC owner attachment and data plane.
- [system.md](system.md) — boot and terminal serial setup.
- [`docs/protocol/uart/`](../protocol/uart/README.md) — the user-facing UART set.
