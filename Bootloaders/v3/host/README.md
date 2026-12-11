<!-- SPDX-License-Identifier: Apache-2.0 -->
# P24QP Python 3 Host

This is the Python 3 port of Joseph Jezak's 2009 GPLv2-or-later
`scripts/P24qp.py`, not a new serial protocol. Original credits and license
remain in `p24qp.py` and `../../host/COPYING`. The upstream reference is
https://github.com/DangerousPrototypes/Bus_Pirate/blob/2188001d0e4c572d955a987290226a698d7bbb18/scripts/P24qp.py .
GitHub searches found historical Python 2 copies, not a verified maintained
Python 3 fork. This port modernizes bytes, deadlines, validation and errors;
its TX/RX framing, core command API and CLI operations follow that host and
AN1157 Table A-1. Tested with Python 3.13; Python 3.10+ is required.

```sh
python -m pip install -r requirements.txt
python p24qp.py --serial COMx --info
python p24qp.py --serial COMx --auto application.hex
python p24qp.py --serial /dev/ttyUSB0 --read application-backup.hex
```

`--auto` validates the complete HEX, erases application pages, writes rows,
reads each row back, commits/reads the relocated entry, then requests reset.
`--write` performs the same verified update but does not request reset.
`--erase` does not erase the loader/config page. Configuration writes and
EEPROM commands are intentionally absent. Remove the entry strap before
expecting the reset to run the application. No automatic retry of NVM writes.

The host requires the new P24QP loader 5.0. There is no ds30, pirate-loader,
clone handshake, old-loader detection, or software migration path. Install
the new loader once through ICSP; retain ICSP recovery.

## Metadata, Not A Wire Format

Historical P24QP uses INI `[DEVICELIST]` and per-chip blocks; YAML is not
native P24QP. `devices.yaml` replaces that **host-side metadata** in this port.
The firmware uses compiled PIC24FJ64GA002 geometry; it does not parse YAML.
Only the official GA002 DEVID `0x0447` ships by default. Users may add profiles
for chips they believe compatible using `--config`, but that does not port or
qualify the firmware for another memory map, package or silicon revision.

All addresses are PIC program addresses; HEX offsets are twice those values.
Rows contain 64 instructions in low/high/upper/zero-phantom order. The loader
preserves the physical reset GOTO and commits the original application GOTO
at `0xA7FC` only on VERIFY_OK. `--read` reconstructs an application HEX with
that GOTO at offset zero. The first page contains hardware reset/IVT: power
failure during its erase/reset restoration may still require ICSP recovery.

**V3 is hardware-unverified: no V3 board is available.** Native tests interpret
the actual assembly framing/flash path; they are not an electrical model.
