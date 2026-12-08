# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Actual V4 TX queue/ISR under an independently timed four-word UART FIFO.

Models an 80us foreground service delay with interrupts enabled. It is not a
PIC instruction-cycle simulator or a substitute for the live 4096-byte test.
The one-byte submission control must starve; 64-byte submission must not.
"""
from pathlib import Path
import re
import subprocess

from test_uart_rx import PREFIX

FW = Path(__file__).resolve().parents[1]

MODEL = r'''
static uint64_t ticks, finish, start_tick, first_start, last_start, max_spacing;
#define TMR1 ((uint16_t)(ticks/8))
#define UART2_9_N 3
#define UART2_8_O 2
#define UART2_8_E 1
static uint16_t tx_fifo[4], tx_latch, shifted_word;
static unsigned tx_used, completed, produced, interrupts;
static bool shifting, pending_write, in_tx_irq;
static uint64_t timer_due;
static bool receive_loopback;
static uint16_t observed[4096];
void _U2TXInterrupt(void);
void _T2Interrupt(void);
static void flags(void) {
 sta.bits.UTXBF=tx_used==4;
 sta.bits.TRMT=!shifting && !tx_used && !pending_write;
}
static void start_word(uint16_t word) {
 assert(!sta.bits.UTXISEL0); /* Tests mode00 and mode10, never TRMT mode01. */
 assert(!shifting);shifting=true;shifted_word=word;start_tick=ticks;finish=ticks+160;
 /* DS39897C p204: UTXISEL=00 flags on a FIFO-to-TSR transfer,
  * independently of IEC. It is not a level flag for every UTXBF=0 read. */
 if(!sta.bits.UTXISEL1 || !tx_used)IFS1bits.U2TXIF=1;
 if(!produced)first_start=ticks;
 else if(ticks-last_start>max_spacing)max_spacing=ticks-last_start;
 last_start=ticks;++produced;
}
static void commit_word(void) {
 if(pending_write) {
  pending_write=false;
  if(!shifting)start_word(tx_latch);
  else {assert(tx_used<4);tx_fifo[tx_used++]=tx_latch;}
 }
 flags();
}
static void raw_advance(uint64_t until) {
 commit_word();
 while(shifting && finish<=until) {
  ticks=finish;assert(completed<4096);observed[completed++]=shifted_word;shifting=false;
  if(receive_loopback){if(fifo_count<4 && !sta.bits.OERR)push(shifted_word,0);else sta.bits.OERR=1;}
  if(tx_used){uint16_t word=tx_fifo[0];for(unsigned i=1;i<tx_used;++i)tx_fifo[i-1]=tx_fifo[i];--tx_used;start_word(word);}
 }
 ticks=until;
 if(T2CONbits.TON && IEC0bits.T2IE && timer_due && ticks>=timer_due){
  IFS0bits.T2IF=1;do{timer_due+=(PR2+1)*8u;}while(timer_due<=ticks);
 }
 flags();
}
static void dispatch(void) {
 unsigned limit=8;
 while(((IEC1bits.U2TXIE && IFS1bits.U2TXIF)||(IEC0bits.T2IE && IFS0bits.T2IF)) && !in_tx_irq) {
  assert(limit--);in_tx_irq=true;++interrupts;
  raw_advance(ticks+24);
  if(IEC0bits.T2IE && IFS0bits.T2IF)_T2Interrupt();else _U2TXInterrupt();
  commit_word();raw_advance(ticks+24);
  in_tx_irq=false;
 }
}
static void advance(unsigned cycles) {
 uint64_t until=ticks+cycles;
 if(T2CONbits.TON && !timer_due)timer_due=ticks+(PR2+1)*8u;
 do {
  uint64_t next=shifting && finish<until?finish:until;
  if(T2CONbits.TON && timer_due<next)next=timer_due;
  raw_advance(next);dispatch();
 }while(ticks<until);
}
static void *stream_status(void) {commit_word();refresh();return &sta.bits;}
static uint16_t *stream_write(void) {commit_word();pending_write=true;return &tx_latch;}
#undef U2STAbits
#undef U2TXREG
#define U2STAbits (*(__typeof__(sta.bits)*)stream_status())
#define U2TXREG (*stream_write())
'''

TEST = r'''
static void reset_stream(void) {
 uart2_disable();ticks=finish=start_tick=first_start=last_start=max_spacing=0;
 tx_used=completed=produced=interrupts=0;shifting=pending_write=in_tx_irq=false;
 timer_due=0;receive_loopback=false;fifo_count=0;previous_oerr=false;
 bp_uart_baud_result_t plan;
 assert(bp_uart_baud_solve(BP_UART_CLOCK_HZ,1000000,&plan)==BP_UART_BAUD_OK && plan.brgh==0 && plan.brg==0);
 uart2_setup_plan(&plan,0,0,0,0);uart2_enable();flags();
}
static void run_stream(unsigned batch,bool empty_event) {
 reset_stream();unsigned accepted=0;uint8_t bytes[64];for(unsigned i=0;i<64;++i)bytes[i]=0x55;
 /* Reference-only mode10 control; the real fast duplex path uses Timer2. */
 U2STAbits.UTXISEL1=empty_event;IPC7bits.U2TXIP=empty_event?5:4;
 if(empty_event)uart2_tx_deadline_ticks=0;
 assert(IPC7bits.U2TXIP==(empty_event?5:4));
 unsigned watchdog=0;
 while(completed<4096) {
  assert(++watchdog<10000);
  advance(1280); /* 80us foreground work; TX interrupts remain serviceable. */
  if(accepted<4096) {
   unsigned n=4096-accepted<batch?4096-accepted:batch;
   unsigned written=uart2_tx_try_write(bytes,n);accepted+=written;
   assert(written<=n);commit_word();dispatch();
  }
 }
 assert(accepted==4096 && produced==4096 && uart2_tx_complete());
 for(unsigned i=0;i<4096;++i)assert(observed[i]==0x55);
 assert(uart2_tx_progress_count()==4096 && !uart2_tx_irq_starvation_count());
 if(batch==1)assert(max_spacing>160*2 && uart2_tx_idle_resume_count()>4000);
 else assert(max_spacing==160 && uart2_tx_idle_resume_count()==1 && last_start-first_start==4095*160ULL);
 if(batch==64)assert(uart2_tx_queue_kick_count()==1 && !uart2_tx_irq_deadline_miss_count());
 assert(uart2_tx_irq_count()==interrupts);
 if(empty_event)assert(interrupts>1000 && interrupts<1100);
 printf("PASS timed 4096-byte stream: batch=%u FIFO_empty_event=%u max_start_spacing=%.3fus expected=10us idle_resumes=%u irq_starvations=%u IRQs=%u\n",batch,empty_event,max_spacing/16.0,uart2_tx_idle_resume_count(),uart2_tx_irq_starvation_count(),interrupts);
}
int main(void) {
 run_stream(1,false);run_stream(64,false);run_stream(64,true);
 reset_stream();uart2_set_streaming_rx(true);uart2_set_duplex_service(40);
 assert(IEC0bits.T2IE && !IEC1bits.U2TXIE && !IEC1bits.U2RXIE && PR2==39 && IPC1bits.T2IP==5);
 receive_loopback=true;unsigned accepted=0,received=0;uint8_t bytes[64],out[64],errors;
 for(unsigned i=0;i<64;++i)bytes[i]=0x55;
 while(completed<4096 || received<4096){
  advance(1280);
  if(accepted<4096){unsigned n=4096-accepted<64?4096-accepted:64;accepted+=uart2_tx_try_write(bytes,n);}
  unsigned n=uart2_rx_try_read(out,64,&errors);assert(!errors);received+=n;
  for(unsigned i=0;i<n;++i)assert(out[i]==0x55);
 }
 assert(accepted==4096 && received==4096 && max_spacing==160);
 assert(!uart2_rx_overrun_count() && !uart2_tx_irq_starvation_count());
 assert(uart2_tx_queue_kick_count()==1 && uart2_tx_idle_resume_count()==1 && uart2_service_max_gap()<=60);
 push(0x33,1);push(0x44,2);advance(320);
 assert(uart2_rx_try_read(out,64,&errors)==2 && errors==3 && out[0]==0x33 && out[1]==0x44);
 puts("PASS actual shared Timer2 FIFO service: 4096 TX plus4096 RX, 10us frames, 80us foreground delay, no RX/TX IRQ bypass, one queue start/resume, no lost tail");
 reset_stream();uart2_set_streaming_rx(true);uart2_set_duplex_service(40);
 assert(uart2_tx_try_write(bytes,3)==3);advance(320);
 assert(uart2_tx_try_write(bytes,3)==3);advance(1600);
 assert(completed==6 && max_spacing==160 && !uart2_tx_irq_starvation_count());
 assert(uart2_tx_queue_kick_count()==1 && uart2_tx_idle_resume_count()==1 && uart2_tx_queue_rejoin_count()==1);
 puts("PASS empty software-ring rejoin while hardware stays busy is not a new TX run; no physical idle or starvation is hidden");
 reset_stream();uart2_set_streaming_rx(true);uart2_set_duplex_service(40);receive_loopback=true;
 uint8_t blackout_data[128]={0};assert(uart2_tx_try_write(blackout_data,128)==128);advance(320);
 in_tx_irq=true;advance(1280);in_tx_irq=false;dispatch();
 assert(uart2_rx_hardware_overrun_count() && uart2_tx_irq_starvation_count() && uart2_service_max_gap()>60);
 uart2_disable();assert(!IEC0bits.T2IE && !T2CONbits.TON);
 reset_stream();U2MODE|=3u<<_U2MODE_PDSEL_POSITION;uart2_set_duplex_service(40);
 assert(!IEC0bits.T2IE && !T2CONbits.TON && IEC1bits.U2RXIE);
 puts("PASS shared Timer2 blackout is detected and disable retires its interrupt/resource");
 reset_stream();uint8_t data[256]={0};
 assert(uart2_tx_try_write(data,256)==255 && !uart2_tx_complete());
 assert(!uart2_tx_try_write(data,1));
 uart2_disable();assert(!IEC1bits.U2TXIE && uart2_tx_head==uart2_tx_tail);
 reset_stream();assert(uart2_tx_try_write(data,128)==128);dispatch();
 in_tx_irq=true;advance(16*80);in_tx_irq=false;dispatch();
 assert(uart2_tx_irq_starvation_count()>0 && uart2_tx_irq_deadline_miss_count()>0);
 assert(uart2_tx_max_irq_gap_ticks()>60);
 reset_stream();uart2_tx_progress=65535;assert(uart2_try_tx(0x155));dispatch();advance(200);
 assert(uart2_tx_progress_count()==0 && observed[0]==0x155);
 puts("PASS queue full/wrap, ninth-bit preservation, reset retirement, TRMT gate and detection of a deliberate 80us IRQ blackout");
}
'''


if __name__ == '__main__':
    driver = (FW/'protocol_uart/uart2.c').read_text()
    driver = re.sub(r'^#include[^\n]*', '', driver, flags=re.M)
    driver = re.sub(r'__attribute__\(\([^)]*\)\)', '', driver)
    driver = re.sub(r'\binline\s+', '', driver)
    out = FW/'build/uart-tx-stream-test';out.mkdir(parents=True,exist_ok=True)
    source = out/'stream.c'
    source.write_text('#define BUSPIRATEV4\n#define BP_ENABLE_UART_SUPPORT\n#define BP_UART_OWNER_MEASUREMENT_ONLY\n'+PREFIX+MODEL+driver+TEST,encoding='ascii')
    subprocess.run(['gcc','-std=gnu99','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function',str(source),'-o',str(source.with_suffix('.exe'))],check=True)
    subprocess.run([str(source.with_suffix('.exe'))],check=True,timeout=20)
