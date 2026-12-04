<!--
SPDX-FileCopyrightText: 2026 Bus Pirate contributors
SPDX-License-Identifier: Apache-2.0
Original #209 core documentation; see ../../LICENSES/Apache-2.0.txt and ../../NOTICE
for terms and provenance.
-->

# Fixed-clock UART integration contract

This is the core API handoff, not a UART personality or target programmer.
`FCY` and `BP_UART_CLOCK_HZ` remain 16000000. No oscillator, PLL, wiring or
target-algorithm changes are part of this implementation.

## Baud mathematics and policy

Include `uart_baud.h`. Call `bp_uart_baud_solve(clock_hz, requested, &result)`
and then `bp_uart_baud_check(&result, &policy, &worst_ppm)` in foreground.
The first call finds the best actual reciprocal frequency over both BRGH modes
and all legal 16-bit BRGs. A request outside the union of the hardware ranges
fails; there is no silent rate clamp. Ties prefer a slower rate, then 16x
sampling. Both functions are pure and reentrant, with no register access.

`result` contains:

- `requested_baud`: unchanged nominal host request.
- `clock_hz / divisor`: exact rational nominal output frequency.
- `actual_baud`: nearest integer report, not a value to feed back to the solver.
- `error_ppm`: signed nominal error, rounded to nearest, half away from zero.
- `brgh` and `brg`: the exact pair the hardware owner must apply together.

Policy acceptance uses exact integers, not the rounded reports. With F the
clock, D the divisor, B the requested baud, T the clock uncertainty in ppm and
M the adapter error budget in ppm, the test is:

```
abs(F - B*D)*1000000 + F*T <= B*D*M
```

This covers both extremes of the adapter clock tolerance. `worst_ppm` rounds
up. Policy fields must be below 1000000 ppm; zero maximum error requires exact
frequency with zero uncertainty. `BP_UART_DEFAULT_ERROR_PPM` is 10000 (1%).
Clock uncertainty must be supplied from a justified board/environment budget;
zero means nominal mathematics ONLY, not a measured perfect oscillator.
Reserve the target oscillator, sampling, signal-integrity and other margins
before choosing the adapter budget. There is no universal safe UART percentage.

At 16 MHz, 115200 selects BRGH=1/BRG=34, actual 114285.714..., -7937 rounded
ppm. 250000/500000/1000000 can use BRGH=0 with BRG=3/1/0 respectively and zero
nominal divider error. 460800 has -35494 rounded ppm; 921600 has +85069 ppm.
They fail the default 1% policy and must not be relabeled as 500000/1000000.
A looser explicit target-specific policy is visible in capability reports; it
does not become general high-speed qualification. 115200 is not exactly
representable on the wire, even though its nominal request is matched exactly.

## Owner attachment and control ordering

`cdc_owner_t` no longer accepts baud min/max or independent format masks. It
contains `lease`, `profiles`, `profile_count`, `break_supported`, `apply`, and
`context`. Each `cdc_uart_profile_t` is one exact tuple:

```
{ requested_baud, data_bits, parity, stop_bits,
  { max_error_ppm, clock_tolerance_ppm } }
```

The format bytes use CDC encodings. Core currently accepts PIC24 hardware
profiles for eight data bits, parity 0 (none), 1 (odd), 2 (even), and stop code
0 (one stop) or 2 (two stops). It rejects unsupported formats, duplicate tuples,
zero/oversized tables and rates that fail their accuracy policy. It does NOT
form a Cartesian product: accepting 115200 8N1 and 57600 8O2 does not accept
115200 8O2. There can be 1..`CDC_UART_MAX_PROFILES` (16) tuples.

For example, an owner could declare 115200/250000/500000/1000000 8N1 tuples,
each with a 10000-ppm budget and its qualified board clock uncertainty. The
owner must qualify framing, FIFO latency, buffering, turnaround, target support
and electrical operation before declaring those transport capabilities. Core
has no built-in claim that these rates work on a particular target.

Required integration sequence:

