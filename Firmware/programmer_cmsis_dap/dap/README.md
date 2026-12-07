# Free-DAP core (imported)

Upstream: <https://github.com/ataradov/free-dap>
Commit: `49a30aa350828b6ce16c09620c8d65985a7fdda8`
License: BSD-3-Clause (see `LICENSE`)

`dap.c` and `dap.h` are imported unmodified.  The Bus Pirate port supplies
`dap_config.h` and the SWD physical layer; upstream files are not edited.  Any
extension (queued commands, host-side hooks) lives in a separate file so a
future upstream update stays a straight copy.

The core is transport-agnostic: `dap_process_request()` exchanges one command
packet for one response packet, and the v4 USB bulk personality owns the
framing.
