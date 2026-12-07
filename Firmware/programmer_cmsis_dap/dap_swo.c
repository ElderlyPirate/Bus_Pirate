/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_swo.c
 *
 * @brief CMSIS-DAP SWO trace command implementation.
 *
 * Only the synchronous DAP_SWO_Data transport is implemented.  The command
 * surface follows CMSIS-DAP v2.1 and the response layouts used by OpenOCD and
 * pyOCD:
 *
 *   0x17 DAP_SWO_Transport        [0x17, transport] -> [0x17, status]
 *   0x18 DAP_SWO_Mode             [0x18, mode]      -> [0x18, status]
 *   0x19 DAP_SWO_Baudrate         [0x19, baud32]    -> [0x19, actual32]
 *   0x1A DAP_SWO_Control          [0x1A, control]   -> [0x1A, status]
 *   0x1B DAP_SWO_Status           [0x1B]            -> [0x1B, status, count32]
 *   0x1C DAP_SWO_Data             [0x1C, count16]   -> [0x1C, status, count16,
 *                                                       data...]
 *   0x1E DAP_SWO_ExtendedStatus   [0x1E, control]   -> [0x1E, (status), (count32)]
 *
 * Like the CMSIS-DAP reference without timestamp support, ExtendedStatus
 * only returns the selected status and count fields.
 *
 * Manchester capture and the WinUSB streaming transport are not implemented;
 * DAP_Info advertises only DAP_CAP_SWO_UART and rejects those modes.
 */

#include "dap_swo.h"

#include <stddef.h>

enum {
  DAP_CMD_INFO = 0x00,
  DAP_CMD_SWO_TRANSPORT = 0x17,
  DAP_CMD_SWO_MODE = 0x18,
  DAP_CMD_SWO_BAUDRATE = 0x19,
  DAP_CMD_SWO_CONTROL = 0x1A,
  DAP_CMD_SWO_STATUS = 0x1B,
  DAP_CMD_SWO_DATA = 0x1C,
  DAP_CMD_SWO_EXTENDED_STATUS = 0x1E,
};

enum {
  DAP_INFO_SWO_BUF_SIZE = 0xFD,
  DAP_OK = 0x00,
  DAP_ERROR = 0xFF,
};

enum {
  DAP_SWO_TRANSPORT_NONE = 0,
  DAP_SWO_TRANSPORT_DATA = 1,
  DAP_SWO_MODE_OFF = 0,
  DAP_SWO_MODE_UART = 1,
  DAP_SWO_CONTROL_STOP = 0,
  DAP_SWO_CONTROL_START = 1,
};

#define DAP_SWO_STATUS_ACTIVE 0x01U
#define DAP_SWO_STATUS_STREAM_ERROR 0x40U
#define DAP_SWO_STATUS_OVERRUN 0x80U

#define DAP_SWO_EXT_STATUS 0x01U
#define DAP_SWO_EXT_COUNT 0x02U

#define DAP_SWO_MASK (DAP_SWO_BUFFER_SIZE - 1U)

static volatile uint8_t swo_buffer[DAP_SWO_BUFFER_SIZE];
/* Single-writer 16-bit cursors: mask only when indexing, so all slots fit. */
static volatile uint16_t swo_head;
static volatile uint16_t swo_tail;
static volatile bool swo_overrun;
static volatile bool swo_stream_error;

static uint8_t swo_transport;
static uint8_t swo_mode;
static uint32_t swo_requested_baud;
static uint32_t swo_actual_baud;
static bool swo_active;

