/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_core.h
 *
 * @brief Thin transport-independent wrapper around the imported Free-DAP core.
 *
 * The USB bulk personality owns framing and calls dap_core_process() once for
 * each CMSIS-DAP request.  DAP_QueueCommands (0x7E) and DAP_ExecuteCommands
 * (0x7F) each carry one complete atomic block and return its
 * [0x7F, count, responses...] reply in the same call; no command state is
 * carried between packets.
 */

#ifndef BP_CMSIS_DAP_CORE_H
#define BP_CMSIS_DAP_CORE_H

#include <stdint.h>
#include <stdbool.h>

/** Maximum request packet accepted by the wrapper (DAP_CONFIG_PACKET_SIZE). */
#define DAP_CORE_REQUEST_MAX 64

/**
 * @brief Initialises the Free-DAP state and clears the command queue.
 *
 * @return 0 on success.
 */
int dap_core_init(void);

/**
 * @brief Processes one CMSIS-DAP request packet.
 *
 * @param[in] req the request bytes, starting with the command ID.
 * @param[in] req_len number of request bytes (1..DAP_CORE_REQUEST_MAX).
 * @param[out] resp buffer for the response bytes.
 * @param[in] resp_max capacity of @p resp in bytes.
 *
 * @return number of response bytes, 0 when the command has no response
 *         (DAP_TransferAbort, 0x07), or -1 on invalid arguments or a response
 *         that cannot be assembled.
 *
 * DAP_QueueCommands and DAP_ExecuteCommands return a
 * [0x7F, count, responses...] block.  The caller must provide a response
 * buffer large enough for the whole block.
 */
int dap_core_process(const uint8_t *req, int req_len, uint8_t *resp,
                     int resp_max);

/**
 * @brief Requests the personality to leave after the response is sent.
 *
 * The Bus Pirate vendor command [0x80, 0x00] sets this flag.  The personality
 * sends the [0x80, 0x00] reply and then restores CDC.
 */
bool dap_core_should_exit(void);

/**
 * @brief Releases the SWD pins after the personality ends.
 */
void dap_core_shutdown(void);

#endif /* !BP_CMSIS_DAP_CORE_H */
