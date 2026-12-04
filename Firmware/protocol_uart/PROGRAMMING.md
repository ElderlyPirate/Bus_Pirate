<!--
SPDX-FileCopyrightText: 2026 Bus Pirate contributors
SPDX-License-Identifier: Apache-2.0
-->

# Fixed-clock UART application

Original #229 documentation is Apache-2.0; see [NOTICE](../../NOTICE) for the
per-component split and [the license text](../../LICENSES/Apache-2.0.txt).
The firmware and linked dependencies are not uniformly Apache-2.0.

This family consumes core `fa96f28d` and `core_system/UART_INTEGRATION.md`.
It does not change FCY, PLL, Timer1, USB core, or DISI conversion. Software
regressions are not physical UART or target qualification.

## Baud ownership and board limitations

UART2 nominal requests now use `bp_uart_baud_solve` and
`bp_uart_baud_check`. `uart2_setup_plan` consumes BOTH BRGH and BRG after
disabling UART2. The console's 1% check with zero uncertainty is explicitly
nominal mathematics, not an oscillator qualification. A rejected request is
not clamped or renamed. UART2 custom/raw-BRG entry and ART1 are removed. The exported
`UART_BRG_SPEED` table is retained ONLY for the fixed core's V3 UART1 host-console
ABI; it is not a UART2 target-programming path.

Evidence available in this checkout:

| Board | Source | What it establishes | Default qualified CDC profiles |
| --- | --- | --- | --- |
| V3 | `core_system/base.c`: FNOSC=FRCPLL, POSCMOD=NONE; `base.h`: FCY=16000000 | Internal oscillator/PLL selection and nominal CPU frequency, NOT an error bound | None; host connection is UART1/FTDI, not this native-USB CDC owner |
| V4 | `core_system/base.c`: FNOSC=PRIPLL, POSCMOD=HS, PLLDIV=DIV3; `main.c`: CLKDIV=0 | Primary oscillator/PLL selection and nominal clock division, NOT crystal tolerance, loading, drift, or transport qualification | None without a qualification record |

This checkout has no oscillator BOM, part tolerance/temperature specification,
or independent clock qualification record from which to derive a nonzero
production ppm bound. In particular, PLL selection does not improve the
source's fractional frequency uncertainty. The core fixture's 500 ppm is NOT
used as production data. No default accurate-rate claim is invented.

For a qualified V4 build, `BP_UART_V4_QUALIFICATION_RECORD` must identify a
real board/environment/transport record (a C string), and
`BP_UART_V4_CLOCK_TOLERANCE_PPM` must give that record's total worst-case
uncertainty, including measurement/specification uncertainty. Both are
required. Zero is rejected as a production clock bound. Do not define these
merely to enable the feature. A single room-temperature reading is not a
bound for all boards or operating conditions.

`uart_programming_profiles` filters these exact candidate tuples through the
core policy, with a 10000 ppm adapter budget after reserving peer margins:

- 9600: 8N1, 8O1, 8E1; 19200: 8E1; 57600: 8N1, 8E1.
- 115200: 8N1, 8O1, 8E1, 8E2.
- 250000, 500000, 1000000: each 8N1 and 8E2.

The table has at most 16 entries, not a Cartesian product. A clock budget that
rejects 115200 does not remove other tuples that pass. At 16 MHz, 115200 is
114285.714... on wire (BRGH=1/BRG=34), NOT exact 115200. With this 1% adapter
budget its allowable clock uncertainty is at most 2080 ppm. The exact-divider
250000/500000/1000000 use BRGH=0, BRG=3/1/0. Neither 460800 nor 921600 is in
the table, and neither is silently substituted by a nearby nominal rate.

The public `uart_bridge_begin` API also accepts caller-owned qualified exact
tuples. This is the core's declaration model, not an evidence-validation
service; callers must retain the actual qualification record. Core copies,
solves and checks the table before accepting it. No hardware callback runs
inside EP0. An absent initial tuple returns UNSUPPORTED; a failing budget
returns ACCURACY. Failed attachment releases the caller's newly acquired lease.

## Entry, data and controls

On V4, UART macro 5 selects the qualified full-duplex CDC programming
personality; macro 6 selects the qualified single-wire personality. With the
default empty qualified set they print an explicit error and leave the board
in HiZ, never in a legacy programming fallback. Selecting programming always
cleans up the manual terminal to HiZ first. Qualified entry asks for confirmation,
drains console output, then re-enumerates using a
family-owned BREAK-capable ACM descriptor. The core terminal descriptor is
unchanged. The host must reopen at a listed tuple within ten seconds, send no
payload before APPLIED becomes valid, and tolerate the intentional disconnect.
If 115200 is excluded, select another listed initial tuple, not default 115200.

