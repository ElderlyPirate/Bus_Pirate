# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Compile the production UART2 driver against a four-deep FIFO mock.

Models register ordering, ring ownership and delayed interrupts, not electrical
timing. Run the established UART/HDUART live batteries for hardware acceptance.
"""
import argparse
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]

PREFIX = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
@UART_BAUD_IMPLEMENTATION@
#define ON 1
#define OFF 0
#define NO 0
#define LOW 0
#define MOSI 2
static uint16_t IOLAT;
#define INPUT 1
#define OUTPUT 0
#define OPEN_DRAIN 1
#define PUSH_PULL 0
#define UART2_OPEN_DRAIN 1
#define UART2_RX_FLAG_PARITY 1
#define UART2_RX_FLAG_FRAMING 2
#define BP_MISO_RPIN 11
#define BP_MOSI_RPIN 12
#define U2TX_IO 5
#define MASKBOTTOM8(v,b) ((v)&((1u<<(b))-1))
#define _U2MODE_STSEL_POSITION 0
#define _U2MODE_PDSEL_POSITION 1
#define _U2MODE_BRGH_MASK 8
#define _U2MODE_RXINV_POSITION 4
#define _U2STA_UTXINV_POSITION 14
static uint16_t BP_MOSI_RPOUT, BP_MOSI_ODC, BP_MOSI_DIR, U2BRG;
bool uart2_rx_ready(void);
static union { uint16_t value; struct { unsigned pad:15, UARTEN:1; } bits; } mode;
static union { uint16_t value; struct {
 unsigned URXDA:1,OERR:1,FERR:1,PERR:1,RIDLE:1,ADDEN:1,URXISEL:2;
 unsigned TRMT:1,UTXBF:1,UTXEN:1,UTXBRK:1,pad:1,UTXISEL0:1,UTXINV:1,UTXISEL1:1;
} bits; } sta;
static struct { unsigned U2RXR; } RPINR19bits;
static struct { unsigned U2RXIF,U2TXIF; } IFS1bits;
static struct { unsigned U2RXIE,U2TXIE; } IEC1bits;
#ifdef BUSPIRATEV4
static struct { unsigned U2TXIP; } IPC7bits;
static struct { unsigned T2IP; } IPC1bits;
static struct { unsigned T2IE; } IEC0bits;
static struct { unsigned T2IF; } IFS0bits;
static uint16_t TMR2,PR2;
static union {uint16_t value;struct {unsigned pad0:1,TCS:1,pad2:1,T32:1,TCKPS:2,TGATE:1,pad7:6,TSIDL:1,pad14:1,TON:1;} bits;} timer2;
#define T2CON timer2.value
#define T2CONbits timer2.bits
#endif
static uint16_t fifo[4], fifo_flags[4], rxreg, txreg;
static unsigned fifo_count, tx_ticks, irq_active, receiving_echo, access_count;
static bool previous_oerr;
void _U2RXInterrupt(void);
static void refresh(void) {
 sta.bits.URXDA=!!fifo_count;
 sta.bits.PERR=fifo_count && (fifo_flags[0]&1);
 sta.bits.FERR=fifo_count && (fifo_flags[0]&2);
}
static void push(uint16_t v, uint8_t flags) {
 assert(fifo_count<4); fifo[fifo_count]=v;fifo_flags[fifo_count++]=flags;
 IFS1bits.U2RXIF=1;refresh();
}
static void *status(void) {
 assert(++access_count<100000);
 if (previous_oerr && !sta.bits.OERR) fifo_count=0;
 previous_oerr=sta.bits.OERR;
 if (tx_ticks && !irq_active) {
   if (++tx_ticks==3 && receiving_echo) push(txreg,0);
   if (tx_ticks>=6) { sta.bits.TRMT=1;tx_ticks=0; }
   if (fifo_count && IEC1bits.U2RXIE) { irq_active=1;_U2RXInterrupt();irq_active=0; }
 }
 refresh();return &sta.bits;
}
static uint16_t *read_rx(void) {
 assert(fifo_count);rxreg=fifo[0];
 for(unsigned i=1;i<fifo_count;++i) {fifo[i-1]=fifo[i];fifo_flags[i-1]=fifo_flags[i];}
 --fifo_count;refresh();return &rxreg;
}
static uint16_t *write_tx(void) { tx_ticks=1;sta.bits.TRMT=0;return &txreg; }
#define U2MODE mode.value
#define U2MODEbits mode.bits
#define U2STA sta.value
#define U2STAbits (*(__typeof__(sta.bits)*)status())
#define U2RXREG (*read_rx())
#define U2TXREG (*write_tx())
'''

PREFIX = PREFIX.replace('@UART_BAUD_IMPLEMENTATION@', '#include "' +
                        (ROOT / 'Firmware/core_system/uart_baud.c').as_posix() + '"')

PLAN_FIXTURE = r'''
static void test_setup(uint16_t expected_brg,bool od,bool inverted,uint8_t format,bool stops) {
 bp_uart_baud_result_t plan;
 assert(expected_brg==416 || expected_brg==34);
 assert(bp_uart_baud_solve(BP_UART_CLOCK_HZ,expected_brg==416 ? 9600 : 115200,&plan)==BP_UART_BAUD_OK);
 assert(plan.brgh==1 && plan.brg==expected_brg);
 uart2_setup_plan(&plan,od,inverted,format,stops);
}
'''

TESTS = {
    "streaming_batch": r'''
int main(void) {
 test_setup(416,1,0,0,0);uart2_enable();uart2_set_streaming_rx(true);
 assert(U2STAbits.URXISEL==2);
 uint8_t bytes[64],flags=0xff;
 for(unsigned n=1;n<=4;++n) {
  for(unsigned i=0;i<n;++i)push(0x20+i,0);
  assert(uart2_rx_try_read(bytes,64,&flags)==n && !flags);
  for(unsigned i=0;i<n;++i)assert(bytes[i]==0x20+i);
  assert(!uart2_rx_pending());
 }
 push(0x42,1);push(0x43,2);
 assert(uart2_rx_try_read(bytes,64,&flags)==2 && flags==3);
 assert(bytes[0]==0x42 && bytes[1]==0x43 && IEC1bits.U2RXIE);
 assert(!uart2_rx_try_read(bytes,0,&flags) && !flags);
 uart2_set_streaming_rx(false);assert(!U2STAbits.URXISEL);
 puts("PASS streaming FIFO threshold10, bounded batch read, 1/2-character tail polling without IRQ, flag aggregation and IRQ-mask preservation");
}
''',
    "plan_break": r'''
int main(void) {
 const uint32_t rates[]={115200,250000,500000,1000000};
 bp_uart_baud_result_t p;
 for(unsigned i=0;i<4;++i) {
  assert(bp_uart_baud_solve(BP_UART_CLOCK_HZ,rates[i],&p)==BP_UART_BAUD_OK);
  uart2_setup_plan(&p,0,0,i%3,i&1);
  assert(!U2MODEbits.UARTEN && U2BRG==p.brg);
  assert(!!(U2MODE&_U2MODE_BRGH_MASK)==!!p.brgh);
  assert((U2MODE&7)==((i%3)<<1 | (i&1)));uart2_enable();
  IOLAT=0xffff;uart2_set_break(true);
  assert(!U2MODEbits.UARTEN && !IEC1bits.U2RXIE && !BP_MOSI_RPOUT && !(IOLAT&MOSI));
  assert(BP_MOSI_DIR==OUTPUT && !uart2_try_tx(0x55));
  uart2_setup_plan(&p,0,0,0,0);uart2_enable();
  assert(!U2MODEbits.UARTEN && !BP_MOSI_RPOUT && BP_MOSI_DIR==OUTPUT && !(IOLAT&MOSI));
  uart2_set_break(false);assert(U2MODEbits.UARTEN && BP_MOSI_RPOUT==U2TX_IO && IEC1bits.U2RXIE);
  uart2_disable();
 }
 assert(bp_uart_baud_solve(BP_UART_CLOCK_HZ,31250,&p)==BP_UART_BAUD_OK);uart2_setup_plan(&p,0,0,3,1);assert(U2BRG==31 && !(U2MODE&_U2MODE_BRGH_MASK));
 puts("PASS both BRGH/BRG plan fields, framing, no raw-BRG API and continuous GPIO BREAK across disabled reconfiguration");
}
''',
    "async": r'''
int main(void) {
 uart2_set_single_wire(true);test_setup(34,1,0,3,0);uart2_enable();
 sta.bits.TRMT=1;receiving_echo=1;
 assert(uart2_try_tx(0x155));assert(!uart2_tx_complete());
 for(unsigned i=0;i<20 && !uart2_tx_complete();++i) {}
 assert(uart2_tx_complete() && !uart2_rx_ready());
 push(0x1aa,2);_U2RXInterrupt();assert(uart2_rx()==0x1aa && uart2_rx_flags()==2);
 sta.bits.UTXBF=1;assert(!uart2_try_tx(1));sta.bits.UTXBF=0;
 /* One expected echo is retired; a peer character in the same FIFO survives. */
 receiving_echo=0;assert(uart2_try_tx(0x100));
 push(0x100,0);push(0x142,1);_U2RXInterrupt();
 sta.bits.TRMT=1;assert(uart2_tx_complete());assert(uart2_rx()==0x142 && uart2_rx_flags()==1);
 assert(!uart2_rx_ready());
 /* A different first word is not a valid local echo and must not disappear. */
 assert(uart2_try_tx(0x144));push(0x177,0);_U2RXInterrupt();sta.bits.TRMT=1;
 assert(!uart2_tx_complete() && uart2_tx_fault() && uart2_rx()==0x177 && !uart2_try_tx(0x155));
 uart2_disable();
 puts("PASS nonblocking nine-bit TX, TRMT completion, FIFO pressure and single-wire echo/peer preservation");
}
''',
    "overrun": r'''
int main(void) {
 test_setup(416,0,0,0,0);uart2_enable();
 for(unsigned i=0;i<4;++i)push(0x40+i,i);
 sta.bits.OERR=1;_U2RXInterrupt();status();
 for(unsigned i=0;i<4;++i) {assert(uart2_rx_ready());assert(uart2_rx()==0x40+i);assert(uart2_rx_flags()==i);}
 assert(!uart2_rx_ready() && uart2_rx_overrun_count()==1);
 push(0x55,0);_U2RXInterrupt();assert(uart2_rx()==0x55);
 puts("PASS hardware overrun retains buffered characters/flags before destructive OERR clear; receiver recovers");
}
''',
    "width": r'''
int main(void) {
 test_setup(416,0,0,3,0);uart2_enable();
 for(uint16_t c=0;c<512;++c) {
   push(c,c&3);_U2RXInterrupt();assert(uart2_rx_ready());
   assert(uart2_rx()==c);assert(uart2_rx_flags()==(c&3));
   uart2_tx(c);assert(txreg==c);
 }
 assert(!uart2_rx_ready());puts("PASS all 512 nine-bit RX/TX words and per-character error flags");
}
''',
    "fifo": r'''
int main(void) {
 test_setup(416,0,0,0,0);uart2_enable();
 for(unsigned round=0;round<100;++round) {
   for(unsigned i=0;i<4;++i)push((round*4+i)&255,i);
   _U2RXInterrupt();assert(!fifo_count);
   for(unsigned i=0;i<4;++i) {assert(uart2_rx()==((round*4+i)&255));assert(uart2_rx_flags()==i);}
 }
 for(unsigned i=0;i<128;++i) {push(i,0);_U2RXInterrupt();}
 assert(uart2_rx_overrun_count()==1);
 for(unsigned i=0;i<127;++i)assert(uart2_rx()==i);
 assert(!uart2_rx_ready());push(222,3);_U2RXInterrupt();assert(uart2_rx()==222 && uart2_rx_flags()==3);
 puts("PASS FIFO drain, flag-before-data, 100 wraps, ring-full drop and recovery");
}
''',
    "echo": r'''
int main(void) {
 for(unsigned irq=0;irq<2;++irq) {
   uart2_set_single_wire(true);test_setup(416,1,0,0,0);uart2_enable();
   push(0x41,1);_U2RXInterrupt();
   /* An already completed peer byte must survive starting our transmission. */
   push(0x42,2);
   IEC1bits.U2RXIE=irq;receiving_echo=1;
   uart2_tx(0x55);assert(IEC1bits.U2RXIE==irq);_U2RXInterrupt();
   assert(uart2_rx()==0x41 && uart2_rx_flags()==1);
   assert(uart2_rx_ready() && uart2_rx()==0x42 && uart2_rx_flags()==2);
   assert(!uart2_rx_ready() && uart2_rx_overrun_count()==0);
   push(0x43,0);_U2RXInterrupt();assert(uart2_rx()==0x43);
   uart2_disable();
 }
 puts("PASS HDUART: queued/pending peer data retained; immediate/delayed self-echo discarded; IRQ mask preserved");
}
''',
    "pending": r'''
int main(void) {
 test_setup(416,0,0,0,0);uart2_enable();assert(!uart2_rx_pending());
 for(unsigned round=0;round<100;++round) {
   for(unsigned i=0;i<127;++i) {
     push(i,0);_U2RXInterrupt();assert(uart2_rx_pending()==i+1);
   }
   unsigned snapshot=uart2_rx_pending();
   assert(uart2_rx()==0 && uart2_rx_pending()==126);
   push(222,0);_U2RXInterrupt();assert(uart2_rx_pending()==127 && snapshot==127);
   for(unsigned i=1;i<127;++i)assert(uart2_rx()==i);
   assert(uart2_rx()==222 && !uart2_rx_pending());
 }
 assert(!uart2_rx_overrun_count());puts("PASS pending snapshots: empty/full, wrap and producer progress");
}
''',
    "disable": r'''
static unsigned no_data, parity_messages, framing_messages;
#define MSG_UART_FAILED_NO_DATA (++no_data)
#define MSG_UART_PARITY_ERROR (++parity_messages)
#define MSG_UART_FRAMING_ERROR (++framing_messages)
@UART_READ@
int main(void) {
 for(unsigned single=0;single<2;++single)for(unsigned irq=0;irq<2;++irq) {
   uart2_set_single_wire(single);test_setup(416,1,0,3,0);uart2_enable();
   for(unsigned i=0;i<128;++i) {push(i,3);_U2RXInterrupt();}
   assert(uart2_rx_overrun_count()==1 && uart2_rx_pending()==127);
   assert(uart2_rx()==0 && uart2_rx_flags()==3);
   push(0x100,2);_U2RXInterrupt();
   assert(uart2_rx_head==0 && uart2_rx_tail==1 && uart2_rx_pending()==127);
   no_data=parity_messages=framing_messages=0;IEC1bits.U2RXIE=irq;
   uart2_disable();
   assert(uart_read()==0 && no_data==1);
   assert(!uart2_rx_ready() && !uart2_rx_pending() && !uart2_rx_flags());
   assert(!IEC1bits.U2RXIE && !U2MODEbits.UARTEN && BP_MOSI_DIR==INPUT);
   assert(!uart2_single_wire && !parity_messages && !framing_messages);
   assert(uart2_rx_overrun_count()==1);
   uart2_disable();assert(!uart2_rx_pending() && uart2_rx_overrun_count()==1);
   uart2_set_single_wire(single);test_setup(416,1,0,3,0);uart2_enable();
   assert(!uart2_rx_pending() && !uart2_rx_flags() && !uart2_rx_overrun_count());
   push(0x1ff,3);_U2RXInterrupt();assert(uart_read()==0x1ff && no_data==1);
   assert(parity_messages==1 && framing_messages==1 && !uart2_rx_ready());
   uart2_disable();
 }
 puts("PASS disable: stale wrapped/full RX flushed, disabled r fails, flags retired, overrun history retained, fresh9-bit RX after enable");
}
''',
}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--revision")
    p.add_argument("--case", choices=(*TESTS, "all"), default="all")
    args = p.parse_args()
    path = "Firmware/protocol_uart/uart2.c"
    text = (subprocess.check_output(["git", "show", args.revision + ":" + path], cwd=ROOT, text=True)
            if args.revision else (ROOT / path).read_text())
    if not args.revision:
        from test_core_system import function
        enable = function(text, "uart2_enable")
        disable = function(text, "uart2_disable")
        assert enable.index("U2RXIE = OFF") < enable.index("uart2_rx_head = 0") < enable.index("UARTEN = !uart2_break_held")
        assert disable.index("BP_MOSI_DIR = INPUT") < disable.index("UARTEN = OFF") < disable.index("UARTTX_PIN = OFF")
        assert disable.index("U2RXIE = OFF") < disable.index("UARTEN = OFF") < disable.index("uart2_rx_head = 0")
    text = re.sub(r'^#include[^\n]*', '', text, flags=re.M)
    text = re.sub(r'__attribute__\(\([^)]*\)\)', '', text)
    text = re.sub(r'\binline\s+', '', text)
    for case, test in TESTS.items():
        if args.case not in (case, "all"):
            continue
        directory = ROOT / "Firmware/build/uart-test/driver"
        directory.mkdir(parents=True, exist_ok=True)
        c = directory / (case + ".c")
        exe = c.with_suffix(".exe")
        if case == "disable":
            from test_core_system import function
            uart_path = "Firmware/protocol_uart/uart.c"
            uart = (subprocess.check_output(["git", "show", args.revision + ":" + uart_path], cwd=ROOT, text=True)
                    if args.revision else (ROOT / uart_path).read_text())
            test = test.replace("@UART_READ@",function(uart,"uart_read"))
        fixture = PLAN_FIXTURE if "test_setup(" in test else ""
        c.write_text(PREFIX + "\n#define BP_ENABLE_UART_SUPPORT\n" + text + fixture + test, encoding="ascii")
        subprocess.run(["gcc", "-std=gnu99", "-O1", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=10)


if __name__ == "__main__":
    main()
