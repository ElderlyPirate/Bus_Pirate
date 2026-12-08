/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Host-native stand-in for the PIC24 UART2 SWO receiver.
 *
 * The protocol layer calls these three hardware hooks.  Tests inject captured
 * bytes directly into dap_swo_rx_byte().
 */

#include "cmsis_dap_swo_sim.h"

#include <stddef.h>

#include "dap_swo.h"

static bool simulated_supported;
static bool simulated_started;
static uint32_t simulated_starts;
static uint32_t simulated_stops;
static uint32_t simulated_baud;

void sim_swo_reset(void) {
  simulated_supported = true;
  simulated_started = false;
  simulated_starts = 0;
  simulated_stops = 0;
  simulated_baud = 0;
}

void sim_swo_set_supported(bool supported) {
  simulated_supported = supported;
}

void sim_swo_inject(const uint8_t *data, int length) {
  int i;

  if (data == NULL) {
    return;
  }
  for (i = 0; i < length; i++) {
    dap_swo_rx_byte(data[i]);
  }
}

void sim_swo_inject_error(void) {
  dap_swo_rx_error(true);
}

void sim_swo_inject_overrun(void) {
  dap_swo_rx_overrun();
}

bool sim_swo_is_started(void) {
  return simulated_started;
}

uint32_t sim_swo_starts(void) {
  return simulated_starts;
}

uint32_t sim_swo_stops(void) {
  return simulated_stops;
}

uint32_t sim_swo_last_baud(void) {
  return simulated_baud;
}

uint32_t dap_swo_hw_baudrate(uint32_t requested) {
  if (!simulated_supported || requested == 0) {
    return 0;
  }

  return requested;
}

bool dap_swo_hw_start(uint32_t requested, uint32_t *actual) {
  if (!simulated_supported || requested == 0 || actual == NULL) {
    return false;
  }

  simulated_started = true;
  simulated_starts++;
  simulated_baud = requested;
  *actual = requested;

  return true;
}

void dap_swo_hw_stop(void) {
  if (simulated_started) {
    simulated_started = false;
    simulated_stops++;
  }
}