The owner leases UART2, Timer2/3 and MOSI/MISO/CS/CLK. Timer2 provides the
bounded checked FIFO service; Timer3 is reserved by the paired resource lease.
It never leases USB, Timer1, power or pull-ups. Reset/boot safe state is input/released; target fail-safe
pull-ups and voltage compatibility remain fixture requirements.

| Function | Pin / behavior |
| --- | --- |
| UART TX | MOSI; push-pull in full duplex, forced open-drain in single-wire |
| UART RX | MISO in full duplex; MOSI in single-wire |
| Logical DTR | CS, active-low open-drain: asserted=LOW, deasserted=released |
| Logical RTS | CLK, active-low open-drain: asserted=LOW, deasserted=released |
| BREAK | Continuous MOSI LOW via GPIO after TRMT/RX drain; finite/indefinite duration handled by core foreground scheduling |
| Abort | Core stops UART/PPS and releases leased pins before software-only owner retirement |

These are separate logical control signals, not an automatic ESP transistor
reset circuit or a target-specific boot sequence. Verify target polarity and
meaning before connecting CS/CLK to reset/boot pins.

Raw data uses checked session-aware CDC copy APIs exclusively. It contains no
console text, ACK insertion, byte escapes or newline conversion. Host staging
is bounded to128 bytes and target staging to64 bytes, backed by the UART's
bounded TX/RX rings; target bytes are not silently
discarded under USB backpressure. Hardware/ring overrun, parity/framing errors,
USB failure or a five-second stuck TX/echo wait abort the lease safely. The
status API retains the fault and abort reason. A finite ring cannot absorb an
unbounded unsolicited stream: host/target protocol pacing is mandatory.

Controls remain ordered by the core's OUT boundary. The owner returns PENDING
while previously consumed host data is awaiting the UART, TRMT is false, old
RX is queued/in flight, the checked CDC ACK fence is incomplete, or the
configured turnaround guard has not elapsed. The normal personality uses a
100 us guard; this is a declared application policy, NOT proof of a target's
ACK deadline. The foreground pump continues servicing CDC throughout. Each
callback consumes its own validated capability, mapping CDC odd/even to PIC24
PDSEL 2/1 and CDC stop code 2 to STSEL=1. Line changes while BREAK is held keep
the GPIO LOW and update disabled UART registers without a release pulse.

Do not send payload while BREAK is asserted. An attempted payload is an
explicit `UART_BRIDGE_BREAK_DATA` fault rather than an ordered STOP BREAK
deadlock or delayed surprise transmission. Single-wire TX retires exactly its
expected local echo, preserving peer words already queued or following it.
Missing local echo is a bounded failure, not permission to discard a peer word.

Checked eight-bit single-wire operation uses a leased Timer2 service at about
2.4 character times: at most three RX reads before four TX FIFO writes. The
256-word TX ring also journals expected echoes; only verified echoes free
slots, and at most eight hardware-submitted words may remain unacknowledged.
A mismatch/flag error is retained as received data and stops further refill.
After expected echoes are exhausted, following peer bytes are preserved even
when equal to the last TX byte. Manual/V3/nine-bit paths remain separate.

At the start of an HD run, the owner gathers up to128 host bytes or waits2ms
from the first accepted host data. This is bounded startup latency, not an
inter-character delay; active runs do not wait at that gate. An HD enqueue is
at most64 bytes, including both spans across the host-ring wrap, and publishes
the UART producer once. The wrap path uses a64-byte temporary buffer. This
prevents already-staged bytes from waiting through another foreground turn.
Finite buffering does not promise continuity through arbitrary host pauses.
Bench pacing/data results do not enable production profiles or establish a
universal interrupt-latency, oscillator or environmental bound.

The personality dispatches core vendor query `0xC1/0x5A` only during ownership.
Use the core's INFO/EPOCH bracketing to read exact tuple, BRGH/BRG, divisor,
actual/error reports, budgets and rejection diagnostics. An OS accepting COM
settings does not prove that the profile was accepted or applied. Default
terminal exit removes the query handler and restores its own descriptor.

