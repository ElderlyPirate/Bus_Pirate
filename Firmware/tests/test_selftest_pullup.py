# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Run the production self-test with the real core pull-up enable/disable bodies.

GPIO/ADC/console mocks isolate delayed and stuck-low PULLUP H failures. Neither
console output nor pin reads advance time; this is not board RC qualification.
"""
from pathlib import Path
import re
import subprocess
import tempfile
from unittest.mock import patch

import test_core_system as core

ROOT = Path(__file__).resolve().parents[2]
TEMP = Path.home() / "AppData/Local/Temp/opencode"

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
#define ALLIO (MOSI|CLK|MISO|CS)
typedef struct { bool quiet; } bus_pirate_configuration_t;
bus_pirate_configuration_t bus_pirate_configuration;
static uint8_t errors;
static uint16_t pullup_latch,pullup_direction,io_latch,io_direction;
static unsigned aux_latch,aux_direction,led_latch,led_direction,power,vpu;
static uint32_t elapsed_us,released_at,rise_us,first_read_us;
static unsigned messages,reads,resets,reported_errors,failures,high_failures,label,enable_waits;
static bool pending,adc,busy;
static unsigned refusals;
static uint16_t *pullup_dir(void) {
 assert(!pullup_latch);
 released_at=elapsed_us;pending=true;
 return &pullup_direction;
}
/* A masked bitfield is unnecessary here: the leaf fixture covers sibling bits. */
#define BP_PULLUP_LAT pullup_latch
#define BP_PULLUP_DIR (*pullup_dir())
static bool pullup_pin(void) {
 if(first_read_us==UINT32_MAX) first_read_us=elapsed_us-released_at;
 return pullup_direction==INPUT && elapsed_us-released_at>=rise_us;
}
#define BP_PULLUP pullup_pin()
#define BP_AUX0_LAT aux_latch
#define BP_AUX0_DIR aux_direction
#define BP_AUX0 aux_latch
#define BP_LEDMODE_LAT led_latch
#define BP_LEDMODE_DIR led_direction
#define BP_LEDMODE led_latch
#define BP_VREGEN power
#define BP_EE_SCL HIGH
#define BP_EE_SDA HIGH
#define BP_EE_WP HIGH
#define IOLAT io_latch
#define IODIR io_direction
static bool io_pin(uint16_t mask) {
 return (io_direction & mask) ? pullup_pin() : !!(io_latch & mask);
}
#define BP_MOSI io_pin(MOSI)
#define BP_CLK io_pin(CLK)
#define BP_MISO io_pin(MISO)
#define BP_CS io_pin(CS)
static void bp_delay_ms(uint16_t ms) {
 if(pending && pullup_direction==INPUT) {
  assert(ms==2 && !pullup_latch);++enable_waits;
 }
 pending=false;elapsed_us+=(uint32_t)ms*1000u;
}
static void message(unsigned id) {
 if(id==1186) { ++failures;if(label==1167) ++high_failures; }
 if(id!=1185 && id!=1186) label=id;
 if(!bus_pirate_configuration.quiet) ++messages;
}
static void bp_enable_voltage_regulator(void) { power=ON; }
static void bp_disable_voltage_regulator(void) { power=OFF; }
static void bp_enable_mode_led(void) { led_latch=HIGH; }
static void bp_disable_mode_led(void) { led_latch=LOW; }
static void bp_enable_usb_led(void) {}
static void bp_disable_usb_led(void) {}
static bool eeprom_test(void) { return true; }
static void bp_enable_3v3_pullup(void) { vpu=33; }
static void bp_enable_5v0_pullup(void) { vpu=50; }
static void bp_disable_3v3_pullup(void) { vpu=0; }
static void bp_disable_5v0_pullup(void) { vpu=0; }
static void bp_enable_adc(void) { adc=true; }
static void bp_disable_adc(void) { adc=false; }
static bool bp_adc_foreground_available(void) { return !busy; }
static bool bp_adc_check_foreground(void) { ++refusals;return !busy; }
static unsigned bp_read_adc(unsigned channel) {
 assert(adc && power);
 if(channel==BP_ADC_5V0) return V5BASE;
 if(channel==BP_ADC_VPU) {
#ifdef BUSPIRATEV4
  assert(vpu==33 || vpu==50);return vpu==33 ? V33BASE : V5BASE;
#else
  return V5BASE;
#endif
 }
#ifdef BUSPIRATEV4
 if(channel==BP_ADC_USB) return V5BASE;
#endif
 assert(channel==BP_ADC_PROBE || channel==BP_ADC_3V3);return V33BASE;
}
static uint8_t user_serial_read_byte(void) { ++reads;return ' '; }
static void user_serial_transmit_character(char c) { (void)c;message(0); }
static void bp_write_voltage(unsigned value) { (void)value;message(0); }
static void bp_write_dec_byte(unsigned value) { reported_errors=value;message(0); }
#define bpSP message(0)
#define MSG_ANY_KEY_TO_EXIT_PROMPT message(0)
static void bp_reset_board_state(void);
'''

TEST = r'''
static void bp_reset_board_state(void) {
 ++resets;bp_disable_pullup();power=vpu=0;adc=false;
 io_direction|=ALLIO;aux_latch=led_latch=LOW;aux_direction=INPUT;
}
int main(void) {
 const unsigned rise_times[]={0,1,100,1500,1999,2000,2001,1000000};
 unsigned checks=0;
 for(unsigned seed=0;seed<256;++seed)
 for(unsigned i=0;i<sizeof(rise_times)/sizeof(*rise_times);++i)
 for(unsigned progress=0;progress<2;++progress)
 for(unsigned jumpers=0;jumpers<2;++jumpers) {
  io_latch=(uint16_t)(seed*257u);io_direction=(uint16_t)~io_latch;
  pullup_latch=seed&1;pullup_direction=(seed>>1)&1;pending=false;
  elapsed_us=0;rise_us=rise_times[i];resets=0;busy=false;
  for(unsigned repeat=0;repeat<3;++repeat) {
   bus_pirate_configuration.quiet=false;errors=0xa5;
   messages=reads=failures=high_failures=enable_waits=refusals=0;
   first_read_us=UINT32_MAX;reported_errors=255;
   uint8_t expected=(rise_us>2000 ? 1 : 0);
   /* A still-low enable node also prevents the four pulled-up bus reads. */
   if(jumpers && rise_us==1000000) expected+=4;
   assert(perform_selftest(progress,jumpers)==expected);
   assert(errors==expected && reported_errors==expected && failures==expected);
   assert(high_failures==(rise_us>2000) && first_read_us==2000);
   assert(enable_waits==1+jumpers && resets==repeat+1 && !refusals);
   assert(reads==(progress && jumpers ? 2 : 0));
   assert((messages!=0)==(progress!=0) && !bus_pirate_configuration.quiet);
   assert(!pullup_latch && pullup_direction==OUTPUT && !power && !adc);
   assert((io_direction&ALLIO)==ALLIO && aux_direction==INPUT && !led_latch);
   ++checks;
  }
 }
 for(unsigned progress=0;progress<2;++progress) for(unsigned jumpers=0;jumpers<2;++jumpers) {
  busy=true;errors=0xa5;elapsed_us=messages=reads=resets=refusals=0;
  bus_pirate_configuration.quiet=false;
  assert(perform_selftest(progress,jumpers)==1);
  assert(errors==0xa5 && !elapsed_us && !messages && !reads && !resets);
  assert(refusals==progress && !bus_pirate_configuration.quiet);
 }
 printf("PASS %u full self-test runs: quiet/progress, short/full, delayed and stuck LOW, real error counts, repeated cleanup; ownership refusal preserved\n",checks);
}
'''


def verify_source_ownership():
    # The grouped implementation wins over a stale flat copy; absence must fail.
    with tempfile.TemporaryDirectory(prefix="bp-selftest-source-", dir=TEMP) as tmp:
        firmware = Path(tmp) / "Firmware"
        grouped = firmware / "capability_selftest/selftest.c"
        grouped.parent.mkdir(parents=True)
        grouped.write_text("grouped implementation", encoding="ascii")
        flat = firmware / "selftest.c"
        flat.write_text("legacy core implementation", encoding="ascii")
        with patch.object(core, "ROOT", Path(tmp)):
            assert core.source("selftest.c") == "grouped implementation"
            grouped.unlink()
            assert core.source("selftest.c") == "legacy core implementation"
            flat.unlink()
            try:
                core.source("selftest.c")
            except RuntimeError as error:
                assert "Missing source: selftest.c" in str(error)
            else:
                raise AssertionError("Missing production self-test source must fail")
    print("PASS grouped self-test ownership, legacy core fallback and missing-source failure", flush=True)


def main():
    verify_source_ownership()
    hardware = core.source("hardware.h")
    selftest = core.source("selftest.c")
    enable = hardware if "static inline void bp_enable_pullup(void)" in hardware else core.source("base.c")
    body = core.function(enable, "bp_enable_pullup") + core.function(hardware, "bp_disable_pullup")
    body += "\n".join(core.function(selftest, name) for name in (
        "check_result", "perform_pins_state_test", "perform_adc_test", "perform_selftest"))
    constants = "\n".join(re.findall(r"^#define V(?:5|33)(?:BASE|H|L)\b[^\n]*", hardware, re.M))
    constants += "\n" + "\n".join(re.findall(r"^#define (?:PIN_STATE_TEST_DELAY|PWR_STATE_TEST_DELAY)\b[^\n]*", selftest, re.M))
    messages = "\n".join("#define " + name + " message(" + name[5:] + ")" for name in
                         sorted(set(re.findall(r"\bBPMSG\d+\b", body))))
    for board, bit in (("V3", 11), ("V4", 4)):
        header = core.source("hardware" + board.lower() + ".h")
        assert re.search(r"^#define BP_PULLUP\s+PORT[BE]bits\.R[BE]" + str(bit) + r"\b", header, re.M)
        pins = "\n".join(re.findall(r"^#define (?:MOSI|CLK|MISO|CS|BP_ADC_(?:PROBE|3V3|5V0|VPU|USB))\s+[^\n]*", header, re.M))
        code = "#define BUSPIRATE" + board + "\n"
        code += pins + "\n" + constants + "\n" + PREFIX + messages + "\n" + body + TEST
        out = ROOT / "Firmware/build/selftest-pullup-test" / board
        out.mkdir(parents=True, exist_ok=True)
        c = out / "selftest.c"
        exe = c.with_suffix(".exe")
        c.write_text(code, encoding="ascii")
        subprocess.run(["gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(c), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=10)
        print("PASS", board, "production self-test and core pull-up integration", flush=True)


if __name__ == "__main__":
    main()
