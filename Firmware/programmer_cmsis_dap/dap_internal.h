/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_internal.h
 *
 * @brief Bus Pirate-side command shim shared by dap_core.c and dap_queue.c.
 *
 * This header is private to the CMSIS-DAP implementation.  It is not part of
 * the two-function public interface in dap_core.h.
 */

#ifndef BP_CMSIS_DAP_INTERNAL_H
#define BP_CMSIS_DAP_INTERNAL_H

#include <stdint.h>

/**
 * @brief Processes one mutable CMSIS-DAP command with the v4 workarounds.
 *
 * Handles DAP_Delay and DAP_SWJ_Pins with the Bus Pirate millisecond delay,
 * scales DAP_SWJ_Clock for the 16-bit XC16 int, and adds the atomic-command
 * capability to DAP_Info before delegating to dap_process_request().
 */
int dap_internal_process_one(uint8_t *req, int req_len, uint8_t *resp,
                             int resp_max);

#endif /* !BP_CMSIS_DAP_INTERNAL_H */
