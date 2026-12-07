/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file cmsis_dap.c
 *
 * @brief CMSIS-DAP v2 personality - entry point and request framing.
 *
 * Entered from the binary bitbang layer with byte 0x0A, in the same way as the
 * AVRISP-MKII personality.  The CDC device detaches, the v4 re-enumerates as a
 * vendor-class bulk device, and the personality serves DAP requests until a
 * timeout or the vendor exit command. USB reconfiguration keeps DAP selected.
 * The SWD pins are released and CDC is restored before returning to BBIO.
 *
 * One bulk OUT packet is one complete request (up to 64 bytes).  The request is
 * passed to the DAP core and one response packet of up to 64 bytes is sent
 * back; no ZLP terminator is used.
 */

#include "base.h"
#include "cmsis_dap.h"
#include "usb_cmsis_dap.h"

#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT

/** CMSIS-DAP error response for an invalid or oversized request. */
#define CMSIS_DAP_RESPONSE_ERROR 0xFF

/** Time to the first complete request after attach.  Matches AVRISP-MKII. */
#define CMSIS_DAP_STARTUP_TIMEOUT_US 120000000UL

/**
 * Idle budget after the first request.  Provisional: the bench test decides
 * whether a debug session tolerates this, a longer value, or no timeout.
 */
#define CMSIS_DAP_IDLE_TIMEOUT_US 300000000UL

/** Poll interval while waiting for a request or a deadline. */
#define CMSIS_DAP_POLL_DELAY_US 100U

static uint8_t cmsis_dap_request_buffer[DAP_CORE_REQUEST_MAX];
static uint8_t cmsis_dap_response_buffer[CMSIS_DAP_RESPONSE_SIZE];

extern volatile uint8_t usb_device_state;

/** @return true when @p limit microseconds have elapsed since @p start. */
static bool cmsis_dap_timed_out(uint32_t start, uint32_t limit) {
  return (uint32_t)(bp_timer_microseconds() - start) >= limit;
}

/**
 * @brief Waits for the host to configure the selected DAP descriptors.
 *
 * A USB deconfiguration or bus reset is not a personality exit.  usbipd,
 * hubs and host driver rebinds can deconfigure and re-enumerate the DAP; the
 * same descriptors stay selected and SET_CONFIGURATION re-arms the endpoints.
 *
 * @return false if the host does not configure the interface within the
 *         budget.
 */
static bool cmsis_dap_wait_configured(uint32_t timeout_us) {
  uint32_t start = bp_timer_microseconds();

  while (usb_device_state < CONFIGURED_STATE) {
    if (cmsis_dap_timed_out(start, timeout_us)) {
      return false;
    }
    bp_delay_ms(1);
  }

  return true;
}

void cmsis_dap_enter(void) {
  uint32_t startup_start;
  uint32_t idle_start = 0;
  uint32_t session;
  bool active = false;

  if (!usb_cmsis_dap_switch_to_dap()) {
    usb_cmsis_dap_restore_cdc();
    return;
  }

  if (dap_core_init() != 0) {
    usb_cmsis_dap_restore_cdc();
    return;
  }

  startup_start = bp_timer_microseconds();

  /* Wait for the host to configure the DAP interface. */
  if (!cmsis_dap_wait_configured(CMSIS_DAP_STARTUP_TIMEOUT_US)) {
    dap_core_shutdown();
    usb_cmsis_dap_restore_cdc();
    return;
  }
  session = usb_session_generation();

  for (;;) {
    usb_cmsis_dap_read_result_t result;
    uint32_t current_session;
    uint16_t request_length;

    if (usb_device_state < CONFIGURED_STATE) {
      /*
       * Host deconfiguration or re-enumeration.  Wait for the DAP interface
       * to be configured again instead of restoring CDC; this survives a
       * USB/IP attach, a hub reset or a host driver rebind.
       */
      if (!cmsis_dap_wait_configured(CMSIS_DAP_STARTUP_TIMEOUT_US)) {
        break;
      }
    }
    current_session = usb_session_generation();
    if (session != current_session) {
      session = current_session;
      startup_start = bp_timer_microseconds();
      active = false;
    }

    result = usb_cmsis_dap_read_request(cmsis_dap_request_buffer,
                                        sizeof(cmsis_dap_request_buffer),
                                        &request_length, session);
    if (result != USB_CMSIS_DAP_READ_EMPTY) {
      bool exit_requested = false;
      int response_length;

      if (result == USB_CMSIS_DAP_READ_OVERSIZE) {
        cmsis_dap_response_buffer[0] = CMSIS_DAP_RESPONSE_ERROR;
        response_length = 1;
      } else if (request_length == 0) {
        /* A ZLP is not a request and does not extend either budget. */
        continue;
      } else {
        response_length = dap_core_process(
            cmsis_dap_request_buffer, (int)request_length,
            cmsis_dap_response_buffer, (int)sizeof(cmsis_dap_response_buffer));
        exit_requested = dap_core_should_exit();
        if (response_length < 0) {
          cmsis_dap_response_buffer[0] = CMSIS_DAP_RESPONSE_ERROR;
          response_length = 1;
        }
      }

      active = true;
      idle_start = bp_timer_microseconds();

      if (response_length > 0 &&
          !usb_cmsis_dap_send_response(cmsis_dap_response_buffer,
                                        (uint16_t)response_length, session)) {
        if (usb_session_generation() != session) {
          continue;
        }
        break;
      }

      if (exit_requested) {
        if (!usb_cmsis_dap_flush_response(session) &&
            usb_session_generation() != session) {
          continue;
        }
        break;
      }
    } else {
      if (!active) {
        if (cmsis_dap_timed_out(startup_start, CMSIS_DAP_STARTUP_TIMEOUT_US)) {
          break;
        }
      } else if (cmsis_dap_timed_out(idle_start, CMSIS_DAP_IDLE_TIMEOUT_US)) {
        break;
      }
      bp_delay_us(CMSIS_DAP_POLL_DELAY_US);
    }
  }

  dap_core_shutdown();
  usb_cmsis_dap_restore_cdc();
}

#endif /* BP_ENABLE_CMSIS_DAP_SUPPORT */
