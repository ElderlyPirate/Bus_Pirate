"""Full production CDC + resource module + actual USB lifecycle/control paths.

Fake BDs model host ACK/backpressure and EP0 completion, not the physical SIE.
No UART programming algorithm or actual target is installed by this fixture.
"""
import argparse
from pathlib import Path
import re

from test_core_system import function
from test_core_programming import FW, compile_fixture

GLOBALS = r'''
#ifndef TEST_USB_GLOBALS_H
#define TEST_USB_GLOBALS_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef uint8_t BYTE;
typedef struct { volatile BYTE BDCNT,BDSTAT;BYTE *BDADDR; } BDentry;
typedef void (*usb_handler_t)(void);
#include "cdc.h"
#define CDC_BUFFER_SIZE 64
#define CDC_FLUSH_MS 4
#define USB_INTERRUPTS 1
#define USB_EP0_BUFFER_SIZE 8
#define CDC_NOTICE_BUFFER_SIZE 10
#define USB_PP_BUF_MODE 0
#define NO_PINGPONG 0
#define USB_CALC_BD(ep,dir,pp) (2*(ep)+(dir))
#define USB_PP_EVEN 0
#define USB_DIR_OUT 0
#define USB_DIR_IN 1
#define USB_EP_IN 4
#define USB_EP_INOUT 12
#define USB_EP_CONTROL 13
#define USB_EP_NONE 0
#define USB_UEP_EPSTALL 2
#define MAX_CHIP_EP 16
#define MAX_EPNUM_USED 2
#define USB_NUM_CONFIGURATIONS 1
#define USB_NUM_INTERFACES 2
#define CONFIGURED_STATE 0x20
#define ADDRESS_STATE 0x10
#define DEFAULT_STATE 4
#define DETACHED_STATE 0
#define UOWN 0x80
#define DTSEN 8
#define DTS 0x40
#define BSTALL 4
extern volatile BYTE usb_device_state,usb_handler_active;
extern BDentry usb_bdt[6];
extern BYTE regs[16];
#define USB_UEP regs
#define USB_UEP0 regs[0]
#define USB_UEP1 regs[1]
#define USB_UEP2 regs[2]
extern unsigned irq;
extern unsigned inject_at,inject_calls,inject_fired;
unsigned test_irq_state(void);
#define TestGlobalUsbInterruptEnable() test_irq_state()
#define DisableGlobalUsbInterrupt() (irq=0)
#define EnableUsbGlobalInterrupt() (irq=1)
#define SetUsbAddress(n) ((void)(n))
#define ResetPPbuffers() ((void)0)
#define ClearAllUsbErrorInterruptFlags() ((void)0)
#define EnablePacketTransfer() ((void)0)
extern BDentry *EP0_Inbdp,*EP0_Outbdp;
extern usb_handler_t sof_handler,class_setup_handler,vendor_setup_handler;
extern BYTE usb_halt_saved[6],usb_addr_pending;
extern unsigned usb_current_cfg,usb_device_status;
extern volatile BYTE usbrequesterrorflag;
void usb_RequestError(void);
#define flag_usb_RequestError() usb_RequestError()
void usb_ack_dat1(int n);
void usb_set_in_handler(int ep,usb_handler_t handler);
void usb_set_out_handler(int ep,usb_handler_t handler);
void usb_unset_in_handler(int ep);
void usb_unset_out_handler(int ep);
void usb_register_class_setup_handler(usb_handler_t handler);
void usb_register_sof_handler(usb_handler_t handler);
uint32_t usb_session_generation(void);
void ClearUSBtoDefault(void);
void usb_handle_setup(void);
void usb_handle_StandardDeviceRequest(BDentry *bdp);
void usb_handle_StandardInterfaceRequest(BDentry *bdp);
void usb_handle_StandardEndpointRequest(BDentry *bdp);
extern volatile BYTE cdc_In_len,cdc_Out_len,ZLPpending,lock;
extern BYTE * volatile InPtr,* volatile OutPtr;
extern BDentry *CDC_Inbdp,*CDC_Outbdp;
extern BYTE cdc_Out_bufferA[64];
uint32_t bp_timer_microseconds(void);
bool user_serial_wait_transmission_done(void);
bool user_serial_transmit_done(void);
void bp_write_buffer(const uint8_t *data,size_t length);
void test_fence_sequence(uint32_t n);
#endif
'''

