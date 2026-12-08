/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_queue.h
 *
 * @brief CMSIS-DAP v2.1 atomic command support for the Free-DAP wrapper.
 *
 * Free-DAP implements neither 0x7E (DAP_QueueCommands) nor 0x7F
 * (DAP_ExecuteCommands).  This module adds both without editing the imported
 * dap.c/dap.h.  Request boundaries are derived from the CMSIS-DAP command
 * definitions, so each command is handed to dap_process_request() with exactly
 * its own bytes.
 *
 * Both requests carry a complete atomic block in one packet:
 *
 *     request:  [0x7E or 0x7F, NumCmd, command requests...]
 *     response: [0x7F, NumCmd, command responses...]
 *
 * There is no command state between USB packets.  The transport sends one
 * response for each request packet, so a queued block is executed and answered
 * immediately; the host pipelines the 0x7E packets and reads the responses in
 * the same order.
 */

#ifndef BP_CMSIS_DAP_QUEUE_H
#define BP_CMSIS_DAP_QUEUE_H

#include <stdint.h>

/** Deepest DAP_ExecuteCommands nesting accepted inside an atomic block. */
#define DAP_QUEUE_MAX_DEPTH 2

/**
 * @brief Returns the request length of one CMSIS-DAP command in @p req.
 *
 * The returned length includes the command ID.  Zero means the command is
 * truncated or cannot be delimited; one means a one-byte/unknown command.
 */
int dap_expected_request_length(const uint8_t *req, int avail);

/**
 * @brief Handles one DAP_QueueCommands (0x7E) or DAP_ExecuteCommands (0x7F)
 *        packet.
 *
 * The two requests have the same packet layout and the same response layout;
 * the response always starts with 0x7F.
 *
 * @return response length, or -1 when the response cannot be assembled.
 */
int dap_queue_handle_block(const uint8_t *req, int req_len, uint8_t *resp,
                           int resp_max);

#endif /* !BP_CMSIS_DAP_QUEUE_H */
