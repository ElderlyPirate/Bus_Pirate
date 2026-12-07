# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""New programming-owner bulk/conservation tests with actual CDC/resource core.

ART1 is deliberately removed, not an alternate or fallback implementation.
UART2 register/ISR/ring semantics remain independently tested by test_uart_rx.
"""
from pathlib import Path
import re

from test_core_cdc import HARNESS
from test_core_programming import compile_fixture
from test_uart_programming import MOCK, without_includes

FW = Path(__file__).resolve().parents[1]

COMMON = r'''
static const cdc_uart_profile_t profiles[]={
 {115200,8,0,0,{10000,1000}}, {250000,8,0,0,{10000,1000}},
 {500000,8,0,0,{10000,1000}}, {1000000,8,0,0,{10000,1000}}
};
static const uart_bridge_options_t options={false,false,100};
static void step(bool acknowledge) {
 now_us+=10;uart_bridge_service();
 if(sof_handler){usb_handler_active=1;hw.sr.IPL=4;sof_handler();hw.sr.IPL=0;usb_handler_active=0;}
 if(acknowledge)host_ack();
}
static void start(void) {
 fresh();tx_complete=tx_accept=rx_idle=true;break_level=echo_fault=false;
 configured_count=sent_count=received_count=receive_pos=overrun_count=0;
 assert(uart_bridge_begin(&options,profiles,4)==CDC_IO_OK);
 for(unsigned i=0;i<30;++i)step(true);
 assert(bridge.configured);
}
'''

BULK = r'''
int main(void) {
 const unsigned sizes[]={1,16,63,64,65,127,128,256,512,1024};
 for(unsigned rate=0;rate<4;++rate)for(unsigned s=0;s<sizeof(sizes)/sizeof(sizes[0]);++s) {
  start();line(profiles[rate].requested_baud,0,0,8,true);
  for(unsigned i=0;i<30;++i)step(true);
  unsigned n=sizes[s];
  for(unsigned offset=0;offset<n;offset+=64) {
   char payload[64];unsigned count=n-offset<64?n-offset:64;
   for(unsigned i=0;i<count;++i)payload[i]=(offset+i)*37u;
   host_out(payload,count);
   for(unsigned i=0;i<500;++i)step(i>=100); /* bounded host stalls */
  }
  for(unsigned i=0;i<500;++i)step(true);
  assert(sent_count==n && seen_size==n && !bridge.host_pending && !bridge.target_pending);
  assert(receive_pos==received_count && !overrun_count);
  for(unsigned i=0;i<n;++i)assert(sent_bytes[i]==(BYTE)(i*37u) && seen[i]==sent_bytes[i]);
  assert(uart_bridge_end()==CDC_IO_OK);
 }
 puts("PASS new owner at four rates and 40 bulk sizes: actual CDC bytes conserved in both directions under bounded host stalls, no legacy ACK/escape path");
}
'''

BACKPRESSURE = r'''
int main(void) {
 start();uint32_t session=usb_session_generation();uint16_t amount;
 BYTE filler[128];memset(filler,0x33,sizeof(filler));
 assert(cdc_tx_try_write(session,filler,64,&amount)==CDC_IO_OK && amount==64);
 assert(cdc_tx_try_write(session,filler+64,64,&amount)==CDC_IO_OK && amount==64);
 assert(CDC_Inbdp->BDSTAT&UOWN);
 received_count=127;receive_pos=0;
 memset(received_bytes,0x55,127);memset(received_flags,0,127);
 for(unsigned i=0;i<1000;++i)step(false);
 assert(bridge.status.active && !seen_size && receive_pos==64 && bridge.target_pending==64);
 assert(received_count-receive_pos+bridge.target_pending==127);
 for(unsigned i=0;i<1000;++i)step(true);
 assert(!bridge.target_pending && receive_pos==127 && seen_size==255);
 for(unsigned i=0;i<128;++i)assert(seen[i]==0x33);
 for(unsigned i=128;i<255;++i)assert(seen[i]==0x55);
 assert(uart_bridge_end()==CDC_IO_OK);
 start();overrun_count=1;step(false);
 assert(!bridge.status.active && !bp_program_active() && bridge.status.error==UART_BRIDGE_OVERRUN);
 puts("PASS new owner under owned/full IN: bounded 64-byte stage, remaining queue retained, all 255 bytes conserved after ACK, idle service stays live and overflow fails safely");
}
'''


def run(test, echo=False):
    header = without_includes((FW/'protocol_uart/uart_programming.h').read_text())
    driver = without_includes((FW/'protocol_uart/uart2.h').read_text())
    body = without_includes((FW/'protocol_uart/uart_programming.c').read_text())
    mock = MOCK.replace('sent_bytes[256]', 'sent_bytes[20000]').replace('sent_count<256', 'sent_count<20000')
    mock = mock.replace('received_bytes[256]', 'received_bytes[20000]').replace('received_flags[256]', 'received_flags[20000]')
    if echo:
        needle = 'sent_bytes[sent_count++]=word;return true;'
        assert needle in mock
        mock = mock.replace(needle, '''sent_bytes[sent_count++]=word;
 assert(received_count<20000 && received_count-receive_pos<127);
 received_bytes[received_count]=word;received_flags[received_count++]=0;return true;''')
    compile_fixture(HARNESS+'\n#define BP_ENABLE_UART_SUPPORT 1\n'+driver+header+mock+body+COMMON+test, usb=True)


def run_backpressure():
    run(BACKPRESSURE)


if __name__ == '__main__':
    assert 'binUART' not in (FW/'protocol_uart/uart.c').read_text()
    run(BULK, echo=True)