LIFECYCLE_PREFIX = r'''
#include "usb_stack_globals.h"
static volatile uint32_t session_generation=1;
static const BYTE dev[18]={[17]=1},cfg[9]={9,2,9,0,2},strings[4]={4,3,9,4};
static const BYTE *usb_device_descriptor=dev,*usb_config_descriptor=cfg,*usb_string_descriptor=strings;
static const BYTE *usb_rom_ptr;
static size_t usb_rom_len;
static int usb_num_string_descriptors=1;
static void usb_set_address(void) {}
static void usb_start_rom_reply(unsigned n) {(void)n;}
static struct {usb_handler_t in_handler,out_handler;} endpoints[16];
static BYTE usb_ep0_out_buf[8],usb_ep0_in_buf[8];
'''

HARNESS = r'''
#include "usb_stack_globals.h"
volatile BYTE usb_device_state,usb_handler_active,usbrequesterrorflag;
BDentry usb_bdt[6];
BYTE regs[16],usb_halt_saved[6],usb_addr_pending;
unsigned usb_current_cfg,usb_device_status,irq=1;
usb_handler_t sof_handler,class_setup_handler,vendor_setup_handler;
static BYTE packet[64],reply[64];
static BDentry request_bd={8,0,packet},reply_bd={0,0,reply};
BDentry *EP0_Outbdp=&request_bd,*EP0_Inbdp=&reply_bd;
static usb_handler_t in_handler,out_handler;
static unsigned errors,ack,pump,packets,zlps,seen_size;
unsigned inject_at,inject_calls,inject_fired;
static bool injecting;
static BYTE seen[8192];
static uint32_t now_us;
static void host_ack(void) {
 if(CDC_Inbdp && (CDC_Inbdp->BDSTAT & UOWN) && !(CDC_Inbdp->BDSTAT & BSTALL)) {
  unsigned n=CDC_Inbdp->BDCNT;
  assert(seen_size+n<=sizeof(seen));memcpy(seen+seen_size,CDC_Inbdp->BDADDR,n);seen_size+=n;
  ++packets;if(!n)++zlps;
  CDC_Inbdp->BDSTAT=0x24; /* completed IN PID overlaps the BSTALL bit */
 }
}
unsigned test_irq_state(void) {
 if(inject_at && irq && !usb_handler_active && !injecting && ++inject_calls==inject_at) {
  injecting=true;inject_fired=1;ClearUSBtoDefault();usb_device_state=CONFIGURED_STATE;
  user_configured_init();injecting=false;
 }
 if(pump && irq && !usb_handler_active) host_ack();
 return irq;
}
uint32_t bp_timer_microseconds(void) {now_us+=10;return now_us&0x7fffffffUL;}
void usb_RequestError(void) {++errors;usbrequesterrorflag=1;}
void usb_ack_dat1(int n) {ack=n;}
void usb_set_in_handler(int ep,usb_handler_t handler) {if(!ep)in_handler=handler;}
void usb_set_out_handler(int ep,usb_handler_t handler) {if(!ep)out_handler=handler;}
void usb_unset_in_handler(int ep) {if(!ep)in_handler=0;}
void usb_unset_out_handler(int ep) {if(!ep)out_handler=0;}
void usb_register_class_setup_handler(usb_handler_t handler) {class_setup_handler=handler;}
void usb_register_sof_handler(usb_handler_t handler) {sof_handler=handler;}
void usb_handle_StandardInterfaceRequest(BDentry *bdp) {(void)bdp;usb_RequestError();}
void usb_handle_StandardEndpointRequest(BDentry *bdp) {(void)bdp;usb_RequestError();}
static void setup(BYTE type,BYTE request,uint16_t value,uint16_t length) {
 memset(packet,0,sizeof(packet));packet[0]=type;packet[1]=request;
 packet[2]=value;packet[3]=value>>8;packet[6]=length;packet[7]=length>>8;
 request_bd.BDCNT=8;errors=0;ack=999;
 usb_handler_active=1;hw.sr.IPL=4;usb_handle_setup();hw.sr.IPL=0;usb_handler_active=0;
}
static void finish_control(void) {
 assert(in_handler);usb_handler_active=1;hw.sr.IPL=4;
 in_handler();hw.sr.IPL=0;usb_handler_active=0;
}
static void configure(unsigned value) {setup(0,USB_REQUEST_SET_CONFIGURATION,value,0);assert(!errors);}
static void fresh(void) {
 pump=0;inject_at=inject_calls=inject_fired=0;irq=1;hw.disi=hw.sr.IPL=0;
 ClearUSBtoDefault();initCDC();usb_device_state=ADDRESS_STATE;configure(1);
 cdc_foreground_service();
 if(bp_program_active())bp_program_abort(BP_ABORT_RELEASE);
 memset(&hw,0,sizeof(hw));hw.timer[0].TON=hw.timer[0].TCKPS=hw.ie0.T1IE=1;hw.period=0xffff;
 checked_pins=0;bus_pirate_configuration.bus_mode=0;
 packets=zlps=seen_size=0;now_us=0;abort_calls=0;
}
static void line(uint32_t baud,BYTE stop,BYTE parity,BYTE bits,bool finish) {
 setup(0x21,CDC_SET_LINE_CODING,0,7);assert(!errors && out_handler);
 packet[0]=baud;packet[1]=baud>>8;packet[2]=baud>>16;packet[3]=baud>>24;
 packet[4]=stop;packet[5]=parity;packet[6]=bits;request_bd.BDCNT=7;
 usb_handler_active=1;hw.sr.IPL=4;out_handler();hw.sr.IPL=0;usb_handler_active=0;
 if(finish && !errors)finish_control();
}
static void lines(BYTE value) {setup(0x21,CDC_SET_CONTROL_LINE_STATE,value,0);if(!errors)finish_control();}
static void break_request(uint16_t ms) {setup(0x21,CDC_SEND_BREAK,ms,0);if(!errors)finish_control();}
static void host_out(const char *data,unsigned length) {
 assert(CDC_Outbdp->BDSTAT & UOWN);assert(length<=64);
 memcpy(CDC_Outbdp->BDADDR,data,length);CDC_Outbdp->BDCNT=length;CDC_Outbdp->BDSTAT=0x04;
}
static cdc_owner_t owner_config;
static bp_program_lease_t data_lease;
static cdc_control_state_t applied[128];
static cdc_control_kind_t kinds[128];
static unsigned applications,attempts,apply_busy,apply_fail,reset_in_apply,revoke_in_apply;
static cdc_io_status_t apply(cdc_control_kind_t kind,const cdc_control_state_t *state,void *context) {
 (void)context;assert(!usb_handler_active && hw.sr.IPL==0 && irq && !hw.disi);
 BYTE scratch=0;uint16_t amount=99;
 assert(cdc_rx_try_read(usb_session_generation(),&scratch,1,&amount)==CDC_IO_CONTEXT && !amount);
 assert(cdc_tx_try_write(usb_session_generation(),&scratch,1,&amount)==CDC_IO_CONTEXT && !amount);
 assert(cdc_owner_attach(&owner_config)==CDC_IO_CONTEXT && cdc_owner_detach()==CDC_IO_CONTEXT);
 ++attempts;
 if(apply_busy)return CDC_IO_PENDING;
 if(reset_in_apply){reset_in_apply=0;ClearUSBtoDefault();return CDC_IO_OK;}
 if(revoke_in_apply){revoke_in_apply=0;bp_program_abort(BP_ABORT_RELEASE);return CDC_IO_OK;}
 if(apply_fail)return CDC_IO_INVALID;
 assert(applications<128);applied[applications]=*state;kinds[applications++]=kind;
 bp_pin_config_t routing={AUX|CS,(state->lines&1 ? AUX:0)|(state->lines&2 ? CS:0),AUX|CS};
 checked_pins=AUX|CS;
 assert(bp_program_prepare_pins(data_lease,AUX|CS,&routing)); /* explicit fake-owner reset routing */
 checked_pins=MOSI|MISO|CLK|CS|AUX;
 return CDC_IO_OK;
}
static void attach(void) {
 bp_pin_config_t safe={0,0,0};
 data_lease=claim(MOSI|MISO|CLK|CS|AUX,BP_RES_UART2,safe);
 owner_config=(cdc_owner_t){data_lease,1200,1000000,1UL<<8,7,5,true,apply,0};
 applications=attempts=apply_busy=apply_fail=reset_in_apply=revoke_in_apply=0;
 setup(0x21,CDC_SET_LINE_CODING,0,7);assert(!errors);
 assert(cdc_owner_attach(&owner_config)==CDC_IO_BUSY); /* EP0 awaiting data */
 line(57600,0,0,8,false);assert(!errors);
 assert(cdc_owner_attach(&owner_config)==CDC_IO_BUSY); /* EP0 awaiting status */
 setup(0xa1,CDC_GET_LINE_CODING,0,7); /* abort the uncommitted stage */
 assert(cdc_owner_attach(&owner_config)==CDC_IO_OK);
 cdc_foreground_service();assert(applications==1 && kinds[0]==CDC_CONTROL_SYNC);
}
'''

