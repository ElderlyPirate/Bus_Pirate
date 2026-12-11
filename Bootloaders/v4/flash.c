/* SPDX-License-Identifier: Apache-2.0; RTSP per local DS39897C 5.6.1. */
#include <xc.h>
#include "dfu.h"
const unsigned int version __attribute__((space(prog),address(0x1FF6)))=LOADER_VERSION;
static uint8_t commit(unsigned int op) {
    NVMCON=op;__builtin_disi(5);__builtin_write_NVM();
    while(NVMCONbits.WR){}
    NVMCONbits.WREN=0;return !NVMCONbits.WRERR;
}
uint8_t flash_target(void) {
    TBLPAG=0xFF;return __builtin_tblrdl(0)==0x1019;
}
uint8_t flash_erase(uint32_t address) {
    if((address&1023) || address>=CONFIG_PAGE || (address>=0x400 && address<APP_ADDRESS))return 0;
    TBLPAG=address>>16;__builtin_tblwtl(address,0xFFFF);return commit(0x4042);
}
void flash_read(uint32_t address,uint8_t *raw) {
    unsigned int i,offset=address,low,high;
    TBLPAG=address>>16;
    for(i=0;i<256;i+=4,offset+=2) {
        low=__builtin_tblrdl(offset);high=__builtin_tblrdh(offset);
        if(address>=0x400 && address<APP_ADDRESS)low=high=0xFFFF;
        raw[i]=low;raw[i+1]=low>>8;raw[i+2]=high;raw[i+3]=0;
    }
}
uint8_t flash_program(uint32_t address,const uint8_t *raw) {
    unsigned int i,offset=address,low;
    if((address&127) || address>=CONFIG_PAGE || (address>=0x400&&address<APP_ADDRESS))return 0;
    TBLPAG=address>>16;
    for(i=0;i<256;i+=4,offset+=2) {
        __builtin_tblwtl(offset,raw[i]|((unsigned int)raw[i+1]<<8));
        __builtin_tblwth(offset,raw[i+2]);
    }
    if(!commit(0x4001))return 0;
    offset=address;
    for(i=0;i<256;i+=4,offset+=2) {
        low=__builtin_tblrdl(offset);
        if((uint8_t)low!=raw[i] || (uint8_t)(low>>8)!=raw[i+1] ||
           (uint8_t)__builtin_tblrdh(offset)!=raw[i+2])return 0;
    }
    return 1;
}
