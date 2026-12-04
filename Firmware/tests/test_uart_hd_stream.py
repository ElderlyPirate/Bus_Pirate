# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Actual HD ring/Timer ISR with a timed UART FIFO, echo and following reply.

Not an instruction-cycle simulator: linked audit/live captures remain required.
"""
from pathlib import Path
import re
import subprocess
from test_uart_rx import PREFIX
from test_uart_tx_stream import MODEL

FW=Path(__file__).resolve().parents[1]
model=MODEL.replace('static bool receive_loopback;','static bool receive_loopback, corrupt_echo, following_reply;')
old='if(receive_loopback){if(fifo_count<4 && !sta.bits.OERR)push(shifted_word,0);else sta.bits.OERR=1;}'
new='''if(receive_loopback){
 if(fifo_count<4 && !sta.bits.OERR)push(shifted_word^((corrupt_echo && completed==2)?1:0),(corrupt_echo && completed==2)?1:0);else sta.bits.OERR=1;
 if(following_reply && completed==4096){assert(fifo_count<4);push(shifted_word,0);}
}'''
assert old in model;model=model.replace(old,new)
test=r'''
#define UART2_8_N 0
static void reset_hd(void){
 uart2_disable();ticks=finish=start_tick=first_start=last_start=max_spacing=0;
 tx_used=completed=produced=interrupts=0;shifting=pending_write=in_tx_irq=false;
 timer_due=0;receive_loopback=corrupt_echo=following_reply=false;fifo_count=0;previous_oerr=false;
 bp_uart_baud_result_t plan;assert(bp_uart_baud_solve(BP_UART_CLOCK_HZ,1000000,&plan)==BP_UART_BAUD_OK);
 uart2_set_single_wire(true);uart2_setup_plan(&plan,true,false,UART2_8_N,false);uart2_enable();
 uart2_set_half_duplex_service(48);flags();
 assert(IEC0bits.T2IE && !IEC1bits.U2TXIE && !IEC1bits.U2RXIE && PR2==47 && BP_MOSI_ODC);
}
int main(void){
 reset_hd();receive_loopback=following_reply=true;unsigned accepted=0,watchdog=0;uint8_t data[64];
 while(completed<4096 || uart2_half_echo_pending()){
  assert(++watchdog<10000);
  if(accepted<4096){unsigned n=4096-accepted<64?4096-accepted:64;
   for(unsigned i=0;i<n;++i)data[i]=(uint8_t)((accepted+i)*73+((accepted+i)>>8));
   accepted+=uart2_tx_try_write(data,n);
  }
  advance(1280); /* Foreground goes away80us while the actual Timer FIFO service runs. */
 }
 advance(640);
 assert(accepted==4096 && completed==4096 && uart2_tx_complete() && max_spacing==160);
 for(unsigned i=0;i<4096;++i)assert(observed[i]==(uint8_t)(i*73+(i>>8)));
 assert(uart2_half_echo_checked()==4096 && !uart2_half_echo_pending());
 assert(!uart2_half_echo_mismatches() && !uart2_half_echo_missing() && uart2_half_echo_high_water()<=8);
 assert(!uart2_tx_irq_starvation_count() && uart2_tx_queue_kick_count()==1 && uart2_tx_idle_resume_count()==1);
 uint8_t out[16],errors;assert(uart2_rx_try_read(out,16,&errors)==1 && !errors && out[0]==(uint8_t)observed[4095]);
 assert(!uart2_rx_overrun_count());
 puts("PASS actual HD Timer:4096 ordered bytes,4096 verified echoes,10us frames through80us foreground gaps, ring wrap, following identical peer byte retained");
 reset_hd();receive_loopback=true;
 for(unsigned i=0;i<16;++i)data[i]=0x55;
 assert(uart2_tx_try_write(data,16)==16);advance(10000);
 /* The producer can leave a completed run idle without polling completion. */
 assert(uart2_tx_try_write(data,1)==1);advance(3200);
 assert(uart2_half_echo_checked()==17 && !uart2_tx_irq_starvation_count());
 assert(uart2_tx_queue_kick_count()==2 && uart2_tx_idle_resume_count()==2);
 puts("PASS acknowledged idle run retires in ISR before a later producer publication; not falsely counted as FIFO starvation");
 reset_hd();corrupt_echo=receive_loopback=true;for(unsigned i=0;i<64;++i)data[i]=0x55;
 assert(uart2_tx_try_write(data,64)==64);
 for(unsigned i=0;i<30 && !uart2_tx_fault();++i)advance(320);
 assert(uart2_tx_fault() && uart2_half_echo_mismatches()==1 && !uart2_tx_try_write(data,1));
 unsigned n=uart2_rx_try_read(out,16,&errors);assert(n && out[0]==0x54 && (errors&1));
 puts("PASS HD mismatch/flags captured before safe-stop; no extra queued TX writes or mistaken peer-byte discard");
 reset_hd();uint8_t full[255]={0};assert(uart2_tx_try_write(full,255)==255);advance(384);
 assert(!uart2_tx_free()); /* Writing into FIFO alone must NOT free expected-echo slots. */
 for(unsigned i=0;i<30 && !uart2_tx_fault();++i)advance(320);
 assert(uart2_tx_fault() && uart2_half_echo_missing()==1 && uart2_tx_progress_count()==8);
 assert(uart2_half_echo_pending()==8 && !uart2_tx_try_write(data,1));
 puts("PASS bounded missing echo: at most8 outstanding hardware writes, unacknowledged ring slots never reused, visible fault");
 reset_hd();receive_loopback=true;assert(uart2_tx_try_write(data,64)==64);advance(384);
 in_tx_irq=true;advance(1280);assert(fifo_count==4);
 sta.bits.OERR=1; /* A following peer word arrives into the full, blacked-out FIFO. */
 in_tx_irq=false;dispatch();
 assert(uart2_rx_hardware_overrun_count() && uart2_service_max_gap()>60);
 uart2_disable();assert(!IEC0bits.T2IE && !T2CONbits.TON);
 puts("PASS HD blackout/overrun visible; disable retires timer and journal");
}
'''
driver=(FW/'protocol_uart/uart2.c').read_text();driver=re.sub(r'^#include[^\n]*','',driver,flags=re.M)
driver=re.sub(r'__attribute__\(\([^)]*\)\)','',driver);driver=re.sub(r'\binline\s+','',driver)
out=FW/'build/uart-hd-stream-test';out.mkdir(parents=True,exist_ok=True);path=out/'stream.c'
path.write_text('#define BUSPIRATEV4\n#define BP_ENABLE_UART_SUPPORT\n#define BP_UART_OWNER_MEASUREMENT_ONLY\n'+PREFIX+model+driver+test,encoding='ascii')
subprocess.run(['gcc','-std=gnu99','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function',str(path),'-o',str(path.with_suffix('.exe'))],check=True)
subprocess.run([str(path.with_suffix('.exe'))],check=True,timeout=20)