static uint32_t read_le32(const uint8_t *data) {
  return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
         ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void write_le16(uint8_t *data, uint16_t value) {
  data[0] = (uint8_t)value;
  data[1] = (uint8_t)(value >> 8);
}

static void write_le32(uint8_t *data, uint32_t value) {
  data[0] = (uint8_t)value;
  data[1] = (uint8_t)(value >> 8);
  data[2] = (uint8_t)(value >> 16);
  data[3] = (uint8_t)(value >> 24);
}

static uint16_t swo_pending(void) {
  return (uint16_t)(swo_head - swo_tail);
}

static uint8_t swo_status(void) {
  uint8_t status = 0;

  if (swo_active) {
    status |= DAP_SWO_STATUS_ACTIVE;
  }
  if (swo_stream_error) {
    status |= DAP_SWO_STATUS_STREAM_ERROR;
  }
  if (swo_overrun) {
    status |= DAP_SWO_STATUS_OVERRUN;
  }

  return status;
}

static void swo_clear(void) {
  swo_head = 0;
  swo_tail = 0;
  swo_overrun = false;
  swo_stream_error = false;
}

static uint16_t swo_read(uint8_t *data, uint16_t capacity) {
  uint16_t count = 0;

  while (count < capacity && swo_tail != swo_head) {
    data[count++] = swo_buffer[swo_tail & DAP_SWO_MASK];
    ++swo_tail;
  }

  return count;
}

static void swo_stop(void) {
  if (swo_active) {
    dap_swo_hw_stop();
    swo_active = false;
  }
}

int dap_swo_process(uint8_t *req, int req_len, uint8_t *resp, int resp_max) {
  uint32_t requested;
  uint32_t actual;
  uint16_t count;
  uint8_t control;

  if (req == NULL || resp == NULL || req_len < 1 || resp_max < 1) {
    return -1;
  }

  switch (req[0]) {
  case DAP_CMD_INFO:
    if (req_len < 2 || req[1] != DAP_INFO_SWO_BUF_SIZE) {
      return 0;
    }
    if (resp_max < 6) {
      return -1;
    }
    resp[0] = DAP_CMD_INFO;
    resp[1] = 4;
    write_le32(resp + 2, (uint32_t)DAP_SWO_BUFFER_SIZE);
    return 6;

  case DAP_CMD_SWO_TRANSPORT:
    if (req_len < 2 || resp_max < 2) {
      return -1;
    }
    resp[0] = DAP_CMD_SWO_TRANSPORT;
    if (req[1] == DAP_SWO_TRANSPORT_NONE) {
      swo_stop();
      swo_transport = DAP_SWO_TRANSPORT_NONE;
      resp[1] = DAP_OK;
    } else if (req[1] == DAP_SWO_TRANSPORT_DATA) {
      swo_transport = DAP_SWO_TRANSPORT_DATA;
      resp[1] = DAP_OK;
    } else {
      resp[1] = DAP_ERROR;
    }
    return 2;

  case DAP_CMD_SWO_MODE:
    if (req_len < 2 || resp_max < 2) {
      return -1;
    }
    resp[0] = DAP_CMD_SWO_MODE;
    if (req[1] == DAP_SWO_MODE_OFF) {
      swo_stop();
      swo_mode = DAP_SWO_MODE_OFF;
      resp[1] = DAP_OK;
    } else if (req[1] == DAP_SWO_MODE_UART) {
      swo_mode = DAP_SWO_MODE_UART;
      resp[1] = DAP_OK;
    } else {
      /* Manchester encoding needs an edge decoder, not the UART receiver. */
      resp[1] = DAP_ERROR;
    }
    return 2;

  case DAP_CMD_SWO_BAUDRATE:
    if (req_len < 5 || resp_max < 5) {
      return -1;
    }
    requested = read_le32(req + 1);
    actual = dap_swo_hw_baudrate(requested);
    if (swo_active) {
      swo_stop();
    }
    swo_requested_baud = requested;
    swo_actual_baud = actual;
    resp[0] = DAP_CMD_SWO_BAUDRATE;
    write_le32(resp + 1, actual);
    return 5;

  case DAP_CMD_SWO_CONTROL:
    if (req_len < 2 || resp_max < 2) {
      return -1;
    }
    control = req[1];
    resp[0] = DAP_CMD_SWO_CONTROL;
    if (control == DAP_SWO_CONTROL_STOP) {
      swo_stop();
      resp[1] = DAP_OK;
      return 2;
    }
    if (control != DAP_SWO_CONTROL_START) {
      resp[1] = DAP_ERROR;
      return 2;
    }
    if (swo_transport != DAP_SWO_TRANSPORT_DATA ||
        swo_mode != DAP_SWO_MODE_UART || swo_requested_baud == 0) {
      resp[1] = DAP_ERROR;
      return 2;
    }
    swo_stop();
    swo_clear();
    if (!dap_swo_hw_start(swo_requested_baud, &actual)) {
      swo_actual_baud = 0;
      resp[1] = DAP_ERROR;
      return 2;
    }
    swo_actual_baud = actual;
    swo_active = true;
    resp[1] = DAP_OK;
    return 2;

  case DAP_CMD_SWO_STATUS:
    if (resp_max < 6) {
      return -1;
    }
    resp[0] = DAP_CMD_SWO_STATUS;
    resp[1] = swo_status();
    write_le32(resp + 2, (uint32_t)swo_pending());
    return 6;

  case DAP_CMD_SWO_DATA:
    if (req_len < 3 || resp_max < 4) {
      return -1;
    }
    requested = (uint32_t)req[1] | ((uint32_t)req[2] << 8);
    if (requested > (uint32_t)(resp_max - 4)) {
      requested = (uint32_t)(resp_max - 4);
    }
    count = swo_read(resp + 4, (uint16_t)requested);
    resp[0] = DAP_CMD_SWO_DATA;
    resp[1] = swo_status();
    write_le16(resp + 2, count);
    return 4 + count;

  case DAP_CMD_SWO_EXTENDED_STATUS: {
    int size = 1;

    if (req_len < 2) {
      return -1;
    }
    control = req[1];
    if (control & DAP_SWO_EXT_STATUS) {
      size += 1;
    }
    if (control & DAP_SWO_EXT_COUNT) {
      size += 4;
    }
    if (resp_max < size) {
      return -1;
    }
    *resp++ = DAP_CMD_SWO_EXTENDED_STATUS;
    if (control & DAP_SWO_EXT_STATUS) {
      *resp++ = swo_status();
    }
    if (control & DAP_SWO_EXT_COUNT) {
      write_le32(resp, swo_pending());
    }
    return size;
  }

  default:
    return 0;
  }
}

void dap_swo_init(void) {
  swo_transport = DAP_SWO_TRANSPORT_NONE;
  swo_mode = DAP_SWO_MODE_OFF;
  swo_requested_baud = 0;
  swo_actual_baud = 0;
  swo_active = false;
  swo_clear();
  dap_swo_hw_stop();
}

void dap_swo_shutdown(void) {
  swo_stop();
  swo_transport = DAP_SWO_TRANSPORT_NONE;
  swo_mode = DAP_SWO_MODE_OFF;
  dap_swo_hw_stop();
}

uint32_t dap_swo_buffer_size(void) {
  return DAP_SWO_BUFFER_SIZE;
}

void dap_swo_rx_byte(uint8_t byte) {
  uint16_t head = swo_head;

  if ((uint16_t)(head - swo_tail) < DAP_SWO_BUFFER_SIZE) {
    swo_buffer[head & DAP_SWO_MASK] = byte;
    swo_head = (uint16_t)(head + 1U);
  } else {
    swo_overrun = true;
  }
}

void dap_swo_rx_error(bool framing_or_parity) {
  if (framing_or_parity) {
    swo_stream_error = true;
  }
}

void dap_swo_rx_overrun(void) {
  swo_overrun = true;
}
