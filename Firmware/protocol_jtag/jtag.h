/*
 * This file is part of the Bus Pirate project (buspirate.com).
 *
 * Originally written by hackaday.com <legal@hackaday.com>
 *
 * To the extent possible under law, hackaday.com <legal@hackaday.com> has
 * waived all copyright and related or neighboring rights to Bus Pirate. This
 * work is published from United States.
 *
 * For details see: http://creativecommons.org/publicdomain/zero/1.0/.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.
 */

/*
 * Copyright (c) 2026 Bus Pirate contributors (#227 additions only).
 * Original #227 changes only: Apache-2.0; see ../../LICENSES/Apache-2.0.txt and NOTICE.
 * Scope: the #227 JTAG interface declarations only; inherited code remains CC0.
 * Boundary: core 5c1c42642be7b06d651f4cb26c485033dac284f7; all inherited
 * portions retain their existing terms.
 */

#ifndef BP_JTAG_H
#define BP_JTAG_H

#include "configuration.h"

#ifdef BP_ENABLE_JTAG_SUPPORT

#define JTAGTDI_TRIS BP_MOSI_DIR
#define JTAGTCK_TRIS BP_CLK_DIR
#define JTAGTDO_TRIS BP_MISO_DIR
#define JTAGTMS_TRIS BP_CS_DIR

#define JTAGTDI BP_MOSI
#define JTAGTCK BP_CLK
#define JTAGTDO BP_MISO
#define JTAGTMS BP_CS

void jtag(void);

#endif /* BP_ENABLE_JTAG_SUPPORT */

#endif /* !BP_JTAG_H */
