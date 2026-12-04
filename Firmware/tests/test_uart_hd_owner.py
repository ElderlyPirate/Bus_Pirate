# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Actual checked HD owner: bounded start staging, not per-word holds."""
from pathlib import Path
from test_core_cdc import HARNESS
from test_core_programming import compile_fixture
from test_uart_programming import MOCK, without_includes

FW=Path(__file__).resolve().parents[1]
source=without_includes((FW/'protocol_uart/uart2.h').read_text())
source+=without_includes((FW/'protocol_uart/uart_programming.h').read_text())
body=without_includes((FW/'protocol_uart/uart_programming.c').read_text())
delay=r'''
static cdc_io_status_t delayed_read(uint32_t session,BYTE *data,uint16_t capacity,uint16_t *received){
 cdc_io_status_t result=cdc_rx_try_read(session,data,capacity,received);
 if(*received)now_us+=2500; /* The service-loop's earlier timestamp is now stale. */
 return result;
}
#define cdc_rx_try_read delayed_read
'''
harness=HARNESS.replace('now_us+=10;return now_us&0x7fffffffUL;', 'return now_us&0x7fffffffUL;')
assert harness!=HARNESS
test=r'''
static const cdc_uart_profile_t lab[]={{115200,8,0,0,{10000,0}}};
static void service(void){assert(uart_bridge_service()==CDC_IO_OK);host_ack();}
static void start(void){
 tx_complete=tx_accept=rx_idle=true;fresh();
 configured_count=sent_count=received_count=receive_pos=overrun_count=0;
 uart_bridge_options_t options={true,true,100};
 assert(uart_bridge_begin(&options,lab,1)==CDC_IO_OK);
 for(unsigned i=0;i<20;++i){now_us+=100;service();}
 assert(mock_half_ticks==420 && bp_program_has(bridge.lease,BP_RES_TIMER23));
}
int main(void){
 char bytes[64];for(unsigned i=0;i<64;++i)bytes[i]=(char)i;
 start();tx_complete=false;
 host_out(bytes,64);service();assert(!sent_count && bridge.host_pending==64 && bridge.tx_staging);
 now_us+=1000;service();assert(!sent_count);
 host_out(bytes,64);service();assert(sent_count==64 && !bridge.tx_staging);
 service();assert(sent_count==128 && !bridge.host_pending);
 host_out(bytes,64);service();assert(sent_count==192 && !bridge.tx_staging);
 uart_bridge_cancel();
 start();host_out("$",1);service();assert(!sent_count && bridge.tx_staging);
 now_us+=1999;service();assert(!sent_count);
 now_us+=1;service();assert(sent_count==1 && sent_bytes[0]=='$' && !bridge.tx_staging);
 uart_bridge_cancel();
 puts("PASS HD owner:128-byte two-packet start, short tail starts at2ms, active run never restaged, raw dollar conserved, timer leased");
}
'''
compile_fixture('#define BP_ENABLE_UART_SUPPORT 1\n'+harness+source+MOCK+delay+body+test,usb=True)
old=body.replace('bridge.tx_stage_started=bp_timer_microseconds();','bridge.tx_stage_started=now;')
assert old!=body
negative=test.split('host_out(bytes,64);service();')[0]+r'''
 host_out(bytes,64);service();assert(sent_count==64 && !bridge.tx_staging);
 puts("PASS negative control: stale pre-read timestamp prematurely expires the start hold after a delayed checked read");return 0;
}
'''
compile_fixture('#define BP_ENABLE_UART_SUPPORT 1\n'+harness+source+MOCK+delay+old+negative,usb=True)
wrap=test.split('int main(void)')[0]+r'''
int main(void){
 char bytes[64];for(unsigned i=0;i<64;++i)bytes[i]=(char)i;
 start();bridge.host_offset=112;tx_complete=false;
 host_out(bytes,64);service();assert(bridge.host_pending==16 && !sent_count);
 service();assert(sent_count==64 && !bridge.host_pending);
 for(unsigned i=0;i<64;++i)assert(sent_bytes[i]==i);
 puts("PASS actual HD host-ring wrap112:16+48 staged bytes publish as one64-byte UART quantum, no intermediate foreground turn");
}
'''
compile_fixture('#define BP_ENABLE_UART_SUPPORT 1\n'+harness+source+MOCK+delay+body+wrap,usb=True)
old=body.replace('if (!bridge.options.single_wire && amount >','if (amount >')
assert old!=body
negative=wrap.replace('assert(sent_count==64 && !bridge.host_pending);','assert(sent_count==16 && bridge.host_pending==48);')
negative=negative.replace('for(unsigned i=0;i<64;++i)assert(sent_bytes[i]==i);','for(unsigned i=0;i<16;++i)assert(sent_bytes[i]==i);')
negative=negative.replace('PASS actual HD host-ring wrap112:16+48 staged bytes publish as one64-byte UART quantum, no intermediate foreground turn','PASS negative control: old span clipping publishes only16 of64 already-staged bytes, delaying48 through another foreground turn')
compile_fixture('#define BP_ENABLE_UART_SUPPORT 1\n'+harness+source+MOCK+delay+old+negative,usb=True)
