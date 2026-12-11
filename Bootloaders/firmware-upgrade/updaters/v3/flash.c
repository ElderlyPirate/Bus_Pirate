/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Independent PIC24F RTSP helpers for the V3 legacy-bootloader updater.
 * The unlock sequence, page erase, row program and readback are written
 * from the PIC24F family reference manual, not from ds30 loader source.
 */
#include <xc.h>
#include "flash.h"

#define NVMCON_ERASE_PAGE 0x4042u
#define NVMCON_WRITE_ROW  0x4001u

static int commit(uint16_t operation)
{
    NVMCON = operation;
    asm volatile ("disi #5");
    NVMKEY = 0x55;
    NVMKEY = 0xAA;
    NVMCONbits.WR = 1;
    asm volatile ("nop\n\t nop");
    while (NVMCONbits.WR) {
        /* self-timed */
    }
    NVMCONbits.WREN = 0;
    return NVMCONbits.WRERR == 0;
}

int nvm_erase_page(uint32_t address)
{
    if ((address & 0x3FFu) != 0 ||
        (address != 0 && address != 0xA400u && address != 0xA800u)) {
        return 0;
    }
    TBLPAG = (uint16_t)(address >> 16);
    __builtin_tblwtl((uint16_t)address, 0xFFFF);
    return commit(NVMCON_ERASE_PAGE);
}

int nvm_program_row(uint32_t address, const uint16_t low[64],
                    const uint16_t upper[64])
{
    unsigned i;
    uint16_t offset;

    if ((address & 0x7Fu) != 0 ||
        (address != 0 && !(address >= 0xA800u && address < 0xAC00u))) {
        return 0;
    }
    for (i = 0; i < 64; ++i) {
        if (upper[i] > 0xFFu) {
            return 0;
        }
    }
    TBLPAG = (uint16_t)(address >> 16);
    offset = (uint16_t)address;
    for (i = 0; i < 64; ++i) {
        __builtin_tblwtl(offset, low[i]);
        __builtin_tblwth(offset, upper[i]);
        offset = (uint16_t)(offset + 2);
    }
    return commit(NVMCON_WRITE_ROW);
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
    unsigned i;
    uint32_t word = address;

    for (i = 0; i < 64; ++i, word += 2) {
        uint16_t actual_low;
        uint8_t actual_upper;
        nvm_read_word(word, &actual_low, &actual_upper);
        if (actual_low != low[i] || actual_upper != (uint8_t)upper[i]) {
            return 0;
        }
    }
    return 1;
}