TERMINAL = r'''
static void test_terminal(void) {
 fresh();test_hw_t before=hw;cdc_control_state_t state;
 setup(0xa1,CDC_GET_LINE_CODING,0,255);
 assert(!errors && ack==7 && !memcmp(reply,"\x00\xc2\x01\x00\x00\x00\x08",7));
 setup(0x21,CDC_SET_LINE_CODING,0,8);assert(errors);
 setup(0xa1,CDC_SET_LINE_CODING,0,7);assert(errors);
 line(0,0,0,8,true);assert(!errors);
 setup(0xa1,CDC_GET_LINE_CODING,0,7);assert(!errors && !memcmp(reply,"\0\0\0\0\0\0\x08",7));
 lines(3);assert(!errors);cdc_control_snapshot(&state,0);assert(state.lines==3);
 assert(!memcmp(&before,&hw,sizeof(hw)) && !bp_program_active());
 break_request(1);assert(errors); /* default terminal still does not advertise/route BREAK */
 line(57600,0,0,8,false);assert(!errors);
 setup(0xa1,CDC_GET_LINE_CODING,0,7);assert(!errors && !reply[0] && !reply[1]);
 cdc_control_snapshot(&state,0);assert(state.lines==3); /* aborted data stage never commits */
 line(57600,0,0,8,true);assert(!errors);
 setup(0xa1,CDC_GET_LINE_CODING,0,7);assert(reply[0]==0 && reply[1]==0xe1);
 line(115200,0,5,8,true);assert(errors);
 line(115200,3,0,8,true);assert(errors);
 line(115200,0,0,9,true);assert(errors);
 line(115200,0,0,16,true);assert(!errors); /* terminal metadata, not UART2 setup */
 assert(!memcmp(&before,&hw,sizeof(hw)));
 puts("PASS terminal CDC: seven bytes, malformed requests, metadata-only baud/DTR/RTS, aborted SETUP and unchanged default BREAK refusal");
}
'''

