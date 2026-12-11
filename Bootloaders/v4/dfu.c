/* SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 * USB DFU 1.1 sections 6/A. No CDC, ds30 or DfuSe transport exists.
 */
#include <string.h>
#include "dfu.h"
enum { DFU_IDLE=2, DFU_SYNC=3, DFU_BUSY=4, DFU_DOWNLOAD=5, DFU_MSYNC=6, DFU_MANIFEST=7, DFU_UPLOAD=9, DFU_ERROR=10 };
static uint8_t state=DFU_IDLE, status, job, manifested, job_ready, detach_pending;
/* CLRSTATUS/ABORT must not bless a partially programmed entry row. */
static uint8_t application_invalidated;
static uint16_t next, block, rows;
static uint32_t crc, wanted;
static uint8_t data[DFU_TRANSFER], entry[DFU_TRANSFER], reply[6];
uint8_t dfu_restart;
static uint32_t dword(const uint8_t *p) {
    return (uint32_t)usb_word(p)|((uint32_t)usb_word(p+2)<<16);
}
static void fail(uint8_t error) { status=error;state=DFU_ERROR;job=job_ready=detach_pending=0; }
void dfu_control_error(void) { if(state!=DFU_ERROR)fail(15); }
void dfu_status_complete(void) { if(job)job_ready=1; }
void dfu_cancel_detach(void) { detach_pending=0; }
void dfu_detach_complete(void) {
    if(detach_pending) { detach_pending=0;dfu_restart=1; }
}
static uint32_t update(uint32_t sum,const uint8_t *p) {
    unsigned int i,b;
    for(i=0;i<DFU_TRANSFER;++i) {
        sum^=p[i];
        for(b=0;b<8;++b)sum=(sum>>1)^((sum&1)?0xEDB88320UL:0);
    }
    return sum;
}
void dfu_reset(void) { state=DFU_IDLE;status=job=job_ready=detach_pending=0;next=rows=0; }
void dfu_bus_reset(void) {
    if(manifested)dfu_restart=1;
    dfu_reset();
}
uint8_t dfu_setup(const uint8_t *s) {
    uint16_t value=usb_word(s+2),length=usb_word(s+6);
    if(usb_word(s+4))return 0;
    if(state==DFU_BUSY || state==DFU_MANIFEST) { fail(15);return 0; }
    if(s[0]==0x21 && s[1]==0 && !length && (state==DFU_IDLE||state==DFU_UPLOAD)) {
        /* dfu-util -R sends DETACH in DFU mode before its USB reset.
         * Leave only after the control status ACK, without requiring that reset. */
        if(application_invalidated) { fail(9);return 0; }
        flash_read(APP_ADDRESS,data);
        if(data[0]==255 && data[1]==255 && data[2]==255) { fail(9);return 0; }
        detach_pending=1;usb_reply(0,0,0);return 1;
    }
    if(s[0]==0xA1 && s[1]==3 && !value && length==6) {
        if(state==DFU_SYNC) { state=DFU_BUSY;job=1; }
        else if(state==DFU_MSYNC) {
            if(manifested)state=DFU_IDLE;
            else { state=DFU_MANIFEST;job=2; }
        }
        reply[0]=status;reply[1]=(state==DFU_BUSY||state==DFU_MANIFEST)?50:0;
        reply[2]=reply[3]=0;reply[4]=state;reply[5]=0;
        usb_reply(reply,6,6);return 1;
    }
    if(s[0]==0xA1 && s[1]==5 && !value && length==1) {
        usb_reply(&state,1,1);return 1;
    }
    if(s[0]==0x21 && s[1]==4 && !value && !length && state==DFU_ERROR) {
        dfu_reset();usb_reply(0,0,0);return 1;
    }
    if(s[0]==0x21 && s[1]==6 && !value && !length &&
       (state==DFU_IDLE||state==DFU_SYNC||state==DFU_DOWNLOAD||state==DFU_UPLOAD)) {
        dfu_reset();usb_reply(0,0,0);return 1;
    }
    if(s[0]==0x21 && s[1]==1 && length<=DFU_TRANSFER && (state==DFU_IDLE||state==DFU_DOWNLOAD)) {
        if(value!=next) { fail(8);return 0; }
        if(!length) {
            if(state!=DFU_DOWNLOAD || next!=rows+1 || crc!=~wanted) { fail(7);return 0; }
            state=DFU_MSYNC;usb_reply(0,0,0);return 1;
        }
        if(length!=DFU_TRANSFER) { fail(8);return 0; }
        block=value;usb_receive(data,length);return 1;
    }
    if(s[0]==0xA1 && s[1]==2 && length==DFU_TRANSFER && (state==DFU_IDLE||state==DFU_UPLOAD)) {
        if(state==DFU_IDLE)next=0;
        if(value!=next) { fail(8);return 0; }
        if(value>=IMAGE_ROWS) { state=DFU_IDLE;next=0;usb_reply(data,0,length); }
        else {
            flash_read((uint32_t)value*128,data);
            state=DFU_UPLOAD;++next;usb_reply(data,DFU_TRANSFER,length);
        }
        return 1;
    }
    fail(15);return 0;
}
void dfu_received(void) { state=DFU_SYNC; }
void dfu_poll(void) {
    uint16_t i;
    uint32_t address;
    /* A GETSTATUS reply alone is not permission to stall the CPU for NVM.
     * Wait for its OUT status ACK, then leave EP0 buffers untouched. */
    if(!job || !job_ready || !usb_control_idle())return;
    job_ready=0;
    if(job==2) {
        job=0;
        if(!flash_program(APP_ADDRESS,entry)) { fail(7);return; }
        manifested=1;application_invalidated=0;state=DFU_MSYNC;next=0;return;
    }
    job=0;
    if(!block) {
        if(memcmp(data,"BP4D",4) || usb_word(data+12)!=0x1019 || !flash_target()) { fail(1);return; }
        rows=usb_word(data+4);
        if(rows<65 || rows>IMAGE_ROWS || usb_word(data+6)!=256) { fail(2);return; }
        for(i=14;i<256;++i)if(data[i]!=255) { fail(2);return; }
        wanted=dword(data+8);crc=0xFFFFFFFFUL;manifested=0;
        /* Invalidate the application before accepting any vectors or rows. */
        application_invalidated=1;
        if(!flash_erase(APP_ADDRESS)) { fail(4);return; }
    } else {
        if(block>rows) { fail(8);return; }
        for(i=3;i<256;i+=4)if(data[i]) { fail(2);return; }
        address=(uint32_t)(block-1)*128;
        crc=update(crc,data);
        if(address>=0x400 && address<APP_ADDRESS) {
            for(i=0;i<256;++i)if(data[i]!=(i%4==3?0:255)) { fail(8);return; }
        } else if(address==APP_ADDRESS) {
            if(data[0]==255 && data[1]==255 && data[2]==255) { fail(10);return; }
            memcpy(entry,data,256);
        }
        else {
            if(!address && memcmp(data,"\x00\x04\x04\x00\x00\x00\x00\x00",8)) { fail(2);return; }
            if(!(address&1023) && !flash_erase(address)) { fail(4);return; }
            if(!flash_program(address,data)) { fail(7);return; }
        }
    }
    ++next;state=DFU_DOWNLOAD;
}
