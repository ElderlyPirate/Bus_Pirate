# SPDX-License-Identifier: Apache-2.0
"""HEX/YAML/image negative tests; no serial, USB or programmer access."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zlib

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'host'))
import dfu_image
from ihex import HEX_File,record
from test_p24qp import host


def application(last=0x2000):
    image=HEX_File()
    image.data=dict(enumerate(bytes.fromhex('0020040000000000')))
    image.data.update({last*2+i:b for i,b in enumerate(bytes.fromhex('34125600'))})
    return image


class HostTests(unittest.TestCase):
    def test_hex_rejections_and_roundtrip(self):
        good=record(0,0,bytes.fromhex('12345600'))+'\n'
        eof='\n'+record(0,1,b'')+'\n'
        cases=[good,good+eof+good,good[:-3]+'01\n'+eof,
               good.replace('56','5g')+eof,good[:5]+' '+good[5:]+eof,
               record(2,0,bytes(4))+eof,record(0,0,bytes(3))+eof,
               record(0,0,b'')+eof,good+record(0,0,bytes(4))+eof,
               good+record(0,1,b'\0'),record(4,4,bytes(2))+good+eof,
               record(0,2,bytes(2))+good+eof,eof,':00000001F\n']
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'input.hex'
            for text in cases:
                with self.subTest(text=text):
                    path.write_text(text)
                    with self.assertRaises(ValueError): HEX_File().read(path)
            for text in (good+eof,good.lower()+eof,record(0xFFFC,0,bytes(16))+'\n'+eof):
                path.write_text(text);image=HEX_File().read(path)
                copy=Path(folder)/'output.hex';image.write(copy)
                result=HEX_File().read(copy)
                self.assertTrue(all(result.data[a]==b for a,b in image.data.items()))

    def test_yaml_rejections(self):
        original=(ROOT/'v3/host/devices.yaml').read_text()
        cases=['', 'schema: 2\ndevices: {}', 'schema: true\ndevices: {}', 'schema: 1\ndevices: []',
               original.replace('0x0447','true'),original.replace('0xA800','0xA801'),
               original.replace('0xA7FC','0xA7FA'),original.replace('0xAC00','0x100000'),
               original.replace('0xABFC','false'),original.replace('PIC24FJ64GA002',''),
               original+'schema: 1\n',original.replace('0xA800','!!python/object/apply:os.system [echo invalid]')]
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'devices.yaml'
            for text in cases:
                path.write_text(text)
                with self.subTest(text=text),self.assertRaises((ValueError,host.yaml.YAMLError)): host.profiles(path)
        self.assertEqual(set(host.profiles(ROOT/'v3/host/devices.yaml')),{0x447})

    def test_dfu_header_suffix_and_raw_upload(self):
        image=application();data=dfu_image.build(image);raw=dfu_image.payload(image)
        self.assertEqual(len(data),256+65*256+16)
        self.assertEqual(struct.unpack('<4sHHIH',data[:14]),(b'BP4D',65,256,zlib.crc32(raw),0x1019))
        self.assertEqual(data[14:256],b'\xff'*242)
        self.assertEqual(data[256:264],bytes.fromhex('0004040000000000'))
        self.assertEqual(data[-16:-4],struct.pack('<HHHH3sB',0x0500,0xFAFF,0x04D8,0x0110,b'UFD',16))
        # Independent reflected CRC recurrence, as used by dfu-util's suffix check.
        crc=0xFFFFFFFF
        for byte in data[:-4]:
            crc^=byte
            for _ in range(8): crc=(crc>>1)^(0xEDB88320 if crc&1 else 0)
        self.assertEqual(int.from_bytes(data[-4:],'little'),crc)
        actual=raw+dfu_image.BLANK*((dfu_image.CONFIG*2-len(raw))//4)
        self.assertEqual(dfu_image.verify_upload(image,actual),65)
        for wrong in (actual[:-256],data,actual[:0x4000]+b'\x01'+actual[0x4001:]):
            with self.assertRaises(ValueError): dfu_image.verify_upload(image,wrong)

    def test_dfu_protected_ranges_and_banks(self):
        for address,byte in ((0x800,0),(0x3FFC,0),(0x55000,0),(0x557F0,0),(0x55800,0),(0x4003,3)):
            image=application();image.data[address]=byte
            with self.subTest(address=hex(address)),self.assertRaises(ValueError): dfu_image.build(image)
        image=HEX_File();image.data={0:0}
        with self.assertRaises(ValueError): dfu_image.build(image)
        for last in (0xFFFE,0x10000,0x1FFFE,0x20000,0x2A7FE):
            image=application(last);image.data[0x4000]=0
            raw=dfu_image.payload(image)
            self.assertEqual(raw[last*2:last*2+4],bytes.fromhex('34125600'))
            self.assertLessEqual(len(raw),dfu_image.CONFIG*2)
        image=application();image.data[0x557FC]=0x7F
        self.assertEqual(len(dfu_image.payload(image)),65*256)  # Config words are never sent.


if __name__=='__main__':unittest.main()