TX = r'''
static void test_tx(void) {
 BYTE data[4096];for(unsigned i=0;i<sizeof(data);++i)data[i]=i;
 for(unsigned size=0;size<=128;++size) {
  fresh();uint32_t session=usb_session_generation();uint16_t done=0,n;
  while(done<size) {
   assert(cdc_tx_try_write(session,data+done,size-done,&n)==CDC_IO_OK && n);
   done+=n;
  }
  cdc_tx_fence_t fence;
  assert(cdc_tx_fence_begin(&fence)==CDC_IO_OK);
  if(size) {
   assert(!user_serial_transmit_done());
   assert(cdc_tx_try_write(session,data,1,&n)==CDC_IO_BUSY && !n);
   assert(cdc_tx_fence_wait(&fence,100)==CDC_IO_TIMEOUT); /* no discard */
   assert(cdc_tx_fence_poll(&fence)==CDC_IO_PENDING);
  }
  unsigned budget=10;
  while(cdc_tx_fence_poll(&fence)==CDC_IO_PENDING && budget--)host_ack();
  assert(cdc_tx_fence_poll(&fence)==CDC_IO_OK && budget && cdc_tx_idle());
  assert(seen_size==size && !memcmp(seen,data,size));
  assert(zlps==(size && size%64==0));
 }
 fresh();uint16_t n;uint32_t session=usb_session_generation();cdc_tx_fence_t fence;
 assert(cdc_tx_try_write(session,data,1,&n)==CDC_IO_OK && n==1);
 assert(!user_serial_transmit_done());pump=1;user_serial_wait_transmission_done();pump=0;
 assert(seen_size==1 && cdc_tx_idle()); /* real wrapper flushes partial bytes */
 cdc_tx_fence_t completed;
 assert(cdc_tx_fence_begin(&completed)==CDC_IO_OK && cdc_tx_fence_poll(&completed)==CDC_IO_OK);
 assert(cdc_tx_try_write(session,data,65,&n)==CDC_IO_OK);
 assert(cdc_tx_fence_begin(&fence)==CDC_IO_OK);
 CDC_Inbdp->BDSTAT=UOWN|BSTALL;assert(cdc_tx_fence_poll(&fence)==CDC_IO_HALTED);
 assert(cdc_tx_fence_poll(&completed)==CDC_IO_OK); /* a later halt cannot undo an ACK */
 CDC_Inbdp->BDSTAT=UOWN|DTSEN;host_ack();
 while(cdc_tx_fence_poll(&fence)==CDC_IO_PENDING)host_ack();
 assert(cdc_tx_fence_poll(&fence)==CDC_IO_OK);
 fresh();session=usb_session_generation();
 assert(cdc_tx_try_write(session,data,1,&n)==CDC_IO_OK);
 assert(cdc_tx_fence_begin(&fence)==CDC_IO_OK);
 ClearUSBtoDefault();assert(cdc_tx_fence_poll(&fence)==CDC_IO_CANCELLED);
 configure(1);assert(cdc_tx_fence_poll(&fence)==CDC_IO_CANCELLED);
 assert(cdc_tx_try_write(session,data,1,&n)==CDC_IO_CANCELLED && !n);
 session=usb_session_generation();
 assert(cdc_tx_try_write(session,data,1,&n)==CDC_IO_OK);
 assert(cdc_tx_fence_begin(&fence)==CDC_IO_OK);configure(0);configure(1);
 assert(cdc_tx_fence_poll(&fence)==CDC_IO_CANCELLED);
 irq=0;assert(cdc_tx_fence_begin(&fence)==CDC_IO_CONTEXT);irq=1;
 hw.timer[0].TON=0;assert(cdc_tx_fence_wait(&fence,10)==CDC_IO_INVALID);hw.timer[0].TON=1;
 hw.sr.IPL=4;assert(cdc_tx_drain()==CDC_IO_CONTEXT);hw.sr.IPL=0;
 usb_handler_active=1;assert(cdc_tx_drain()==CDC_IO_CONTEXT);usb_handler_active=0;
 const unsigned sizes[]={0,1,63,64,65,128,4096};
 for(unsigned fill=0;fill<=64;++fill)for(unsigned j=0;j<7;++j) {
  fresh();for(unsigned i=0;i<fill;++i)putc_cdc(0x5a);
  pump=1;bp_write_buffer(data,sizes[j]);assert(user_serial_wait_transmission_done());pump=0;
  assert(seen_size==fill+sizes[j]);
  for(unsigned i=0;i<fill;++i)assert(seen[i]==0x5a);
  assert(!memcmp(seen+fill,data,sizes[j]) && cdc_tx_idle());
 }
 /* Reset and immediate reconfiguration at every instrumented IRQ boundary.
  * A cancelled submission may have delivered a prefix; never its tail in the
  * new session, and never a successful fence for the wrong session. */
 for(unsigned cut=1;cut<=100;++cut) {
  fresh();session=usb_session_generation();pump=1;
  inject_calls=inject_fired=0;inject_at=cut;
  cdc_io_status_t status=cdc_tx_submit(session,data,128,&fence);
  unsigned fired=inject_fired;inject_at=0;
  if(fired) {
   assert(status==CDC_IO_CANCELLED || (status==CDC_IO_OK && fence.session==session && cdc_tx_fence_poll(&fence)==CDC_IO_CANCELLED));
   unsigned prefix=seen_size;
   cdc_tx_fence_t replacement;
   assert(cdc_tx_submit(usb_session_generation(),(const BYTE *)"NEW",3,&replacement)==CDC_IO_OK);
   assert(cdc_tx_drain()==CDC_IO_OK);
   assert(seen_size==prefix+3 && !memcmp(seen+prefix,"NEW",3));
  } else assert(status==CDC_IO_OK);
  pump=0;
 }
 fresh();test_fence_sequence(0xfffffffeUL);session=usb_session_generation();
 assert(cdc_tx_fence_begin(&fence)==CDC_IO_OK && fence.serial==0xffffffffUL);
 assert(cdc_tx_fence_poll(&fence)==CDC_IO_OK);
 cdc_tx_fence_t wrapped;
 assert(cdc_tx_try_write(session,data,1,&n)==CDC_IO_OK);
 assert(cdc_tx_fence_begin(&wrapped)==CDC_IO_OK && wrapped.serial==1);
 assert(cdc_tx_fence_poll(&wrapped)==CDC_IO_PENDING);
 host_ack();assert(cdc_tx_fence_poll(&wrapped)==CDC_IO_OK && cdc_tx_fence_poll(&fence)==CDC_IO_OK);
 puts("PASS 129 TX boundaries, 455 bulk cases and 100 reset cutpoints: data/ZLP ACK fences, timeout/backpressure, halt, actual wrappers, sequence wrap, rapid reconnect and forbidden contexts");
}
'''

