/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BP_UPGRADE_IMAGE_H
#define BP_UPGRADE_IMAGE_H

#include <stdint.h>
#include "image_meta.h"

uint16_t image_low_word(unsigned index);
uint16_t image_upper_word(unsigned index);
uint32_t image_crc32(void);

#endif
