# SPDX-License-Identifier: Apache-2.0
"""Production assembly + Python 3 host integration, without a V3 board."""
from collections import deque
import importlib.util
from pathlib import Path
import random
import unittest

from p24qp_vm import Machine

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('p24qp',ROOT/'v3/host/p24qp.py')
host=importlib.util.module_from_spec(spec);spec.loader.exec_module(host)


class Serial:
    def __init__(self): self.vm=Machine();self.rx=deque()
    def write(self,data): self.rx.extend(self.vm.feed(data));return len(data)
    def read(self,n=1):return bytes(self.rx.popleft() for _ in range(min(n,len(self.rx))))
    def close(self):pass
    def flush(self):pass


class P24QPTests(unittest.TestCase):
    def setUp(self):
        self.serial=Serial()
        self.prog=host.PIC24F_Prog(ROOT/'v3/host/devices.yaml',connection=self.serial)

    def transact(self,payload):return host.decode(self.serial.vm.feed(host.frame(payload)))

    def test_identity_read_and_escape(self):
        self.assertEqual(self.prog.devid,0x447)
        self.assertEqual(self.transact(b'\0\2'),b'\0\2\0\5')
        for n in range(256):
            payload=bytes([n])*261
            self.assertEqual(host.decode(host.frame(payload)),payload)
        self.assertEqual(self.prog.ReadFlash(0xFF0000,8),b'\x47\x04\0\0\4\0\0\0')

    def test_program_finalize_and_readback(self):
        image=host.HEX_File()
        raw=b'\x00\x02\x04\0\0\0\0\0'+bytes([0x55,4,5,0])*62
        image.data=dict(enumerate(raw))
        image.data.update({0x400+i:b for i,b in enumerate(bytes([0x13,0x42,0x61,0])*64)})
        self.prog.Program(image)
        vm=self.serial.vm
        self.assertTrue(vm.reset)
        self.assertEqual(vm.flash[0],0x04A800)
        self.assertEqual(vm.flash[0xA7FC],0x040200)
        self.assertEqual(vm.flash[0xA7FE],0)
        self.assertEqual([a for op,a in vm.commits[-2:]],[0xA7FE,0xA7FC])
        self.assertEqual(vm.flash[0x200],0x614213)
        self.assertTrue(all(a<0xA800 for op,a in vm.commits))

    def test_guards(self):
        before=len(self.serial.vm.commits)
        row=bytes([0x33,0x11,0x22,0])*64
        for a in (1,0xA781,0xA800,0xAB80,0x10000,0xFF0000):
            self.assertEqual(self.transact(b'\2\1'+a.to_bytes(3,'little')+row),b'\xff')
        for a,count in ((0xA400,2),(0xA800,1),(1,1),(0xFF0000,1)):
            self.assertEqual(self.transact(bytes([3,count])+a.to_bytes(3,'little')),b'\xff')
        self.assertEqual(len(self.serial.vm.commits),before)
        for invalid in (b'\1\0',b'\x08\0',b'\xff\0'):
            self.assertEqual(self.transact(invalid),b'\xff')
            self.assertFalse(self.serial.vm.reset)
        for size in (0,1,2,63,255,260):
            payload=b'\2\1\x00\2\0'+bytes(size)
            if len(payload)<=261:self.assertEqual(self.transact(payload),b'\xff')
        for a in (0xFFFFFE,0x00FFFE,0xFF0004):
            self.assertEqual(self.transact(b'\1\2'+a.to_bytes(3,'little')),b'\xff')

    def test_repeat_replication_and_faults(self):
        self.prog.EraseFlash()
        row=bytes([0x55,4,5,0])*64
        self.prog.WriteFlash(0x200,row)
        # A read changes the last command; a replication cannot consume old data.
        self.assertEqual(self.transact(b'\2\1\x80\2\0'),b'\xff')
        self.assertEqual(self.transact(b'\2\1\x00\2\0'+row),b'\2')
        self.assertEqual(self.transact(b''),b'\2')
        self.assertEqual(self.serial.vm.flash[0x280],0x050455)
        self.assertEqual(self.transact(b'\1\1\x00\2\0')[-4:],row[:4])
        self.assertEqual(self.transact(b'')[-4:],row[4:8])
        before=len(self.serial.vm.commits)
        bad=bytearray(host.frame(b'\2\1\x00\3\0'+row));bad[-2]^=1
        self.serial.vm.feed(bad)
        self.assertEqual(len(self.serial.vm.commits),before)
        self.assertEqual(self.transact(b'\0\2'),b'\0\2\0\5')
        self.serial.vm.fail_commit=True
        self.assertEqual(self.transact(b'\2\1\x00\3\0'+row),b'\xff')

    def test_noise_and_lengths(self):
        vm=self.serial.vm
        rng=random.Random(214)
        for _ in range(100):
            vm.feed(bytes(rng.randrange(256) for _ in range(rng.randrange(1,80))))
            # First prefix may finish an incomplete escape; second must resync.
            vm.feed(host.frame(b'\0\2'))
            self.assertEqual(host.decode(vm.feed(host.frame(b'\0\2'))),b'\0\2\0\5')
        self.assertFalse(vm.commits)
        self.assertEqual(set(host.profiles(ROOT/'v3/host/devices.yaml')),{0x447})

    def test_oversize_truncated_and_staged_entry_faults(self):
        vm=self.serial.vm
        row=bytes([0x33,0x22,0x11,0])*64
        self.assertEqual(self.transact(b'\2\1\x00\2\0'+row),b'\2')
        # A buffer-overflow frame cannot leave a previous write repeatable.
        oversized=bytes([host.STX,host.STX])+bytes(264)+bytes([host.ETX])
        vm.feed(oversized)
        before=len(vm.commits)
        self.assertEqual(self.transact(b''),b'\xff')
        self.assertEqual(len(vm.commits),before)
        self.assertEqual(self.transact(b'\2\1\x00\2\0'+row),b'\2')
        vm.feed(host.frame(b'\1\1\0\2\0')[:-2])
        # Enter the production receive-fault path; UART timing is not modeled.
        vm.pc=vm.labels['rxerror'];vm.reg[8]=1;vm.feed(b'')
        self.assertEqual(self.transact(b''),b'\xff')
        self.prog.EraseFlash()
        entry=b'\0\2\4\0'+bytes(4)
        self.prog.WriteFlash(0,entry+row[8:])
        self.assertEqual(vm.flash.get(0xA7FC),0xFFFFFF)
        # Rejected input invalidates a staged entry as well as the repeat cache.
        self.assertEqual(self.transact(b'\x08\x01'),b'\xff')
        self.assertEqual(self.transact(b'\x08'),b'\xff')
        self.assertEqual(vm.flash.get(0xA7FC),0xFFFFFF)
        self.prog.WriteFlash(0,entry+row[8:])
        vm.fail_at=len(vm.commits)+2
        self.assertEqual(self.transact(b'\x08'),b'\xff')
        self.assertEqual(vm.flash.get(0xA7FE),0)
        self.assertEqual(vm.flash.get(0xA7FC),0xFFFFFF)

    def test_host_preflight_never_erases_invalid_images(self):
        for field,value in ((0,1),(3,255),(0x15000,0),(0x157F0,7),(0x15800,0)):
            image=host.HEX_File();image.data=dict(enumerate(b'\0\2\4\0'+bytes(4)))
            image.data[field]=value
            before=len(self.serial.vm.commits)
            with self.subTest(field=hex(field)),self.assertRaises(ValueError): self.prog.Program(image)
            self.assertEqual(len(self.serial.vm.commits),before)

    def test_final_application_page_reprogram_and_configuration_preservation(self):
        vm=self.serial.vm
        protected={a:((a*317)^0x5A1234)&0xFFFFFF for a in range(0xA800,0xAC00,2)}
        protected.update({0xABFA:0x0500,0xABFC:0x799F,0xABFE:0x3F7F});vm.flash.update(protected)
        for value in (0x123456,0x654321):
            image=host.HEX_File();image.data=dict(enumerate(b'\0\2\4\0'+bytes(4)))
            for pc in range(0xA400,0xA7FC,2):
                image.data.update({pc*2+i:b for i,b in enumerate(value.to_bytes(3,'little')+b'\0')})
            self.prog.Program(image,finalize=False)
            self.assertTrue(all(vm.flash[a]==v for a,v in protected.items()))
            self.assertTrue(all(vm.flash[pc]==value for pc in range(0xA400,0xA7FC,2)))
            self.assertEqual(self.prog.ReadFlash(0xA7FC,8),b'\0\2\4\0'+bytes(4))

    def test_erase_invalidates_entry_first_and_never_touches_configuration(self):
        vm=self.serial.vm;vm.flash[0xA7FC]=0x040200
        vm.fail_at=2
        with self.assertRaises(host.ProtocolError):self.prog.EraseFlash()
        self.assertEqual(vm.commits,[(0x4042,0xA400)])
        self.assertEqual(vm.flash[0xA7FC],0xFFFFFF)
        self.assertEqual((vm.flash[0xABFC],vm.flash[0xABFE]),(0x799F,0x3F7F))
        vm.fail_at=None;vm.pc=vm.labels['quit'];vm.feed(b'')
        self.assertIsNone(vm.application_jump)

    def test_complete_erase_page_scope_and_first_commit_failure(self):
        vm=self.serial.vm
        for pc in range(0,0xAC00,2):vm.flash[pc]=0x123456
        protected={a:vm.flash[a] for a in range(0xA800,0xAC00,2)}
        vm.fail_at=1
        with self.assertRaises(host.ProtocolError):self.prog.EraseFlash()
        self.assertFalse(vm.commits)
        self.assertEqual(vm.flash[0],0x123456)
        vm.fail_at=None
        self.prog.EraseFlash()
        pages=[a&~1023 for op,a in vm.commits if op==0x4042]
        self.assertEqual(pages,[0xA400]+list(range(0,0xA400,1024)))
        self.assertEqual(len(set(pages)),42)
        self.assertTrue(all(vm.flash[a]==v for a,v in protected.items()))
        self.assertEqual((vm.flash[0],vm.flash[2]),(0x04A800,0))
        self.assertTrue(all(vm.flash[a]==0xFFFFFF for a in range(4,0xA800,2)))

    def test_partial_erase_does_not_destroy_unrequested_pages(self):
        vm=self.serial.vm;vm.flash.update({0xA000:0x123456,0xA400:0x654321})
        self.assertEqual(self.transact(b'\3\1\0\xA0\0'),b'\3')
        self.assertEqual(vm.flash[0xA000],0xFFFFFF)
        self.assertEqual(vm.flash[0xA400],0x654321)
        self.assertEqual(self.transact(b''),b'\3')
        self.assertEqual(vm.flash[0xA400],0xFFFFFF)
        self.assertEqual(self.transact(b''),b'\xff')

    def test_fixed_uart_registers_and_application_handoff(self):
        vm=self.serial.vm;vm.pc=vm.labels['uart'];vm.feed(b'')
        self.assertEqual((vm.sfr['RPINR18'],vm.sfr['RPOR2']),(5,3))
        self.assertEqual(vm.sfr['U1BRG'],0x22)
        self.assertEqual(vm.sfr['U1MODE'],0x8008)
        self.assertFalse(vm.sfr['U1MODE']&(1<<5))  # ABDEN is never enabled.
        self.assertTrue(vm.sfr['U1MODE']&(1<<3))
        self.assertEqual(vm.sfr['LATA']&(1<<1),1<<1)
        vm.flash[0xA7FC]=0x040200;vm.pc=vm.labels['quit'];vm.feed(b'')
        self.assertEqual(vm.application_jump,0xA7FC)
        self.assertFalse(vm.sfr['U1MODE']&(1<<15))
        with self.assertRaises(ValueError):vm.bit('#unknown_bit')


if __name__=='__main__':unittest.main()
