# CMSIS-DAP — edge cases and failure modes

Part of the CMSIS-DAP documentation set.  Each entry is a concrete trigger,
the symptom, what the firmware does and the way out.  The normal flow is in
[entry.md](entry.md); the command bytes are in [commands.md](commands.md).

| Trigger | Symptom | Behaviour | Recovery |
|---|---|---|---|
| the host attaches or reads `IDCODE` with no target, no target power, or a target held in reset | a DP/IDCODE error; the probe still answers | transfers return a non-OK status and the probe does not hang; line-reset and switch sequences still shift | check target power, common ground, `SWDIO`/`SWCLK` and the reset state; retry |
| the DP is locked or access-protected, or the wired DP is not the one selected | `WAIT`/`FAULT`, a bad `IDCODE`, or an attach that never completes | the probe returns the SWD ACK it saw; it cannot unlock the DP and has no target database | power-cycle or reset the target; use the target's mass-erase or unlock procedure; for multi-drop, select the correct TARGETSEL |
| several DPs share `SWDIO`/`SWCLK` and the host sends the wrong TARGETSEL | the selected DP does not answer, or the wrong core is halted | the probe shifts the host's selection sequence; it does not check which DP is present | redo the line reset and TARGETSEL with the correct DP ID; see [swd-operations.md](swd-operations.md) §Multi-drop and dormant |
| a normal command with a missing operand, an unknown command, or a request that cannot be delimited | a one-byte `FF` reply | the handler does not run and the target is not touched; the next OUT packet is a fresh request, so no resync is needed.  An atomic block instead stops at its last complete sub-command with a reduced count | send a complete valid request; split a block so every sub-command is complete |
| a `TransferBlock` read above 15 words, a write above 14 words, or an atomic block whose replies do not all fit in one packet | a one-byte `FF` for the oversized `TransferBlock`; a truncated atomic reply with a reduced count | `TransferBlock` is rejected, not fragmented; an atomic block is assembled in the 64-byte response and only complete sub-replies are counted | split into packet-sized transfers or sub-blocks; the standard hosts do this automatically |
| the host sends `07` `DAP_TransferAbort` | no reply | the personality processes one request at a time, so there is no in-flight transfer to cancel | do not wait for a reply; after the host's own timeout, send the next request |
| a USB bus reset, `SET_CONFIGURATION(0)`, a hub reset, a host driver rebind or a `usbipd` handover | the device reconfigures; the old handle may see a stall | the same DAP identity is kept; the full wait and reply-drop rules are in [entry.md](entry.md) §Host deconfiguration and bus reset | reconfigure and reopen the device; if the wait expires, the probe returns to CDC — re-enter with `0x0A` |
| the host enumerates `04D8:FB01` but does not configure the interface | the probe disappears when the startup budget expires | the firmware restores CDC instead of leaving the endpoint unarmed | re-enter with `0x0A`; fix the host driver or binding |
| no complete, non-empty request within about 120 s of attach | `04D8:FB01` disappears; CDC returns; `BBIO1` is printed | the SWD pins are released and CDC is restored; a bare ZLP does not renew the budget | re-enter with `0x0A`; start the host tool sooner |
| more than about five minutes between requests, for example a paused GDB session or a host that stops polling | the probe disappears mid-session; the host reports a lost target | the SWD pins are released, CDC is restored and `BBIO1` is printed | re-enter with `0x0A`; use the vendor exit for a deliberate stop — the five-minute value is fixed in this build |
| the host does not open or configure the CDC port after the personality ends | `BBIO1` is not visible; the device detaches and retries | the firmware retries the CDC detach/attach until the host configures it | open the CDC port in the host; if the host is stuck, replug the board or reset it |
| the host sends `80 00` and closes without reading the reply | the host does not see `80 00` | the firmware waits up to about five seconds for the read, then restores CDC anyway | none needed; the personality has gone — re-enter with `0x0A` to get it back |
| the host sends a request but does not read the IN packet | the request is accepted but the host is stuck; the probe disappears | the send waits up to about five seconds for the IN endpoint, then the personality ends, releases the pins and restores CDC | reopen the endpoint and read the reply; re-enter with `0x0A` if the personality has gone |
| the host sends `0x08` or `0x09` while the DAP personality is running | the bytes do not enter AVRISP-MKII | they are DAP commands: `0x08` is `DAP_WriteABORT` and `0x09` is `DAP_Delay`; a short form is rejected with `FF` | exit to `BBIO1` first, then send the AVRISP entry byte |
| `0x0A` on a build without the personality | the reply is `00`, then `BBIO1`; no USB change | the binary layer reports failure and stays in `BBIO1` | use a v4 default image, or add the feature switch to a custom v4 build |
| capture started but the target emits nothing on `MISO` | status is active, pending count is zero | the ring is empty; the probe is waiting for the target | check the target's trace enable, the `TRACESWO` pin, the selected baud and ground; SWO is input-only |
| the target's trace rate is faster than the host drains the ring | status bit `0x80`; gaps in the captured stream | new bytes are dropped when the 512-byte ring is full; bytes already in the ring remain readable | poll `DAP_SWO_Data` more often, lower the trace rate, or accept the loss |
| the target's trace baud does not match the selected baud, or the signal is disturbed | status bit `0x40`; framing or parity errors | damaged bytes are dropped and the sticky error bit is set | select the matching baud, restart capture, and check the ground and signal integrity |
| a high `adapter speed` or a long, marginal SWD connection | `WAIT`/`FAULT`, a bad `IDCODE`, or intermittent attach | the probe clamps requests above about 1 MHz, but the delivered clock can still be too fast for the target or the wiring | lower the speed and retry; verify the SWD wiring |

## Related docs

- [entry.md](entry.md) — the normal entry/exit, budgets and the USB
  deconfiguration rules.
- [usb.md](usb.md) — error replies and packet rules.
- [swo.md](swo.md) — the SWO status bits and ring.
- [host-setup.md](host-setup.md) — drivers and host tool commands.
