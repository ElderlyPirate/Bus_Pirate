# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Opt-in USB-only DFU interruption/repeat tests; never opens an ICSP port."""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

import serial
from serial.tools import list_ports

UPLOAD_BYTES=348160
BLANK_ROW=b'\xff\xff\xff\0'*64
PROGRESS=re.compile(r'Download\s*\[.*?\]\s*\d+%\s+(\d+)\s+bytes')


def now(): return datetime.datetime.now().astimezone().isoformat()
def digest(data): return hashlib.sha256(data).hexdigest()


def download_progress(line):
    match=PROGRESS.search(line)
    return int(match[1]) if match else None


def verify_upload(data,expected):
    if len(data)!=UPLOAD_BYTES or digest(data)!=expected:
        raise ValueError('complete upload size/hash mismatch')


def atomic_json(path,value):
    temporary=path.with_name(path.name+'.tmp')
    with temporary.open('w',encoding='utf-8',newline='\n') as stream:
        json.dump(value,stream,indent=2);stream.write('\n');stream.flush();os.fsync(stream.fileno())
    for attempt in range(51):
        try: os.replace(temporary,path);return
        except PermissionError:
            if attempt==50:raise
            time.sleep(.1)


class Bench:
    def __init__(self,args):
        self.args=args;self.root=args.evidence
        self.root.mkdir(parents=True,exist_ok=True)
        self.result=self.root/'result.json'
        if self.result.exists():raise ValueError('refuse to overwrite an existing test attempt')
        if digest(args.capsule.read_bytes())!=args.capsule_sha256:raise ValueError('application capsule hash mismatch')
        self.state={'started':now(),'mode':args.mode,'capsule':str(args.capsule),'capsule_sha256':args.capsule_sha256,
                    'expected_upload_sha256':args.upload_sha256,'owner_confirmed_signal_leads_disconnected':True,
                    'owner_confirmed_no_jumper_NORMAL_released':True,'ICSP_commands':False,
                    'loader_reflash':False,'full_backup_restore':False,'physical_power_cycle_or_reset':False,
                    'commands':[],'serial_sessions':[],'completed_cycles':0,'pass':False}
        self.save('start')

    def save(self,phase=None):
        if phase:self.state['phase']=phase
        self.state['updated']=now();atomic_json(self.result,self.state)

    def command(self,label,extra,timeout=300):
        command=[self.args.dfu_util,'-d',',04d8:faff','-S','BP4DFU50','-a','0']+extra
        self.state['pending_command']=command;self.save(label)
        print(json.dumps({'at':now(),'phase':label}),flush=True)
        try:
            result=subprocess.run(command,capture_output=True,text=True,encoding='utf-8',errors='replace',timeout=timeout)
        except subprocess.TimeoutExpired as error:
            output=error.stdout or b''
            (self.root/(label+'.log')).write_bytes(output.encode() if isinstance(output,str) else output)
            raise
        text=result.stdout+result.stderr;(self.root/(label+'.log')).write_text(text,encoding='utf-8')
        self.state['commands'].append({'at':now(),'phase':label,'command':command,'exit_code':result.returncode})
        self.state.pop('pending_command',None);self.save()
        if result.returncode or "can't detach" in text:raise RuntimeError(f'{label}: DFU command failed')
        return text

    def wait_dfu(self,label):
        deadline=time.monotonic()+15;probes=[]
        while True:
            command=[self.args.dfu_util,'-d',',04d8:faff','-S','BP4DFU50','-a','0','-l']
            result=subprocess.run(command,capture_output=True,text=True,encoding='utf-8',errors='replace',timeout=30)
            found=result.returncode==0 and 'Found DFU: [04d8:faff]' in result.stdout and 'BP4DFU50' in result.stdout
            probes.append({'at':now(),'exit_code':result.returncode,'found':found,'output':result.stdout+result.stderr})
            atomic_json(self.root/(label+'-discovery.json'),probes)
            if found:return
            if result.returncode or time.monotonic()>=deadline:raise RuntimeError('DFU enumeration timeout/failure')
            time.sleep(.5)

    def application(self,label,enter=False):
        deadline=time.monotonic()+15;ports=[]
        while time.monotonic()<deadline:
            ports=[p for p in list_ports.comports() if p.vid==0x04D8 and p.pid==0xFB00]
            if ports:break
            time.sleep(.25)
        if len(ports)!=1:raise RuntimeError('application port absent or ambiguous')
        raw=bytearray();record={'at':now(),'label':label,'port':ports[0].device,'software_DFU_entry_requested':enter}
        def receive(connection,seconds,disconnect_ok=False):
            start=len(raw);deadline=time.monotonic()+seconds
            while time.monotonic()<deadline:
                try:raw.extend(connection.read(connection.in_waiting or 1))
                except serial.SerialException:
                    if disconnect_ok:return bytes(raw[start:])
                    raise
            return bytes(raw[start:])
        try:
            with serial.Serial(ports[0].device,115200,timeout=.1,write_timeout=2) as connection:
                receive(connection,.5)
                for index in range(2 if not enter else 1):
                    if connection.write(b'\ri\r')!=3:raise RuntimeError('short serial information write')
                    reply=receive(connection,2)
                    if not all(token in reply for token in (b'Bus Pirate v4',b'ElderlyPirate Firmware v9.0',b'HiZ>',self.args.application_build.encode())):
                        raise RuntimeError('application information/prompt mismatch')
                    if not index and not enter:receive(connection,1)
                if enter:
                    connection.write(b'$\r');prompt=receive(connection,1)
                    if b'Are you sure?' not in prompt:raise RuntimeError('DFU entry confirmation missing')
                    connection.write(b'y');connection.flush();receive(connection,3,True)
            record['pass']=True
        finally:
            (self.root/(label+'-serial.bin')).write_bytes(raw)
            (self.root/(label+'-serial.log')).write_text(raw.decode('utf-8',errors='replace'),encoding='utf-8')
            record['transcript_sha256']=digest(raw);self.state['serial_sessions'].append(record);self.save()
        if enter:self.wait_dfu(label)

    def upload(self,label,leave=False,verify=True):
        target=self.root/(label+'.bin')
        if target.exists():raise ValueError('upload output already exists')
        self.command(label,['-U',str(target)]+(['-R'] if leave else []),120)
        data=target.read_bytes()
        if verify:verify_upload(data,self.args.upload_sha256)
        self.state.setdefault('uploads',[]).append({'label':label,'bytes':len(data),'sha256':digest(data),'verified':verify})
        self.save()
        return data

    def download(self,label):
        if digest(self.args.capsule.read_bytes())!=self.args.capsule_sha256:raise ValueError('capsule changed')
        text=self.command(label,['-D',str(self.args.capsule)])
        if ('Download done.' not in text or 'DFU state(7)' not in text
                or text.rfind('DFU state(2)')<text.rfind('DFU state(7)')):
            raise RuntimeError('download/manifestation incomplete')

    def interrupt(self):
        self.application('before-interruption',enter=True)
        if digest(self.args.capsule.read_bytes())!=self.args.capsule_sha256:raise ValueError('capsule changed')
        command=[self.args.dfu_util,'-d',',04d8:faff','-S','BP4DFU50','-a','0','-D',str(self.args.capsule)]
        self.state['pending_command']=command;self.save('interrupt-download')
        process=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace',bufsize=1)
        killed=False;progress=None
        try:
            with (self.root/'interrupted-download.log').open('w',encoding='utf-8',buffering=1) as log:
                for line in process.stdout:
                    log.write(line);count=download_progress(line)
                    if count is not None and count>=self.args.interrupt_bytes:
                        if process.poll() is not None:raise RuntimeError('download ended before interruption')
                        progress=count;process.terminate();killed=True;break
                rest,_=process.communicate(timeout=30);log.write(rest or '')
        finally:
            if process.poll() is None:process.terminate();process.wait(timeout=30)
        self.state.pop('pending_command',None)
        self.state['interruption']={'host_process_terminated':killed,'progress_bytes':progress,'exit_code':process.returncode,
                                    'USB_unplug_or_target_reset':False,'target_power_loss':False}
        self.save()
        if not killed or process.returncode==0:raise RuntimeError('requested interruption did not occur')
        time.sleep(1.5);self.wait_dfu('after-interruption')
        partial=self.upload('interrupted-image',verify=False)
        if len(partial)!=UPLOAD_BYTES or partial[0x4000:0x4100]!=BLANK_ROW:raise RuntimeError('interrupted application entry was committed or upload incomplete')
        if partial[:8]!=b'\x00\x04\x04\0\0\0\0\0':raise RuntimeError('reset redirection changed')
        if any(p.vid==0x04D8 and p.pid==0xFB00 for p in list_ports.comports()):raise RuntimeError('application appeared during interrupted download')
        self.state['interruption'].update(application_entry_row_erased=True,DFU_residency=True);self.save()
        self.download('interruption-recovery-download')
        self.upload('interruption-recovery-upload-leave',leave=True)
        self.application('after-interruption-recovery')

    def cycles(self):
        for index in range(1,self.args.cycles+1):
            label=f'cycle-{index:02d}'
            self.application(label+'-entry',enter=True)
            self.download(label+'-download')
            self.upload(label+'-upload-leave',leave=True)
            self.application(label+'-application')
            self.state['completed_cycles']=index;self.save(label+'-pass')
            print(json.dumps({'at':now(),'completed_cycles':index,'requested_cycles':self.args.cycles,'pass':True}),flush=True)

    def execute(self):
        try:
            if self.args.mode=='interrupted':self.interrupt()
            else:self.cycles()
            self.state['pass']=True;self.state['finished']=now();self.save('complete')
            print(json.dumps({'mode':self.args.mode,'pass':True,'completed_cycles':self.state['completed_cycles']}),flush=True)
        except BaseException as error:
            self.state['error']=str(error);self.state['stopped_at']=now();self.save('STOP');raise


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode',choices=('interrupted','cycles'))
    parser.add_argument('--capsule',type=Path,required=True)
    parser.add_argument('--capsule-sha256',required=True)
    parser.add_argument('--upload-sha256',required=True)
    parser.add_argument('--application-build',required=True)
    parser.add_argument('--evidence',type=Path,required=True)
    parser.add_argument('--dfu-util',default='dfu-util')
    parser.add_argument('--cycles',type=int,default=10)
    parser.add_argument('--interrupt-bytes',type=int,default=32768)
    parser.add_argument('--confirm-isolated-no-jumper',action='store_true',help='PA4/PA5/PA6 disconnected, no PGC-PGD jumper, NORMAL released')
    parser.add_argument('--permit-application-update',action='store_true')
    args=parser.parse_args()
    if not args.confirm_isolated_no_jumper or not args.permit_application_update:parser.error('explicit isolated-fixture and application-update permissions are required')
    args.capsule_sha256=args.capsule_sha256.lower();args.upload_sha256=args.upload_sha256.lower()
    if not all(re.fullmatch(r'[0-9a-f]{64}',s) for s in (args.capsule_sha256,args.upload_sha256)):parser.error('SHA-256 values must contain 64 hexadecimal digits')
    if not 1<=args.cycles<=100 or not 32768<=args.interrupt_bytes<UPLOAD_BYTES:parser.error('cycle count or interruption offset outside permitted bounds')
    Bench(args).execute()


if __name__=='__main__':main()
