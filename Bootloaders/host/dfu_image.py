#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Uses the ported P24QP HEX layer; see COPYING and ihex.py for credits.
"""Convert a V4 application HEX to the DFU 1.1 block image, or verify upload.

Transport remains standard DFU: dfu-util -d ,04d8:faff -a 0 -D image.dfu.
Do not use the DfuSe-only -s option. Upload is canonical raw PIC24 data:
dfu-util -d ,04d8:faff -a 0 -U readback.bin.
"""
import argparse
from pathlib import Path
import struct
import zlib

from ihex import HEX_File

CONFIG=0x2A800
BLANK=bytes([255,255,255,0])


def payload(image):
    memory=image.data
    for address, byte in memory.items():
        if address>=0x2AC00*2: raise ValueError('image exceeds GB106 flash')
        pc=address//4*2
        if address%4==3 and byte not in (0,255): raise ValueError('invalid phantom byte')
        if 0x400<=pc<0x2000 and byte!=(0 if address%4==3 else 255):
            raise ValueError('bootloader data is not an application image')
        if CONFIG<=pc<0x2ABFA and byte!=(0 if address%4==3 else 255):
            raise ValueError('image uses protected configuration page')
    if bytes(memory.get(0x4000+i,255) for i in range(3))==b'\xff'*3:
        raise ValueError('application entry is blank')
    high=max(a for a in memory if a<CONFIG*2)
    rows=max(65,(high//256)+1)
    raw=bytearray(BLANK*(rows*64))
    for address, byte in memory.items():
        if address<len(raw) and address%4!=3: raw[address]=byte
    raw[:8]=struct.pack('<II',0x040400,0)
    return bytes(raw)


def build(image):
    raw=payload(image)
    header=struct.pack('<4sHHIH',b'BP4D',len(raw)//256,256,zlib.crc32(raw),0x1019)
    data=header+bytes([255])*(256-len(header))+raw
    suffix=struct.pack('<HHHH3sB',0x0500,0xFAFF,0x04D8,0x0110,b'UFD',16)
    return data+suffix+struct.pack('<I',~zlib.crc32(data+suffix)&0xFFFFFFFF)


def verify_upload(image,actual):
    expected=payload(image)
    if len(actual)!=CONFIG*2: raise ValueError('DFU upload is not the complete raw application region')
    if actual[:len(expected)]!=expected:
        mismatch=next(i for i,(a,b) in enumerate(zip(actual,expected)) if a!=b)
        raise ValueError(f'DFU upload mismatch at raw byte offset 0x{mismatch:x}')
    return len(expected)//256


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('hex',type=Path)
    action=p.add_mutually_exclusive_group(required=True)
    action.add_argument('--output',type=Path)
    action.add_argument('--verify-upload',type=Path)
    args=p.parse_args();image=HEX_File().read(args.hex)
    if args.output:
        data=build(image);args.output.write_bytes(data)
        print(f'{len(data)} bytes; DFU 1.1 suffix, CRC and 256-byte transfer blocks')
    else:
        rows=verify_upload(image,args.verify_upload.read_bytes())
        print(f'PASS: {rows} raw rows, including vectors and declared application extent')


if __name__=='__main__':main()
