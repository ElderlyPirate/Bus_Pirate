# Copyright (c) 2026 Bus Pirate contributors (#212 additions only).
# Original #212 changes only: Apache-2.0; see ../../LICENSES/Apache-2.0.txt
# and ../tool_basic/NOTICE.
# Scope: the #212 grouped ADC source lookup only, not inherited core test bodies.
# Boundary: core 5c1c42642be7b06d651f4cb26c485033dac284f7; all inherited
# portions retain their existing terms.

# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0

# Copyright (c) 2026 Bus Pirate contributors (#218 additions only).
# Original #218 changes only: Apache-2.0; see ../../LICENSES/Apache-2.0.txt
# and ../protocol_binary/NOTICE.
# Scope: the #218 grouped ADC source lookup only, not inherited core test bodies.
# Boundary: core fa96f28d; all inherited portions retain their existing terms.
"""Production manual ADC transaction with deterministic register histories.

This fixture models a pending old-channel completion, not PIC24 electrical
timing. Actual startup spacing and the first-read artifact have target/bench
evidence; no data-discard retry or arbitrary settling sleep is modeled here.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

from test_core_system import function, source

ROOT = Path(__file__).resolve().parents[2]
from test_platform import TEMP

PREFIX = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#define ON 1
#define OFF 0
static struct { unsigned ADON,SAMP,DONE; } control;
static uint16_t mux,result,latched,values[16];
static unsigned observed_on,old_pending,old_left,phase,left,accesses,nops,mux_while_on;
static void step(void) {
 assert(++accesses<250);
 if (!control.ADON) {
  observed_on=old_pending=phase=0;
  control.SAMP=control.DONE=0;
  return;
 }
 if (!observed_on) { observed_on=1; latched=mux; }
 if (old_pending) {
  if (!--old_left) {
   result=values[latched]; control.SAMP=0; control.DONE=1; old_pending=0;
  }
  return;
 }
 if (!phase && control.SAMP) { phase=1;left=3;latched=mux; }
 if (phase==1) {
  if (!--left) { control.SAMP=0;control.DONE=0;phase=2;left=2; }
 } else if (phase==2 && !--left) {
  result=values[latched];control.DONE=1;phase=3;
 }
}
static void *controls(void) { step(); return &control; }
static uint16_t *selection(void) { step();mux_while_on+=!!control.ADON;return &mux; }
static uint16_t *output(void) { step();return &result; }
#define AD1CON1bits (*( __typeof__(control) *)controls())
#define AD1CHS (*selection())
#define ADC1BUF0 (*output())
#define Nop() do { assert(control.ADON);++nops;step(); } while(0)
'''

TEST = r'''
int main(void) {
 unsigned checks=0;
 const unsigned seeds[]={0,1,511,1023};
 for (unsigned history=0;history<2;++history)
 for (unsigned seed=0;seed<4;++seed)
 for (unsigned prior=0;prior<16;++prior)
 for (unsigned offset=1;offset<=16;++offset) {
  unsigned requested=(prior+offset)&15;
  for (unsigned i=0;i<16;++i) values[i]=(i*61+seeds[seed])&1023;
  control.ADON=observed_on=1;control.SAMP=control.DONE=0;
  mux=latched=prior;result=0xffff;old_pending=!history;old_left=4;
  phase=accesses=nops=mux_while_on=0;
  uint16_t got=bp_read_adc(requested);
  assert(got==values[requested]);
  assert(!mux_while_on && mux==requested && control.ADON);
  assert(!control.SAMP && control.DONE && nops==5);
  ++checks;
 }
 printf("PASS %u manual ADC reads: old-channel startup retired, mux selected while off, fresh completion and enabled exit\n",checks);
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--revision")
    args = p.parse_args()
    try:
        text = source("adc.c", args.revision)
    except RuntimeError:
        text = source("base.c", args.revision)
    body = function(text, "bp_read_adc")
    with tempfile.TemporaryDirectory(prefix="bp-core-adc-", dir=TEMP) as tmp:
        c = Path(tmp) / "adc.c"
        exe = c.with_suffix(".exe")
        c.write_text(PREFIX + body + TEST, encoding="ascii")
        subprocess.run(["gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
