# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0

"""Production Timer1 snapshot with rollover/ISR injection at every read boundary."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from test_core_system import function

ROOT = Path(__file__).resolve().parents[2]
from test_platform import TEMP
PREFIX = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
static uint64_t hardware;
static uint32_t serviced,expected;
static struct { bool T1IF; } flags;
static unsigned step,wrap_at,isr_at;
static void advance(void) {
 ++step;assert(step<100);
 if(step==wrap_at) { hardware=((hardware>>16)+1)*65536+3;flags.T1IF=true; }
 if(step==isr_at && flags.T1IF) { ++serviced;flags.T1IF=false; }
}
static uint32_t upper(void) { advance();return serviced; }
static uint16_t timer(void) { advance();expected=(uint32_t)hardware>>1;return (uint16_t)hardware; }
static void *flag_read(void) { advance();return &flags; }
#define timer_overflows upper()
#define TMR1 timer()
#define IFS0bits (*(__typeof__(flags) *)flag_read())
'''
TEST = r'''
int main(void) {
 unsigned cases=0;
 const uint32_t counts[]={0,1,3,0xffff,0x10000};
 const uint16_t ticks[]={0,1,0x7fff,0xfffe,0xffff};
 for(unsigned u=0;u<5;++u)for(unsigned t=0;t<5;++t)
 for(unsigned wrap=0;wrap<=8;++wrap)for(unsigned isr=0;isr<=12;++isr) {
  hardware=((uint64_t)counts[u]<<16)|ticks[t];serviced=counts[u];
  flags.T1IF=false;step=0;wrap_at=wrap;isr_at=isr;
  uint32_t value=bp_timer_microseconds();
  assert(value==expected);++cases;
 }
 /* One overflow pending before entry: the read must neither lose it nor
  * consume the ISR's pending flag. Includes the public 2^31-us wrap. */
 for(unsigned u=0;u<5;++u)for(unsigned t=0;t<5;++t) {
  hardware=((uint64_t)(counts[u]+1)<<16)|ticks[t];serviced=counts[u];
  flags.T1IF=true;step=wrap_at=isr_at=0;
  assert(bp_timer_microseconds()==((uint32_t)hardware>>1));
  assert(flags.T1IF && serviced==counts[u]);++cases;
 }
 printf("PASS %u timestamp snapshots: pending overflow, ISR at every boundary, counter carry and 31-bit wrap\n",cases);
}
'''

ISR_PREFIX = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define OFF 0
static unsigned ipl,sections;
static bool resetting,programming_owned;
static uint16_t TMR1;
static struct { bool T1IE; } IEC0bits;
#define ON 1
static bool bp_program_active(void) { return programming_owned; }
static uint32_t count;
static struct { bool T1IF; } flags;
static uint32_t *count_address(void) { assert(ipl==7 || resetting);return &count; }
static void *flag_address(void) { assert(ipl==7 || resetting);return &flags; }
#define timer_overflows (*count_address())
#define IFS0bits (*(__typeof__(flags) *)flag_address())
#define SET_AND_SAVE_CPU_IPL(saved,level) do { saved=ipl;ipl=level;++sections; } while(0)
#define RESTORE_CPU_IPL(saved) do { assert(ipl==7);ipl=saved; } while(0)
'''
ISR_TEST = r'''
int main(void) {
 const uint32_t starts[]={0,1,0xffff,0x10000,0xffffffffUL};
 for(unsigned i=0;i<5;++i) {
  ipl=1;count=starts[i];flags.T1IF=true;
  _T1Interrupt();
  assert(ipl==1 && !flags.T1IF && count==(uint32_t)(starts[i]+1));
 }
 assert(sections==5);
 programming_owned=true;TMR1=123;flags.T1IF=true;count=5;IEC0bits.T1IE=true;
 bp_timer_reset();assert(TMR1==123 && flags.T1IF && count==5 && IEC0bits.T1IE);
 programming_owned=false;resetting=true;bp_timer_reset();
 assert(!TMR1 && !flags.T1IF && !count && IEC0bits.T1IE);
 puts("PASS production Timer1 ISR retires flag/count together at IPL7, including software carry/wrap, and restores entry IPL");
}
'''


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--revision")
    args = p.parse_args()
    if args.revision:
        text = subprocess.check_output(["git", "show", args.revision + ":Firmware/core_system/base.c"], cwd=ROOT, text=True)
    else:
        text = (ROOT / "Firmware/core_system/base.c").read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory(prefix="bp-timestamp-", dir=TEMP) as tmp:
        c = Path(tmp) / "timestamp.c"
        exe = c.with_suffix(".exe")
        c.write_text(PREFIX + function(text, "bp_timer_microseconds") + TEST, encoding="ascii")
        subprocess.run(["gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        c.write_text(ISR_PREFIX + function(text, "_T1Interrupt") + function(text, "bp_timer_reset") + ISR_TEST, encoding="ascii")
        subprocess.run(["gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
