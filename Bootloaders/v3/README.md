<!-- SPDX-License-Identifier: Apache-2.0 -->
# Bus Pirate v3 P24QP Loader 5.0

PIC24FJ64GA002, UART1 RP5 RX / RP4 TX, 115200 8N1 with the retained silicon
A3 BRG workaround `0x22`. Install once through ICSP. Only AN1157/P24QP
framing exists: no ds30, pirate-loader, `#` exit or legacy `0xABF8` entry.

| Item | PIC program address |
| --- | --- |
| Reset GOTO | `0x0000` -> `0xA800` |
| Application IVT / AIVT | `0x0004` / `0x0104` |
| Relocated application entry | `0xA7FC`, `0xA7FE` |
| Loader budget | `0xA800`..`0xABF7`, 1,016 PC units |
| Version | `0xABFA` = `0x0500` |
| CONFIG2 / CONFIG1 | `0xABFC` / `0xABFE`, `0x799F` / `0x3F7F` |
| Firmware request flag / signature | RAM `0x27FA` / `0x27FC` |

The compiled reset/flash geometry does not depend on host metadata. Neither
the application map nor its signature-based `$` entry requires a change.
PGC/PGD at reset also selects the loader. Erased application entry stays
resident. Remove the entry strap before expecting RESET to start an app.

## Protocol And Safety

AN1157 Table A-1: two `55` start bytes, DLE `05` escaping, additive zero-sum
checksum and ETX `04`. RD_VER returns `00 02 00 05`; RD_FLASH, WT_FLASH,
ER_FLASH, VERIFY_OK, RESET and repeat/replicate operations are supported.
Unimplemented EEPROM/configuration write commands fail closed. GA002 has no
data EEPROM. RD_FLASH can read user flash/configuration and the actual DEVID
at `0xFF0000`; this is not the former ds30 device ID.

Writes accept one aligned 64-instruction row (256 bytes including phantom
bytes). Erases accept aligned 512-instruction pages, never the loader/config
page. UART faults, oversize/truncated frames and checksum errors invalidate
cached commands. NVM uses DISI/key/WR/two NOPs, WREN clearing, WRERR checks
and row readback. The physical reset GOTO is restored after page-zero erase;
its words are not reprogrammed by subsequent row writes. The original app
GOTO is staged and verified at `0xA7FC` on VERIFY_OK, after host readback.
The continuation word is programmed first and the entry opcode last, so a
reset between the two commits cannot expose an entry with an erased continuation.

Page zero contains reset/IVT: power loss during its erase/reset restoration
can still require ICSP recovery. This layout is not an atomic update scheme.
No application repartitioning or hidden alternate-vector layout is used.

## Host And Build

See `host/README.md` for the Python 3 port and YAML schema. Historical P24QP
INI is not YAML; the new YAML is host metadata only, official GA002 by default.
The host verifies every written row with a separate P24QP read operation.
`make -C Bootloaders v3` builds the image; `make -C Bootloaders test` runs
source-assembly interpreter and host tests without serial hardware.

The assembly exports its own XC16 startup symbols; no unused CRT/data-init
path is linked. The application partition is unchanged. The inherited board
entry/RTSP portions retain GPLv3-or-later; new marked contributions are
Apache-2.0. The Python port separately retains Joseph Jezak's GPLv2-or-later
grant. See COPYING.txt, ../host/COPYING and ../NOTICE.

**Hardware-unverified:** no V3 board is available. The instruction interpreter
is not a complete PIC or UART timing model; do not claim a V3 bench result.
