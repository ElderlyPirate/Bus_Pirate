# STM32F103RBT6 source-level GDB test image

This directory builds the symbol-bearing image used for the Bus Pirate
CMSIS-DAP GDB session.  It is a bare-metal image with no vendor HAL or libc:

```c
volatile uint32_t g_counter;
volatile uint32_t g_result;

static uint32_t add(uint32_t left, uint32_t right) {
  return left + right;
}
```

`add()` and `delay()` are `noinline`; the image is built with `-O0 -g3`, so
GDB can set breakpoints, step, print arguments/locals and walk the call stack.

## Build

```sh
cd Firmware/tests/stm32f103_gdb
make ARM_PREFIX=arm-none-eabi-
# -> stm32f103_gdb.elf and stm32f103_gdb.bin (476 bytes)
```

## Flash

```sh
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -f target/stm32f1x.cfg \
  -c "adapter speed 100" -c "reset_config none" \
  -c "init" -c "halt" \
  -c "flash write_image erase stm32f103_gdb.bin 0x08000000 bin" \
  -c "verify_image stm32f103_gdb.bin 0x08000000 bin" \
  -c "shutdown"
```

## GDB server and session

Start OpenOCD without `shutdown`:

```sh
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -f target/stm32f1x.cfg \
  -c "adapter speed 100" -c "reset_config none"
```

Then run `gdb-multiarch`:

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

Recorded result:

```text
Breakpoint 1, main () at main.c:27
27	  g_counter = 0;
$2 = 0
$3 = 0
Breakpoint 2, add (left=1, right=7) at main.c:23
left = 1
right = 7
#0  add (left=1, right=7) at main.c:23
#1  0x080001c2 in main () at main.c:32
Value returned is $6 = 8
$7 = 8
0x20000000 <g_counter>:	0x00000001	0x00000008
pc (/32): 0x080001c8
```

This proves source-level symbols, a hardware breakpoint in flash, line
stepping, a function breakpoint, argument inspection, a call stack and
variable/memory reads through the Bus Pirate.  The GDB warning about the
missing Windows OS ABI handler is harmless; the ARM target session is
unaffected.

## Restore

```sh
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -f target/stm32f1x.cfg \
  -c "adapter speed 100" -c "reset_config none" \
  -c "init" -c "halt" -c "flash probe 0" \
  -c "stm32f1x mass_erase 0" \
  -c "shutdown"
```
