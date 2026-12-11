# CMSIS-DAP — host setup

Part of the CMSIS-DAP documentation set.  This page covers the host-side
drivers and the three common host paths: OpenOCD, pyOCD and GDB.  The
byte-level protocol is in [commands.md](commands.md).

## The rule: use the standard CMSIS-DAP path

The probe speaks the standard CMSIS-DAP v2 bulk protocol.  Use the CMSIS-DAP
support that is already in your host tool:

| Host tool | What to select | Notes |
|---|---|---|
| OpenOCD | `interface/cmsis-dap.cfg` | the standard driver; no Bus Pirate cfg |
| pyOCD | the built-in CMSIS-DAP probe | matches the `CMSIS-DAP` interface string |
| GDB | the GDB server started by OpenOCD or pyOCD | GDB does not open the probe directly |

There is **no Bus Pirate-specific host program, plugin or patch**.  If a host
tool asks for a CMSIS-DAP backend, choose USB bulk (v2), not HID.

## Before the host tool

1. Enter the personality with `0x0A`; see [entry.md](entry.md).
2. Wait for `04D8:FB01` to appear.
3. Make sure the operating system lets the host tool open the vendor
   interface (drivers below).
4. Start the host tool within the startup budget (about 120 s).

## Windows

The probe appears as a vendor-class USB device.  The host tool's standard
CMSIS-DAP driver opens it through WinUSB/libusb, so bind the interface once:

- Use Zadig or an equivalent WinUSB/libusb INF to bind `04D8:FB01`.
- Bind the **vendor interface**, not a serial port.  There is no CDC port in
  DAP mode.
- A first bind can reset or re-enumerate the device; the firmware keeps the
  same DAP identity and waits for the host to configure it again.
- If the binding takes longer than the startup budget, the probe returns to
  CDC; re-enter with `0x0A` and repeat the bind.

Then use OpenOCD or pyOCD as below.

## Linux

Grant the user access to `04D8:FB01`.  A udev rule for the CDC PID does not
cover the DAP PID; add one for the DAP device, for example:

```
SUBSYSTEM=="usb", ATTR{idVendor}=="04d8", ATTR{idProduct}=="fb01", MODE="0666"
```

Reload the rules (`sudo udevadm control -R`) and replug, or run the host tool
with the permissions it needs.  No kernel driver is required; libusb opens the
vendor interface.

## WSL2 and usbipd

WSL2 has no native USB passthrough.  Use `usbipd-win` on the Windows host:

```powershell
winget install --id dorssel.usbipd-win --exact
usbipd list
usbipd bind --busid <busid>
usbipd attach --wsl --busid <busid>
```

Then run the Linux host tool inside WSL.  The attach/detach performs a USB
deconfiguration; the personality survives it and keeps the DAP identity, as
described in [entry.md](entry.md) §Host deconfiguration and bus reset.  If the
handover takes longer than the startup budget, the probe returns to CDC;
re-enter with `0x0A`.

## OpenOCD

Discovery only:

```
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -c "adapter speed 100" \
  -c "init" -c "shutdown"
```

The probe is found through the standard CMSIS-DAP driver.  With no target the
DP/IDCODE error is expected; the identity lines before it show the probe.
`adapter speed` is a **request** in kHz; the probe accepts up to a 1 MHz
request and the delivered `SWCLK` is lower.  Start slow (for example
`adapter speed 100`) and raise it only when the target is stable; the rate is
not calibrated (**unverified**).

A target session:

```
openocd -f interface/cmsis-dap.cfg \
  -c "transport select swd" \
  -c "adapter speed 100" \
  -f target/stm32f1x.cfg
```

`target/stm32f1x.cfg` is an example; use the target file for your part.  The
target file owns the flash algorithm, the reset policy and the memory map.

## pyOCD

```
pyocd list
pyocd flash -t stm32f103rc application.hex
pyocd gdbserver -t stm32f103rc
pyocd commander -t stm32f103rc
```

`pyocd list` shows the probe by its USB strings (`Dangerous Prototypes` /
`Bus Pirate v4 CMSIS-DAP`, serial `00000001`).  Use `--uid 00000001` when more
than one CMSIS-DAP probe is attached.  `-t` is the target type; use the pyOCD
name for your part.

## GDB

GDB talks to the GDB server, not to the probe.  Start OpenOCD (or
`pyocd gdbserver`) without `shutdown`, then connect:

```gdb
set pagination off
set confirm off
file application.elf
target extended-remote localhost:3333
monitor reset halt
break main
continue
next
info args
bt
finish
x/2xw &g_counter
detach
quit
```

Use `monitor` commands only with an OpenOCD server; a pyOCD GDB server has its
own command set.  The probe supplies the SWD transport; breakpoints, stepping
and symbol handling are the server's and the target's.

## Related docs

- [entry.md](entry.md) — entry, budgets and exit.
- [swd-operations.md](swd-operations.md) — attach, memory, flash and reset.
- [sessions.md](sessions.md) — worked host and byte sessions.
- [OpenOCD tool set](../../tools/openocd/README.md).
