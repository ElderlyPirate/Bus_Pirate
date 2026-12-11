# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Build/run production native tests; no target or programmer access."""
import os
from pathlib import Path
import shutil
import subprocess
import unittest

from test_host import application,dfu_image

ROOT=Path(__file__).resolve().parents[1]


class NativeTests(unittest.TestCase):
    def build(self,name):
        cc=shutil.which(os.environ.get('HOST_CC','gcc'))
        if not cc: self.fail('Install a native C compiler or set HOST_CC')
        build=ROOT/'tests/build';build.mkdir(exist_ok=True)
        exe=build/(name+('.exe' if os.name=='nt' else ''))
        subprocess.run([cc,'-std=c99','-D_DEFAULT_SOURCE','-O2','-Wall','-Wextra','-Werror',
                        '-I'+str(ROOT/'tests/mock'),str(ROOT/'tests'/(name+'.c')),'-o',str(exe)],check=True)
        return exe

    def test_production_v4_state_machines(self):
        subprocess.run([str(self.build('test_v4'))],check=True)

    def test_production_v4_rtsp(self):
        subprocess.run([str(self.build('test_flash'))],check=True)

    def test_production_v4_detach(self):
        subprocess.run([str(self.build('test_v4_detach'))],check=True)

    def test_host_capsules_on_production_dfu(self):
        exe=self.build('test_v4')
        for last in (0x2000,0x10000,0x2A7FE):
            image=application(last);image.data[0x4000]=0
            path=ROOT/'tests/build'/f'capsule-{last:x}.dfu'
            path.write_bytes(dfu_image.build(image))
            subprocess.run([str(exe),str(path)],check=True)


if __name__=='__main__':unittest.main()
