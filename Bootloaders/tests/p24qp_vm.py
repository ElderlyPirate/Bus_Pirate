# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Limited production-assembly interpreter; not a PIC/UART timing model."""
from collections import deque
from pathlib import Path
import re


class Machine:
    BITS = dict(WR=15, WREN=14, WRERR=13, OERR=1, URXDA=0, UTXBF=9,
                TRMT=8, UARTEN=15, SOSCEN=1, LOCK=5, CN5PUE=5)

    def __init__(self):
        self.symbols = dict(packet=0x800, vector=0x906, valid=0x90E,
                            flag=0x27FA, sig=0x27FC, __SP_init=0x920)
        self.aliases = {}
        self.code, self.labels = [], {}
        source = Path(__file__).resolve().parents[1] / "v3/p24qp.s"
        for line in source.read_text().splitlines():
            line = line.split(";", 1)[0].strip()
            if line.startswith(".equ"):
                name, value = map(str.strip, line[4:].split(","))
                if value.startswith("W"): self.aliases[name] = int(value[1:])
                else: self.symbols[name] = int(value, 0)
            if not line or line.startswith("."): continue
            if ":" in line:
                label, line = line.split(":", 1)
                self.labels[label] = len(self.code)
                line = line.strip()
            if line.startswith(".") or not line: continue
            op, _, args = line.partition(" ")
            self.code.append((op, list(map(str.strip, args.split(","))) if args else []))
        self.reg, self.ram, self.sfr = [0]*16, bytearray(0x4800), {}
        self.flash = {0xFF0000: 0x447, 0xFF0002: 4,
                      0xABFC: 0x799F, 0xABFE: 0x3F7F}
        self.latches, self.commits, self.calls = {}, [], []
        self.input, self.output = deque(), bytearray()
        self.equal = self.carry = False
        self.pc = self.labels['sync']
        self.reg[7] = 0xFFFF
        self.repeat = 1
        self.reset = False
        self.fail_commit = False
        self.fail_at = None
        self.last_latch_address = 0
        self.application_jump = None

    def bit(self, operand):
        name = operand.removeprefix('#')
        return self.BITS[name] if name in self.BITS else int(name, 0)

    def regno(self, s):
        return self.aliases[s] if s in self.aliases else int(s[1:])

    def expr(self, s):
        terms = s.split('+')
        return sum(self.symbols[t] if t in self.symbols else int(t, 0) for t in terms)

    def pointer(self, s, byte):
        inner = s[1:-1]
        delta = 1 if byte else 2
        post = delta if inner.endswith('++') else -delta if inner.endswith('--') else 0
        inner = inner.replace('++', '').replace('--', '')
        parts = inner.split('+')
        reg = self.regno(parts[0])
        address = self.reg[reg] + (int(parts[1], 0) if len(parts)>1 else 0)
        if post: self.reg[reg] = (self.reg[reg]+post)&0xFFFF
        return address

    def get(self, s, byte=False):
        if s.startswith('#'): return self.expr(s[1:])
        if s.startswith('['):
            a = self.pointer(s, byte)
            return self.ram[a] if byte else int.from_bytes(self.ram[a:a+2], 'little')
        if s in self.aliases or re.fullmatch(r'W\d+', s):
            return self.reg[self.regno(s)] & (255 if byte else 65535)
        if s.split('+')[0] in self.symbols:
            a = self.expr(s)
            return self.ram[a] if byte else int.from_bytes(self.ram[a:a+2], 'little')
        return self.sfr.get(s, 0)

    def put(self, s, value, byte=False):
        value &= 255 if byte else 65535
        if s in self.aliases or re.fullmatch(r'W\d+', s):
            r = self.regno(s)
            self.reg[r] = (self.reg[r]&0xFF00 | value) if byte else value
            if r==15: self.calls.clear()
        elif s.startswith('[') or s.split('+')[0] in self.symbols:
            a = self.pointer(s, byte) if s.startswith('[') else self.expr(s)
            assert 0x800 <= a < len(self.ram), hex(a)
            self.ram[a:a+(1 if byte else 2)] = value.to_bytes(1 if byte else 2, 'little')
        else:
            self.sfr[s] = value
            if s=='U1TXREG': self.output.append(value&255)

    def commit(self):
        op = self.sfr['NVMCON']
        if self.fail_commit or self.fail_at == len(self.commits)+1:
            self.sfr['NVMCON'] = op | (1<<13)
            return
        address = self.last_latch_address
        self.commits.append((op, address))
        if op==0x4042:
            base = address & ~1023
            for a in range(base, base+1024, 2): self.flash[a] = 0xFFFFFF
        else:
            assert op in (0x4001, 0x4003), hex(op)
            for a, value in self.latches.items():
                if (op==0x4003 and a==address) or (op==0x4001 and a&~127==address&~127):
                    self.flash[a] = self.flash.get(a, 0xFFFFFF)&value
        self.latches.clear()

    def feed(self, data):
        self.input.extend(data)
        self.output.clear()
        for _ in range(200000):
            op, a = self.code[self.pc]
            if op=='rcall' and a[0]=='Receive' and not self.input: return bytes(self.output)
            self.pc += 1
            byte = op.endswith('.b'); base = op.removesuffix('.b')
            repetitions, self.repeat = self.repeat, 1
            for _ in range(repetitions):
                if base=='rcall':
                    if a[0]=='Receive': self.reg[0] = self.input.popleft()
                    else: self.calls.append(self.pc); self.pc = self.labels[a[0]]
                elif base=='return': self.pc = self.calls.pop()
                elif base=='bra':
                    take = len(a)==1 or {'z':self.equal,'nz':not self.equal,
                        'c':self.carry,'ltu':not self.carry,'geu':self.carry,
                        'gtu':self.carry and not self.equal,'leu':not self.carry or self.equal}[a[0]]
                    if take:
                        if a[-1] in self.labels: self.pc = self.labels[a[-1]]
                        else:
                            self.application_jump=self.expr(a[-1]);return bytes(self.output)
                elif base in ('mov','ze'): self.put(a[1], self.get(a[0], byte or base=='ze'), byte)
                elif base in ('clr','setm'): self.put(a[0], 0 if base=='clr' else 65535, byte)
                elif base in ('cp','cp0'):
                    lhs=self.get(a[0],byte);rhs=self.get(a[1],byte) if base=='cp' else 0
                    self.equal,self.carry=lhs==rhs,lhs>=rhs
                elif base in ('inc','inc2','dec','neg','swap'):
                    x=self.get(a[0],byte)
                    result = x+1 if base=='inc' else x+2 if base=='inc2' else x-1 if base=='dec' else -x if base=='neg' else ((x>>8)|(x<<8))
                    self.put(a[-1],result,byte);self.equal=not (result&(255 if byte else 65535))
                elif base in ('add','sub','and','ior','sl','lsr'):
                    lhs=self.get(a[0],byte);rhs=self.get(a[1],byte)
                    result = lhs+rhs if base=='add' else lhs-rhs if base=='sub' else lhs&rhs if base=='and' else lhs|rhs if base=='ior' else lhs<<rhs if base=='sl' else lhs>>rhs
                    if base=='add':self.carry=result>(255 if byte else 65535)
                    if base=='sub':self.carry=lhs>=rhs
                    self.put(a[-1],result,byte);self.equal=not (result&(255 if byte else 65535))
                elif base=='btst': self.equal=not (self.get(a[0])&(1<<self.bit(a[1])))
                elif base in ('bset','bclr'):
                    bit=self.bit(a[1])
                    if a[0]=='NVMCON' and base=='bset' and bit==15:self.commit()
                    else:self.put(a[0],self.get(a[0]) | (1<<bit) if base=='bset' else self.get(a[0]) & ~(1<<bit))
                elif base in ('btsc','btss'):
                    bit=self.bit(a[1])
                    value=bool(self.get(a[0])&(1<<bit))
                    if (base=='btsc' and not value) or (base=='btss' and value):self.pc+=1
                elif base.startswith('tbl'):
                    write=base.startswith('tblw');high='h' in base
                    pointer=a[1] if write else a[0]
                    addr=(self.sfr.get('TBLPAG',0)<<16)|self.pointer(pointer,byte)
                    wordaddr=addr&~1;shift=16 if high else 8*(addr&1)
                    if write:
                        self.last_latch_address=wordaddr
                        value=self.get(a[0],byte)
                        mask=(255 if byte or high else 65535)<<shift
                        old=self.latches.get(wordaddr,0xFFFFFF)
                        self.latches[wordaddr]=(old&~mask)|((value<<shift)&mask)
                    else:self.put(a[1],(self.flash.get(wordaddr,0xFFFFFF)>>shift)&(255 if byte or high else 65535),byte)
                elif base=='repeat':self.repeat=self.get(a[0])+1
                elif base in ('nop','disi'):pass
                elif base=='reset':self.reset=True;return bytes(self.output)
                else:raise AssertionError((op,a))
        raise AssertionError('instruction limit exceeded')
