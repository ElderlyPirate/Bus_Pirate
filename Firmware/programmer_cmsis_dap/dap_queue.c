/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_queue.c
 *
 * @brief CMSIS-DAP v2.1 DAP_QueueCommands and DAP_ExecuteCommands support.
 *
 * Free-DAP exposes one request/one response processing without request-length
 * reporting.  Atomic commands concatenate several CMSIS-DAP requests, so this
 * module derives each request's length from the command definitions before
 * dispatching each slice through dap_internal_process_one().
 */

#include "base.h"

#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT

#include <string.h>

#include "dap_internal.h"
#include "dap_queue.h"

/*- Definitions -------------------------------------------------------------*/

enum {
  DAP_CMD_INFO = 0x00,
  DAP_CMD_HOST_STATUS = 0x01,
  DAP_CMD_CONNECT = 0x02,
  DAP_CMD_DISCONNECT = 0x03,
  DAP_CMD_TRANSFER_CONFIGURE = 0x04,
  DAP_CMD_TRANSFER = 0x05,
  DAP_CMD_TRANSFER_BLOCK = 0x06,
  DAP_CMD_TRANSFER_ABORT = 0x07,
  DAP_CMD_WRITE_ABORT = 0x08,
  DAP_CMD_DELAY = 0x09,
  DAP_CMD_RESET_TARGET = 0x0A,
  DAP_CMD_SWJ_PINS = 0x10,
  DAP_CMD_SWJ_CLOCK = 0x11,
  DAP_CMD_SWJ_SEQUENCE = 0x12,
  DAP_CMD_SWD_CONFIGURE = 0x13,
  DAP_CMD_JTAG_SEQUENCE = 0x14,
  DAP_CMD_JTAG_CONFIGURE = 0x15,
  DAP_CMD_JTAG_IDCODE = 0x16,
  DAP_CMD_SWO_TRANSPORT = 0x17,
  DAP_CMD_SWO_MODE = 0x18,
  DAP_CMD_SWO_BAUDRATE = 0x19,
  DAP_CMD_SWO_CONTROL = 0x1A,
  DAP_CMD_SWO_STATUS = 0x1B,
  DAP_CMD_SWO_DATA = 0x1C,
  DAP_CMD_SWD_SEQUENCE = 0x1D,
  DAP_CMD_SWO_EXTENDED_STATUS = 0x1E,
  DAP_CMD_QUEUE = 0x7E,
  DAP_CMD_EXECUTE = 0x7F,
};

enum {
  DAP_TRANSFER_RNW = 1 << 1,
  DAP_TRANSFER_MATCH_VALUE = 1 << 4,
  DAP_SWD_SEQUENCE_COUNT = 0x3F,
  DAP_SWD_SEQUENCE_DIN = 0x80,
  DAP_JTAG_SEQUENCE_COUNT = 0x3F,
};

/*- Request framing ---------------------------------------------------------*/

/**
 * @brief Returns the total request length of one CMSIS-DAP command.
 *
 * The returned length includes the command ID.  Zero means that the command
 * cannot be delimited in the available bytes (truncated, nested too deeply, or
 * DAP_QueueCommands inside an atomic block).
 */
