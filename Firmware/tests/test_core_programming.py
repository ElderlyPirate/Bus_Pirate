# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0

"""Compile the complete programming resource module with deterministic MMIO.

Tests resource/safe-state ordering and DISI budget logic, not pad voltages or
automatic hardware DISICNT countdown. Target builds verify actual DISI code.
Shared fixture is also used by the full production CDC tests.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
FW = ROOT / "Firmware"
from test_platform import TEMP

BASE = r'''
#ifndef TEST_BASE_H
#define TEST_BASE_H
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "programming.h"
#define OFF 0
#define NULL_IO 0
#define FCY 16000000UL
#define BP_TERMINAL_BUFFER_SIZE 4096
#ifdef BUSPIRATEV4
#define MOSI 2
#define CLK 4
#define MISO 8
#define CS 16
#define AUX 32
#define AUX0 32
#define AUX1 256
#define AUX2 1
#else
#define MOSI 512
#define CLK 256
#define MISO 128
#define CS 64
#define AUX 1024
#endif
typedef struct {
 uint16_t direction,latch,odc,pps[7];
 unsigned pullups,vpu,power;
 struct { unsigned IPL; } sr;
 struct { unsigned TON,TCKPS,TCS; } timer[5];
 struct { unsigned U2RXIE,U2TXIE,MI2C1IE,SI2C1IE,T4IE,T5IE; } ie1;
 struct { unsigned SPI1IE,T1IE,T2IE,T3IE,AD1IE; } ie0;
 struct { unsigned OC5IE; } ie2;
 struct { unsigned U2ERIE; } ie4;
 struct { unsigned MI2C3IE,SI2C3IE; } ie5;
 struct { unsigned U2RXIF,U2TXIF,MI2C1IF,SI2C1IF,T4IF,T5IF; } if1;
 struct { unsigned SPI1IF,T2IF,T3IF,AD1IF; } if0;
 struct { unsigned OC5IF; } if2;
 struct { unsigned U2ERIF; } if4;
 struct { unsigned MI2C3IF,SI2C3IF; } if5;
 struct { unsigned UTXBRK,UTXEN; } u2sta;
 struct { unsigned UARTEN; } u2mode;
 struct { unsigned SPIEN; } spi;
 struct { unsigned I2CEN; } i2c1,i2c3;
 struct { unsigned ADON,ASAM; } adc;
 uint16_t oc1,oc2,disi,ticks,period;
} test_hw_t;
extern test_hw_t hw;
extern unsigned smps_owned,abort_calls,abort_reason;
extern uint16_t checked_pins;
uint16_t *test_latch(void);
uint16_t *test_odc(void);
#define IODIR hw.direction
#define IOLAT (*test_latch())
#define ODCD (*test_odc())
#define ODCB (*test_odc())
#define BP_MOSI_RPOUT hw.pps[0]
#define BP_CLK_RPOUT hw.pps[1]
#define BP_MISO_RPOUT hw.pps[2]
#define BP_CS_RPOUT hw.pps[3]
#define BP_AUX_RPOUT hw.pps[4]
#define BP_AUX1_RPOUT hw.pps[5]
#define BP_AUX2_RPOUT hw.pps[6]
#define BPV4_HWI2CPINS_SETUP() ((void)0)
#define SRbits hw.sr
#define DISICNT hw.disi
#define TMR1 hw.ticks
#define PR1 hw.period
#define T1CONbits hw.timer[0]
#define T2CONbits hw.timer[1]
#define T3CONbits hw.timer[2]
#define T4CONbits hw.timer[3]
#define T5CONbits hw.timer[4]
#define IEC0bits hw.ie0
#define IEC1bits hw.ie1
#define IEC2bits hw.ie2
#define IEC4bits hw.ie4
#define IEC5bits hw.ie5
#define IFS0bits hw.if0
#define IFS1bits hw.if1
#define IFS2bits hw.if2
#define IFS4bits hw.if4
#define IFS5bits hw.if5
#define U2STAbits hw.u2sta
#define U2MODEbits hw.u2mode
#define SPI1STATbits hw.spi
#define I2C1CONbits hw.i2c1
#define I2C3CONbits hw.i2c3
#define AD1CON1bits hw.adc
#define OC5CON1 hw.oc1
#define OC5CON2 hw.oc2
#define OC5CON hw.oc1
#define __builtin_disi(n) (hw.disi=(n))
bool bp_adc_foreground_available(void);
void bp_disable_pullup(void);
void bp_disable_3v3_pullup(void);
void bp_disable_voltage_regulator(void);
#endif
'''

COMMON = r'''
#include <stdio.h>
#include "base.h"
#include "core.h"
test_hw_t hw;
unsigned smps_owned,abort_calls,abort_reason;
uint16_t checked_pins;
static uint8_t shared_buffer[4096];
static bp_program_lease_t callback_lease;
static bp_pin_config_t callback_safe;
test_bus_t bus_pirate_configuration={0,shared_buffer};
static const uint16_t pins[]={MOSI,CLK,MISO,CS,AUX,
#ifdef BUSPIRATEV4
 AUX1,AUX2,
#endif
};
uint16_t *test_latch(void) {
 assert((hw.direction & checked_pins)==checked_pins);
 for(unsigned i=0;i<sizeof(pins)/sizeof(pins[0]);++i) if(pins[i]&checked_pins) assert(!hw.pps[i]);
 return &hw.latch;
}
uint16_t *test_odc(void) { assert((hw.direction & checked_pins)==checked_pins);return &hw.odc; }
bool bp_adc_foreground_available(void) { return !smps_owned; }
void bp_disable_pullup(void) { hw.pullups=0; }
void bp_disable_3v3_pullup(void) { hw.vpu=0; }
void bp_disable_voltage_regulator(void) { assert((hw.direction&checked_pins)==checked_pins);hw.power=0; }
static void on_abort(bp_abort_reason_t reason,void *context) {
 bp_program_lease_t *lease=context;
 assert(!bp_program_valid(*lease));
 assert((hw.direction&checked_pins)==(checked_pins&~callback_safe.outputs));
 assert((hw.latch&checked_pins)==callback_safe.high);
 assert((hw.odc&checked_pins)==callback_safe.open_drain);
 bp_program_lease_t reentrant;
 assert(!bp_program_claim(AUX,0,&callback_safe,on_abort,context,&reentrant));
 ++abort_calls;abort_reason=reason;
}
static bp_program_lease_t claim(uint16_t pin_mask,uint16_t resources,bp_pin_config_t safe) {
 bp_program_lease_t lease={0};
 checked_pins=pin_mask;
 callback_safe=safe;
 assert(bp_program_claim(pin_mask,resources,&safe,on_abort,&callback_lease,&lease));
 callback_lease=lease;
 return lease;
}
'''

TEST = r'''
int main(void) {
 bp_program_lease_t lease,other={99};bp_critical_t window,second;
 uint16_t mask=MOSI|CLK|MISO|CS|AUX,length;
 bp_pin_config_t safe={AUX,0,AUX},run={MOSI|CLK,CLK,CLK};
 for(unsigned seed=0;seed<256;++seed) {
  memset(&hw,0,sizeof(hw));
  hw.direction=seed*257u;hw.latch=(255-seed)*257u;hw.odc=0xffff;
  for(unsigned i=0;i<7;++i)hw.pps[i]=22;
  uint16_t old_dir=hw.direction,old_lat=hw.latch,old_odc=hw.odc;
  hw.timer[0].TON=hw.timer[0].TCKPS=hw.ie0.T1IE=1;hw.period=0xffff;
  bus_pirate_configuration.bus_mode=0;
  lease=claim(mask,1023,safe);
  other.id=lease.id+1;
  assert(bp_program_active() && bp_program_valid(lease));
  assert(bp_program_has(lease,BP_RES_PULLUPS|BP_RES_POWER));
  assert(hw.direction==(uint16_t)((old_dir|mask)&~AUX));
  assert(hw.latch==(uint16_t)(old_lat&~mask));
  assert(hw.odc==(uint16_t)((old_odc&~mask)|AUX));
  assert(hw.timer[0].TON && !hw.timer[1].TON && !hw.timer[2].TON);
  assert(bp_program_buffer(lease,&length)==shared_buffer && length==4096);
  assert(!bp_program_claim(mask,0,&safe,on_abort,0,&other));
  assert(!bp_program_prepare(other,&run));
  assert(bp_program_prepare(lease,&run));
  assert((hw.direction&mask)==(mask&~run.outputs) && (hw.latch&mask)==CLK && (hw.odc&mask)==run.open_drain);
  hw.u2mode.UARTEN=1;hw.pps[0]=3;checked_pins=AUX;
  bp_pin_config_t reset_only={AUX,0,AUX};
  assert(bp_program_prepare_pins(lease,AUX,&reset_only));
  checked_pins=mask;assert(hw.u2mode.UARTEN && hw.pps[0]==3);
  hw.u2mode.UARTEN=hw.u2sta.UTXEN=hw.u2sta.UTXBRK=1;
  hw.spi.SPIEN=hw.adc.ADON=hw.adc.ASAM=1;
  hw.pullups=hw.vpu=hw.power=1;
  hw.ie0.AD1IE=hw.ie0.T2IE=hw.ie1.T5IE=1;
  hw.if0.AD1IF=hw.if0.T2IF=hw.if1.T5IF=1;
  hw.ie4.U2ERIE=hw.if4.U2ERIF=hw.ie1.SI2C1IE=hw.if1.SI2C1IF=1;
  hw.ie5.SI2C3IE=hw.if5.SI2C3IF=1;
  hw.timer[1].TON=hw.timer[2].TON=hw.timer[3].TON=hw.timer[4].TON=1;
  assert(bp_program_release(lease));
  assert(!bp_program_active() && !bp_program_valid(lease));
  assert(!hw.u2mode.UARTEN && !hw.u2sta.UTXBRK && !hw.spi.SPIEN && !hw.adc.ADON);
  assert(!hw.pullups && !hw.power);
#ifdef BUSPIRATEV4
  assert(!hw.vpu);
#endif
  assert(!hw.ie0.AD1IE && !hw.ie0.T2IE && !hw.ie1.T5IE && hw.timer[0].TON);
  assert(!hw.if0.AD1IF && !hw.if0.T2IF && !hw.if1.T5IF);
  assert(!hw.ie4.U2ERIE && !hw.if4.U2ERIF);
#ifdef BUSPIRATEV4
  assert(!hw.ie5.SI2C3IE && !hw.if5.SI2C3IF);
#else
  assert(!hw.ie1.SI2C1IE && !hw.if1.SI2C1IF);
#endif
  assert((hw.direction&mask)==(mask&~AUX) && !(hw.latch&mask) && (hw.odc&mask)==AUX);
  assert(!bp_program_release(lease) && !bp_program_buffer(lease,&length));
 }
 /* Invalid/context/conflicting requests are side-effect free. */
 test_hw_t before=hw;checked_pins=0;
 smps_owned=1;assert(!bp_program_claim(mask,0,&safe,on_abort,0,&lease));smps_owned=0;
 bus_pirate_configuration.bus_mode=1;assert(!bp_program_claim(mask,0,&safe,on_abort,0,&lease));
 bus_pirate_configuration.bus_mode=0;
 assert(!bp_program_claim(0x8000,0,&safe,on_abort,0,&lease));
 assert(!bp_program_claim(mask,1024,&safe,on_abort,0,&lease));
 bp_pin_config_t unsafe_power={AUX,AUX,0};
 assert(!bp_program_claim(mask,BP_RES_POWER,&unsafe_power,on_abort,0,&lease));
 assert(!memcmp(&before,&hw,sizeof(hw)));
 /* GPIO-only ownership must not retire unclaimed peripherals. */
 hw.u2mode.UARTEN=1;lease=claim(mask,0,safe);assert(hw.u2mode.UARTEN);
 hw.timer[0].TON=1;hw.ticks=65500;
 hw.ie0.T1IE=0;assert(!bp_program_clock_ready() && !bp_program_critical_enter(lease,&window,10));hw.ie0.T1IE=1;
 hw.timer[0].TCKPS=0;assert(!bp_program_clock_ready());hw.timer[0].TCKPS=1;
 hw.timer[0].TCS=1;assert(!bp_program_clock_ready());hw.timer[0].TCS=0;
 hw.period=0;assert(!bp_program_clock_ready());hw.period=0xffff;
 assert(!bp_program_critical_enter(lease,&window,0));
 assert(!bp_program_critical_enter(lease,&window,1001));
 hw.sr.IPL=1;assert(!bp_program_critical_enter(lease,&window,10));hw.sr.IPL=0;
 hw.disi=1;assert(!bp_program_critical_enter(lease,&window,10));hw.disi=0;
 assert(bp_program_critical_enter(lease,&window,100));
 assert(hw.disi==1600 && !bp_program_foreground());
 assert(!bp_program_critical_enter(lease,&second,1) && !bp_program_release(lease));
 hw.ticks=(uint16_t)(65500+100);hw.disi=800;
 assert(bp_program_critical_remaining(&window)==50);
 assert(bp_program_critical_leave(&window) && !hw.disi && !hw.sr.IPL);
 assert(!bp_program_critical_leave(&window));
 assert(bp_program_critical_enter(lease,&window,10));
 hw.ticks+=30;hw.disi=0; /* model the hardware's automatic DISI expiration */
 assert(!bp_program_critical_remaining(&window));
 assert(!bp_program_critical_leave(&window) && !hw.disi && !bp_program_active());
 assert(abort_reason==BP_ABORT_CRITICAL_OVERRUN);
 puts("PASS 256 full-module lease/safe-state histories; invalid claims, stale handles, scoped quiesce, buffer and bounded DISI rollover/expiry");
}
'''


def compile_fixture(test, board="V4", usb=False):
    with tempfile.TemporaryDirectory(prefix="bp-programming-", dir=TEMP) as tmp:
        out = Path(tmp)
        (out / "base.h").write_text(BASE, encoding="ascii")
        (out / "core.h").write_text('#ifndef TEST_CORE_H\n#define TEST_CORE_H\n#define BP_HIZ 0\ntypedef struct {unsigned bus_mode;uint8_t *terminal_input;} test_bus_t;\ntypedef test_bus_t bus_pirate_configuration_t;\nextern test_bus_t bus_pirate_configuration;\n#endif\n', encoding="ascii")
        for name in ("programming.h", "programming.c", "uart_baud.h", "uart_baud.c"):
            (out / name).write_bytes((FW / "core_system" / name).read_bytes())
        inputs = [str(out / "programming.c")]
        if usb:
            from test_core_cdc import prepare_usb
            inputs += prepare_usb(out)
        (out / "test.c").write_text(COMMON + test, encoding="ascii")
        exe = out / "program.exe"
        subprocess.run(["gcc", "-std=gnu99", "-fgnu89-inline", "-Wall", "-Wextra", "-Werror", "-Wno-unknown-pragmas",
                        "-Wno-unused-function", "-Wno-unused-variable", "-O2", "-DBUSPIRATE" + board,
                        "-I" + str(out), "-I" + str(out / "usb"), *inputs, str(out / "test.c"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    for board in ("V3", "V4"):
        compile_fixture(TEST, board)
        print("PASS", board, "programming core", flush=True)
