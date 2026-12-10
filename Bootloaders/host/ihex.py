# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2009 Joseph Jezak <josejx@gentoo.org>
# Copyright (C) 2026 Bus Pirate contributors
# Python 3 port of the historical P24qp.py HEX layer; see COPYING.
from pathlib import Path
import re


class HEX_File:
    """Strict Intel HEX replacement for the original HEX_File data layer."""
    def __init__(self): self.data = {}

    def read(self, filename):
        base, eof = 0, False
        self.data = {}
        for number, line in enumerate(Path(filename).read_text().splitlines(), 1):
            if not line.strip(): continue
            if eof or not line.startswith(':'): raise ValueError(f"bad record at line {number}")
            if not re.fullmatch(r':[0-9a-fA-F]+',line): raise ValueError(f"bad hex at line {number}")
            try: raw = bytes.fromhex(line[1:])
            except ValueError as error: raise ValueError(f"bad hex at line {number}") from error
            if len(raw)<5 or len(raw)!=raw[0]+5 or sum(raw)&255:
                raise ValueError(f"bad record/checksum at line {number}")
            size, address, kind = raw[0], int.from_bytes(raw[1:3], 'big'), raw[3]
            if kind==0:
                if not size or size%4 or address%4: raise ValueError("PIC24 instruction alignment")
                for i, byte in enumerate(raw[4:-1]):
                    a = base+address+i
                    if a in self.data and self.data[a]!=byte: raise ValueError("conflicting HEX data")
                    self.data[a]=byte
            elif kind==4 and size==2 and not address: base=int.from_bytes(raw[4:6], 'big')<<16
            elif kind==1 and not size and not address: eof=True
            else: raise ValueError(f"unsupported HEX record at line {number}")
        if not eof or not self.data: raise ValueError("missing EOF or empty image")
        return self

    def write(self, filename):
        if not self.data: raise ValueError("empty image")
        lines, last = [], None
        for address in range(0, max(self.data)+1, 16):
            if not any(address+i in self.data for i in range(16)): continue
            upper=address>>16
            if upper!=last:
                lines.append(record(0,4,upper.to_bytes(2,'big')));last=upper
            data=bytes(self.data.get(address+i,255 if i%4!=3 else 0) for i in range(16))
            lines.append(record(address&65535,0,data))
        lines.append(record(0,1,b''))
        Path(filename).write_text('\n'.join(lines)+'\n')


def record(address, kind, data):
    raw=bytes([len(data),address>>8,address&255,kind])+data
    return ':'+(raw+bytes([-sum(raw)&255])).hex().upper()