OWNER = r'''
static void test_owner(void) {
 fresh();attach();uint32_t session=usb_session_generation();BYTE byte;uint16_t n;
 bp_write_buffer((const BYTE *)"console",7);putc_cdc('!');
 assert(!cdc_In_len && cdc_tx_idle());
 host_out("O",1);lines(1);assert(!errors && applications==1);
 assert(cdc_rx_try_read(session,&byte,1,&n)==CDC_IO_OK && n==1 && byte=='O');
 host_out("N",1);apply_busy=1;
 assert(cdc_rx_try_read(session,&byte,1,&n)==CDC_IO_PENDING && !n && applications==1);
 assert(!cdc_rx_available() && !poll_getc_cdc(&byte));
 apply_busy=0;
 assert(cdc_rx_try_read(session,&byte,1,&n)==CDC_IO_OK && byte=='N');
 assert(applications==2 && applied[1].lines==1 && (hw.latch&AUX));
 line(0,0,0,8,true);assert(errors);line(2000000,0,0,8,true);assert(errors);
 line(115200,0,0,16,true);assert(errors);
 line(115200,1,0,8,true);assert(errors);line(115200,0,3,8,true);assert(errors);
 line(57600,2,2,8,true);assert(!errors);cdc_foreground_service();
 assert(applied[applications-1].line_coding[1]==0xe1 && applied[applications-1].line_coding[4]==2);
 unsigned no_apply=applications;
 line(38400,0,0,8,false);assert(!errors);host_out("A",1);
 assert(cdc_rx_try_read(session,&byte,1,&n)==CDC_IO_PENDING && !n);
 setup(0xa1,CDC_GET_LINE_CODING,0,7);assert(!errors && reply[1]==0xe1);
 assert(cdc_rx_try_read(session,&byte,1,&n)==CDC_IO_OK && byte=='A' && applications==no_apply);
 unsigned start=applications;
 for(unsigned i=0;i<8;++i){lines(i&1);assert(!errors);}
 lines(3);assert(errors); /* no silent edge coalescing on queue pressure */
 for(unsigned i=0;i<8;++i)cdc_foreground_service();
 assert(applications==start+8);
 for(unsigned i=0;i<8;++i)assert(applied[start+i].lines==(i&1));
 now_us=0x7ffff000UL;break_request(4);assert(!errors);cdc_foreground_service();
 assert(applied[applications-1].break_ms==4);
 now_us+=4000;apply_busy=1;host_out("B",1);
 assert(cdc_rx_try_read(session,&byte,1,&n)==CDC_IO_PENDING && !n);
 assert(applied[applications-1].break_ms==4);
 apply_busy=0;
 assert(cdc_rx_try_read(session,&byte,1,&n)==CDC_IO_OK && byte=='B');
 assert(!applied[applications-1].break_ms);
 break_request(0xffff);cdc_foreground_service();start=applications;
 now_us+=1000000;cdc_foreground_service();assert(applications==start);
 break_request(0);cdc_foreground_service();assert(!applied[applications-1].break_ms);
 /* Each loss invalidates data immediately but makes pins safe only in foreground. */
 lines(3);cdc_foreground_service();assert(hw.latch&(AUX|CS));
 unsigned aborted=abort_calls;
 usb_handler_active=1;hw.sr.IPL=4;ClearUSBtoDefault();
 assert(abort_calls==aborted && bp_program_active());
 hw.sr.IPL=0;usb_handler_active=0;
 assert(cdc_rx_try_read(session,&byte,1,&n)==CDC_IO_CANCELLED && !n);
 assert(abort_calls==aborted+1 && !bp_program_active() && abort_reason==BP_ABORT_USB_RESET);
 cdc_foreground_service();assert(abort_calls==aborted+1);
 configure(1);assert(cdc_tx_try_write(session,&byte,1,&n)==CDC_IO_CANCELLED);
 attach();session=usb_session_generation();aborted=abort_calls;
 configure(0);assert(abort_calls==aborted);cdc_foreground_service();
 assert(abort_calls==aborted+1 && abort_reason==BP_ABORT_USB_DECONFIGURED);
 configure(1);attach();aborted=abort_calls;
 configure(1);cdc_foreground_service();assert(abort_calls==aborted+1 && abort_reason==BP_ABORT_USB_RECONFIGURED);
 attach();lines(1);apply_fail=1;cdc_foreground_service();
 assert(!bp_program_active() && cdc_owner_active() && abort_reason==BP_ABORT_CONTROL_FAILED);
 assert(cdc_owner_attach(&owner_config)!=CDC_IO_OK);
 fresh();attach();lines(1);reset_in_apply=1;cdc_foreground_service();
 assert(!bp_program_active() && abort_reason==BP_ABORT_USB_RESET);
 fresh();attach();lines(1);revoke_in_apply=1;host_out("X",1);
 assert(cdc_rx_try_read(usb_session_generation(),&byte,1,&n)==CDC_IO_CANCELLED && !n);
 fresh();attach();hw.timer[0].TON=0;cdc_foreground_service();
 assert(!bp_program_active() && cdc_owner_active() && abort_reason==BP_ABORT_CONTROL_FAILED);
 fresh();attach();assert(cdc_owner_detach()==CDC_IO_OK && !bp_program_active() && !cdc_owner_active());
 puts("PASS programming owner: capability validation, ordered controls/RX barrier, BUSY apply, queue overflow STALL, finite/indefinite BREAK, safe foreground abort exactly once and callback/reset races");
}
'''


