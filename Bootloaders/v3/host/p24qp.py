#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2009 Joseph Jezak <josejx@gentoo.org>
# Copyright (C) 2026 Bus Pirate contributors
"""Python 3 port of scripts/P24qp.py; AN1157/P24QP only, not ds30.

Preserves the original host's packet framing, command API and core CLI.
Modernizes bytes, deadlines, HEX validation, errors and device metadata.
The upstream Python 2 program is GPL version 2 or (at your option) later;
this port retains that grant. See COPYING and README.md for provenance.
"""
import argparse
from pathlib import Path
import struct
import time

import yaml

STX, ETX, DLE = 0x55, 4, 5
MAX_PACKET = 261
BLANK_ROW = bytes([255, 255, 255, 0]) * 64


class ProtocolError(RuntimeError):
    pass


def frame(data):
    """Original TX_PKT encoding: two STX, escaped payload/checksum, ETX."""
    if len(data) > MAX_PACKET:
        raise ProtocolError("packet exceeds device buffer")
    wire = bytearray([STX, STX])
    for byte in bytes(data) + bytes([-sum(data) & 255]):
        if byte in (STX, ETX, DLE): wire.append(DLE)
        wire.append(byte)
    wire.append(ETX)
    return bytes(wire)


def decode(wire):
    if wire[:2] != bytes([STX, STX]): raise ProtocolError("missing frame start")
    data, escaped = bytearray(), False
    for index, byte in enumerate(wire[2:], 2):
        if escaped:
            data.append(byte); escaped = False
        elif byte == DLE: escaped = True
        elif byte == ETX:
            if index != len(wire)-1 or not data or sum(data)&255:
                raise ProtocolError("invalid frame checksum/termination")
            return bytes(data[:-1])
        elif byte == STX: raise ProtocolError("unescaped frame start")
        else: data.append(byte)
        if len(data) > MAX_PACKET+1: raise ProtocolError("oversized response")
    raise ProtocolError("incomplete frame")


class HEX_File:
    """Strict Intel HEX replacement for the original HEX_File data layer."""
    def __init__(self): self.data = {}

    def read(self, filename):
        base, eof = 0, False
        self.data = {}
        for number, line in enumerate(Path(filename).read_text().splitlines(), 1):
            if not line.strip(): continue
            if eof or not line.startswith(':'): raise ValueError(f"bad record at line {number}")
            try: raw = bytes.fromhex(line[1:])
            except ValueError as error: raise ValueError(f"bad hex at line {number}") from error
            if len(raw)<5 or len(raw)!=raw[0]+5 or sum(raw)&255:
                raise ValueError(f"bad record/checksum at line {number}")
            size, address, kind = raw[0], int.from_bytes(raw[1:3], 'big'), raw[3]
            if kind==0:
                if size%4 or address%4: raise ValueError("PIC24 instruction alignment")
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


def profiles(path):
    doc=yaml.safe_load(Path(path).read_text())
    if not isinstance(doc,dict) or doc.get('schema')!=1 or not isinstance(doc.get('devices'),dict):
        raise ValueError("expected device schema 1")
    for devid, profile in doc['devices'].items():
        if type(devid) is not int or not 0<=devid<=65535 or not isinstance(profile,dict):
            raise ValueError("invalid device entry")
        for key in ('flash_end','loader_start','userresetvector','config_start'):
            if type(profile.get(key)) is not int: raise ValueError(f"invalid {key}")
        if not (0x200 < profile['userresetvector']==profile['loader_start']-4 <
                profile['loader_start'] < profile['config_start'] < profile['flash_end'] <= 0x10000):
            raise ValueError("inconsistent device memory map")
        if profile['loader_start']%1024 or profile['flash_end']%1024:
            raise ValueError("invalid page boundaries")
    return doc['devices']