1. Leave a legacy mode through normal cleanup to HiZ. Acquire an exclusive
   `bp_program_claim` lease with `BP_RES_UART2`, the UART pins, reset/boot pins
   and only the other resources actually needed. Declare an explicit safe
   policy and a nonblocking abort callback. Never take over USB, Timer1 or ICSP.
2. Set up a profile table and a `cdc_owner_t`. Call `cdc_owner_attach`. The table
   is copied, solved and accuracy-checked with USB interrupts ENABLED. No solver
   or owner callback runs in EP0. Input profile storage is needed only for the
   duration of attach; context must survive detach/abort. Failed attach does
   not release the caller's lease or change UART/pins. Handle its return value.
3. The existing accepted terminal line coding must match a profile at attach;
   otherwise attach returns `CDC_IO_UNSUPPORTED` without changing that coding.
   Arrange the initial nominal line coding/profile before entry. Attach queues
   a `CDC_CONTROL_SYNC`, not an immediate hardware operation. Session loss
   during preparation cancels attachment rather than attaching a stale session.
4. Implement the callback signature exactly:

   ```c
   cdc_io_status_t apply(cdc_control_kind_t kind,
                         const cdc_control_state_t *state,
                         const cdc_uart_capability_t *capability,
                         void *context);
   ```

   The capability is non-NULL for every event and is the validated plan for
   THAT event, not the latest accepted host coding. Use its `baud.brgh` and
   `baud.brg` together. The callback/state/capability pointers are callback-scoped.
   Return PENDING or BUSY for nonblocking UART drain/turnaround, OK only after
   actual application; other statuses cause foreground safe abort and gate data
   until reconnect. Never reenter CDC I/O/attach/detach from the callback.
5. Before changing UART format/rate, complete previous target transmissions
   (TRMT, not just FIFO space), retire/drain old-format RX under an explicit
   protocol policy, and stop the UART before programming its registers. The
   main pump can drain target RX to checked CDC TX outside the callback while
   the callback reports PENDING. Core's RX boundary prevents later host OUT
   bytes from crossing the control change. Core cannot infer target ACK timing.
6. Map CDC parity none/odd/even to PIC24 PDSEL 0/2/1; map CDC stop code 0/2 to
   STSEL 0/1. Apply BRGH before re-enabling the UART. The legacy `uart2_setup`
   currently forces BRGH=1: the UART owner must add a plan-aware setup API or
   otherwise apply the chosen BRGH while disabled. Passing BRG alone is WRONG.
7. Service `cdc_foreground_service` during idle and backpressure. Use checked
   generation-aware CDC data APIs, not terminal output or borrowed spans.
   A normal detach waits for idle queues/control/BREAK and releases the lease
   to its safe policy. Forced failure/reset follows the core abort contract.

The UART owner must replace baud-to-BRG truncating expressions in its own
application with the shared solver, and remove any competing nearest-divisor
implementation. Preserve commands explicitly defined as literal RAW BRG
values; they are not nominal baud requests. The UART owner also owns UI/host
error presentation and target-specific baud negotiation. No UART application
file or family branch is changed by this core implementation.

## Capability and error reporting

`cdc_uart_capability(index, &cap)` copies an attached owner's profile, exact
plan and worst-case error. `cdc_uart_status(&status)` reports current generation,
attachment, failure/pending abort, capability revision, profile count, applied validity and the last
rejected line coding/reason. These foreground snapshots do not service callbacks.
Both reject inappropriate execution contexts; capability reads cancel after
session loss or lease revocation. Failed snapshots leave their outputs intact.
The legacy `cdc_control_snapshot` retains historical applied bytes; consult
`cdc_uart_status.applied_valid` before treating them as current hardware state.

Attach distinguishes INVALID (bad descriptor/policy/lease), UNSUPPORTED
(unrepresentable rate/format or no matching initial profile), ACCURACY (profile
outside its exact error budget), BUSY, CONTEXT and CANCELLED. Preflight individual
profiles with solve/check if the UI needs a failing profile's detailed math.

