<!-- SPDX-License-Identifier: Apache-2.0 -->
# Migration Test Plan

## Offline

1. Build both production loaders and both updaters with XC16 2.10 and
   warnings as errors. Check linker maps for code/array overlap and write ranges.
2. Run `python Bootloaders/firmware-upgrade/host/run_tests.py` after building;
   real-artifact tests must run, not skip. Validate generated configuration,
   embedded CRC, SHA-256 binding, entry encoding and complete write plans.
   `make -C Bootloaders/firmware-upgrade test` also executes production C reset,
   silicon-ID and flash-range functions with native NVM stand-ins; these are not
   PIC instruction/timing or power-loss simulations.
3. Exercise invalid HEX/manifests, cross-target inputs, wrong source identities,
   versions/status/ports, protected writes, interrupted flows and failed readback
   using fake transports. Dry runs must never open hardware.
4. Verify V3 banner/GO/P24QP and V4 restart/DFU state transitions. Treat masked
   DFU loader bytes as a masking check, not an actual loader-code comparison.
5. Test ICSP restore construction: reset/code/configuration from the loader,
   IVT/AIVT/application from the application. Reject whole-loader overlays and
   compare full regions, not just reset and application-entry words.

## Hardware Prerequisites

- Obtain explicit authorization for each destructive operation and preserve
  recovery images/hashes before writing.
- Confirm current host enumeration before any hardware command. Stop if the
  required target USB connection is absent; do not blind-retry commands.
- Confirm ICSP pin-1 orientation, wiring, target power and no PGC/PGD jumper.
  Use the programmer's power/voltage rules; never assume programmer power is
  appropriate for an already USB-powered target.
- Verify programmer liveness, expected target ID/revision and configuration.
  Stop on unexpected values. CONFIG3 requires its own table read if the
  programmer's configuration command exposes only CONFIG1/CONFIG2.
- Validate the intended restore image including both interrupt tables before
  any erase. Keep logs/readbacks in ignored build directories, not this plan.

## V3

1. Use a PIC24FJ64GA002, 115200 8N1 UART and working ICSP recovery. Enter ds30
   via `$` without an entry jumper.
2. Run the matching updater/manifest with `--yes`; require accepted source
   identity, page/row acknowledgements, matching banner CRC, GO and updater PASS.
3. Require P24QP version `00 02 00 05`, complete `0xA800..0xABFF` comparison,
   generated configuration/version values and blank `0xA7FC`/`0xA7FE`.
4. Confirm residency after reboot; install a test application and verify it runs.
5. Restore the checked recovery image and confirm normal operation. No V3
   hardware result is claimed until these steps have actually run.

## V4

1. Use a PIC24FJ256GB106, dfu-util 0.11 and ICSP recovery. If testing migration
   from a currently migrated board, installing the ds30 source by ICSP needs
   separate authorization; it is not part of ordinary tool execution.
2. Remove ICSP wiring before the application/USB run. An already resident ds30
   CDC loader is addressed directly with `--port`; an old application uses
   `--enter`. Release NORMAL and remove entry straps before restart.
3. Require accepted ds30 identity, complete upload acknowledgements and DFU
   enumeration `04D8:FAFF`, version `0500`, serial `BP4DFU50` after restart.
4. Require a complete 348,160-byte canonical upload, masked loader window and
   blank application entry. Record enumeration-only and skipped verification
   separately; neither proves actual loader bytes.
5. Independently compare `0x0400..0x1FFF` via ICSP where authorized. Install a
   test application with normal DFU tooling and verify console identity/return.
6. Restore the checked combined image, compare reset/vectors/loader/application/
   configuration, remove ICSP wiring and confirm USB operation after reboot.

## Fault And Recovery Tests

Only perform destructive interruption tests with separate authorization after a
normal migration and restore path have passed. Interrupting loader replacement
or page-zero/reset repair can require ICSP recovery. Test host-upload interruption
and retry independently from target power loss. Record only observed results;
offline models do not qualify electrical timing, power loss or a disconnected board.
