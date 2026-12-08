# STM32F103RBT6 single-drop SWD end-to-end

**Status:** maintainer-facing bench procedure and recorded result.  The bench
runs used SWD probe images `6c263e88` (author) and `0a2ee79c` (audit-fixed
image; Session 1 started from the frozen family base `6e66b258`).  Current
build head is **`3614f611`**; a full re-run on the merged image is **not
recorded**.  The image identifiers are mapped in
[swd-verification.md §Family-image provenance](swd-verification.md#family-image-provenance).

This page covers the single-drop STM32F103RBT6 matrix: DPIDR/identity, flash
erase/write/verify, reset into main flash, execution, blank restore, and the
source-level GDB session.  SWO has its own page
([swd-swo-e2e.md](swd-swo-e2e.md)); the RP2040 multi-drop counterpart is
[swd-rp2040-e2e.md](swd-rp2040-e2e.md).  Architecture is
[swd-architecture.md](swd-architecture.md).

## Target

| Item | Value |
|---|---|
| Device | **STM32F103RBT6**, LQFP-64 |
| Core | Cortex-M3 r1p1 |
| DPIDR | `0x1BA01477` |
| CPUID | `0x411FC231` |
| DBGMCU_IDCODE | `0x20036410` |
| Flash size | `0x0080` = 128 KiB |
| Flash state before the test | blank, all `0xFF` |

The bench carrier had the fitted SWD network: SWDIO about 2.35 kOhm pull-up to
+3.3 V and SWCLK about 5 kOhm pull-down to GND.  That is the **target board's**
network, not a probe-side requirement; a bare SoC needs its own SWDIO pull-up
and SWCLK pull-down.

## Wiring and power

| Bus Pirate v4 | Target |
|---|---|
| `GND` | `GND` |
| `CLK` | `PA14` / LQFP pin 49 / `SWCLK` |
| `MOSI` | `PA13` / LQFP pin 46 / `SWDIO` |

- Target powered separately at 3.3 V; the probe does not power it.
- Common ground is mandatory.
- No nRESET wire; `reset_config none`.
- `+3V3` is not connected.
- Only the Bus Pirate drives SWDIO/SWCLK.

### BOOT0

On the first reset the core entered system memory (PC `0x1FFFF...`) because a
rig line held BOOT0 high.  Main flash needs BOOT0 low.  If a reset lands at
`0x1FFFF...`, check BOOT0; it is a board boot-pin issue, not an SWD or
flash-write failure.

## Minimal test image

```
python Firmware/tests/stm32f103_minimal_image.py stm32f103rb_test.bin
```

```
wrote stm32f103rb_test.bin size=1024 sp=0x20005000 reset=0x08000101
loop=0x08000100 sha256=897b34de99e955a3050cf0045b1b987155604cd2eab2274a57ec2e979fc3bca4
```

The image is one 1 KiB flash page: initial SP `0x20005000`, reset vector
`0x08000101` (Thumb), `b .` (`0xE7FE`) at `0x08000100`, and `0xFF` elsewhere.
It does not initialise clocks or peripherals; it only proves erase, program,
verify and boot.

## Procedure and recorded result

```
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -f target/stm32f1x.cfg \
  -c "adapter speed 100" -c "reset_config none" \
  -c "init" -c "halt" \
  -c "flash probe 0" \
  -c "flash write_image erase stm32f103rb_test.bin 0x08000000 bin" \
  -c "verify_image stm32f103rb_test.bin 0x08000000 bin" \
  -c "reset run" -c "sleep 500" -c "halt" -c "reg pc" \
  -c "shutdown"
```

```
Info : SWD DPIDR 0x1ba01477
Info : [stm32f1x.cpu] Cortex-M3 r1p1 processor detected
Info : device id = 0x20036410
Info : flash size = 128 KiB
flash 'stm32f1x' found at 0x08000000
wrote 1024 bytes ...
verified 1024 bytes ...
pc (/32): 0x08000100
0x08000000: 20005000 08000101 ffffffff ffffffff
```

With BOOT0 low, PC after reset is `0x08000100`: the written image executes
from main flash.

## GDB source-level session

`Firmware/tests/stm32f103_gdb/` builds a `-O0 -g3` image with `add()` and
`delay()` marked `noinline`, so GDB can break, step, print arguments/locals and
walk the stack.  Build it with an ARM GNU toolchain on `PATH`:

```
cd Firmware/tests/stm32f103_gdb
make ARM_PREFIX=arm-none-eabi-
# -> stm32f103_gdb.elf and stm32f103_gdb.bin
```

Flash it, then start OpenOCD **without** `shutdown` and run `gdb-multiarch`:

```gdb
set pagination off
set confirm off
file stm32f103_gdb.elf
target extended-remote localhost:3333
monitor reset halt
monitor gdb_breakpoint_override hard
break main
continue
next
next
print g_counter
print g_result
break add
continue
info args
bt
step
finish
next
print g_result
x/2xw &g_counter
monitor reg pc
detach
quit
```

Recorded result (verbatim GDB output; the `main.c` line numbers are the target
test image's source, not firmware references):

```text
Breakpoint 1, main () at main.c:27
27    g_counter = 0;
$2 = 0
$3 = 0
Breakpoint 2, add (left=1, right=7) at main.c:23
left = 1
right = 7
#0  add (left=1, right=7) at main.c:23
#1  0x080001c2 in main () at main.c:32
Value returned is $6 = 8
$7 = 8
0x20000000 <g_counter>:  0x00000001  0x00000008
pc (/32): 0x080001c8
```

This covers symbols, a hardware breakpoint in flash, line stepping, a function
breakpoint, arguments, a call stack, `finish`, and variable/memory reads.  The
missing Windows OS ABI handler warning is harmless.

The same session was repeated from WSL2 with `gdb-multiarch` 17.1 against Linux
OpenOCD through `usbipd-win`, and against Windows OpenOCD over TCP 3333, with
the ELF source directory mapped into WSL.

## Restore blank

```
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -f target/stm32f1x.cfg \
  -c "adapter speed 100" -c "reset_config none" \
  -c "init" -c "halt" -c "flash probe 0" \
  -c "flash erase_sector 0 0 0" \
  -c "shutdown"
```

A pyOCD read of the full 128 KiB flash returned 131,072 bytes all `0xFF`.

## Recorded results

| Test | Result |
|---|---|
| DPIDR / IDCODE | PASS |
| 128 KiB flash detection | PASS |
| RDP / option bytes (`0xA5`, level 0) | PASS |
| Flash erase | PASS |
| 1 KiB write + verify | PASS |
| Reset into main flash (`0x08000100`, BOOT0 low) | PASS |
| Image execution (`b .` loop) | PASS |
| GDB attach / halt / register / memory | PASS |
| GDB symbols, breakpoints, step, args, backtrace, `finish` | PASS |
| Restore blank | PASS (all `0xFF`) |

## Limits

- No nRESET wire; the run used `reset_config none`.
- SWO is validated separately; see [swd-swo-e2e.md](swd-swo-e2e.md).
- The rows are from the author run and the independent audit, not a rerun on
  the merged image.
- A locked/protected chip is a separate case; use the no-reset DP scan in
  [swd-locked-dp-scan.md](swd-locked-dp-scan.md).

## Reuse

- Minimal image generator: `Firmware/tests/stm32f103_minimal_image.py`.
- GDB test image: `Firmware/tests/stm32f103_gdb/`.
- SWO test image: `Firmware/tests/stm32f103_swo/`.
- No-reset DP scan: `Firmware/tests/swd_no_reset_dp_scan.cfg`.
- RP2040 counterpart: [swd-rp2040-e2e.md](swd-rp2040-e2e.md).
- Audit record: [swd-verification.md](swd-verification.md).
