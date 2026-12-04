# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
# Original #227 native test; production code it extracts keeps its own terms.

"""Production OpenOCD reset-latch and delay contracts; no electrical simulation.

python Firmware/tests/test_openocd.py [--revision commit] [--case gpio|delay|asm]
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from test_core_system import function

ROOT = Path(__file__).resolve().parents[2]
from test_platform import TEMP

PREFIX = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#define ON 1
#define OFF 0
#ifdef BUSPIRATEV3
#define CS (1u<<6)
#define MOSI (1u<<9)
#define CLK (1u<<8)
#define AUX (1u<<10)
#define RESET_PIN (1u<<0)
#else
#define CS (1u<<4)
#define MOSI (1u<<1)
#define CLK (1u<<2)
#define AUX (1u<<5)
#define AUX1 (1u<<8)
#define RESET_PIN AUX1
#endif
static uint16_t latch, forced_low;
struct Latch {
 void operator&=(unsigned v) { latch&=v; }
 void operator|=(unsigned v) { latch|=v; }
};
static Latch IOLAT;
/* A PORT write samples other pins before rewriting the entire output latch.
   A slow/restrained HIGH can therefore overwrite another intended HIGH. */
struct Pin {
 unsigned mask;
 operator unsigned() const { return !!((latch&~forced_low)&mask); }
 void operator=(unsigned v) { latch&=~forced_low;if(v)latch|=mask;else latch&=~mask; }
};
static Pin BP_CS={CS}, BP_MOSI={MOSI}, BP_CLK={CLK}, BP_AUX0={AUX};
static Pin BP_PGD={RESET_PIN}, BP_AUX1={RESET_PIN}, BP_MISO={0x8000};
static unsigned BP_MISO_DIR,BP_CS_DIR,BP_CLK_DIR,BP_MOSI_DIR,BP_AUX0_DIR,BP_PGD_DIR,BP_AUX1_DIR;
static unsigned BP_MISO_ODC,BP_CS_ODC,BP_CLK_ODC,BP_MOSI_ODC,BP_AUX0_ODC,BP_AUX_ODC,BP_PGD_ODC,BP_AUX1_ODC;
static void bp_set_mode_led_state(unsigned) {}
static void bp_set_voltage_regulator_state(unsigned) {}
static void bp_set_pullup_state(unsigned) {}
static uint16_t openocd_jtag_delay;
static uint8_t input[2],used;
static uint8_t user_serial_read_byte(void) { assert(used<2);return input[used++]; }
'''

GPIO_TEST = r'''
int main(void) {
 unsigned checks=0;
 const unsigned owned=CS|MOSI|CLK|AUX|RESET_PIN;
 for(unsigned seed=0;seed<256;++seed)
 for(unsigned mode=0;mode<3;++mode)
 for(unsigned levels=0;levels<4;++levels) {
  latch=seed*257u;forced_low=RESET_PIN|AUX;
  uint16_t siblings=latch&~owned;
  binOpenOCDPinMode(mode);
  assert(!(latch&owned) && (latch&~owned)==siblings);
  assert(OOCD_TDO_TRIS==1 && OOCD_CLK_TRIS==(mode==0));
  assert(OOCD_TRST_TRIS==(mode==0) && OOCD_SRST_TRIS==(mode==0));
  assert(OOCD_TRST_ODC==(mode==2) && OOCD_SRST_ODC==(mode==2));
  binOpenOCDHandleFeature(FEATURE_TRST,levels&1);
  binOpenOCDHandleFeature(FEATURE_SRST,(levels>>1)&1);
  assert(!!(latch&RESET_PIN)==!!(levels&1));
  assert(!!(latch&AUX)==!!(levels&2));
  assert((latch&~owned)==siblings);
  /* Repeat in reverse order, including nonzero action values. */
  binOpenOCDHandleFeature(FEATURE_SRST,(levels&2)?255:0);
  binOpenOCDHandleFeature(FEATURE_TRST,(levels&1)?255:0);
  assert(!!(latch&RESET_PIN)==!!(levels&1));
  assert(!!(latch&AUX)==!!(levels&2));
  ++checks;
 }
 for(unsigned action=0;action<256;++action) {
  latch=RESET_PIN|AUX;forced_low=RESET_PIN|AUX;
  binOpenOCDHandleFeature(FEATURE_TRST,action);
  assert(!!(latch&RESET_PIN)==!!(action&1) && (latch&AUX));
  binOpenOCDHandleFeature(FEATURE_SRST,action);
  assert(!!(latch&RESET_PIN)==!!(action&1) && !!(latch&AUX)==!!(action&1));
 }
 printf("PASS %u production mode/reset cases plus all 256 action bytes: reset orders, restrained pins, ODC/directions, sibling latches and original low-bit semantics\n",checks);
}
'''

DELAY_TEST = r'''
int main(void) {
 for(unsigned request=0;request<65536;++request) {
  input[0]=request>>8;input[1]=request;used=0;
  set_delay();
  assert(used==2 && openocd_jtag_delay==(request>0x3fff?0x3fff:request));
 }
 puts("PASS 65536 production delay requests: 14-bit saturation, big-endian operands and unchanged input length");
}
'''


def source(path, revision):
    if revision:
        return subprocess.check_output(['git', 'show', revision + ':' + path], cwd=ROOT, text=True)
    return (ROOT / path).read_text()


def main():
    TEMP.mkdir(parents=True, exist_ok=True)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--revision')
    parser.add_argument('--case', choices=('gpio', 'delay', 'asm'))
    args = parser.parse_args()
    text = source('Firmware/tool_openocd/openocd.c', args.revision)
    macros = text[text.index('// tris registers'):text.index('static void binOpenOCDPinMode')]
    enums = '\n'.join(re.findall(r'enum\s*\{[^}]*\};', text))
    helper = function(text, 'binOpenOCDSetLatch') if 'static void binOpenOCDSetLatch(' in text else ''
    gpio = helper + function(text, 'binOpenOCDPinMode') + function(text, 'binOpenOCDHandleFeature')
    case = re.search(r'case CMD_JTAG_SPEED:\s*(.*?)\s*break;', text, re.S).group(1)
    delay = 'static void set_delay(void) { unsigned char inByte,inByte2; do {\n' + case + '\n} while(0); }\n'
    for board in ('BUSPIRATEV3', 'BUSPIRATEV4'):
        for name, body in (('gpio', gpio + GPIO_TEST), ('delay', delay + DELAY_TEST)):
            if args.case and args.case != name:
                continue
            with tempfile.TemporaryDirectory(prefix='bp-openocd-', dir=TEMP) as tmp:
                cpp = Path(tmp) / 'test.cpp'
                exe = cpp.with_suffix('.exe')
                cpp.write_text('#define ' + board + '\n' + PREFIX + macros + enums + body, encoding='ascii')
                subprocess.run(['g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror',
                                '-Wno-unused-variable', '-Wno-unused-function', str(cpp), '-o', str(exe)], check=True)
                subprocess.run([str(exe)], check=True)
                print('PASS', board, name, flush=True)
    if not args.case or args.case == 'asm':
        asm = source('Firmware/tool_openocd/openocd_asm.s', args.revision)
        assert re.search(r'\.equ\s+IOLAT,\s*LATB', asm)
        assert re.search(r'mov.w\s+#IOLAT,\s*w9', asm)
        assert re.search(r'mov.w\s+#IOPOR,\s*w13', asm)
        assert re.search(r'btst.c\s+\[w13\],\s*#OOCD_TDO_BIT', asm)
        assert re.search(r'push.w\s+w13', asm) and re.search(r'pop.w\s+w13', asm)
        assert not re.search(r'btst.c\s+\[w9\]', asm)
        assert 'IOLAT &= ~CLK;' in text and 'IOLAT |= CLK;' in text
        assert '#define OOCD_TRST_ODC BP_PGD_ODC' in text
        assert '#define OOCD_TRST_ODC BP_AUX1_ODC' in text
        print('PASS v3 output base is LATB, TDO stays PORTB; v4 clock uses LAT; corrected TRST ODC aliases retained', flush=True)


if __name__ == '__main__':
    main()
