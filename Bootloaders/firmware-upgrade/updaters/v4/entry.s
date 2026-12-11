; SPDX-License-Identifier: Apache-2.0
;
; The legacy V4 bootloader always enters user space at 0x2000.  Keep a
; three-byte trampoline there so the updater itself can live above the
; 0x2000 page that it must erase before returning to DFU mode.
        .section .entry,code,address(0x2000)
        .global _entry
_entry:
        goto    __reset
