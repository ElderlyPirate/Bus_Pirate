/* SPDX-License-Identifier: Apache-2.0
 * Production RTSP range/latch/readback code with native table/NVM stand-ins.
 * Does not simulate silicon timing, key sequences, or power interruption. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static unsigned int TBLPAG,NVMCON;
static struct { unsigned int WR,WREN,WRERR; } NVMCONbits;
static uint32_t memory[0x15600],latches[64],last;
static unsigned int commits,checks,corrupt;
#define CHECK(x) do { ++checks;assert(x); } while(0)
static uint32_t address(unsigned int offset) { return ((uint32_t)TBLPAG<<16)|(offset&65535); }
static unsigned int read_low(unsigned int offset) {
    uint32_t a=address(offset);return a==0xFF0000?0x1019:memory[a/2]&65535;
}
static unsigned int read_high(unsigned int offset) { return memory[address(offset)/2]>>16; }
static void write_low(unsigned int offset,unsigned int low) {
    last=address(offset);latches[(last/2)%64]=(latches[(last/2)%64]&0xFF0000)|(low&65535);
}
static void write_high(unsigned int offset,unsigned int high) {
    last=address(offset);latches[(last/2)%64]=(latches[(last/2)%64]&65535)|((uint32_t)(high&255)<<16);
}
static void program(void) {
    unsigned int i;++commits;
    if(NVMCON==0x4042) {
        for(i=0;i<512;++i)memory[(last&~1023UL)/2+i]=0xFFFFFF;
    } else {
        CHECK(NVMCON==0x4001);
        for(i=0;i<64;++i)memory[(last&~127UL)/2+i]&=latches[i];
        if(corrupt)memory[(last&~127UL)/2]^=1;
    }
    for(i=0;i<64;++i)latches[i]=0xFFFFFF;
    NVMCONbits.WREN=1;
}
#define __builtin_tblrdl read_low
#define __builtin_tblrdh read_high
#define __builtin_tblwtl write_low
#define __builtin_tblwth write_high
#define __builtin_write_NVM program
#define __builtin_disi(n) ((void)(n))
#define __attribute__(x)
#define TEST_XC_H
#include "../v4/flash.c"
int main(void) {
    uint8_t raw[256],readback[256];unsigned int i,before;
    for(i=0;i<sizeof(memory)/sizeof(memory[0]);++i)memory[i]=0xFFFFFF;
    for(i=0;i<64;++i)latches[i]=0xFFFFFF;
    CHECK(flash_target());
    for(i=0;i<256;++i)raw[i]=i%4==3?0:(uint8_t)(i+42);
    for(i=0;i<CONFIG_PAGE;i+=128) {
        if(i>=0x400 && i<APP_ADDRESS)continue;
        CHECK(flash_program(i,raw));CHECK(!NVMCONbits.WREN);
        flash_read(i,readback);CHECK(!memcmp(raw,readback,256));
    }
    before=commits;
    CHECK(!flash_program(1,raw));CHECK(!flash_program(0x400,raw));
    CHECK(!flash_program(0x1F80,raw));CHECK(!flash_program(CONFIG_PAGE,raw));
    CHECK(!flash_program(0xFFFFFFFFUL,raw));CHECK(!flash_erase(128));
    CHECK(!flash_erase(0x400));CHECK(!flash_erase(CONFIG_PAGE));
    CHECK(commits==before);
    CHECK(flash_erase(APP_ADDRESS));
    for(i=APP_ADDRESS/2;i<(APP_ADDRESS+1024)/2;++i)CHECK(memory[i]==0xFFFFFF);
    corrupt=1;CHECK(!flash_program(APP_ADDRESS,raw));corrupt=0;
    NVMCONbits.WRERR=1;CHECK(!flash_erase(APP_ADDRESS));CHECK(!NVMCONbits.WREN);
    memory[0x400/2]=0;flash_read(0x400,readback);
    for(i=0;i<256;++i)CHECK(readback[i]==(i%4==3?0:255));
    printf("production RTSP: %u checks passed\n",checks);return 0;
}
