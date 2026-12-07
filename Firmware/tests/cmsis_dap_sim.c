/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Native-only simulated SWD target for the CMSIS-DAP core tests.
 *
 * The mock dap_config.h calls these pin hooks.  The simulator samples the
 * host-driven SWDIO bit on each SWCLK rising edge and prepares the target bit
 * on each falling edge, which matches the order used by the imported Free-DAP
 * core (clock low, sample or change data, clock high).
 */

#include <string.h>

#include "cmsis_dap_sim.h"

enum {
  ACK_OK = 0x1,
};

static int host_dir_in;
static int host_bit;
static int host_clock;
static int target_bit;

static uint8_t request_window;
static uint8_t pending_request;
static int have_pending_request;
static unsigned host_high_run;
static unsigned output_count;
static uint32_t output_value;
static uint32_t last_output_bits;

static int read_phase;
static int ack_index;
static int data_index;
static uint32_t pending_read_value;
static int pending_rnw;
static int pending_ap;
static int pending_addr;

static int write_capture;
static int pending_write_data;
static int write_bit_index;
static uint64_t write_shift;

static uint32_t idcode;
static uint32_t ctrl_stat;
static uint32_t select_reg;
static uint32_t rdbuff;
static uint32_t abort_value;
static uint32_t selected_target;
static uint32_t csw;
static uint32_t tar;

static uint32_t memory[256];

static unsigned line_reset_count;
static unsigned parity_error_count;
static unsigned reset_target_count;
static uint32_t delay_ms_total;
static uint32_t delay_us_total;
static int nreset_level;

static int parity32(uint32_t value) {
  value ^= value >> 16;
  value ^= value >> 8;
  value ^= value >> 4;
  value &= 0x0F;

  return (0x6996 >> value) & 1;
}

static void sim_accept_request(uint8_t request);

static void sim_commit_request(void) {
  if (have_pending_request) {
    have_pending_request = 0;
    sim_accept_request(pending_request);
  }
}

static void sim_start_host_output(void) {
  host_dir_in = 0;

  if (pending_write_data) {
    write_capture = 1;
    write_bit_index = 0;
    write_shift = 0;
    pending_write_data = 0;
  }
}

static uint32_t sim_ap_read(int address) {
  uint32_t previous = rdbuff;
  uint32_t value;

  switch (address) {
  case 0:
    value = csw;
    break;
  case 1:
    value = tar;
    break;
  case 3:
    value = memory[(tar & 0x3FCu) >> 2];
    tar += 4;
    break;
  default:
    value = 0;
    break;
  }

  rdbuff = value;

  return previous;
}

static void sim_ap_write(int address, uint32_t value) {
  switch (address) {
  case 0:
    csw = value;
    break;
  case 1:
    tar = value & ~3u;
    break;
  case 3:
    memory[(tar & 0x3FCu) >> 2] = value;
    tar += 4;
    break;
  default:
    break;
  }
}

static uint32_t sim_read_value(int ap, int address) {
  if (ap == 0) {
    switch (address) {
    case 0:
      return idcode;
    case 1:
      return ctrl_stat;
    case 2:
      return select_reg;
    case 3:
      return rdbuff;
    default:
      return 0;
    }
  }

  return sim_ap_read(address);
}

static void sim_write_value(int ap, int address, uint32_t value) {
  if (ap == 0) {
    switch (address) {
    case 0:
      abort_value = value;
      break;
    case 1:
      ctrl_stat = value;
      break;
    case 2:
      select_reg = value;
      break;
    case 3:
      selected_target = value;
      break;
    default:
      break;
    }
    return;
  }

  sim_ap_write(address, value);
}

static void sim_accept_request(uint8_t request) {
  /* Raw SWD request: start, APnDP, RnW, A2, A3, parity, stop, park. */
  int ap = (request >> 1) & 1;
  int rnw = (request >> 2) & 1;
  int address = (request >> 3) & 3;
  int parity = (request >> 5) & 1;

  if (parity != parity32((request >> 1) & 0x0F)) {
    parity_error_count++;
    return;
  }

  pending_ap = ap;
  pending_addr = address;
  pending_rnw = rnw;
  read_phase = 1;
  ack_index = 0;
  data_index = 0;

  if (rnw) {
    pending_read_value = sim_read_value(ap, address);
  } else {
    pending_write_data = 1;
  }
}

static void sim_target_falling_edge(void) {
  target_bit = 0;

  switch (read_phase) {
  case 1:
    /* Host-to-target turnaround. */
    read_phase = 2;
    ack_index = 0;
    break;

  case 2:
    target_bit = (ACK_OK >> ack_index) & 1;
    ack_index++;
    if (ack_index == 3) {
      read_phase = pending_rnw ? 3 : 4;
      data_index = 0;
    }
    break;

  case 3:
    target_bit = (pending_read_value >> data_index) & 1;
    data_index++;
    if (data_index == 32) {
      read_phase = 5;
    }
    break;

  case 4:
    /* Target-to-host turnaround before write data. */
    read_phase = 0;
    break;

  case 5:
    target_bit = parity32(pending_read_value);
    read_phase = 0;
    break;

  default:
    read_phase = 0;
    break;
  }
}

