/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_core.c
 *
 * @brief Thin wrapper around the imported Free-DAP core.
 */

#include "base.h"

#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT

#include <string.h>

#include "dap/dap.h"
#include "dap_config.h"
#include "dap_core.h"
#include "dap_internal.h"
#include "dap_queue.h"
#include "dap_swo.h"

/*- Definitions -------------------------------------------------------------*/

enum {
  DAP_CMD_INFO = 0x00,
  DAP_CMD_DELAY = 0x09,
  DAP_CMD_SWJ_PINS = 0x10,
  DAP_CMD_SWJ_CLOCK = 0x11,
  DAP_CMD_SWJ_SEQUENCE = 0x12,
  DAP_CMD_TRANSFER_BLOCK = 0x06,
  DAP_CMD_QUEUE = 0x7E,
  DAP_CMD_EXECUTE = 0x7F,
  DAP_CMD_VENDOR_EXIT = 0x80,
};

enum {
  DAP_TRANSFER_RNW = 1 << 1,
};

enum {
  DAP_INFO_CAPABILITIES = 0xF0,
  DAP_CAP_SWO_UART = 0x04,
  DAP_CAP_ATOMIC_COMMANDS = 0x10,
};

enum {
  DAP_SWJ_SWCLK_TCK = 1 << 0,
  DAP_SWJ_SWDIO_TMS = 1 << 1,
  DAP_SWJ_TDI = 1 << 2,
  DAP_SWJ_TDO = 1 << 3,
  DAP_SWJ_nTRST = 1 << 5,
  DAP_SWJ_nRESET = 1 << 7,
};

#define DAP_SWJ_WRITABLE_MASK                                                  \
  (DAP_SWJ_SWCLK_TCK | DAP_SWJ_SWDIO_TMS | DAP_SWJ_TDI | DAP_SWJ_nTRST |      \
   DAP_SWJ_nRESET)

/* Keep SWJ_Pins waits bounded to the CMSIS-DAP maximum (3 s). */
#define DAP_SWJ_PINS_WAIT_LIMIT_US 3000000UL

/*- Variables ---------------------------------------------------------------*/

/*
 * dap_process_request() takes a mutable pointer even though it only reads the
 * request.  Keep one private copy so the public wrapper can accept const data
 * and so dap_filter_request() can inspect the same bytes.
 */
static uint8_t dap_core_request[DAP_CORE_REQUEST_MAX];
static bool dap_core_exit_requested;

/*- Helpers -----------------------------------------------------------------*/

