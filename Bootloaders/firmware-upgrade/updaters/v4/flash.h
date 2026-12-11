/* SPDX-License-Identifier: Apache-2.0
 *
 * Bus Pirate v4 legacy CDC/ds30/5.0 -> USB DFU 1.1 bootloader updater.
 *
 * This file is an independent implementation of the PIC24F RTSP described
 * in the device family reference manual.  It contains no ds30 loader code.
 */
#ifndef BP_UPGRADE_V4_FLASH_H
#define BP_UPGRADE_V4_FLASH_H

#include <stdint.h>

int nvm_erase_page(uint32_t address);
int nvm_program_row(uint32_t address, const uint16_t low[64],
                    const uint16_t upper[64]);
int nvm_verify_row(uint32_t address, const uint16_t low[64],
                   const uint16_t upper[64]);
int nvm_read_word(uint32_t address, uint16_t *low, uint8_t *upper);
int nvm_blank_word(uint32_t address);

#endif
