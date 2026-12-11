/* SPDX-License-Identifier: Apache-2.0
 *
 * Embedded V4 DFU loader accessors and CRC.  The generated arrays are
 * placed at fixed program addresses by image_data.c and read with table
 * reads so PSV placement cannot change the result.
 */
#include <xc.h>
#include <stdint.h>
#include "image.h"

#define IMAGE_LOW_ADDR   LOADER_ARRAY_LOW_ADDRESS
#define IMAGE_UPPER_ADDR LOADER_ARRAY_UPPER_ADDRESS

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
    unsigned index;

    for (index = 0; index < LOADER_IMAGE_WORDS; ++index) {
        uint32_t word = (uint32_t)image_low_word(index)
                      | ((uint32_t)image_upper_word(index) << 16);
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