static uint32_t dap_core_read_le32(const uint8_t *data) {
  return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
         ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void dap_core_write_le32(uint8_t *data, uint32_t value) {
  data[0] = (uint8_t)value;
  data[1] = (uint8_t)(value >> 8);
  data[2] = (uint8_t)(value >> 16);
  data[3] = (uint8_t)(value >> 24);
}

static int dap_core_read_pins(void) {
  return (DAP_CONFIG_SWCLK_TCK_read() ? DAP_SWJ_SWCLK_TCK : 0) |
         (DAP_CONFIG_SWDIO_TMS_read() ? DAP_SWJ_SWDIO_TMS : 0) |
         (DAP_CONFIG_TDI_read() ? DAP_SWJ_TDI : 0) |
         (DAP_CONFIG_TDO_read() ? DAP_SWJ_TDO : 0) |
         (DAP_CONFIG_nTRST_read() ? DAP_SWJ_nTRST : 0) |
         (DAP_CONFIG_nRESET_read() ? DAP_SWJ_nRESET : 0);
}

static int dap_core_delay(const uint8_t *req, int req_len, uint8_t *resp,
                          int resp_max) {
  uint16_t microseconds;

  if (req_len < 3 || resp_max < 2) {
    return -1;
  }

  microseconds =
      (uint16_t)((uint32_t)req[1] | ((uint32_t)req[2] << 8));
  DAP_CONFIG_DELAY_US(microseconds);

  resp[0] = DAP_CMD_DELAY;
  resp[1] = 0x00;

  return 2;
}

static int dap_core_swj_pins(const uint8_t *req, int req_len, uint8_t *resp,
                             int resp_max) {
  uint8_t value;
  uint8_t select;
  uint32_t wait;
  uint32_t elapsed;
  int wait_mask;

  if (req_len < 7 || resp_max < 2) {
    return -1;
  }

  value = req[1];
  select = req[2];
  wait = dap_core_read_le32(req + 3);

  if ((select & DAP_SWJ_SWCLK_TCK) != 0) {
    DAP_CONFIG_SWCLK_TCK_write(value & DAP_SWJ_SWCLK_TCK);
  }
  if ((select & DAP_SWJ_SWDIO_TMS) != 0) {
    DAP_CONFIG_SWDIO_TMS_write(value & DAP_SWJ_SWDIO_TMS);
  }
  if ((select & DAP_SWJ_TDI) != 0) {
    DAP_CONFIG_TDI_write(value & DAP_SWJ_TDI);
  }
  if ((select & DAP_SWJ_nTRST) != 0) {
    DAP_CONFIG_nTRST_write(value & DAP_SWJ_nTRST);
  }
  if ((select & DAP_SWJ_nRESET) != 0) {
    DAP_CONFIG_nRESET_write(value & DAP_SWJ_nRESET);
  }

  if (wait > DAP_SWJ_PINS_WAIT_LIMIT_US) {
    wait = DAP_SWJ_PINS_WAIT_LIMIT_US;
  }

  wait_mask = select & DAP_SWJ_WRITABLE_MASK;
  for (elapsed = 0; elapsed < wait; elapsed++) {
    if ((dap_core_read_pins() & wait_mask) == (value & wait_mask)) {
      break;
    }
    DAP_CONFIG_DELAY_US(1);
  }

  resp[0] = DAP_CMD_SWJ_PINS;
  resp[1] = (uint8_t)dap_core_read_pins();

  return 2;
}

static void dap_core_scale_clock(uint8_t *req) {
  uint32_t frequency;
  uint32_t scaled;

  frequency = dap_core_read_le32(req + 1);
  if (frequency == 0) {
    return;
  }

  scaled = frequency / BP_CMSIS_DAP_TIMING_CLOCK_SCALE;
  if (scaled < BP_CMSIS_DAP_TIMING_MIN_SCALED_CLOCK) {
    scaled = BP_CMSIS_DAP_TIMING_MIN_SCALED_CLOCK;
  } else if (scaled > BP_CMSIS_DAP_TIMING_MAX_SCALED_CLOCK) {
    scaled = BP_CMSIS_DAP_TIMING_MAX_SCALED_CLOCK;
  }

  dap_core_write_le32(req + 1, scaled);
}

static int dap_core_swj_sequence_256(const uint8_t *req, int req_len,
                                     uint8_t *resp, int resp_max) {
  enum { HALF_BYTES = 16 };
  uint8_t part[2 + HALF_BYTES] = {DAP_CMD_SWJ_SEQUENCE, 8 * HALF_BYTES};

  if (req_len < 2 + 2 * HALF_BYTES || resp_max < 2) {
    return -1;
  }

  /* Free-DAP treats a zero count as no clocks. Send two byte-aligned halves
     through its normal path to keep the configured clock and bit order. */
  for (int i = 0; i < 2; ++i) {
    memcpy(part + 2, req + 2 + i * HALF_BYTES, HALF_BYTES);
    if (dap_process_request(part, sizeof(part), resp, resp_max) != 2 ||
        dap_is_buf_error()) {
      return -1;
    }
  }
  return 2;
}

int dap_internal_process_one(uint8_t *req, int req_len, uint8_t *resp,
                             int resp_max) {
  int added;

  if (req_len < 1 || resp_max < 1) {
    return -1;
  }

  /*
   * The imported Free-DAP core predates SWO.  Handle the SWO commands and
   * DAP_Info(SWO_BUF_SIZE) here; every other command falls through.
   */
  added = dap_swo_process(req, req_len, resp, resp_max);
  if (added != 0) {
    return added;
  }

  switch (req[0]) {
  case DAP_CMD_DELAY:
    return dap_core_delay(req, req_len, resp, resp_max);

  case DAP_CMD_SWJ_PINS:
    return dap_core_swj_pins(req, req_len, resp, resp_max);

  case DAP_CMD_SWJ_CLOCK:
    if (req_len < 5 || resp_max < 2) {
      return -1;
    }
    if (dap_core_read_le32(req + 1) == 0) {
      resp[0] = DAP_CMD_SWJ_CLOCK;
      resp[1] = 0xFF;
      return 2;
    }
    dap_core_scale_clock(req);
    break;

  case DAP_CMD_SWJ_SEQUENCE:
    if (req_len < 2) {
      return -1;
    }
    if (req[1] == 0) {
      return dap_core_swj_sequence_256(req, req_len, resp, resp_max);
    }
    break;

  case DAP_CMD_TRANSFER_BLOCK: {
    uint32_t count;
    int max_words;

    if (req_len < 5) {
      return -1;
    }
    count = (uint32_t)req[2] | ((uint32_t)req[3] << 8);

    if ((req[4] & DAP_TRANSFER_RNW) != 0) {
      /* Response: [command, count lo, count hi, status, data...]. */
      max_words = (resp_max > 4) ? (resp_max - 4) / 4 : 0;
      if (count > (uint32_t)max_words) {
        return -1;
      }
    } else if (count > (uint32_t)((req_len - 5) / 4)) {
      return -1;
    }
    break;
  }

  default:
    break;
  }

  added = dap_process_request(req, req_len, resp, resp_max);
  /* Free-DAP resets this flag only when it handles a request. */
  if (dap_is_buf_error()) {
    return -1;
  }
  if (added <= 0) {
    return added;
  }

  /*
   * Free-DAP predates the v2.1 atomic-command capability bit.  Advertise it
   * for DAP_Info(Capabilities) without editing the imported core.
   */
  if (req[0] == DAP_CMD_INFO && req_len >= 2 &&
      req[1] == DAP_INFO_CAPABILITIES && added >= 3) {
    resp[2] |= DAP_CAP_ATOMIC_COMMANDS | DAP_CAP_SWO_UART;
  }

  return added;
}

/*- Public interface --------------------------------------------------------*/

int dap_core_init(void) {
  dap_core_exit_requested = false;
  dap_init();
  dap_swo_init();

  return 0;
}

int dap_core_process(const uint8_t *req, int req_len, uint8_t *resp,
                     int resp_max) {
  int command;
  int added;

  if (req == NULL || resp == NULL || req_len < 1 ||
      req_len > DAP_CORE_REQUEST_MAX || resp_max < 1) {
    return -1;
  }

  memcpy(dap_core_request, req, (size_t)req_len);
  command = dap_core_request[0];
  dap_core_exit_requested = false;

  /* Bus Pirate vendor extension: [0x80, 0x00] leaves the personality. */
  if (command == DAP_CMD_VENDOR_EXIT) {
    if (req_len < 2 || dap_core_request[1] != 0x00 || resp_max < 2) {
      return -1;
    }
    resp[0] = DAP_CMD_VENDOR_EXIT;
    resp[1] = 0x00;
    dap_core_exit_requested = true;
    return 2;
  }

  /*
   * 0x7E and 0x7F carry the same complete atomic block in one packet and both
   * answer with [0x7F, count, responses...].  There is no state between USB
   * packets: the transport sends one response for each request packet.
   */
  if (command == DAP_CMD_QUEUE || command == DAP_CMD_EXECUTE) {
    return dap_queue_handle_block(dap_core_request, req_len, resp, resp_max);
  }

  /*
   * Reject a truncated command before Free-DAP reads past the request.  Extra
   * trailing bytes are ignored by the command handlers.
   */
  {
    int expected = dap_expected_request_length(dap_core_request, req_len);
    if (expected <= 0 || expected > req_len) {
      return -1;
    }
  }

  /*
   * Free-DAP treats TransferAbort outside the normal request queue.  A
   * synchronous core has no transfer in flight, so there is no response.
   */
  if (!dap_filter_request(dap_core_request)) {
    return 0;
  }

  added = dap_internal_process_one(dap_core_request, req_len, resp, resp_max);
  if (added <= 0) {
    return -1;
  }

  return added;
}

bool dap_core_should_exit(void) {
  return dap_core_exit_requested;
}

void dap_core_shutdown(void) {
  dap_swo_shutdown();
  DAP_CONFIG_DISCONNECT();
}

#endif /* BP_ENABLE_CMSIS_DAP_SUPPORT */
