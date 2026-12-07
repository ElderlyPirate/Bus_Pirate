# Licensing

This directory contains components under different licenses.  The SPDX header
on each source file is authoritative.

## Bus Pirate SWD port and tests — Apache-2.0

All Bus Pirate-authored files in this directory and the CMSIS-DAP/SWD tests
under `Firmware/tests/`:

- `cmsis_dap.c/.h`
- `dap_config.h`
- `dap_core.c/.h`
- `dap_internal.h`
- `dap_queue.c/.h`
- `dap_swo.c/.h`
- `dap_swo_hw.c`
- `usb_cmsis_dap.c/.h`
- `dap/dap_build.c`
- the CMSIS-DAP/SWD test programs and Python checks under `Firmware/tests/`

Full text: `LICENSE`.

The `0x0A` entry and the feature-switch/integration snippets added to existing
Bus Pirate files are Apache-2.0; those files retain their own file-level
licenses for the inherited material.

## Free-DAP — BSD-3-Clause

`dap/dap.c` and `dap/dap.h`, imported unmodified.

Copyright (c) 2016 Alex Taradov <alex@taradov.com>.  Full text: `dap/LICENSE`.

## Existing components

- AVRISP-MKII/LUFA pattern: MIT-style permissive,
  `docs/programmers/avrisp/license.md`.
- Bus Pirate v4 USB stack: CC BY 3.0, see the `core_usb/` headers.
- Bus Pirate base firmware: CC0 where noted in the file headers.
- v3/v4 bootloaders: GPL, separate images and not part of this personality.

## Distribution note

The imported Free-DAP core is BSD-3-Clause and the Bus Pirate-authored SWD port
is Apache-2.0.  Existing components, including the CC BY 3.0 v4 USB stack, keep
their own terms.  Review the combined image's notices before distribution.
