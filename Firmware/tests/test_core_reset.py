# Copyright (c) 2026 Bus Pirate contributors (#212 additions only).
# Original #212 changes only: Apache-2.0; see ../../LICENSES/Apache-2.0.txt
# and ../tool_basic/NOTICE.
# Scope: the #212 grouped SMPS lookup/fixture adaptation only.
# Boundary: core 5c1c42642be7b06d651f4cb26c485033dac284f7; all inherited
# portions retain their existing terms.

# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0

# Copyright (c) 2026 Bus Pirate contributors (#218 additions only).
# Original #218 changes only: Apache-2.0; see ../../LICENSES/Apache-2.0.txt
# and ../protocol_binary/NOTICE.
# Scope: the #218 grouped SMPS source lookup and capability fixture adaptations only.
# Boundary: core fa96f28d; all inherited portions retain their existing terms.
"""Hardware-free checks of the production reset and SMPS stop bodies.

Register fixtures verify state/order, not PIC24 timing or electrical HiZ.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from test_core_system import function
from test_core_system import source as grouped_source

ROOT = Path(__file__).resolve().parents[2]
from test_platform import TEMP


def source(path, revision):
    if revision:
        return subprocess.check_output(
            ["git", "show", revision + ":" + path], cwd=ROOT,
            text=True, encoding="utf-8")
    return (ROOT / path).read_text(encoding="utf-8")


PREFIX = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define INPUT 1
#define LOW 0
#define OFF 0
#define NO 0
#define BP_HIZ 0
#define NULL_IO 0
#define BP_ABORT_BOARD_RESET 0
static bool programming_owned,foreground=true;
static unsigned program_aborts;
static bool bp_program_active(void) { return programming_owned; }
static bool bp_program_foreground(void) { return foreground; }
static bool bp_program_abort(unsigned reason) { assert(reason==BP_ABORT_BOARD_RESET);if(programming_owned)++program_aborts;programming_owned=false;return true; }
typedef union {
 uint16_t word;
 struct { unsigned short D0:1,D1:1,D2:1,D3:1,D4:1,D5:1,D6:1,D7:1,
                         D8:1,D9:1,D10:1,D11:1,D12:1,D13:1,D14:1,D15:1; } bits;
} port_t;
static port_t direction, latch, odc;
static union {
 uint16_t word;
 struct { unsigned short low:15,TON:1; } bits;
} timer2;
#define T2CONbits timer2.bits
static uint16_t T1CON,T3CON,TMR2,PR2;
#define BP_MOSI_DIR direction.bits.D1
#define BP_CLK_DIR direction.bits.D2
#define BP_MISO_DIR direction.bits.D3
#define BP_CS_DIR direction.bits.D4
#define BP_AUX0_DIR direction.bits.D5
static unsigned aux1_route, aux2_route, aux0_route;
static unsigned stop_calls, adc_setups, eeprom_setups, aux_resets, expected_ssrc;
static unsigned pullups, supplies, mode_led, usb_led;
static struct { unsigned numbits,int16,write_with_read,command_error,
 high_impedance,speed,periodicService,alternate_aux,little_endian; } mode_configuration;
static struct { unsigned bus_mode; } bus_pirate_configuration;
static struct { unsigned ADON,ASAM,SSRC; } AD1CON1bits;
static struct { unsigned AD1IE; } IEC0bits;
#if defined(BUSPIRATEV4) && defined(BP_ENABLE_SMPS_SUPPORT)
static struct { unsigned AD1IF; } IFS0bits;
#endif
static uint16_t AD1CSSL,AD1CON2,AD1CON3,OC5R,OC5RS,OC5CON1,OC5CON2;
static void bp_disable_mode_led(void) { mode_led=0; }
static void bp_enable_usb_led(void) { usb_led=1; }
static void bp_disable_pullup(void) { pullups=0; }
static void bp_disable_voltage_regulator(void) { supplies=0; }
static void bp_aux_pin_reset_state(void) { assert(!T2CONbits.TON);aux0_route=0; ++aux_resets; }
#ifdef BUSPIRATEV4
#define BP_AUX1_DIR direction.bits.D8
#define BP_AUX2_DIR direction.bits.D0
#define BP_AUX1_LAT latch.bits.D8
#define BP_AUX2_LAT latch.bits.D0
#define BP_AUX1_RPOUT aux1_route
#define BP_AUX2_RPOUT aux2_route
static port_t *released_aux1_odc(void) {
 assert(BP_AUX1_DIR==INPUT && !aux1_route);
#ifdef BP_ENABLE_SMPS_SUPPORT
 assert(stop_calls==1 && !AD1CON1bits.ADON && !IEC0bits.AD1IE);
#endif
 return &odc;
}
#define BP_AUX1_ODC released_aux1_odc()->bits.D8
#define BPV4_HWI2CPINS_SETUP() ((void)0)
#define BP_BUTTON_SETUP() ((void)0)
static void bp_disable_3v3_pullup(void) {}
static void eeprom_initialize(void) { ++eeprom_setups; }
#endif
static void bp_adc_pin_setup(void) {
 ++adc_setups;
#if defined(BUSPIRATEV4) && defined(BP_ENABLE_SMPS_SUPPORT)
 assert(stop_calls==1 && !IEC0bits.AD1IE && !AD1CON1bits.ADON && !AD1CON1bits.ASAM);
 assert(!OC5R && !OC5RS && !OC5CON1 && !OC5CON2);
#endif
}
'''

SMPS_WRAPPER = r'''
static void smps_stop(void) {
 assert(BP_AUX1_DIR==INPUT && BP_AUX2_DIR==INPUT);
 assert(AD1CON1bits.SSRC==expected_ssrc && !adc_setups);
 ++stop_calls;
 fixture_smps_stop();
}
'''

TEST = r'''
int main(void) {
 for (unsigned seed=0; seed<256; ++seed) {
  direction.word=(uint16_t)(seed*257u);
  latch.word=(uint16_t)((255u-seed)*257u);
  uint16_t old_dir=direction.word, old_lat=latch.word;
  odc.word=(uint16_t)(seed*257u);
  uint16_t old_odc=odc.word;
  timer2.word=(uint16_t)(0x8000u | (seed*257u));
  uint16_t old_timer2=timer2.word;
  T1CON=0x8000;T3CON=0x8008;TMR2=0x1234;PR2=0x4567;
  aux0_route=aux1_route=aux2_route=22;
  stop_calls=adc_setups=eeprom_setups=aux_resets=0;
  AD1CON1bits.ADON=AD1CON1bits.ASAM=IEC0bits.AD1IE=1;
  AD1CON1bits.SSRC=expected_ssrc=3;
  OC5R=64; OC5RS=127; OC5CON1=0x1c06; OC5CON2=0x1f;
  mode_led=pullups=supplies=1; usb_led=0;
  memset(&mode_configuration,0xff,sizeof(mode_configuration));
  bus_pirate_configuration.bus_mode=7;
#ifdef TEST_PROGRAM_LEASE
  programming_owned=true;foreground=false;program_aborts=0;
  bp_reset_board_state();
  assert(direction.word==old_dir && latch.word==old_lat && !program_aborts && !adc_setups && !aux_resets);
  foreground=true;
#endif
  bp_reset_board_state();
#ifdef TEST_PROGRAM_LEASE
  assert(program_aborts==1 && !programming_owned);
#endif
  unsigned released=0x3eu;
#ifdef BUSPIRATEV4
  released|=0x101u;
  assert(!aux1_route && !aux2_route);
  assert(!(latch.word&0x101u) && (latch.word&~0x101u)==(old_lat&~0x101u));
  assert(eeprom_setups==1);
  assert(odc.word==(uint16_t)(old_odc & ~0x100u));
#else
  assert(latch.word==old_lat && !eeprom_setups);
  assert(aux1_route==22 && aux2_route==22);
  assert(odc.word==old_odc);
#endif
  assert(timer2.word==(uint16_t)(old_timer2 & ~0x8000u));
  assert(T1CON==0x8000 && T3CON==0x8008 && TMR2==0x1234 && PR2==0x4567);
  assert(direction.word==(uint16_t)(old_dir|released));
  assert(!aux0_route && aux_resets==1 && adc_setups==1);
  assert(!pullups && !supplies && !mode_led && usb_led);
  assert(bus_pirate_configuration.bus_mode==BP_HIZ && mode_configuration.numbits==8);
  assert(!mode_configuration.int16 && !mode_configuration.write_with_read &&
         !mode_configuration.alternate_aux && !mode_configuration.little_endian);
  assert(AD1CON1bits.SSRC==7 && !AD1CSSL && AD1CON3==0x1f02 && !AD1CON2);
#if defined(BUSPIRATEV4) && defined(BP_ENABLE_SMPS_SUPPORT)
  assert(stop_calls==1);
#else
  assert(!stop_calls);
#endif
  stop_calls=adc_setups=0; expected_ssrc=7;
  bp_reset_board_state();
  assert(adc_setups==1 && aux_resets==2);
  assert(direction.word==(uint16_t)(old_dir|released));
  assert(timer2.word==(uint16_t)(old_timer2 & ~0x8000u));
#ifdef BUSPIRATEV4
  assert(eeprom_setups==2 && !aux1_route && !aux2_route && !(latch.word&0x101u));
  assert(odc.word==(uint16_t)(old_odc & ~0x100u));
#endif
#if defined(BUSPIRATEV4) && defined(BP_ENABLE_SMPS_SUPPORT)
  assert(stop_calls==1 && !IEC0bits.AD1IE && !AD1CON1bits.ADON && !AD1CON1bits.ASAM);
#endif
 }
  puts("PASS 256 states plus repeated reset: GPIO/latch/PPS release, Timer2 stop with pairing/siblings preserved, V4 AUX1 ODC release, defaults and SMPS/ADC ordering");
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision")
    args = parser.parse_args()
    base = source("Firmware/core_system/base.c", args.revision)
    header = source("Firmware/hardwarev4.h", args.revision)
    assert re.search(r"^#define BP_AUX1_ODC\s+ODCDbits\.ODD8\b", header, re.M)
    smps = grouped_source("smps.c", args.revision)
    body = function(base, "clear_mode_configuration") + "\n" + function(base, "bp_reset_board_state")
    if "bp_program_abort" in body:
        body = "#define TEST_PROGRAM_LEASE\n" + body
    for label, defines in (("v3", "#define BUSPIRATEV3\n"),
                           ("v4", "#define BUSPIRATEV4\n"),
                           ("v4-smps", "#define BUSPIRATEV4\n#define BP_ENABLE_SMPS_SUPPORT\n")):
        production_stop = ""
        if label == "v4-smps":
            production_stop = function(smps, "smps_stop").replace("void smps_stop(", "static void fixture_smps_stop(") + SMPS_WRAPPER
        with tempfile.TemporaryDirectory(prefix="bp-core-reset-", dir=TEMP) as tmp:
            c = Path(tmp) / "reset.c"
            exe = c.with_suffix(".exe")
            c.write_text(defines + PREFIX + production_stop + body + TEST, encoding="ascii")
            subprocess.run(["gcc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                            "-Wno-unused-function", str(c), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
        print("PASS", label, "production reset fixture", flush=True)

    menu = source("Firmware/core_system/proc_menu.c", args.revision)
    assert "bp_reset_board_state();" in function(menu, "reset_terminal_state")
    assert function(menu, "changemode").count("bp_reset_board_state();") == 2
    assert "bp_reset_board_state();" in function(menu, "bp_change_mode")
    assert re.search(r"case '#':.*?reset_terminal_state\(\);", menu, re.S)
    assert re.search(r"enter_binary_bitbang_mode\(\);\s*#ifdef BUSPIRATEV4\s*reset_terminal_state\(\);", menu)
    print("PASS source reachability: m1/mode changes, scripted MODE, # and binary return share board reset")


if __name__ == "__main__":
    main()
