# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0

"""Full production baud module vs independent exhaustive rational oracles.

No PIC registers, floating point or loopback assumptions. Covers the complete
16-bit divisor space, reciprocal decision boundaries and full uint32 inputs.
"""
from pathlib import Path
import argparse
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
from test_platform import TEMP

TEST = r'''
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "uart_baud.h"
static uint32_t divisors[131072];
static unsigned divisor_count,cases;
static uint64_t delta(uint64_t a,uint64_t b) {return a>b?a-b:b-a;}
static int compare(const void *a,const void *b) {
 uint32_t x=*(const uint32_t*)a,y=*(const uint32_t*)b;return (x>y)-(x<y);
}
static void init(void) {
 unsigned n=0;
 for(uint32_t d=1;d<=65536;++d){divisors[n++]=4*d;divisors[n++]=16*d;}
 qsort(divisors,n,sizeof(divisors[0]),compare);
 for(unsigned i=0;i<n;++i)if(!divisor_count || divisors[i]!=divisors[divisor_count-1])
  divisors[divisor_count++]=divisors[i];
 assert(divisor_count==114688);
}
/* Independent oracle: all realizable denominators, sorted once, bracketed by
 * rational output frequency. No per-mode quotient/candidate code from solver. */
static uint32_t oracle(uint32_t f,uint32_t b,bool exhaustive) {
 if(!f || !b || (uint64_t)b*4>f || (uint64_t)b*1048576<f)return 0;
 uint32_t best=0;uint64_t error=0;
 unsigned first=0,last=divisor_count;
 if(!exhaustive) {
  while(first<last) {
   unsigned mid=first+(last-first)/2;
   if((uint64_t)b*divisors[mid]<f)first=mid+1;else last=mid;
  }
  last=first<divisor_count?first+1:first;
  if(first)--first;
 }
 for(unsigned i=first;i<last;++i) {
  uint32_t d=divisors[i];uint64_t e=delta(f,(uint64_t)b*d);
  if(!best || e*best<error*d || (e*best==error*d && d>best)){best=d;error=e;}
 }
 return best;
}
static void check(uint32_t f,uint32_t b,bool exhaustive) {
 bp_uart_baud_result_t got,saved;memset(&got,0xa5,sizeof(got));saved=got;
 uint32_t d=oracle(f,b,exhaustive);
 bp_uart_baud_status_t status=bp_uart_baud_solve(f,b,&got);
 if(!f || !b){assert(status==BP_UART_BAUD_INVALID && !memcmp(&got,&saved,sizeof(got)));return;}
 if(!d){assert(status==BP_UART_BAUD_RANGE && !memcmp(&got,&saved,sizeof(got)));return;}
 assert(status==BP_UART_BAUD_OK && got.divisor==d && got.clock_hz==f && got.requested_baud==b);
 assert(got.brgh==(d%16!=0));
 assert(got.brg==d/(got.brgh?4:16)-1);
 assert(got.actual_baud==((uint64_t)f+d/2)/d);
 uint64_t target=(uint64_t)b*d,e=delta(f,target);
 int32_t ppm=(int32_t)((e*1000000+target/2)/target);
 assert(got.error_ppm==(f<target?-ppm:ppm));
 const bp_uart_baud_policy_t policies[]={{0,0},{10000,0},{10000,500},{10000,2500},{999999,999999}};
 for(unsigned i=0;i<sizeof(policies)/sizeof(policies[0]);++i) {
  uint32_t worst=UINT32_MAX;
  uint64_t numerator=e*1000000+(uint64_t)f*policies[i].clock_tolerance_ppm;
  bp_uart_baud_status_t expected=numerator<=target*policies[i].max_error_ppm?BP_UART_BAUD_OK:BP_UART_BAUD_ACCURACY;
  assert(bp_uart_baud_check(&got,&policies[i],&worst)==expected);
  assert(worst==(numerator+target-1)/target);
 }
 ++cases;
}
int main(void) {
 init();
 const uint32_t clocks[]={1,3,4,16,48,16000000,UINT32_MAX};
 const uint32_t rates[]={0,1,15,16,60,61,62,300,9600,19200,38400,57600,115200,128000,
  230400,250000,256000,460800,471000,500000,921600,1000000,4000000,4000001,UINT32_MAX};
 for(unsigned f=0;f<sizeof(clocks)/sizeof(clocks[0]);++f)
  for(unsigned b=0;b<sizeof(rates)/sizeof(rates[0]);++b)check(clocks[f],rates[b],true);
 /* Every 16-bit BRG in both modes. Integer exact-rate cases, all adjacent
  * reciprocal decision boundaries and neighbors, including UINT32_MAX math. */
 for(unsigned mode=0;mode<2;++mode)for(uint32_t n=1;n<=65536;++n) {
  uint32_t sampling=mode?4:16;
  check(UINT32_MAX,UINT32_MAX/(sampling*n),false);
  check(16000000,16000000/(sampling*n),false);
 }
 for(unsigned i=1;i<divisor_count;++i) {
  uint64_t a=divisors[i-1],b=divisors[i];
  uint32_t midpoint=(uint32_t)((uint64_t)UINT32_MAX*(a+b)/(2*a*b));
  for(unsigned j=0;j<3;++j)if(midpoint+j>1)check(UINT32_MAX,midpoint+j-1,false);
 }
 /* Every integer nominal rate in the fixed core clock's entire upper range,
  * not just a list of common baud rates. Out-of-range low requests must fail. */
 for(uint32_t baud=1;baud<=4000000;++baud)check(16000000,baud,false);
 uint32_t random=0x40b91723;
 for(unsigned i=0;i<20000;++i) {
  random=random*1664525u+1013904223u;uint32_t f=random;
  random=random*1664525u+1013904223u;
  uint32_t b=(random%1073741824u)+1;
  check(f,b,i<64);
 }
 bp_uart_baud_result_t r;
 assert(bp_uart_baud_solve(48,5,&r)==BP_UART_BAUD_OK && r.divisor==12); /* tie -> slower */
 assert(bp_uart_baud_solve(16000000,471000,&r)==BP_UART_BAUD_OK && r.brg==8); /* divisor rounding would choose 8, not 9 */
 assert(bp_uart_baud_solve(16000000,115200,&r)==BP_UART_BAUD_OK && r.brg==34 && r.brgh==1);
 uint32_t worst=123;
 bp_uart_baud_policy_t p={7936,0};
 assert(bp_uart_baud_check(&r,&p,&worst)==BP_UART_BAUD_ACCURACY && worst==7937);
 p.max_error_ppm=7937;assert(bp_uart_baud_check(&r,&p,&worst)==BP_UART_BAUD_OK);
 p.max_error_ppm=10000;p.clock_tolerance_ppm=2500;
 assert(bp_uart_baud_check(&r,&p,&worst)==BP_UART_BAUD_ACCURACY && worst==10417);
 p.max_error_ppm=1000000;worst=123;
 assert(bp_uart_baud_check(&r,&p,&worst)==BP_UART_BAUD_INVALID && worst==123);
 p.max_error_ppm=10000;p.clock_tolerance_ppm=1000000;
 assert(bp_uart_baud_check(&r,&p,&worst)==BP_UART_BAUD_INVALID && worst==123);
 assert(bp_uart_baud_check(0,&p,&worst)==BP_UART_BAUD_INVALID);
 assert(bp_uart_baud_check(&r,0,&worst)==BP_UART_BAUD_INVALID);
 assert(bp_uart_baud_check(&r,&p,0)==BP_UART_BAUD_INVALID);
 assert(bp_uart_baud_solve(16000000,115200,0)==BP_UART_BAUD_INVALID);
 check(0,115200,true);
 p=(bp_uart_baud_policy_t){7936,0};
 assert(bp_uart_baud_check(&r,&p,&p.max_error_ppm)==BP_UART_BAUD_ACCURACY && p.max_error_ppm==7937);
 p=(bp_uart_baud_policy_t){10000,500};
 bp_uart_baud_result_t forged=r;forged.divisor=0;
 assert(bp_uart_baud_check(&forged,&p,&worst)==BP_UART_BAUD_INVALID);
 forged=r;forged.clock_hz=UINT32_MAX;forged.requested_baud=1;
 assert(bp_uart_baud_check(&forged,&p,&worst)==BP_UART_BAUD_INVALID);
 r.brgh=2;assert(bp_uart_baud_check(&r,&p,&worst)==BP_UART_BAUD_INVALID);
 printf("PASS %u baud/policy oracle cases: exhaustive divisor scans, all BRGs/modes, all 1..4000000 requests, reciprocal boundaries, UINT32/range/rounding and exact tolerance budgets\n",cases);
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true", help="requires a compiler with the UBSan runtime")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="bp-uart-baud-", dir=TEMP) as tmp:
        out = Path(tmp)
        c, exe = out / "test.c", out / "test.exe"
        c.write_text(TEST, encoding="ascii")
        for optimization in ("-O0", "-O2"):
            flags = ["-fsanitize=undefined", "-fno-sanitize-recover=all"] if args.sanitize else ["-ftrapv"]
            subprocess.run(["gcc", "-std=gnu99", optimization, "-Wall", "-Wextra", "-Werror", *flags,
                            "-I" + str(ROOT / "Firmware/core_system"), str(c),
                            str(ROOT / "Firmware/core_system/uart_baud.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
