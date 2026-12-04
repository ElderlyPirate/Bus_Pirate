# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
# Original #226 native test; production code it extracts keeps its own terms.

import ast
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from test_bitbang import PREFIX, ROOT, source


revision = sys.argv[1] if len(sys.argv) > 1 else None
if revision:
    binary = subprocess.check_output(
        ['git', 'show', revision + ':Firmware/binary_io.c'],
        cwd=ROOT, text=True, encoding='utf-8')
else:
    binary = (ROOT / 'Firmware/binary_io.c').read_text(encoding='utf-8')


def function(name):
    start = re.search(r'void ' + name + r'\([^;]*?\) \{', binary).start()
    return binary[start:binary.index('\n}', start) + 2]


host = ast.parse((ROOT / 'scripts/pyBusPirateLite/pyBusPirateLite/rawwire.py').read_text())
config = next(node for node in host.body if isinstance(node, ast.ClassDef)
              and node.name == 'RawWireCfg')
constants = {node.targets[0].id: ast.literal_eval(node.value)
             for node in config.body if isinstance(node, ast.Assign)}
assert constants['OUTPUT'] == 8 and constants['_3WIRE'] == 4 and constants['LSB'] == 2

body = r'''
#define YES 1
#define NO 0
#define BINARY_IO_2_WIRES 0
#define BINARY_IO_3_WIRES 1
static struct { int wires; } io_state;
static unsigned acks;
#define REPORT_IO_SUCCESS() (++acks)
'''
main = r'''
int main(void) {
  for (unsigned speed=0;speed<4;speed++) for (unsigned nibble=0;nibble<16;nibble++) {
    mode_configuration.speed=speed;
    mode_configuration.numbits=8;
    acks=0;lat=0;dir=0xffff;
    handle_configuration(0x80|nibble);
    assert(acks==1 && mode_configuration.high_impedance==!(nibble&8));
    assert(mode_configuration.little_endian==!!(nibble&2));
    assert(io_state.wires==((nibble&4)?BINARY_IO_3_WIRES:BINARY_IO_2_WIRES));
    assert(miso_pin==((nibble&4)?MISO:MOSI));
    assert(mode_configuration.speed==speed && mode_configuration.numbits==8);
    assert(delay_profile==&BITBANG_DELAYS[speed]);
    assert((dir&CS)==((nibble&8)?0:CS));
    for(unsigned pin=1;pin;pin<<=1) {
      if (!(pin&(MOSI|CLK|CS))) continue;
      bitbang_set_pins(LOW,pin,0);
      assert(!(lat&pin) && !(dir&pin));
      bitbang_set_pins(HIGH,pin,0);
      assert((dir&pin)==((nibble&8)?0:pin));
      assert((lat&pin)==((nibble&8)?pin:0));
    }
    handle_set_speed(0x60|((speed+1)&3));
    assert(acks==2 && mode_configuration.high_impedance==!(nibble&8));
    assert(mode_configuration.speed==((speed+1)&3));
    assert((dir&CS)==((nibble&8)?0:CS));
  }
  puts("PASS 64 raw-wire configurations: polarity, wire count, order, speed, ACK and real bitbang LAT/TRIS drive/release");
}
'''
bitbang = re.sub(r'^#include[^\n]*', '', source('bitbang.c', revision), flags=re.M)
for board in ('v3', 'v4'):
    prefix = PREFIX.replace('numbits,high_impedance;', 'numbits,high_impedance,speed,little_endian;')
    hardware = (ROOT / ('Firmware/hardware' + board + '.h')).read_text()
    for pin in ('MOSI', 'CLK', 'MISO', 'CS'):
        value = re.search(r'^#define ' + pin + r'\s+(0b[01]+)', hardware, re.M).group(1)
        prefix = re.sub(r'^#define ' + pin + r' .*$', '#define ' + pin + ' ' + value, prefix, flags=re.M)
    with tempfile.TemporaryDirectory(prefix='bp-raw-config-', dir=Path(__file__).parent) as tmp:
        path = Path(tmp) / 'test.c'
        exe = Path(tmp) / 'test.exe'
        path.write_text(prefix + source('bitbang.h', revision) + bitbang + body +
                        function('handle_configuration') + function('handle_set_speed') + main)
        subprocess.run(['gcc', '-std=c99', '-O1', '-Wall', '-Werror',
                        str(path), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print('PASS ' + board + ' board masks and bundled host OUTPUT=0x08', flush=True)