static int dap_queue_request_length(const uint8_t *req, int avail, int depth) {
  int count;
  int total;
  int info;
  int size;

  if (avail < 1) {
    return 0;
  }

  switch (req[0]) {
  case DAP_CMD_INFO:
  case DAP_CMD_CONNECT:
  case DAP_CMD_SWD_CONFIGURE:
  case DAP_CMD_JTAG_IDCODE:
  case DAP_CMD_SWO_TRANSPORT:
  case DAP_CMD_SWO_MODE:
  case DAP_CMD_SWO_CONTROL:
  case DAP_CMD_SWO_EXTENDED_STATUS:
    return 2;

  case DAP_CMD_HOST_STATUS:
  case DAP_CMD_DELAY:
    return 3;

  case DAP_CMD_DISCONNECT:
  case DAP_CMD_TRANSFER_ABORT:
  case DAP_CMD_RESET_TARGET:
  case DAP_CMD_SWO_STATUS:
    return 1;

  case DAP_CMD_TRANSFER_CONFIGURE:
    return 6;

  case DAP_CMD_WRITE_ABORT:
    return 6;

  case DAP_CMD_SWJ_PINS:
    return 7;

  case DAP_CMD_SWJ_CLOCK:
  case DAP_CMD_SWO_BAUDRATE:
    return 5;

  case DAP_CMD_SWO_DATA:
    return 3;

  case DAP_CMD_SWJ_SEQUENCE:
    if (avail < 2) {
      return 0;
    }
    count = req[1];
    if (count == 0) {
      count = 256;
    }
    total = 2 + ((count + 7) / 8);
    return (total <= avail) ? total : 0;

  case DAP_CMD_JTAG_SEQUENCE:
  case DAP_CMD_SWD_SEQUENCE:
    if (avail < 2) {
      return 0;
    }
    count = req[1];
    total = 2;
    for (int i = 0; i < count; i++) {
      if (avail - total < 1) {
        return 0;
      }
      info = req[total++];
      size = info & DAP_JTAG_SEQUENCE_COUNT;
      if (size == 0) {
        size = 64;
      }
      size = (size + 7) / 8;

      if (req[0] == DAP_CMD_SWD_SEQUENCE &&
          (info & DAP_SWD_SEQUENCE_DIN) != 0) {
        /* Input sequences carry no request data. */
        size = 0;
      }

      if (avail - total < size) {
        return 0;
      }
      total += size;
    }
    return total;

  case DAP_CMD_JTAG_CONFIGURE:
    if (avail < 2) {
      return 0;
    }
    count = req[1];
    total = 2 + count;
    return (total <= avail) ? total : 0;

  case DAP_CMD_TRANSFER:
    if (avail < 3) {
      return 0;
    }
    count = req[2];
    total = 3;
    for (int i = 0; i < count; i++) {
      if (avail - total < 1) {
        return 0;
      }
      info = req[total++];

      /* Writes always carry a word; reads carry one only for a match. */
      if ((info & DAP_TRANSFER_RNW) == 0 ||
          (info & DAP_TRANSFER_MATCH_VALUE) != 0) {
        if (avail - total < 4) {
          return 0;
        }
        total += 4;
      }
    }
    return total;

  case DAP_CMD_TRANSFER_BLOCK:
    if (avail < 5) {
      return 0;
    }
    count = (int)((uint32_t)req[2] | ((uint32_t)req[3] << 8));
    total = 5;
    if ((req[4] & DAP_TRANSFER_RNW) == 0) {
      if (count > (avail - total) / 4) {
        return 0;
      }
      total += count * 4;
    }
    return total;

  case DAP_CMD_EXECUTE:
    if (avail < 2 || depth >= DAP_QUEUE_MAX_DEPTH) {
      return 0;
    }
    count = req[1];
    total = 2;
    for (int i = 0; i < count; i++) {
      size = dap_queue_request_length(req + total, avail - total, depth + 1);
      if (size <= 0) {
        return 0;
      }
      total += size;
    }
    return total;

  case DAP_CMD_QUEUE:
    /* DAP_QueueCommands is not permitted inside a queued/atomic block. */
    return 0;

  default:
    /*
     * Unknown, vendor and UART commands without a defined length here are
     * treated as one-byte requests.  Free-DAP answers them with an invalid
     * command response without consuming further bytes.
     */
    return 1;
  }
}

int dap_expected_request_length(const uint8_t *req, int avail) {
  return dap_queue_request_length(req, avail, 0);
}

/*- Execution ---------------------------------------------------------------*/

/**
 * @brief Executes a concatenated block of CMSIS-DAP commands.
 *
 * @param[out] executed number of commands for which a response was produced.
 *
 * @return response bytes written, or -1 on a response buffer failure.
 */
static int dap_queue_run_block(const uint8_t *req, int req_len, int count,
                               uint8_t *resp, int resp_max, int depth,
                               int *executed) {
  int offset = 0;
  int used = 0;

  *executed = 0;

  for (int i = 0; i < count; i++) {
    int size = dap_queue_request_length(req + offset, req_len - offset, depth);
    int added;

    if (size <= 0 || size > req_len - offset) {
      break;
    }

    if (req[offset] == DAP_CMD_QUEUE) {
      break;
    }

    if (req[offset] == DAP_CMD_EXECUTE) {
      int nested_count = (size >= 2) ? req[offset + 1] : 0;
      int nested_executed;

      if (depth >= DAP_QUEUE_MAX_DEPTH || resp_max - used < 2) {
        break;
      }

      resp[used] = DAP_CMD_EXECUTE;
      resp[used + 1] = 0;

      added = dap_queue_run_block(req + offset + 2, size - 2, nested_count,
                                  resp + used + 2, resp_max - used - 2,
                                  depth + 1, &nested_executed);
      if (added < 0) {
        break;
      }

      resp[used + 1] = (uint8_t)nested_executed;
      used += 2 + added;
      (*executed)++;
      offset += size;
      continue;
    }

    added = dap_internal_process_one((uint8_t *)(req + offset), size,
                                     resp + used, resp_max - used);
    if (added <= 0) {
      break;
    }

    used += added;
    (*executed)++;
    offset += size;
  }

  return used;
}

/*- Public interface --------------------------------------------------------*/

int dap_queue_handle_block(const uint8_t *req, int req_len, uint8_t *resp,
                           int resp_max) {
  int count;
  int executed;
  int used;

  if (resp_max < 2) {
    return -1;
  }

  resp[0] = DAP_CMD_EXECUTE;
  resp[1] = 0;

  if (req_len < 2) {
    return 2;
  }

  count = req[1];
  used = dap_queue_run_block(req + 2, req_len - 2, count, resp + 2,
                             resp_max - 2, 0, &executed);
  if (used < 0) {
    return -1;
  }

  resp[1] = (uint8_t)executed;

  return 2 + used;
}

#endif /* BP_ENABLE_CMSIS_DAP_SUPPORT */