Normal API detach returns BUSY until UART/RX/CDC/control/BREAK queues are idle.
NORMAL-button exit is cancellation, not successful target delivery; it releases
the lease and re-enumerates back to the terminal. USB reset/deconfiguration
does not auto-resume target programming. Reconnect and explicitly re-enter.
UART macro 7 replays the last result, fault enum and abort reason after the host
has reopened the terminal. It never writes diagnostics into the owned raw stream.
Fault enum order is NONE, OVERRUN, PARITY, FRAMING, TIMEOUT, USB, BREAK_DATA, ECHO.

## Sole programming path and retained terminal feature

The new CDC/resource-owner application is the ONLY UART programming path.
ART1 binary UART dispatch now NACKs without pin/peripheral side effects. Its
implementation, raw BRG commands, framed word extensions, automatic byte echo,
raw streaming bridges and legacy fallback are removed. Macros 1/2/3 explicitly
retire to HiZ and report removal; they do not forward bytes. UART2's public raw
setup API is removed too: applications must pass the complete core plan.

The general UART terminal is a separate manual inspection feature, not a
programming transport. It keeps ten fixed presets (300, 1200, 2400, 4800, 9600,
19200, 38400, 57600, 115200, 31250), manual formatted word reads/writes,
parity/framing display, selected duplex/polarity/output type and passive baud
measurement. It has NO custom/raw-BRG entry, raw byte tunnel, binary UART
subprotocol, target download algorithm or programming fallback. Its retained
nine-bit word width is manual terminal I/O only. Core fa96f28d accepts only
eight-bit CDC profiles; nine-bit programming is not advertised or rerouted to
legacy code. No new core round is requested or assumed.

The new owner is a transport for host-owned MSP430 BSL, STM32/ESP bootloader,
console and SerialUPDI implementations, not new target flash algorithms.
Choose documented startup framing/rate for the exact target variant. For a
speed change: finish the target's old-rate response, negotiate a target-supported
listed nominal rate, send one exact CDC coding change, inspect STALL/rejection,
and wait for APPLIED validity before new payload. On rejection retain the old
host profile; do not assume the target retained its rate. If target negotiation
has already changed it, reset/re-enter the target's documented startup state
before falling back within the NEW owner. There is no legacy fallback.

## Measurement-only new-owner image

The artifact-local `measurement_entry.c` wraps unchanged core initialization
and redirects its final `serviceuser` call to `uart_measurement_run`. The
legacy parser is never entered. All four rates use caller-owned test tuples,
`cdc_owner_attach`, CDC SET_LINE_CODING, the per-event `bridge_apply` callback
and `uart2_setup_plan`. Payload is ONLY host-written raw CDC data processed by
the new pump; there is no direct TX generator or legacy rate selector.

`BP_UART_OWNER_MEASUREMENT_ONLY` compiles this isolated lab entry and four 8N1
tuples for 115200/250000/500000/1000000, with `{10000,0}` accuracy policy. Zero
uncertainty explicitly means nominal mathematics, NOT a qualified oscillator.
No synthetic production qualification record or production profile is enabled.
The TX-only fixture deliberately retires its unconnected RX input; this image
cannot qualify RX, single-wire, target behavior or production transport.
READY reports the applied exact plan; DONE is emitted only after the new pump
has accepted each 4096-byte burst and TRMT/turnaround has completed. Both reports
use checked CDC TX. The host script sends no legacy command, menu entry, raw BRG,
PSU enable or pull-up enable. USB reset/fault discards the old lease/session.

## Qualification still required before enabling profiles

The #229 lab keeps its authoritative wiring table and raw evidence outside
this PR's production source distribution. Those records are not a production
qualification record. Do not infer a target wiring map or permission to flash
hardware from a native test or a source build; use the complete, owner-confirmed
map for the actual fixture. Physical connector pin numbers are not the `v`
display order. Lab artifacts and local Makefiles are intentionally uncommitted.

### High-Rate Full-Duplex Service Contract

The #229 R20 bench image passes the complete 60-case independent-peer matrix,
including simultaneous 4096-byte transfers each way at 1 Mbaud in 8N1, 8E1,
8O1 and 8N2. Evidence is under
`.uart-programming-20261203/hardware-qualification/live-r20-matrix/`; ten
additional 1M 8N1 duplex bursts are retained under `repeat-r20-1m/`. This is not
an automatic production qualification record or an environmental clock bound.

- The checked full-duplex and single-wire owners reserve
  `BP_RES_UART2 | BP_RES_TIMER23` before attach. The timer pair must be
  exclusively available; the single-wire service is described separately above.
