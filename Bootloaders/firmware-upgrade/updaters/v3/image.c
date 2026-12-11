/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Embedded V3 P24QP loader accessors and CRC.  The image arrays are
 * generated at build time by tools/make_image.py and placed at the fixed
 * addresses below by image_data.c.  They are read with table reads so the
 * updater does not depend on PSV window placement.
 */
#include <xc.h>
#include <stdint.h>
#include "image.h"

/* These addresses are part of the build contract and are repeated in the
 * generated image_data.c.  Keep them below 0x10000 so TBLPAG stays zero. */
#define IMAGE_LOW_ADDR   0x9000u
#define IMAGE_UPPER_ADDR 0x9800u

uint16_t image_low_word(unsigned index)
{
    return __builtin_tblrdl((uint16_t)(IMAGE_LOW_ADDR + 2u * index));
}

uint16_t image_upper_word(unsigned index)
{
    return __builtin_tblrdl((uint16_t)(IMAGE_UPPER_ADDR + 2u * index)) & 0xFFu;
}

uint32_t image_crc32(void)
{
    uint32_t crc = 0xFFFFFFFFu;
    unsigned i;

    for (i = 0; i < LOADER_IMAGE_WORDS; ++i) {
        uint32_t word = (uint32_t)image_low_word(i)
                      | ((uint32_t)image_upper_word(i) << 16);
        unsigned byte;
        for (byte = 0; byte < 3; ++byte) {
            unsigned bit;
            crc ^= (word >> (8u * byte)) & 0xFFu;
            for (bit = 0; bit < 8; ++bit) {
                crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
            }
        }
    }
    return crc ^ 0xFFFFFFFFu;
}
