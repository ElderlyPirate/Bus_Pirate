/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file cmsis_dap.h
 *
 * @brief CMSIS-DAP v2 personality entry and request framing.
 *
 * The USB transport is owned by usb_cmsis_dap.c.  This layer accumulates one
 * complete CMSIS-DAP request from a bulk packet, hands it to the DAP core and
 * sends the complete response back through the same endpoint pair.  The
 * personality is entered from the binary bitbang layer like AVRISP-MKII; it is
 * not a separate firmware image.
 */

#ifndef BP_CMSIS_DAP_H
#define BP_CMSIS_DAP_H

#include "base.h"

#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT

#include "dap_core.h"

/**
 * Response buffer size.
 *
 * One CMSIS-DAP response must fit in one 64-byte packet.  A longer response
 * would leave bytes queued on the IN endpoint while the host reads exactly the
 * negotiated packet size, desynchronising the next command.
 */
#define CMSIS_DAP_RESPONSE_SIZE 64

/**
 * @brief Enter and run the CMSIS-DAP personality.
 *
 * Called from binary_io.c after the BBIO1 entry byte 0x0A.  Switches the USB
 * link from CDC to the CMSIS-DAP bulk descriptors, initialises the DAP core
 * and serves requests.  The personality ends on a USB reset/deconfiguration,
 * the startup or idle budget, or the vendor exit command; it releases the SWD
 * pins, restores CDC and returns to the binary layer, which prints BBIO1.
 */
void cmsis_dap_enter(void);

#endif /* BP_ENABLE_CMSIS_DAP_SUPPORT */

#endif /* BP_CMSIS_DAP_H */
