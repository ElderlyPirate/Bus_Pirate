/* SPDX-License-Identifier: Apache-2.0
 *
 * Independent PIC24F RTSP helpers for the V4 legacy-bootloader updater.
 */
#include <xc.h>
#include "flash.h"

#define NVMCON_ERASE_PAGE 0x4042u
#define NVMCON_WRITE_ROW  0x4001u

static int nvm_commit(uint16_t command)
{
    NVMCON = command;
    asm volatile ("disi #5");
    NVMKEY = 0x55;
    NVMKEY = 0xAA;
    NVMCONbits.WR = 1;
    asm volatile ("nop\n\t nop");
    while (NVMCONbits.WR) {
    }
    NVMCONbits.WREN = 0;
    return NVMCONbits.WRERR == 0;
}

int nvm_erase_page(uint32_t address)
{
    if ((address & 0x3FFu) != 0 ||
        (address != 0 && !(address >= 0x0400u && address <= 0x2000u))) {
        return 0;
    }
    TBLPAG = (uint16_t)(address >> 16);
    __builtin_tblwtl((uint16_t)address, 0xFFFF);
    return nvm_commit(NVMCON_ERASE_PAGE);
}

int nvm_program_row(uint32_t address, const uint16_t low[64],
                    const uint16_t upper[64])
{
    unsigned index;
    uint16_t offset;

    if ((address & 0x7Fu) != 0 ||
        (address != 0 && !(address >= 0x0400u && address < 0x2000u))) {
        return 0;
    }
    for (index = 0; index < 64; ++index) {
        if (upper[index] > 0xFFu) {
            return 0;
        }
    }
    TBLPAG = (uint16_t)(address >> 16);
    offset = (uint16_t)address;
    for (index = 0; index < 64; ++index) {
        __builtin_tblwtl(offset, low[index]);
        __builtin_tblwth(offset, upper[index]);
        offset = (uint16_t)(offset + 2);
    }
    return nvm_commit(NVMCON_WRITE_ROW);
}

int nvm_read_word(uint32_t address, uint16_t *low, uint8_t *upper)
{
    TBLPAG = (uint16_t)(address >> 16);
    *low = __builtin_tblrdl((uint16_t)address);
    *upper = (uint8_t)__builtin_tblrdh((uint16_t)address);
    return 1;
}

int nvm_blank_word(uint32_t address)
{
    uint16_t low;
    uint8_t upper;
    nvm_read_word(address, &low, &upper);
    return low == 0xFFFFu && upper == 0xFFu;
}

int nvm_verify_row(uint32_t address, const uint16_t low[64],
                   const uint16_t upper[64])
{
    unsigned index;
    uint32_t word = address;

    for (index = 0; index < 64; ++index, word += 2) {
        uint16_t actual_low;
        uint8_t actual_upper;
        nvm_read_word(word, &actual_low, &actual_upper);
        if (actual_low != low[index] || actual_upper != (uint8_t)upper[index]) {
            return 0;
        }
    }
    return 1;
}