class PIC24F_Prog:
    def __init__(self, device_list, SerialPort=None, connection=None):
        self.devices=profiles(device_list)
        if connection is None:
            import serial
            connection=serial.Serial(SerialPort,115200,timeout=.05,write_timeout=3)
        self.ser=connection
        self.last_cmd=None
        version=self.BootloaderCMD('RD_VER')
        if version!=b'\x00\x02\x00\x05':
            raise ProtocolError("requires the new P24QP bootloader 5.0; install once via ICSP")
        self.devid=self.GetDevice()
        if self.devid not in self.devices: raise ProtocolError(f"unlisted device 0x{self.devid:04x}")
        self.device=self.devices[self.devid]

    def close(self): self.ser.close()

    def TX_PKT(self, data):
        data=frame(data)
        if self.ser.write(data)!=len(data): raise ProtocolError("short serial write")

    def RX_PKT(self):
        deadline=time.monotonic()+3
        wire, escaped, started = bytearray(),False,0
        while time.monotonic()<deadline:
            raw=self.ser.read(1)
            if not raw: continue
            byte=raw[0]
            if started<2:
                started=started+1 if byte==STX else 0
                if started==2: wire.extend([STX,STX])
                continue
            wire.append(byte)
            if not escaped and byte==ETX: return decode(wire)
            if escaped: escaped=False
            elif byte==DLE: escaped=True
            if len(wire)>2*(MAX_PACKET+1)+3: raise ProtocolError("oversized serial frame")
        raise ProtocolError("serial frame timeout")

    def BootloaderCMD(self, cmd, args=None):
        args={} if args is None else args
        if cmd=='RESET': self.TX_PKT(b'\0\0');return b''
        if cmd=='RD_VER': payload=b'\0\2'
        elif cmd=='VERIFY_OK': payload=b'\x08'
        elif cmd in ('RD_FLASH','WT_FLASH','ER_FLASH'):
            code={'RD_FLASH':1,'WT_FLASH':2,'ER_FLASH':3}[cmd]
            payload=bytes([code,args['LEN']])+args['ADDR'].to_bytes(3,'little')+args.get('DATA',b'')
        else: raise ValueError("unsupported P24QP command")
        self.TX_PKT(payload);response=self.RX_PKT()
        if cmd in ('WT_FLASH','ER_FLASH','VERIFY_OK') and response!=payload[:1]:
            raise ProtocolError(f"{cmd} rejected: {response.hex()}")
        self.last_cmd=cmd
        return response

    def ReadFlash(self, address, length):
        if length%4: raise ValueError("read must contain whole instructions")
        result=bytearray()
        while length:
            count=min(length//4,64)
            response=self.BootloaderCMD('RD_FLASH',{'LEN':count,'ADDR':address})
            expected=bytes([1,count])+address.to_bytes(3,'little')
            if response[:5]!=expected or len(response)!=5+count*4: raise ProtocolError("invalid read response")
            result+=response[5:];address+=count*2;length-=count*4
        return bytes(result)

    def GetDevice(self): return int.from_bytes(self.ReadFlash(0xFF0000,4)[:2],'little')

    def EraseFlash(self):
        # The loader/configuration page is never part of the erase range.
        pages=self.device['loader_start']//1024
        self.BootloaderCMD('ER_FLASH',{'LEN':pages,'ADDR':0})

    def WriteFlash(self, address, data):
        if len(data)!=256 or address%128: raise ValueError("one aligned row required")
        self.BootloaderCMD('WT_FLASH',{'LEN':1,'ADDR':address,'DATA':data})
        expected=bytearray(data)
        if not address:
            expected[:8]=struct.pack('<II',0x040000|self.device['loader_start'],0)
        if address==self.device['loader_start']-128: expected[-8:]=BLANK_ROW[:8]
        if self.ReadFlash(address,256)!=expected: raise ProtocolError(f"readback failed at {address:06x}")

    def image_rows(self, image):
        limit=self.device['userresetvector']*2
        config=self.device['config_start']*2
        for address, byte in image.data.items():
            if address>=self.device['flash_end']*2: raise ValueError("image exceeds device")
            if limit<=address<config and byte!=(0 if address%4==3 else 255):
                raise ValueError("image overlaps loader/reserved entry")
            if address%4==3 and byte not in (0,255): raise ValueError("noncanonical phantom byte")
        original=bytes(image.data.get(i,255) for i in range(8))
        target=int.from_bytes(original[:2],'little')
        if original[2:4]!=b'\x04\0' or original[4:]!=bytes(4) or target%2 or not 0x200<=target<self.device['userresetvector']:
            raise ValueError("missing or invalid application reset GOTO")
        rows={}
        for address in range(0,self.device['loader_start'],128):
            data=bytes(image.data.get(address*2+i,255) if i%4!=3 else 0 for i in range(256))
            if data!=BLANK_ROW or not address: rows[address]=data
        return rows, original

    def Program(self, image, finalize=True):
        rows, original=self.image_rows(image)  # Validate everything before erasing.
        self.EraseFlash()
        for address, data in sorted(rows.items()): self.WriteFlash(address,data)
        self.BootloaderCMD('VERIFY_OK')
        if self.ReadFlash(self.device['userresetvector'],8)!=original: raise ProtocolError("entry commit failed")
        if finalize:self.BootloaderCMD('RESET')

    def ReadFile(self, filename): return HEX_File().read(filename)

    def WriteFile(self, filename):
        data=bytearray(self.ReadFlash(0,self.device['loader_start']*2))
        entry=self.device['userresetvector']*2
        data[:8]=data[entry:entry+8];data[entry:entry+8]=BLANK_ROW[:8]
        image=HEX_File();image.data=dict(enumerate(data));image.write(filename)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('-s','--serial',required=True)
    parser.add_argument('-c','--config',type=Path,default=Path(__file__).with_name('devices.yaml'),help='host YAML metadata, not native P24QP INI')
    mode=parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('-i','--info',action='store_true')
    mode.add_argument('-a','--auto',type=Path)
    mode.add_argument('-w','--write',type=Path,help='erase/write/readback/finalize, stay resident')
    mode.add_argument('-r','--read',type=Path)
    mode.add_argument('-e','--erase',action='store_true')
    mode.add_argument('-t','--reset',action='store_true')
    args=parser.parse_args()
    image=HEX_File().read(args.auto or args.write) if args.auto or args.write else None
    connection=None
    try:
        connection=PIC24F_Prog(args.config,args.serial)
        if args.info: print(f"P24QP loader 5.0; {connection.device['name']}; DEVID {connection.devid:04x}")
        elif image: connection.Program(image,finalize=bool(args.auto));print('Write and independent serial readback passed')
        elif args.read: connection.WriteFile(args.read)
        elif args.erase: connection.EraseFlash()
        elif args.reset: connection.BootloaderCMD('RESET')
    finally:
        if connection: connection.close()


if __name__=='__main__': main()
