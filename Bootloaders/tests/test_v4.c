/* SPDX-License-Identifier: Apache-2.0
 * Execute production DFU and EP0 state machines, not a second DFU model. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../v4/usb_stack.c"
#include "../v4/dfu.c"
static uint8_t memory[0x55000];
static unsigned int erases,writes,checks;
static uint8_t supported=1,broken=0;
#define CHECK(x) do { ++checks;assert(x); } while(0)
uint8_t flash_target(void) { return supported; }
uint8_t flash_erase(uint32_t address) {
    CHECK(!(address&1023) && address<CONFIG_PAGE && !(address>=0x400 && address<APP_ADDRESS));
    ++erases;memset(memory+address*2,255,2048);return !broken;
}
uint8_t flash_program(uint32_t address,const uint8_t *raw) {
    unsigned int i;
    CHECK(!(address&127) && address<CONFIG_PAGE && !(address>=0x400 && address<APP_ADDRESS));
    ++writes;
    for(i=0;i<256;++i)memory[address*2+i]&=raw[i];
    return !broken;
}
void flash_read(uint32_t address,uint8_t *raw) {
    unsigned int i;
    memcpy(raw,memory+address*2,256);
    if(address>=0x400 && address<APP_ADDRESS)memset(raw,255,256);
    for(i=3;i<256;i+=4)raw[i]=0;
}
static void setup_request(uint8_t type,uint8_t code,uint16_t value,uint16_t index,uint16_t length) {
    uint8_t s[8]={type,code,value,value>>8,index,index>>8,length,length>>8};
    memcpy(ep0_out,s,8);usb_bdt[0].BDCNT=8;usb_bdt[0].BDSTAT=0x34;transaction(0);
}
static void in_done(void) { usb_bdt[1].BDSTAT=(usb_bdt[1].BDSTAT&DTS)|0x24;transaction(8); }
static void out_packet(const uint8_t *p,uint8_t length) {
    if(length)memcpy(ep0_out,p,length);
    usb_bdt[0].BDCNT=length;usb_bdt[0].BDSTAT=(usb_bdt[0].BDSTAT&DTS)|4;transaction(0);
}
static void finish(void) {
    while(usb_bdt[1].BDSTAT&UOWN)in_done();
    if(phase==STATUS_OUT)out_packet(0,0);
}
static void configure(void) {
    reset();setup_request(0,5,7,0,0);in_done();CHECK(U1ADDR==7);
    setup_request(0,9,1,0,0);in_done();CHECK(usb_configured());
}
static void block_data(uint16_t block,const uint8_t *raw) {
    unsigned int i,before=erases+writes;
    setup_request(0x21,1,block,0,256);CHECK(phase==DATA_OUT);
    for(i=0;i<256;i+=64)out_packet(raw+i,64);
    CHECK(state==DFU_SYNC);dfu_poll();CHECK(erases+writes==before);
    in_done();
    setup_request(0xA1,3,0,0,6);CHECK(ep0_in[4]==DFU_BUSY);
    dfu_poll();CHECK(erases+writes==before); /* Status not acknowledged yet. */
    finish();dfu_poll();
}
static void clear_error(void) {
    setup_request(0x21,4,0,0,0);finish();CHECK(state==DFU_IDLE && !status);
}
static void blank(uint8_t *p) {
    unsigned int i;memset(p,255,256);for(i=3;i<256;i+=4)p[i]=0;
}
static void corpus(uint8_t rows[65][256],uint8_t *header) {
    uint32_t sum=0xFFFFFFFFUL;unsigned int i;
    for(i=0;i<65;++i)blank(rows[i]);
    memcpy(rows[0],"\x00\x04\x04\x00\x00\x00\x00\x00",8);
    rows[64][0]=0;rows[64][1]=0x20;rows[64][2]=0x04;
    for(i=0;i<65;++i)sum=update(sum,rows[i]);
    memset(header,255,256);memcpy(header,"BP4D",4);
    header[4]=65;header[5]=0;header[6]=0;header[7]=1;
    sum=~sum;
    for(i=0;i<4;++i)header[8+i]=sum>>(8*i);
    header[12]=0x19;header[13]=0x10;
}
static void manifest(uint16_t count) {
    setup_request(0x21,1,count+1,0,0);in_done();CHECK(state==DFU_MSYNC);
    setup_request(0xA1,3,0,0,6);CHECK(ep0_in[4]==DFU_MANIFEST);finish();dfu_poll();
    CHECK(state==DFU_MSYNC);
    setup_request(0xA1,3,0,0,6);CHECK(ep0_in[4]==DFU_IDLE);finish();
}
static void fixture(const char *path) {
    FILE *f=fopen(path,"rb");uint8_t header[256],raw[256],actual[256];unsigned int i,count;
    CHECK(f && fread(header,1,256,f)==256);count=usb_word(header+4);
    memset(memory,255,sizeof(memory));configure();block_data(0,header);
    for(i=1;i<=count;++i) {
        CHECK(fread(raw,1,256,f)==256);block_data(i,raw);CHECK(state==DFU_DOWNLOAD);
    }
    manifest(count);CHECK(!fseek(f,256,SEEK_SET));
    for(i=0;i<count;++i) {
        CHECK(fread(raw,1,256,f)==256);flash_read((uint32_t)i*128,actual);
        CHECK(!memcmp(raw,actual,256));
    }
    fclose(f);printf("host capsule/production DFU: %u rows; %u checks passed\n",count,checks);
}
int main(int argc,char **argv) {
    static uint8_t rows[65][256],header[256];unsigned int i,n,before;
    if(argc==2) { fixture(argv[1]);return 0; }
    memset(memory,255,sizeof(memory));memset(memory+0x800,0x42,0x3800);
    configure();
    CHECK(sizeof(dfu_config_descriptor)==27 && dfu_config_descriptor[13]==0);
    CHECK(dfu_config_descriptor[14]==0xFE && dfu_config_descriptor[15]==1 && dfu_config_descriptor[16]==2);
    for(i=1;i<256;++i) {
        setup_request(0x80,6,0x200|i,0,255);CHECK(phase==STALLED);
        setup_request(0x80,6,0x300|i,0x409,255);
        if(i>=4)CHECK(phase==STALLED);
    }
    for(i=1;i<256;++i) {
        setup_request(0xA1,3,0,i,6);CHECK(phase==STALLED);
    }
    dfu_reset();
    setup_request(0x80,6,0x03EE,0,255);CHECK(ep0_in[0]==18);finish();
    setup_request(0xC0,0x20,0,4,255);CHECK(ep0_in[0]==40);finish();
    setup_request(0xC0,0x20,0,5,255);CHECK(ep0_in[0]==142);finish();
    corpus(rows,header);
    before=erases+writes;
    setup_request(0x21,1,0,0,256);out_packet(header,64);
    setup_request(0xA1,3,0,0,6);finish();dfu_poll();
    CHECK(erases+writes==before && state==DFU_ERROR);clear_error();
    setup_request(0x21,1,0,0,256);out_packet(header,63);
    CHECK(phase==STALLED && state==DFU_ERROR);clear_error();
    for(i=0;i<7;++i) {
        uint8_t bad[256];memcpy(bad,header,256);
        if(i==0)bad[0]^=1;
        if(i==1)bad[4]=64;
        if(i==2) { bad[4]=0xFF;bad[5]=0xFF; }
        if(i==3)bad[6]=1;
        if(i==4)bad[12]^=1;
        if(i==5)bad[14]=0;
        if(i==6)bad[255]=0;
        before=erases+writes;block_data(0,bad);
        CHECK(state==DFU_ERROR && erases+writes==before);clear_error();
    }
    /* A canceled status stage cannot release a deferred erase. */
    setup_request(0x21,1,0,0,256);
    for(i=0;i<256;i+=64)out_packet(header+i,64);
    in_done();setup_request(0xA1,3,0,0,6);before=erases+writes;
    out_packet(0,0);dfu_poll();CHECK(state==DFU_ERROR && erases+writes==before);clear_error();
    setup_request(0x21,1,0,0,256);
    for(i=0;i<256;i+=64)out_packet(header+i,64);
    in_done();setup_request(0xA1,3,0,0,6);
    setup_request(0x21,6,0,0,0);dfu_poll();
    CHECK(state==DFU_ERROR && erases+writes==before);clear_error();
    setup_request(0x21,1,0,0,256);out_packet(header,64);
    for(i=0;i<5;++i) { TMR1=(TMR1+50000)&65535;usb_handler(); }
    CHECK(state==DFU_ERROR && phase==STALLED && erases+writes==before);clear_error();
    setup_request(0x21,1,0,0,256);out_packet(header,64);
    dfu_bus_reset();reset();dfu_poll();CHECK(!dfu_restart && erases+writes==before);configure();
    setup_request(0x21,1,0,0,256);usb_bdt[0].BDCNT=65;usb_bdt[0].BDSTAT=4;transaction(0);
    CHECK(state==DFU_ERROR && phase==STALLED);clear_error();
    supported=0;block_data(0,header);CHECK(state==DFU_ERROR && !erases);clear_error();supported=1;
    block_data(0,header);CHECK(state==DFU_DOWNLOAD && erases==1);
    for(i=1;i<=65;++i) { block_data(i,rows[i-1]);CHECK(state==DFU_DOWNLOAD); }
    CHECK(memory[0x4000]==255); /* Entry is not programmed before manifest. */
    for(i=0x800;i<0x4000;++i)CHECK(memory[i]==0x42); /* Loader is untouched. */
    setup_request(0x21,1,66,0,0);in_done();CHECK(state==DFU_MSYNC);
    setup_request(0xA1,3,0,0,6);CHECK(ep0_in[4]==DFU_MANIFEST);finish();dfu_poll();
    CHECK(state==DFU_MSYNC && memory[0x4000]==0);
    setup_request(0xA1,3,0,0,6);CHECK(ep0_in[4]==DFU_IDLE);finish();
    for(i=0;i<65;++i) {
        setup_request(0xA1,2,i,0,256);CHECK(state==DFU_UPLOAD);
        n=0;
        while(usb_bdt[1].BDSTAT&UOWN) {
            if(i<8 || i>=64)CHECK(!memcmp(ep0_in,rows[i]+n,usb_bdt[1].BDCNT));
            n+=usb_bdt[1].BDCNT;in_done();
        }
        CHECK(n==256);out_packet(0,0);
    }
    setup_request(0x21,6,0,0,0);finish();CHECK(state==DFU_IDLE);
    dfu_bus_reset();CHECK(dfu_restart);
    dfu_restart=0;manifested=0;configure();
    header[8]^=1;block_data(0,header);
    for(i=1;i<=65;++i)block_data(i,rows[i-1]);
    setup_request(0x21,1,66,0,0);CHECK(state==DFU_ERROR && memory[0x4000]==255);clear_error();
    before=writes;setup_request(0x21,1,1,0,256);CHECK(phase==STALLED && writes==before);clear_error();
    broken=1;block_data(0,header);CHECK(state==DFU_ERROR);broken=0;clear_error();
    corpus(rows,header);block_data(0,header);
    rows[0][3]=255;before=writes;block_data(1,rows[0]);
    CHECK(state==DFU_ERROR && writes==before);clear_error();
    corpus(rows,header);block_data(0,header);
    for(i=1;i<=8;++i)block_data(i,rows[i-1]);
    rows[8][0]=0;before=erases+writes;block_data(9,rows[8]);
    CHECK(state==DFU_ERROR && erases+writes==before);clear_error();
    corpus(rows,header);block_data(0,header);
    for(i=1;i<=64;++i)block_data(i,rows[i-1]);
    blank(rows[64]);block_data(65,rows[64]);
    CHECK(state==DFU_ERROR && memory[0x4000]==255);clear_error();
    setup_request(0xA1,2,0,0,256);finish();
    setup_request(0xA1,2,2,0,256);CHECK(state==DFU_ERROR);clear_error();
    /* Upload ends with a standard short (zero-byte) transfer. */
    for(i=0;i<=IMAGE_ROWS;++i) {
        setup_request(0xA1,2,i,0,256);
        CHECK(usb_bdt[1].BDCNT==(i==IMAGE_ROWS?0:64));finish();
    }
    CHECK(state==DFU_IDLE);
    printf("production EP0/DFU: %u checks passed\n",checks);return 0;
}