static void sim_finish_write(void) {
  uint32_t value = (uint32_t)(write_shift & 0xFFFFFFFFu);
  int parity = (int)((write_shift >> 32) & 1);

  if (parity != parity32(value)) {
    parity_error_count++;
  } else {
    sim_write_value(pending_ap, pending_addr, value);
  }

  write_capture = 0;
  request_window = 0;
  host_high_run = 0;
}

static void sim_host_rising_edge(void) {
  int bit = host_bit ? 1 : 0;

  output_value = (output_value >> 1) | ((uint32_t)bit << 31);
  ++output_count;
  if (output_count < 32) {
    last_output_bits = output_value >> (32 - output_count);
  } else {
    last_output_bits = output_value;
  }

  if (write_capture) {
    if (write_bit_index < 33) {
      write_shift |= (uint64_t)bit << write_bit_index;
      write_bit_index++;
    }
    if (write_bit_index == 33) {
      sim_finish_write();
    }
    return;
  }

  if (bit) {
    if (host_high_run < 1000) {
      host_high_run++;
    }
  } else {
    host_high_run = 0;
  }

  if (host_high_run == 50) {
    /* At least 50 clocks with SWDIO high: a line reset. */
    line_reset_count++;
    request_window = 0;
    have_pending_request = 0;
    read_phase = 0;
    pending_write_data = 0;
    write_capture = 0;
    pending_rnw = 0;
  }

  request_window = (uint8_t)((request_window >> 1) | (bit << 7));

  if ((request_window & 0xC1) == 0x81 &&
      ((request_window >> 5) & 1) == parity32((request_window >> 1) & 0x0F)) {
    /*
     * A line reset leaves high bits in the window, so a suffix can look like
     * an early request.  Keep the last candidate of the output burst and
     * commit it when the host changes direction or starts write data.
     */
    pending_request = request_window;
    have_pending_request = 1;
  }
}

void sim_reset(void) {
  host_dir_in = 1;
  host_bit = 1;
  host_clock = 1;
  target_bit = 0;

  request_window = 0;
  pending_request = 0;
  have_pending_request = 0;
  host_high_run = 0;
  output_count = 0;
  output_value = 0;
  last_output_bits = 0;

  read_phase = 0;
  ack_index = 0;
  data_index = 0;
  pending_read_value = 0;
  pending_rnw = 0;
  pending_ap = 0;
  pending_addr = 0;

  write_capture = 0;
  pending_write_data = 0;
  write_bit_index = 0;
  write_shift = 0;

  idcode = SIM_IDCODE;
  ctrl_stat = 0;
  select_reg = 0;
  rdbuff = 0;
  abort_value = 0;
  selected_target = 0;
  csw = 0;
  tar = 0;

  memset(memory, 0, sizeof(memory));

  line_reset_count = 0;
  parity_error_count = 0;
  reset_target_count = 0;
  delay_ms_total = 0;
  delay_us_total = 0;
  nreset_level = 1;
}

void sim_setup(void) {
  host_dir_in = 1;
}

void sim_disconnect(void) {
  host_dir_in = 1;
}

void sim_connect_swd(void) {
  host_dir_in = 0;
}

void sim_led(int index, int state) {
  (void)index;
  (void)state;
}

void sim_swclk_write(int value) {
  host_clock = value ? 1 : 0;
}

void sim_swclk_set(void) {
  host_clock = 1;

  if (!host_dir_in) {
    sim_host_rising_edge();
  }
}

void sim_swclk_clr(void) {
  host_clock = 0;

  if (host_dir_in) {
    sim_target_falling_edge();
  }
}

int sim_swclk_read(void) {
  return host_clock;
}

void sim_swdio_write(int value) {
  sim_start_host_output();
  host_bit = value ? 1 : 0;
}

int sim_swdio_read(void) {
  return host_dir_in ? target_bit : host_bit;
}

void sim_swdio_in(void) {
  sim_commit_request();
  host_dir_in = 1;
}

void sim_swdio_out(void) {
  sim_commit_request();
  sim_start_host_output();
}

void sim_nreset_write(int value) {
  nreset_level = value ? 1 : 0;
}

int sim_nreset_read(void) {
  return nreset_level;
}

void sim_reset_target(void) {
  reset_target_count++;
  sim_nreset_write(0);
  sim_nreset_write(1);
}

void sim_delay_ms(uint32_t milliseconds) {
  delay_ms_total += milliseconds;
}

void sim_delay_us(uint32_t microseconds) {
  delay_us_total += microseconds;
}

uint32_t sim_selected_target(void) {
  return selected_target;
}

uint32_t sim_last_abort(void) {
  return abort_value;
}

uint32_t sim_last_output_bits(void) {
  return last_output_bits;
}

unsigned sim_output_clocks(void) {
  return output_count;
}

uint32_t sim_line_resets(void) {
  return line_reset_count;
}

uint32_t sim_parity_errors(void) {
  return parity_error_count;
}

uint32_t sim_reset_targets(void) {
  return reset_target_count;
}

uint32_t sim_delay_ms_total(void) {
  return delay_ms_total;
}

uint32_t sim_delay_us_total(void) {
  return delay_us_total;
}

uint32_t sim_memory_read(uint32_t address) {
  return memory[(address & 0x3FFu) >> 2];
}

void sim_memory_write(uint32_t address, uint32_t value) {
  memory[(address & 0x3FFu) >> 2] = value;
}
