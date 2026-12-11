# SPDX-License-Identifier: Apache-2.0
"""Offline harness checks; no device discovery or serial connection."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

import bench_v4_dfu as bench


class DFUBenchTests(unittest.TestCase):
    def test_progress_cutoff_parser(self):
        for line,value in [
            ('Download\t[                         ]   0%            0 bytes\r',0),
            ('Download\t[==                       ]   9%        34304 bytes\n',34304),
            ('Download [=========================] 100%       348416 bytes',348416),
            ('Device returned transfer size 256',None),
            ('Upload [==] 99% 34304 bytes',None)]:
            with self.subTest(line=line):self.assertEqual(bench.download_progress(line),value)

    def test_complete_upload_guard(self):
        raw=bytes(bench.UPLOAD_BYTES)
        bench.verify_upload(raw,bench.digest(raw))
        for data,expected in [(raw[:-1],bench.digest(raw)),(raw,'0'*64)]:
            with self.assertRaises(ValueError):bench.verify_upload(data,expected)

    def test_checkpoint_replace_retry(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/'result.json';replace=bench.os.replace;attempts=[]
            def transient(source,dest):
                attempts.append(1)
                if len(attempts)<3:raise PermissionError('temporary rename lock')
                return replace(source,dest)
            with mock.patch.object(bench.os,'replace',side_effect=transient),mock.patch.object(bench.time,'sleep'):
                bench.atomic_json(path,{'rows':128})
            self.assertEqual(len(attempts),3)
            self.assertEqual(json.loads(path.read_text()),{'rows':128})
            with mock.patch.object(bench.os,'replace',side_effect=PermissionError('persistent lock')),mock.patch.object(bench.time,'sleep'):
                with self.assertRaises(PermissionError):bench.atomic_json(path,{'rows':129})
            self.assertEqual(json.loads(path.read_text()),{'rows':128})
            self.assertEqual(json.loads(path.with_name('result.json.tmp').read_text()),{'rows':129})

    def test_no_hardware_without_explicit_permissions(self):
        with tempfile.TemporaryDirectory() as temp:
            target=Path(temp)/'evidence'
            command=[sys.executable,str(Path(bench.__file__)), 'cycles',
                     '--capsule',str(Path(temp)/'absent.dfu'),'--capsule-sha256','0'*64,
                     '--upload-sha256','0'*64,'--application-build','test','--evidence',str(target)]
            result=subprocess.run(command,capture_output=True,text=True)
            self.assertEqual(result.returncode,2)
            self.assertIn('explicit isolated-fixture',result.stderr)
            self.assertFalse(target.exists())

    def test_invalid_inputs_stop_before_hardware(self):
        with tempfile.TemporaryDirectory() as temp:
            target=Path(temp)/'evidence'
            command=[sys.executable,str(Path(bench.__file__)),'cycles',
                     '--capsule',str(Path(temp)/'absent.dfu'),'--capsule-sha256','0'*64,
                     '--upload-sha256','0'*64,'--application-build','test','--evidence',str(target),
                     '--confirm-isolated-no-jumper','--permit-application-update']
            for extra,message in [(['--capsule-sha256','invalid'],'64 hexadecimal digits'),
                                  (['--cycles','101'],'outside permitted bounds'),
                                  (['--interrupt-bytes','1'],'outside permitted bounds')]:
                result=subprocess.run(command+extra,capture_output=True,text=True)
                self.assertEqual(result.returncode,2)
                self.assertIn(message,result.stderr)
                self.assertFalse(target.exists())


if __name__=='__main__':unittest.main()