Unlisted programming line codings STALL before any IN status is armed. They
do not change accepted/applied state, enqueue an event or invoke the owner.
Rejection diagnostics survive later successful requests; they clear at attach
or USB generation loss. Queue pressure, malformed coding, unsupported profiles,
formats, BREAK and owner/session failures have distinct rejection codes.
GET_LINE_CODING still returns the accepted NOMINAL seven bytes, never actual
rounded frequency. Applied validity is separate and clears on detach/loss.
Default terminal metadata-only line coding (including zero baud) is preserved;
no programming policy or UART register changes are installed for the terminal.

An optional read-only vendor query is provided. The personality may register
`cdc_uart_query_setup` with `usb_register_vendor_setup_handler`, or dispatch to
it from its existing vendor mux. This does NOT happen automatically; preserve
other personality vendor requests and stop dispatching it on terminal exit.
Default terminal descriptors/behavior are unchanged.

Request: bmRequestType=0xC1, bRequest=`CDC_UART_QUERY_REQUEST` (0x5A),
wIndex=0, wValue=(profile_index<<8)|page. Each reply is up to eight bytes,
truncated to wLength; full eight-byte EP0 packets get a terminating ZLP when
the host asks for more. All integers are little-endian. Unknown/malformed
requests and invalid profile indices STALL. No native structs are put on wire.

| Page | Eight-byte contents |
|---|---|
| 0 INFO | version=1, flags, count, last rejection, session u32 |
| 1 FORMAT | requested u32, data bits, parity, stop code, BRGH |
| 2 RATE | rounded actual u32, BRG u16, two zero bytes |
| 3 ERROR | signed nominal error i32 ppm, worst error u32 ppm |
| 4 POLICY | maximum error u32 ppm, clock uncertainty u32 ppm |
| 5 DIVISOR | nominal clock u32 Hz, exact denominator u32 |
| 6 ACCEPTED | accepted line coding (7), zero |
| 7 APPLIED | applied line coding (7), valid flag; zero coding if invalid |
| 8 REJECTED | last rejected line coding (7), rejection code |
| 9 CONTROLS | accepted lines, applied lines, accepted BREAK u16, applied BREAK u16, queue count, uncommitted-stage flag |
| 10 EPOCH | capability revision u32, USB session u32 |

Pages 1..5 use a profile index; other pages require index zero. INFO flag bits
are attached=0, failed=1, applied-valid=2, abort-pending=3. Rejection codes are
the explicitly ordered `cdc_control_reject_t` values in `cdc.h` (0..7).
Reads are observational but, like ANY new USB SETUP, abort an unfinished prior
control stage. They do not cancel already committed controls. Bracket multi-page
reads with EPOCH and INFO: require identical revision/session and a live attached
flag, otherwise retry. Revision changes on attach/invalidation, including normal
detach/reattach in the SAME USB session; it is not a permanent object identifier
across 2^32 changes. The foreground status API supplies the same revision.
The personality/host tool must expose attach failures and inspect control STALLs;
an operating system accepting a COM-port setting is not proof of target baud.

## Timing and qualification obligations

Do not change FCY, PLL, Timer1 setup or DISI conversion. A core critical-window
maximum is NOT a UART-safe masking interval. At 1 Mbaud 8N1 four received bytes
take only 40 us; unbounded USB backpressure cannot be solved by a finite RX ring.
The owner must derive a FIFO/ISR latency budget, use protocol pacing or existing
flow control, report overrun/framing/parity errors and fail safely rather than
silently lose bytes. No additional wires or components are assumed.

MSP430 BSL, STM32/ESP bootloaders, console and SerialUPDI rate selection remain
with their owners. Use documented startup rates, explicit target-supported rate
changes and verified fallback; never silently call 1 Mbaud '921600'. Native
oracles and V3/V4 compilation verify software contracts only. Actual baud,
signal margins, throughput, target behavior and worst-case latency still need
independent hardware qualification; same-clock UART loopback cannot measure
absolute frequency. No such hardware qualification is claimed here.