def prepare_usb(out):
    usb = out / "usb"
    usb.mkdir()
    stack = (FW / "core_usb/usb_stack.c").read_text(encoding="utf-8")
    header = (FW / "core_usb/usb_stack.h").read_text(encoding="utf-8")
    defines = "\n".join(line for line in header.splitlines() if re.match(r"#define USB_(b|w|REQUEST_|.*DESCRIPTOR_TYPE)", line))
    (usb / "usb_stack_globals.h").write_text(GLOBALS + "\n" + defines + "\n", encoding="ascii")
    for name in ("cdc.h", "cdc.c"):
        (usb / name).write_bytes((FW / "core_usb" / name).read_bytes())
    # Test-only visibility for a counter wrap without billions of transfers.
    with (usb / 'cdc.c').open('a', encoding='utf-8') as stream:
        stream.write('\nvoid test_fence_sequence(uint32_t n) { fence_serial=fence_done=n; }\n')
    (out / "configuration.h").write_text("", encoding="ascii")
    lifecycle = LIFECYCLE_PREFIX + "\n" + "\n".join(function(stack, name) for name in (
        "usb_session_generation", "usb_session_invalidate", "ClearUSBtoDefault", "usb_handle_setup", "usb_handle_StandardDeviceRequest"))
    serial = (FW / "core_system/base.c").read_text(encoding="utf-8").split("#if defined(BUSPIRATEV4)")[-1]
    lifecycle += "\n" + function(serial, "user_serial_wait_transmission_done") + "\n" + function(serial, "user_serial_transmit_done")
    lifecycle += "\n" + function((FW / "core_system/base.c").read_text(encoding="utf-8"), "bp_write_buffer")
    (usb / "lifecycle.c").write_text(lifecycle, encoding="ascii")
    return [str(usb / "cdc.c"), str(usb / "lifecycle.c")]


def main(case="all"):
    tests = HARNESS + TERMINAL + TX + OWNER + "\nint main(void) {"
    if case in ("all", "terminal"):
        tests += "test_terminal();"
    if case in ("all", "tx"):
        tests += "test_tx();"
    if case in ("all", "owner"):
        tests += "test_owner();"
    tests += "}\n"
    compile_fixture(tests, usb=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--case", choices=("all", "terminal", "tx", "owner"), default="all")
    main(parser.parse_args().case)
