/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Bus Pirate v3 legacy ds30/5.0 -> P24QP/AN1157 bootloader updater.
 *
 * This file is part of a combined work that embeds the V3 P24QP loader
 * image.  The loader retains GPL-3.0-or-later provenance (see
 * ../../../../v3/COPYING.txt and ../../../../NOTICE).  The updater must
 * therefore be distributed under GPL-3.0-or-later as a whole.
 *
 * The flash sequence below is an independent implementation of the
 * PIC24F RTSP documented in the device family reference manual.  It does
 * not contain ds30 loader source.
 */
#ifndef BP_UPGRADE_FLASH_H
#define BP_UPGRADE_FLASH_H

#include <stdint.h>

int nvm_erase_page(uint32_t address);
int nvm_program_row(uint32_t address, const uint16_t low[64],
                    const uint16_t upper[64]);
int nvm_verify_row(uint32_t address, const uint16_t low[64],
                   const uint16_t upper[64]);
int nvm_read_word(uint32_t address, uint16_t *low, uint8_t *upper);
int nvm_blank_word(uint32_t address);

#endif
