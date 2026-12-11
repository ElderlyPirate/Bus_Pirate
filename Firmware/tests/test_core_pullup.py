# Copyright (c) 2026 Bus Pirate contributors (#212 additions only).
# Original #212 changes only: Apache-2.0; see ../../LICENSES/Apache-2.0.txt
# and ../tool_basic/NOTICE.
# Scope: the grouped capability_selftest source lookup only, not inherited
# core test bodies.
# Boundary: core 5c1c42642be7b06d651f4cb26c485033dac284f7; all inherited
# portions retain their existing terms.

# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0

# Copyright (c) 2026 Bus Pirate contributors (#218 additions only).
# Original #218 changes only: Apache-2.0; see ../../LICENSES/Apache-2.0.txt
# and ../protocol_binary/NOTICE.
# Scope: the #218 grouped lookup and expanded boundary/fault expectations only, not the core settle policy/model.
# Boundary: core fa96f28d; all inherited portions retain their existing terms.
"""Core pull-up enable settling and the production self-test HIGH check.

Deterministic delayed-rise GPIO model, not measured v3.a/v3.5 RC timing or
electrical qualification. Console output intentionally consumes no model time.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from test_core_system import function, source as grouped_source

ROOT = Path(__file__).resolve().parents[2]
from test_platform import TEMP

PREFIX = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define LOW 0
#define HIGH 1
#define INPUT 1
#define OUTPUT 0
#define ON 1
#define OFF 0
typedef union {
 uint16_t word;
 struct { unsigned short b0:1,b1:1,b2:1,b3:1,b4:1,b5:1,b6:1,b7:1,
 b8:1,b9:1,b10:1,b11:1,b12:1,b13:1,b14:1,b15:1; } bits;
} port_t;
static port_t latch,direction;
static unsigned elapsed_us,rise_us,waits,messages;
static bool quiet,last_result;
static char events[32];
static void event(char c) { size_t n=strlen(events);assert(n+1<sizeof(events));events[n]=c;events[n+1]=0; }
static port_t *lat(void) { event('L');return &latch; }
static port_t *dir(void) { assert(!(latch.word & PIN_MASK));event('T');return &direction; }
#define BP_PULLUP_LAT lat()->bits.@@BIT@@
#define BP_PULLUP_DIR dir()->bits.@@BIT@@
static bool pin(void) {
 event('R');
 if(!(direction.word & PIN_MASK)) return !!(latch.word & PIN_MASK);
 return elapsed_us>=rise_us;
}
#define BP_PULLUP pin()
static void bp_delay_ms(uint16_t ms) {
 assert(ms==2 && !(latch.word & PIN_MASK) && (direction.word & PIN_MASK));
 event('W');++waits;elapsed_us+=ms*1000u;
}
static void progress(void) { if(!quiet) ++messages; }
#define BPMSG1167 progress()
static void check_result(bool obtained,bool expected) { last_result=obtained==expected; }
'''

TEST = r'''
static void prepare(unsigned seed,unsigned rise) {
 latch.word=(uint16_t)(seed*257u);direction.word=(uint16_t)((255u-seed)*257u);
 direction.word&=(uint16_t)~PIN_MASK;
 elapsed_us=waits=messages=0;rise_us=rise;events[0]=0;last_result=false;quiet=seed&1;
}
int main(void) {
  const unsigned rise_times[]={1,0,100,1500,1999,2000,2001,1000000};
 for(unsigned seed=0;seed<256;++seed)
 for(unsigned i=0;i<sizeof(rise_times)/sizeof(rise_times[0]);++i) {
  prepare(seed,rise_times[i]);
  uint16_t old_lat=latch.word,old_dir=direction.word;
  run_high_check();
   assert(last_result==(rise_times[i]<=2000) && waits==1 && elapsed_us==2000);
  assert(!strcmp(events,"LTWR") && messages==!quiet);
  assert(latch.word==(uint16_t)(old_lat & ~PIN_MASK));
  assert(direction.word==(uint16_t)(old_dir | PIN_MASK));
  events[0]=0;bp_disable_pullup();assert(!strcmp(events,"LT"));
  assert(!BP_PULLUP && waits==1 && elapsed_us==2000);

  prepare(seed,rise_times[i]);bp_set_pullup_state(ON);
   assert(!strcmp(events,"LTW") && waits==1 && BP_PULLUP==(rise_times[i]<=2000));
  events[0]=0;bp_set_pullup_state(OFF);
  assert(!strcmp(events,"LT") && waits==1 && !BP_PULLUP);
 }
 prepare(0,1000000);run_high_check();
 assert(!last_result && waits==1 && elapsed_us==2000); /* Stuck LOW stays a failure. */
  puts("PASS @@BOARD@@: 2048 rise/state cases, real selftest HIGH read, LAT/TRIS/wait order, quiet output, setter and immediate disable; late/stuck LOW remains a failure");
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision")
    args = parser.parse_args()

    def source(path):
        candidates = [path]
        if path == "selftest.c":
            candidates.insert(0, "capability_selftest/selftest.c")
        for candidate in candidates:
            if args.revision:
                try:
                    return subprocess.check_output(
                        ["git", "show", args.revision + ":Firmware/" + candidate],
                        cwd=ROOT, text=True, encoding="utf-8", stderr=subprocess.DEVNULL)
                except subprocess.CalledProcessError:
                    continue
            candidate_path = ROOT / "Firmware" / candidate
            if candidate_path.is_file():
                return candidate_path.read_text(encoding="utf-8")
        raise FileNotFoundError(path)

    hardware = source("hardware.h")
    enable = hardware if "static inline void bp_enable_pullup(void)" in hardware else source("core_system/base.c")
    body = function(enable, "bp_enable_pullup") + "\n" + "\n".join(
        function(hardware, name) for name in ("bp_disable_pullup", "bp_set_pullup_state"))
    selftest = function(grouped_source("selftest.c", args.revision), "perform_selftest")
    high_check = re.search(r"\bbp_enable_pullup\(\);\s*BPMSG1167;\s*check_result\(BP_PULLUP,\s*HIGH\);",
                           selftest)
    assert high_check, "Production self-test must enable, label and read pull-up HIGH"
    body += "\nstatic void run_high_check(void) {\n" + high_check[0] + "\n}\n"
    for board, bit in (("V3", 11), ("V4", 4)):
        with tempfile.TemporaryDirectory(prefix="bp-core-pullup-", dir=TEMP) as tmp:
            c = Path(tmp) / "pullup.c"
            exe = c.with_suffix(".exe")
            prefix = "#define PIN_MASK (1u<<%d)\n" % bit + PREFIX.replace("@@BIT@@", "b" + str(bit))
            c.write_text(prefix + body + TEST.replace("@@BOARD@@", board), encoding="ascii")
            subprocess.run(["gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                            str(c), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
