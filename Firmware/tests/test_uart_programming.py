# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""UART owner with actual CDC, EP0 lifecycle, baud solver and resource core.

UART register timing is mocked here; test_uart_rx compiles the complete driver.
All policy values in this fixture are synthetic, NOT board qualification data.
"""
from pathlib import Path
import re
import subprocess

from test_core_cdc import HARNESS
from test_core_programming import compile_fixture
from test_core_system import function
from test_usb import function as usb_function

FW = Path(__file__).resolve().parents[1]

MOCK = r'''
#define BP_ENABLE_UART_SUPPORT 1
static bool tx_complete=true, tx_accept=true, rx_idle=true, break_level, echo_fault;
static unsigned configured_count, sent_count, received_count, receive_pos;
static uint16_t overrun_count;
static uint16_t mock_duplex_ticks;
static uint16_t mock_half_ticks;
static BYTE received_bytes[256], received_flags[256], sent_bytes[256];
static bp_uart_baud_result_t plans[64];
static BYTE formats[64], stops[64];
void uart2_disable(void) {break_level=false;mock_duplex_ticks=mock_half_ticks=0;}
void uart2_retire(void) {break_level=false;received_count=receive_pos=0;mock_duplex_ticks=mock_half_ticks=0;}
void uart2_set_single_wire(bool single) {(void)single;}
void uart2_set_streaming_rx(bool enabled) {(void)enabled;}
void uart2_set_duplex_service(uint16_t ticks) {mock_duplex_ticks=ticks;}
void uart2_set_half_duplex_service(uint16_t ticks) {mock_half_ticks=ticks;}
void uart2_setup_plan(const bp_uart_baud_result_t *p,bool od,bool inv,uint8_t format,bool stop) {
 (void)od;(void)inv;assert(configured_count<64 && tx_complete && rx_idle);
  plans[configured_count]=*p;formats[configured_count]=format;stops[configured_count++]=stop;
  mock_duplex_ticks=mock_half_ticks=0;
}
void uart2_enable(void) {overrun_count=0;}
bool uart2_tx_complete(void) {return tx_complete;}
bool uart2_tx_fault(void) {return echo_fault;}
uint16_t uart2_tx_progress_count(void) {return (uint16_t)sent_count;}
bool uart2_rx_idle(void) {return rx_idle && received_count==receive_pos;}
bool uart2_rx_ready(void) {return received_count!=receive_pos;}
uint8_t uart2_rx_pending(void) {unsigned n=received_count-receive_pos;return n>127?127:(uint8_t)n;}
uint16_t uart2_rx(void) {assert(uart2_rx_ready());return received_bytes[receive_pos++];}
uint8_t uart2_rx_flags(void) {assert(receive_pos);return received_flags[receive_pos-1];}
uint16_t uart2_rx_try_read(uint8_t *data,uint16_t size,uint8_t *flags) {
 uint16_t n=0;*flags=0;while(n<size && uart2_rx_ready()){data[n++]=(uint8_t)uart2_rx();*flags|=uart2_rx_flags();}return n;
}
uint16_t uart2_rx_overrun_count(void) {return overrun_count;}
bool uart2_try_tx(uint16_t word) {
 if(!tx_accept || break_level)return false;
 assert(word<=255 && sent_count<256);sent_bytes[sent_count++]=word;return true;
}
uint16_t uart2_tx_try_write(const uint8_t *data,uint16_t size) {
 uint16_t n=0;while(n<size && uart2_try_tx(data[n]))++n;return n;
}
uint8_t uart2_tx_free(void) {return tx_accept?255:0;}
void uart2_set_break(bool active) {break_level=active;}
'''

TEST = r'''
/* Deliberately artificial policies. Nothing here declares a production board
 * oscillator to be within these test bounds. Exact tuples are not masks. */
static const cdc_uart_profile_t profiles[]={
 {115200,8,0,0,{10000,1000}}, {115200,8,2,0,{10000,1000}},
 {250000,8,0,0,{10000,1000}}, {500000,8,2,2,{10000,1000}},
 {1000000,8,0,0,{10000,1000}}, {115200,8,1,0,{10000,1000}}
};
static const uart_bridge_options_t options={false,false,100};
static void spin(unsigned count,bool ack_host) {
 while(count--) {if(ack_host)host_ack();now_us+=100;uart_bridge_service();}
}
static void start(void) {
 fresh();tx_complete=tx_accept=rx_idle=true;break_level=echo_fault=false;
 configured_count=sent_count=received_count=receive_pos=overrun_count=0;
 assert(uart_bridge_begin(&options,profiles,6)==CDC_IO_OK);spin(12,true);
 assert(bridge.configured && configured_count==1);
 assert(plans[0].brgh==1 && plans[0].brg==34 && formats[0]==UART2_8_N);
}
int main(void) {
 start();cdc_uart_capability_t cap;cdc_uart_status_t status;
 assert(cdc_uart_capability(4,&cap)==CDC_IO_OK && !cap.baud.brgh && !cap.baud.brg);
 unsigned before=configured_count;
 cdc_control_state_t accepted_before,applied_before,accepted_after,applied_after;
 cdc_control_snapshot(&accepted_before,&applied_before);
 line(460800,0,0,8,true);assert(errors && ack==999 && configured_count==before);
 cdc_control_snapshot(&accepted_after,&applied_after);
 assert(!memcmp(accepted_before.line_coding,accepted_after.line_coding,7) && !memcmp(applied_before.line_coding,applied_after.line_coding,7));
 line(921600,0,0,8,true);assert(errors && ack==999 && configured_count==before);
 line(250000,0,2,8,true);assert(errors); /* not a Cartesian product */
 line(115200,0,0,9,true);assert(errors);
 assert(cdc_uart_status(&status)==CDC_IO_OK && status.last_reject==CDC_REJECT_MALFORMED);
 lines(3);spin(12,true);assert(!(hw.latch&(CS|CLK)) && (hw.direction&(CS|CLK))==0);
 lines(0);spin(12,true);assert((hw.latch&(CS|CLK))==(CS|CLK));

 /* One consumed host byte still waiting for FIFO space holds the callback. */
 tx_accept=false;host_out("X",1);spin(1,true);assert(bridge.host_pending);
 line(250000,0,0,8,true);spin(12,true);assert(configured_count==before);
 tx_accept=true;tx_complete=false;spin(3,true);assert(sent_count==1 && sent_bytes[0]=='X');
 assert(configured_count==before);tx_complete=true;spin(12,true);
 assert(configured_count==before+1 && plans[before].brgh==0 && plans[before].brg==3);

 /* Target RX and USB ACK fence drain before a format change. A second queued
  * control cannot overwrite the first event's validated plan. */
 received_bytes[0]=0x55;received_flags[0]=0;received_count=1;receive_pos=0;
 line(500000,2,2,8,true);line(1000000,0,0,8,true);spin(8,false);
 assert(configured_count==before+1);spin(30,true);
 assert(configured_count==before+3);
 assert(plans[before+1].brg==1 && !plans[before+1].brgh && formats[before+1]==UART2_8_E && stops[before+1]);
 assert(plans[before+2].brg==0 && !plans[before+2].brgh);
 assert(seen_size==1 && seen[0]==0x55);

 break_request(0xffff);spin(12,true);assert(break_level);
 assert(uart_bridge_end()==CDC_IO_BUSY);
 line(115200,0,2,8,true);spin(12,true);assert(break_level && formats[configured_count-1]==UART2_8_E);
 break_request(0);spin(12,true);assert(!break_level);
 break_request(1);spin(12,true);now_us+=2000;spin(12,true);assert(!break_level);
 assert(uart_bridge_end()==CDC_IO_OK && !bp_program_active());

 start();received_bytes[0]=0xa5;received_flags[0]=1;received_count=1;
 assert(uart_bridge_service()==CDC_IO_CANCELLED);
 assert(bridge.status.error==UART_BRIDGE_PARITY && !bp_program_active());
 start();received_bytes[0]=0xa5;received_flags[0]=2;received_count=1;
 assert(uart_bridge_service()==CDC_IO_CANCELLED && bridge.status.error==UART_BRIDGE_FRAMING);
 start();overrun_count=1;
 assert(uart_bridge_service()==CDC_IO_CANCELLED && bridge.status.error==UART_BRIDGE_OVERRUN);
 start();echo_fault=true;
 assert(uart_bridge_service()==CDC_IO_CANCELLED && bridge.status.error==UART_BRIDGE_ECHO);
 start();tx_complete=false;host_out("Y",1);spin(2,true);now_us+=5000001;spin(1,true);
 assert(!bridge.status.active && bridge.status.error==UART_BRIDGE_TIMEOUT);
 start();break_request(0xffff);spin(12,true);host_out("Z",1);break_request(0);spin(2,true);
 assert(!bridge.status.active && bridge.status.error==UART_BRIDGE_BREAK_DATA && !bp_program_active());
 start();ClearUSBtoDefault();spin(1,true);
 assert(!bridge.status.active && !bp_program_active() && bridge.status.abort_reason==BP_ABORT_USB_RESET);
 fresh();cdc_uart_profile_t bad=profiles[0];bad.requested_baud=921600;
 assert(uart_bridge_begin(&options,&bad,1)==CDC_IO_ACCURACY && !bp_program_active());
 assert(!bridge.status.active);
 start();line(115200,0,1,8,true);spin(12,true);
 assert(configured_count==2 && formats[1]==UART2_8_O);uart_bridge_cancel();
 fresh();irq=0;
 assert(uart_bridge_begin(&options,profiles,6)==CDC_IO_CONTEXT && !bp_program_active());irq=1;
 puts("PASS actual UART owner/core: exact profiles, rejection, ordered per-event plans, DTR/RTS, BREAK, raw bytes, TRMT/fences/backpressure, faults, timeout and reset-safe release");
}
'''


def without_includes(text):
    return re.sub(r'^#include[^\n]*', '', text, flags=re.M)


if __name__ == '__main__':
    driver_header = without_includes((FW / 'protocol_uart/uart2.h').read_text())
    header = without_includes((FW / 'protocol_uart/uart_programming.h').read_text())
    body = without_includes((FW / 'protocol_uart/uart_programming.c').read_text())
    compile_fixture(HARNESS + '\n#define BP_ENABLE_UART_SUPPORT 1\n' + driver_header + header + MOCK + body + TEST, usb=True)
    personality = (FW / 'protocol_uart/uart_personality.c').read_text()
    entry = function(personality, 'uart_programming_run')
    assert entry.index('bp_current_protocol()->cleanup()') < entry.index('if (!count)')
    assert entry.index('bp_reset_board_state()') < entry.index('if (!count)')
    assert 'binUART' not in (FW / 'protocol_uart/uart.c').read_text()
    assert 'uart2_setup(' not in (FW / 'protocol_uart/uart2.h').read_text()
    helpers = function(personality, 'uart_board_policy') + usb_function(personality, 'uart_programming_profiles')
    out = FW / 'build/uart-programming-profile-test'
    out.mkdir(parents=True, exist_ok=True)
    for tolerance, expected in ((None, 0), (2000, 16), (2500, 12), (10001, 0)):
        definitions = '' if tolerance is None else (
            '#define BP_UART_V4_QUALIFICATION_RECORD "SYNTHETIC TEST ONLY"\n'
            '#define BP_UART_V4_CLOCK_TOLERANCE_PPM ' + str(tolerance) + '\n')
        source = ('#include <assert.h>\n#include <stddef.h>\ntypedef unsigned char BYTE;\n' +
                  '#include "' + (FW / 'core_system/uart_baud.c').as_posix() + '"\n' +
                  '#include "' + (FW / 'core_usb/cdc.h').as_posix() + '"\n' + definitions + helpers +
                  '\nint main(void) {cdc_uart_profile_t p[16];unsigned n=uart_programming_profiles(p);assert(n==' + str(expected) + ');' +
                  'for(unsigned i=0;i<n;++i){assert(p[i].requested_baud!=460800 && p[i].requested_baud!=921600);' +
                  'assert(p[i].data_bits==8 && p[i].accuracy.clock_tolerance_ppm==' + str(tolerance or 0) + ');}}')
        c = out / ('profiles-' + str(tolerance) + '.c')
        c.write_text(source, encoding='ascii')
        exe = c.with_suffix('.exe')
        subprocess.run(['gcc', '-std=gnu99', '-Wall', '-Wextra', '-Werror', '-I'+str(FW/'core_system'), str(c), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    descriptor = re.search(r'uart_config_descriptor\[\] = \{(.*?)\};', personality, re.S)[1]
    values = descriptor.replace('CDC_NOTICE_BUFFER_SIZE', '10').replace('CDC_BUFFER_SIZE', '64')
    data = bytes(int(token.strip(), 0) for token in values.split(','))
    assert len(data) == 67 and int.from_bytes(data[2:4], 'little') == len(data)
    offset = 0
    while offset < len(data):
        block = data[offset:offset+data[offset]]
        if block[:3] == bytes((4, 0x24, 2)):
            assert block[3] == 6
            break
        offset += len(block)
    else:
        raise AssertionError('missing UART ACM descriptor')
    print('PASS production qualification gate: no profiles without evidence, exact tuple filtering at tolerance bounds, no inaccurate fast-rate advertisements, UART-only BREAK descriptor')