- At 500k and 1M, independent 16-bit Timer2 runs at FCY/8, once every two UART
  character times (40/44us at 500k, 20/22us at 1M). Its priority-5 ISR is the sole
  FIFO servicer: at most five TX writes and four RX reads, with fixed index
  snapshots and bounded pointer spans. The separate UART RX/TX IRQs are disabled
  in that mode. Core's `NSTDIS` and USB interrupt policy are unchanged.
- UART driver/owner compile at `-O2`; core and other families retain `-O1`.
  The committed per-file MPLAB overrides preserve this requirement; the local
  bench Makefile is not part of this PR. Do not transfer the timing result to
  an untested build setting.
- OUT staging is a bounded two-packet ring. Readiness is only a hint; all
  payload still uses the checked, session/boundary-aware CDC APIs. RX has at
  most two foreground drain quanta per service call, and TX submission uses
  bounded queue-space snapshots. No caller loops waiting for USB ownership.
- Short RX tails become eligible for a checked write at 500us; controls force
  immediate eligibility. Actual publication/host delivery still depends on USB
  availability. Quiet/format-change fences and precise completion guards remain.
- Timer service and its IRQ are stopped on setup/disable/retirement; core abort
  also stops the explicitly leased timer pair. During GPIO BREAK the UART is
  disabled, so the shared handler performs no FIFO access. Timer ownership is
  retained through BREAK and normal RX service resumes on release.
- On the timer backend, `kicks/resumes` describe continuous hardware TX runs.
  `queue_rejoins` separately reports software-ring empty/refill episodes while
  the hardware FIFO remains busy. A physical mid-run idle is still detected as
  either another resume or starvation; it is not hidden by the rejoin counter.

The linked-code audit includes compiler cold blocks after RETFIE and a full
Timer1 quantization tick. The observed active-data service gaps plus first FIFO
access bounds fit the FIFO runway in every tested case. Idle diagnostics are
not treated as an active refill deadline. The audit is a code bound combined
with this run's measured IRQ latency, not a universal bound on future traffic.

No unbounded receive stall is promised. The software RX ring has 127 usable
characters (1.27ms at 1M 8N1), plus bounded staging/USB buffers; a sufficiently
long USB IN stall still produces a visible safe abort. There is no physical
target CTS/RTS wiring in this qualification. Nine-bit terminal I/O does not use
this timer path. HDUART uses its separate RX-first echo-journal service; neither
the full-duplex cycle bound nor its physical results qualify that HD path.

No rewire or flash is performed by native tests. Physical bench wiring is not
part of this source contract: use the complete, owner-confirmed fixture table
appropriate to the actual board and duplex mode. Do not use a full-duplex
connection list as an HDUART wiring table. This PR does not authorize hardware
connection changes, supply ties or flashing. Voltage compatibility, open-drain
drivers, pull-ups and scope grounding must be verified for the actual fixture.

Measure and decide:

1. Measure repeated 0x55 over many bit cells against the independent scope
   timebase. Nominal periods: 8.75 us at requested 115200, 4 us at 250000,
   2 us at 500000, 1 us at 1000000. Include instrument timebase uncertainty
   and intended supply/temperature envelope in the oscillator bound. This
   decides which exact profiles pass the core policy; loopback alone cannot.
2. With the independent peer, sweep the checked eight-bit framing profiles. Test
   all 512 nine-bit words separately on the retained manual path, not CDC. Exercise
   USB/control traffic, burst/sequence/CRC checks, host read stalls and deliberate
   overrun. Require either conservation or a visible safe abort, never silent
   success. At 1 Mbaud four 8N1 characters are only 40 us; the usable RX ring is
   127 characters (1.27 ms at that framing), not an unlimited stall budget.
   This decides rate-specific FIFO latency and pacing qualification.
3. Capture final stop bit to rate change, finite/indefinite BREAK and release,
   GPIO control edges, single-wire last echo and earliest peer response.
   This decides guard/pacing and whether the physical BREAK/turnaround path
   is acceptable before enabling its corresponding profile/path.
4. Only then connect a named target using its actual voltage/reset/boot map.
   Test documented startup, negotiated rate, forced rejection/fallback and
   USB-reset safe release. This decides target support, not just transport support.

Native fixtures use explicitly SYNTHETIC qualification records to test both
accepted and filtered table branches; they are not production clock evidence.
