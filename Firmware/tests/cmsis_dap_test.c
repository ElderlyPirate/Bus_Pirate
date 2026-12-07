/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Host-native conformance tests for the Bus Pirate v4 CMSIS-DAP core.
 *
 * The production dap.c, dap_core.c and dap_queue.c are compiled against the
 * mock dap_config.h and the cmsis_dap_sim.c target.  These tests cover packet
 * framing and command behaviour only; they are not hardware validation.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dap_core.h"
#include "dap_swo.h"
#include "cmsis_dap_sim.h"
#include "cmsis_dap_swo_sim.h"

static int failures;
static uint8_t response[1024];

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);             \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static uint32_t read_le32(const uint8_t *data) {
  return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
         ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void write_le32(uint8_t *data, uint32_t value) {
  data[0] = (uint8_t)value;
  data[1] = (uint8_t)(value >> 8);
  data[2] = (uint8_t)(value >> 16);
  data[3] = (uint8_t)(value >> 24);
}

static int parity32(uint32_t value) {
  value ^= value >> 16;
  value ^= value >> 8;
  value ^= value >> 4;
  value &= 0x0F;

  return (0x6996 >> value) & 1;
}

static int run(const uint8_t *request, int length) {
  int size = dap_core_process(request, length, response, (int)sizeof(response));

  if (size < 0) {
    printf("FAIL: dap_core_process(0x%02X) returned -1\n", request[0]);
    failures++;
    return 0;
  }

  return size;
}

static void begin_test(void) {
  sim_reset();
  sim_swo_reset();
  CHECK(dap_core_init() == 0);
}

static void connect_swd(void) {
  const uint8_t request[] = {0x02, 0x01};
  int size = run(request, (int)sizeof(request));

  CHECK(size == 2);
  CHECK(response[0] == 0x02);
  CHECK(response[1] == 0x01);
}

static void test_info(void) {
  const uint8_t vendor[] = {0x00, 0x01};
  const uint8_t product[] = {0x00, 0x02};
  const uint8_t version[] = {0x00, 0x04};
  const uint8_t packet_size[] = {0x00, 0xFF};
  const uint8_t capabilities[] = {0x00, 0xF0};
  const uint8_t swo_buffer[] = {0x00, 0xFD};
  int size;

  begin_test();

  size = run(vendor, (int)sizeof(vendor));
  CHECK(size == 2 + (int)strlen("Bus Pirate") + 1);
  CHECK(response[0] == 0x00);
  CHECK(response[1] == (uint8_t)(strlen("Bus Pirate") + 1));
  CHECK(memcmp(response + 2, "Bus Pirate", strlen("Bus Pirate")) == 0);

  size = run(product, (int)sizeof(product));
  CHECK(size == 2 + (int)strlen("Bus Pirate CMSIS-DAP") + 1);
  CHECK(response[1] == (uint8_t)(strlen("Bus Pirate CMSIS-DAP") + 1));
  CHECK(memcmp(response + 2, "Bus Pirate CMSIS-DAP",
               strlen("Bus Pirate CMSIS-DAP")) == 0);

  size = run(version, (int)sizeof(version));
  CHECK(size == 2 + (int)strlen("2.1.0") + 1);
  CHECK(memcmp(response + 2, "2.1.0", strlen("2.1.0")) == 0);

  size = run(packet_size, (int)sizeof(packet_size));
  CHECK(size == 4);
  CHECK(response[0] == 0x00);
  CHECK(response[1] == 2);
  CHECK(response[2] == 64);
  CHECK(response[3] == 0);

  size = run(capabilities, (int)sizeof(capabilities));
  CHECK(size == 3);
  CHECK(response[1] == 1);
  CHECK((response[2] & 0x01) != 0); /* SWD */
  CHECK((response[2] & 0x04) != 0); /* SWO UART */
  CHECK((response[2] & 0x10) != 0); /* Atomic commands */

  size = run(swo_buffer, (int)sizeof(swo_buffer));
  CHECK(size == 6);
  CHECK(response[0] == 0x00);
  CHECK(response[1] == 4);
  CHECK(read_le32(response + 2) == 512);
}

static void test_connect_and_configure(void) {
  const uint8_t host_status[] = {0x01, 0x00, 0x01};
  const uint8_t configure[] = {0x04, 0x00, 0x40, 0x00, 0x40, 0x00};
  const uint8_t delay[] = {0x09, 0x01, 0x00};
  const uint8_t clock[] = {0x11, 0x40, 0x42, 0x0F, 0x00};
  const uint8_t clock_zero[] = {0x11, 0x00, 0x00, 0x00, 0x00};
  const uint8_t reset_high[] = {0x10, 0x80, 0x80, 0x00, 0x00, 0x00, 0x00};
  const uint8_t reset_low[] = {0x10, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00};
  const uint8_t swdio_high[] = {0x10, 0x02, 0x02, 0x00, 0x00, 0x00, 0x00};
  const uint8_t transfer_abort[] = {0x07};
  const uint8_t disconnect[] = {0x03};
  int size;

  begin_test();
  connect_swd();

  size = run(host_status, (int)sizeof(host_status));
  CHECK(size == 2);
  CHECK(response[0] == 0x01);
  CHECK(response[1] == 0x00);

  size = run(configure, (int)sizeof(configure));
  CHECK(size == 2);
  CHECK(response[0] == 0x04);
  CHECK(response[1] == 0x00);

  size = run(delay, (int)sizeof(delay));
  CHECK(size == 2);
  CHECK(response[0] == 0x09);
  CHECK(response[1] == 0x00);
  CHECK(sim_delay_us_total() == 1);

  size = run(clock, (int)sizeof(clock));
  CHECK(size == 2);
  CHECK(response[0] == 0x11);
  CHECK(response[1] == 0x00);

  size = run(clock_zero, (int)sizeof(clock_zero));
  CHECK(size == 2);
  CHECK(response[0] == 0x11);
  CHECK(response[1] == 0xFF);

  size = run(reset_high, (int)sizeof(reset_high));
  CHECK(size == 2);
  CHECK(response[0] == 0x10);
  CHECK((response[1] & 0x80) != 0);

  size = run(reset_low, (int)sizeof(reset_low));
  CHECK(size == 2);
  CHECK(response[0] == 0x10);
  CHECK((response[1] & 0x80) == 0);

  size = run(swdio_high, (int)sizeof(swdio_high));
  CHECK(size == 2);
  CHECK(response[0] == 0x10);
  CHECK((response[1] & 0x02) != 0);

  /* Free-DAP handles abort outside the request queue and sends no reply. */
  size = run(transfer_abort, (int)sizeof(transfer_abort));
  CHECK(size == 0);

  size = run(disconnect, (int)sizeof(disconnect));
  CHECK(size == 2);
  CHECK(response[0] == 0x03);
  CHECK(response[1] == 0x00);
}

static void test_dp_idcode(void) {
  const uint8_t request[] = {0x05, 0x00, 0x01, 0x02};
  int size;

  begin_test();
  connect_swd();

  size = run(request, (int)sizeof(request));
  CHECK(size == 7);
  CHECK(response[0] == 0x05);
  CHECK(response[1] == 1);
  CHECK(response[2] == 0x01);
  CHECK(read_le32(response + 3) == SIM_IDCODE);
}

static void test_ap_memory(void) {
  const uint32_t address = 0x20000100;
  const uint32_t value = 0x12345678;
  uint8_t write_tar[8] = {0x05, 0x00, 0x01, 0x05, 0, 0, 0, 0};
  uint8_t write_drw[13] = {0x05, 0x00, 0x02, 0x05, 0, 0, 0, 0,
                           0x0D, 0,    0,    0,    0};
  uint8_t read_drw[] = {0x05, 0x00, 0x01, 0x0F};
  uint8_t write_abort[] = {0x08, 0x00, 0x1E, 0x00, 0x00, 0x00};
  const uint8_t reset_target[] = {0x0A};
  int size;

  begin_test();
  connect_swd();

  write_le32(write_tar + 4, address);
  size = run(write_tar, (int)sizeof(write_tar));
  CHECK(size == 3);
  CHECK(response[0] == 0x05);
  CHECK(response[1] == 1);
  CHECK(response[2] == 0x01);

  write_le32(write_drw + 4, address);
  write_le32(write_drw + 9, value);
  size = run(write_drw, (int)sizeof(write_drw));
  CHECK(size == 3);
  CHECK(response[0] == 0x05);
  CHECK(response[1] == 2);
  CHECK(response[2] == 0x01);
  CHECK(sim_memory_read(address) == value);

  /* Point TAR back at the word; the write auto-incremented it. */
  write_le32(write_tar + 4, address);
  size = run(write_tar, (int)sizeof(write_tar));
  CHECK(size == 3);

  size = run(read_drw, (int)sizeof(read_drw));
  CHECK(size == 7);
  CHECK(response[0] == 0x05);
  CHECK(response[1] == 1);
  CHECK(response[2] == 0x01);
  CHECK(read_le32(response + 3) == value);

  size = run(write_abort, (int)sizeof(write_abort));
  CHECK(size == 2);
  CHECK(response[0] == 0x08);
  CHECK(response[1] == 0x00);
  CHECK(sim_last_abort() == 0x1E);

  CHECK(sim_reset_targets() == 0);
  size = run(reset_target, (int)sizeof(reset_target));
  CHECK(size == 3);
  CHECK(response[0] == 0x0A);
  CHECK(response[1] == 0x00);
  CHECK(response[2] == 0x01);
  CHECK(sim_reset_targets() == 1);
}

static void test_transfer_block(void) {
  const uint32_t address = 0x20000200;
  const uint32_t values[4] = {0x11111111, 0x22222222, 0x33333333,
                              0x44444444};
  uint8_t write_tar[8] = {0x05, 0x00, 0x01, 0x05, 0, 0, 0, 0};
  uint8_t block_write[21] = {0x06, 0x00, 0x04, 0x00, 0x0D};
  uint8_t block_read[] = {0x06, 0x00, 0x04, 0x00, 0x0F};
  int size;

  begin_test();
  connect_swd();

  write_le32(write_tar + 4, address);
  size = run(write_tar, (int)sizeof(write_tar));
  CHECK(size == 3);

  for (int i = 0; i < 4; i++) {
    write_le32(block_write + 5 + (i * 4), values[i]);
  }

  size = run(block_write, (int)sizeof(block_write));
  CHECK(size == 4);
  CHECK(response[0] == 0x06);
  CHECK(response[1] == 4);
  CHECK(response[2] == 0);
  CHECK(response[3] == 0x01);

  for (int i = 0; i < 4; i++) {
    CHECK(sim_memory_read(address + (i * 4)) == values[i]);
  }

  write_le32(write_tar + 4, address);
  size = run(write_tar, (int)sizeof(write_tar));
  CHECK(size == 3);

  size = run(block_read, (int)sizeof(block_read));
  CHECK(size == 20);
  CHECK(response[0] == 0x06);
  CHECK(response[1] == 4);
  CHECK(response[2] == 0);
  CHECK(response[3] == 0x01);
  for (int i = 0; i < 4; i++) {
    CHECK(read_le32(response + 4 + (i * 4)) == values[i]);
  }

  CHECK(sim_parity_errors() == 0);
}

static void test_swj_sequence(void) {
  const uint8_t request[] = {0x12, 16, 0x33, 0xCC};
  int size;

  begin_test();
  connect_swd();

  size = run(request, (int)sizeof(request));
  CHECK(size == 2);
  CHECK(response[0] == 0x12);
  CHECK(response[1] == 0x00);
  CHECK(sim_last_output_bits() == 0xCC33);
}

static void test_swj_sequence_256(void) {
  uint8_t block[39] = {0x7F, 2, 0x12, 0};
  uint8_t *sequence = block + 2;

  memset(sequence + 2, 0xFF, 16);
  memset(sequence + 18, 0xAA, 12);
  write_le32(sequence + 30, 0x44332211);
  block[36] = 0x09;
  block[37] = 1;

  begin_test();
  connect_swd();
  CHECK(dap_core_process(sequence, 33, response, (int)sizeof(response)) == -1);
  CHECK(sim_output_clocks() == 0);
  CHECK(run(sequence, 34) == 2);
  CHECK(response[0] == 0x12 && response[1] == 0);
  CHECK(sim_output_clocks() == 256);
  CHECK(sim_line_resets() == 1);
  CHECK(sim_last_output_bits() == 0x44332211);

  CHECK(run(block, (int)sizeof(block)) == 6);
  CHECK(memcmp(response, "\x7f\x02\x12\x00\x09\x00", 6) == 0);
  CHECK(sim_output_clocks() == 512);
  CHECK(sim_delay_us_total() == 1);
}

static void test_swd_sequence(void) {
  const uint32_t targetsel = 0x04740041;
  uint8_t line_reset[10] = {0x1D, 1, 0x38, 0xFF, 0xFF,
                            0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  uint8_t target_select[32];
  int offset = 0;
  int size;

  begin_test();
  connect_swd();

  size = run(line_reset, (int)sizeof(line_reset));
  CHECK(size == 2);
  CHECK(response[0] == 0x1D);
  CHECK(response[1] == 0x00);
  CHECK(sim_line_resets() >= 1);

  begin_test();
  connect_swd();

  target_select[offset++] = 0x1D;
  target_select[offset++] = 4;
  target_select[offset++] = 0x38;
  for (int i = 0; i < 7; i++) {
    target_select[offset++] = 0xFF;
  }
  target_select[offset++] = 0x08;
  target_select[offset++] = 0x99; /* DP write TARGETSEL request */
  target_select[offset++] = 0x85; /* read Trn + ACK + Trn */
  target_select[offset++] = 0x21; /* 32 data bits + parity */
  write_le32(target_select + offset, targetsel);
  offset += 4;
  target_select[offset++] = (uint8_t)parity32(targetsel);

  size = run(target_select, offset);
  CHECK(size == 3);
  CHECK(response[0] == 0x1D);
  CHECK(response[1] == 0x00);
  CHECK(sim_line_resets() >= 1);
  CHECK(sim_selected_target() == targetsel);
  CHECK(sim_parity_errors() == 0);
}

static void test_malformed_requests(void) {
  const uint8_t short_info[] = {0x00};
  const uint8_t short_clock[] = {0x11, 0x00, 0x00};
  const uint8_t short_abort[] = {0x08, 0x00};
  const uint8_t huge_block[] = {0x06, 0x00, 0xFE, 0x7F, 0x0F};
  int size;

  begin_test();

  size = dap_core_process(short_info, (int)sizeof(short_info), response,
                          (int)sizeof(response));
  CHECK(size == -1);

  size = dap_core_process(short_clock, (int)sizeof(short_clock), response,
                          (int)sizeof(response));
  CHECK(size == -1);

  size = dap_core_process(short_abort, (int)sizeof(short_abort), response,
                          (int)sizeof(response));
  CHECK(size == -1);

  size = dap_core_process(huge_block, (int)sizeof(huge_block), response,
                          (int)sizeof(response));
  CHECK(size == -1);
}

static void test_buffer_error_isolation(void) {
  const uint8_t vendor[] = {0x00, 0x01};
  const uint8_t swo_info[] = {0x00, 0xFD};
  const uint8_t execute_delay[] = {0x7F, 1, 0x09, 1, 0};

  begin_test();
  /* The vendor string overflows this small buffer in Free-DAP. */
  CHECK(dap_core_process(vendor, (int)sizeof(vendor), response, 3) == -1);
  /* These successful wrapper commands must not inherit that error. */
  CHECK(run(swo_info, (int)sizeof(swo_info)) == 6);
  CHECK(run(execute_delay, (int)sizeof(execute_delay)) == 4);
  CHECK(sim_delay_us_total() == 1);
  CHECK(memcmp(response, "\x7f\x01\x09\x00", 4) == 0);
}

static void test_clock_response_bounds(void) {
  const uint8_t zero_clock[] = {0x11, 0, 0, 0, 0};
  const uint8_t clock[] = {0x11, 0x40, 0x42, 0x0F, 0};
  uint8_t output[2] = {0xcc, 0xcc};

  begin_test();
  CHECK(dap_core_process(zero_clock, (int)sizeof(zero_clock), output, 1) == -1);
  CHECK(output[1] == 0xcc);
  CHECK(dap_core_process(clock, (int)sizeof(clock), output, 1) == -1);
  CHECK(output[1] == 0xcc);
}

static void test_vendor_exit(void) {
  const uint8_t exit_request[] = {0x80, 0x00};
  const uint8_t bad_exit[] = {0x80, 0x01};
  const uint8_t info[] = {0x00, 0x01};
  int size;

  begin_test();

  size = run(exit_request, (int)sizeof(exit_request));
  CHECK(size == 2);
  CHECK(response[0] == 0x80);
  CHECK(response[1] == 0x00);
  CHECK(dap_core_should_exit());

  size = dap_core_process(bad_exit, (int)sizeof(bad_exit), response,
                          (int)sizeof(response));
  CHECK(size == -1);
  CHECK(!dap_core_should_exit());

  size = run(info, (int)sizeof(info));
  CHECK(size > 0);
  CHECK(!dap_core_should_exit());
}

static void test_queued_commands(void) {
  const uint8_t queue_first[] = {0x7E, 0x02, 0x12, 0x10, 0x33,
                                 0xCC, 0x09, 0x01, 0x00};
  const uint8_t queue_second[] = {0x7E, 0x01, 0x09, 0x01, 0x00};
  const uint8_t final_connect[] = {0x02, 0x01};
  const uint8_t execute[] = {0x7F, 0x02, 0x09, 0x02, 0x00, 0x00, 0xFF};
  const uint8_t execute_caps[] = {0x7F, 0x01, 0x00, 0xF0};
  int size;

  begin_test();

  /* Each 0x7E packet is a complete atomic block and answers immediately. */
  size = run(queue_first, (int)sizeof(queue_first));
  CHECK(size == 6);
  CHECK(response[0] == 0x7F);
  CHECK(response[1] == 2);
  CHECK(response[2] == 0x12);
  CHECK(response[3] == 0x00);
  CHECK(response[4] == 0x09);
  CHECK(response[5] == 0x00);
  CHECK(sim_last_output_bits() == 0xCC33);
  CHECK(sim_delay_us_total() == 1);

  size = run(queue_second, (int)sizeof(queue_second));
  CHECK(size == 4);
  CHECK(response[0] == 0x7F);
  CHECK(response[1] == 1);
  CHECK(response[2] == 0x09);
  CHECK(response[3] == 0x00);
  CHECK(sim_delay_us_total() == 2);

  /* A normal command is answered directly; no queued block is prepended. */
  size = run(final_connect, (int)sizeof(final_connect));
  CHECK(size == 2);
  CHECK(response[0] == 0x02);
  CHECK(response[1] == 0x01);
  CHECK(sim_delay_us_total() == 2);

  size = run(execute, (int)sizeof(execute));
  CHECK(size == 8);
  CHECK(response[0] == 0x7F);
  CHECK(response[1] == 2);
  CHECK(response[2] == 0x09);
  CHECK(response[3] == 0x00);
  CHECK(response[4] == 0x00);
  CHECK(response[5] == 0x02);
  CHECK(response[6] == 0x40);
  CHECK(response[7] == 0x00);
  CHECK(sim_delay_us_total() == 4);

  size = run(execute_caps, (int)sizeof(execute_caps));
  CHECK(size == 5);
  CHECK(response[0] == 0x7F);
  CHECK(response[1] == 1);
  CHECK(response[2] == 0x00);
  CHECK(response[3] == 0x01);
  CHECK(response[4] == 0x15);

  CHECK(sim_parity_errors() == 0);
}

static void test_swo(void) {
  const uint8_t transport_data[] = {0x17, 0x01};
  const uint8_t transport_none[] = {0x17, 0x00};
  const uint8_t transport_stream[] = {0x17, 0x02};
  const uint8_t mode_uart[] = {0x18, 0x01};
  const uint8_t mode_off[] = {0x18, 0x00};
  const uint8_t mode_manchester[] = {0x18, 0x02};
  const uint8_t baud_1m[] = {0x19, 0x40, 0x42, 0x0F, 0x00};
  const uint8_t control_start[] = {0x1A, 0x01};
  const uint8_t control_stop[] = {0x1A, 0x00};
  const uint8_t status[] = {0x1B};
  const uint8_t data_8[] = {0x1C, 0x08, 0x00};
  const uint8_t data_0[] = {0x1C, 0x00, 0x00};
  const uint8_t extended_none[] = {0x1E, 0x00};
  const uint8_t extended_status[] = {0x1E, 0x01};
  const uint8_t extended_count[] = {0x1E, 0x02};
  const uint8_t extended_time[] = {0x1E, 0x04};
  const uint8_t extended[] = {0x1E, 0x07};
  const uint8_t queued[] = {0x7F, 0x04,
                            0x17, 0x01,
                            0x18, 0x01,
                            0x19, 0x40, 0x42, 0x0F, 0x00,
                            0x1A, 0x01};
  const uint8_t text[] = "BP-SWO";
  const uint8_t tail[] = {0xAA, 0x55, 0x7E};
  const uint8_t short_transport[] = {0x17};
  const uint8_t short_baud[] = {0x19, 0x00, 0x00};
  const uint8_t short_data[] = {0x1C, 0x01};
  const uint8_t short_extended[] = {0x1E};
  int size;

  begin_test();

  size = run(transport_data, (int)sizeof(transport_data));
  CHECK(size == 2);
  CHECK(response[0] == 0x17);
  CHECK(response[1] == 0x00);

  size = run(mode_uart, (int)sizeof(mode_uart));
  CHECK(size == 2);
  CHECK(response[0] == 0x18);
  CHECK(response[1] == 0x00);

  size = run(baud_1m, (int)sizeof(baud_1m));
  CHECK(size == 5);
  CHECK(response[0] == 0x19);
  CHECK(read_le32(response + 1) == 1000000);

  size = run(control_start, (int)sizeof(control_start));
  CHECK(size == 2);
  CHECK(response[1] == 0x00);
  CHECK(sim_swo_is_started());
  CHECK(sim_swo_starts() == 1);
  CHECK(sim_swo_last_baud() == 1000000);

  size = run(status, (int)sizeof(status));
  CHECK(size == 6);
  CHECK(response[0] == 0x1B);
  CHECK((response[1] & 0x01) != 0);
  CHECK(read_le32(response + 2) == 0);

  sim_swo_inject(text, (int)sizeof(text) - 1);
  size = run(status, (int)sizeof(status));
  CHECK(size == 6);
  CHECK(read_le32(response + 2) == 6);

  size = run(data_8, (int)sizeof(data_8));
  CHECK(size == 10);
  CHECK(response[0] == 0x1C);
  CHECK((response[1] & 0x01) != 0);
  CHECK(response[2] == 6);
  CHECK(response[3] == 0);
  CHECK(memcmp(response + 4, text, sizeof(text) - 1) == 0);

  size = run(data_0, (int)sizeof(data_0));
  CHECK(size == 4);
  CHECK(response[2] == 0);
  CHECK(response[3] == 0);

  size = run(data_8, (int)sizeof(data_8));
  CHECK(size == 4);
  CHECK(response[2] == 0);

  size = run(control_stop, (int)sizeof(control_stop));
  CHECK(size == 2);
  CHECK(response[1] == 0x00);
  CHECK(!sim_swo_is_started());
  CHECK(sim_swo_stops() == 1);

  size = run(status, (int)sizeof(status));
  CHECK(size == 6);
  CHECK((response[1] & 0x01) == 0);

  /* A new start flushes the previous capture and its sticky flags. */
  size = run(control_start, (int)sizeof(control_start));
  CHECK(size == 2);
  CHECK(response[1] == 0x00);
  CHECK(sim_swo_starts() == 2);
  size = run(status, (int)sizeof(status));
  CHECK(size == 6);
  CHECK(read_le32(response + 2) == 0);

  sim_swo_inject_error();
  sim_swo_inject_overrun();
  size = run(status, (int)sizeof(status));
  CHECK(size == 6);
  CHECK((response[1] & 0x40) != 0);
  CHECK((response[1] & 0x80) != 0);

  /* Extended status returns only the selected, supported fields. */
  sim_swo_inject(tail, (int)sizeof(tail));
  CHECK(run(extended_none, (int)sizeof(extended_none)) == 1);
  CHECK(response[0] == 0x1E);
  CHECK(run(extended_status, (int)sizeof(extended_status)) == 2);
  CHECK(response[1] == 0xC1);
  CHECK(run(extended_count, (int)sizeof(extended_count)) == 5);
  CHECK(read_le32(response + 1) == 3);
  CHECK(run(extended_time, (int)sizeof(extended_time)) == 1);
  size = run(extended, (int)sizeof(extended));
  CHECK(size == 6);
  CHECK(response[0] == 0x1E);
  CHECK(response[1] == 0xC1);
  CHECK(read_le32(response + 2) == 3);
  CHECK(dap_core_process(extended, (int)sizeof(extended), response, 5) == -1);

  /* Unsupported transport/mode and an unconfigured start are errors. */
  size = run(transport_stream, (int)sizeof(transport_stream));
  CHECK(size == 2);
  CHECK(response[1] == 0xFF);
  size = run(mode_manchester, (int)sizeof(mode_manchester));
  CHECK(size == 2);
  CHECK(response[1] == 0xFF);

  begin_test();
  size = run(control_start, (int)sizeof(control_start));
  CHECK(size == 2);
  CHECK(response[1] == 0xFF);

  size = run(transport_data, (int)sizeof(transport_data));
  CHECK(response[1] == 0x00);
  size = run(mode_off, (int)sizeof(mode_off));
  CHECK(response[1] == 0x00);
  size = run(control_start, (int)sizeof(control_start));
  CHECK(response[1] == 0xFF);

  size = run(transport_none, (int)sizeof(transport_none));
  CHECK(response[1] == 0x00);

  /* An unsupported baud rate returns zero, not the requested value. */
  begin_test();
  sim_swo_set_supported(false);
  size = run(baud_1m, (int)sizeof(baud_1m));
  CHECK(size == 5);
  CHECK(read_le32(response + 1) == 0);
  sim_swo_set_supported(true);

  /* A response that does not fit the caller's buffer is clamped. */
  begin_test();
  size = run(transport_data, (int)sizeof(transport_data));
  CHECK(response[1] == 0x00);
  size = run(mode_uart, (int)sizeof(mode_uart));
  CHECK(response[1] == 0x00);
  size = run(baud_1m, (int)sizeof(baud_1m));
  CHECK(read_le32(response + 1) == 1000000);
  size = run(control_start, (int)sizeof(control_start));
  CHECK(response[1] == 0x00);
  sim_swo_inject(text, (int)sizeof(text) - 1);
  size = dap_core_process(data_8, (int)sizeof(data_8), response, 8);
  CHECK(size == 8);
  CHECK(response[2] == 4);
  CHECK(response[3] == 0);
  CHECK(memcmp(response + 4, text, 4) == 0);

  /* SWO commands also work inside a DAP_ExecuteCommands block. */
  begin_test();
  size = run(queued, (int)sizeof(queued));
  CHECK(size == 13);
  CHECK(response[0] == 0x7F);
  CHECK(response[1] == 4);
  CHECK(response[2] == 0x17);
  CHECK(response[3] == 0x00);
  CHECK(response[4] == 0x18);
  CHECK(response[5] == 0x00);
  CHECK(response[6] == 0x19);
  CHECK(read_le32(response + 7) == 1000000);
  CHECK(response[11] == 0x1A);
  CHECK(response[12] == 0x00);
  CHECK(sim_swo_starts() == 1);

  /* Truncated SWO requests are rejected before any handler runs. */
  CHECK(dap_core_process(short_transport, (int)sizeof(short_transport),
                         response, (int)sizeof(response)) == -1);
  CHECK(dap_core_process(short_baud, (int)sizeof(short_baud), response,
                         (int)sizeof(response)) == -1);
  CHECK(dap_core_process(short_data, (int)sizeof(short_data), response,
                         (int)sizeof(response)) == -1);
  CHECK(dap_core_process(short_extended, (int)sizeof(short_extended), response,
                         (int)sizeof(response)) == -1);
}

static void test_swo_ring_capacity(void) {
  const uint8_t setup[] = {0x7F, 4, 0x17, 1, 0x18, 1,
                            0x19, 0x40, 0x42, 0x0F, 0, 0x1A, 1};
  const uint8_t status[] = {0x1B};
  const uint8_t data[] = {0x1C, 0xFF, 0xFF};
  uint8_t payload[DAP_SWO_BUFFER_SIZE];

  begin_test();
  CHECK(run(setup, (int)sizeof(setup)) == 13);
  for (size_t i = 0; i < sizeof(payload); ++i) {
    payload[i] = (uint8_t)(i ^ (i >> 8));
  }

  /* Fill and drain across both the slot and 16-bit cursor wraps. */
  for (unsigned round = 0; round < UINT16_MAX / DAP_SWO_BUFFER_SIZE + 2; ++round) {
    sim_swo_inject(payload, (int)sizeof(payload));
    CHECK(run(status, (int)sizeof(status)) == 6);
    if (read_le32(response + 2) != sizeof(payload)) {
      CHECK(read_le32(response + 2) == sizeof(payload));
      return;
    }
    if (round == 0) {
      CHECK(response[1] == 0x01);
      sim_swo_inject(payload, 1);
      CHECK(run(status, (int)sizeof(status)) == 6);
      CHECK(response[1] == 0x81);
      CHECK(read_le32(response + 2) == sizeof(payload));
    }

    for (size_t offset = 0; offset < sizeof(payload); offset += 60) {
      size_t count = sizeof(payload) - offset;
      if (count > 60) {
        count = 60;
      }
      CHECK(dap_core_process(data, (int)sizeof(data), response, 64) == (int)(4 + count));
      CHECK(response[2] == count && response[3] == 0);
      CHECK(memcmp(response + 4, payload + offset, count) == 0);
    }
    CHECK(run(status, (int)sizeof(status)) == 6);
    CHECK(read_le32(response + 2) == 0);
  }
}

int main(void) {
  test_info();
  test_connect_and_configure();
  test_dp_idcode();
  test_ap_memory();
  test_transfer_block();
  test_swj_sequence();
  test_swj_sequence_256();
  test_swd_sequence();
  test_malformed_requests();
  test_buffer_error_isolation();
  test_clock_response_bounds();
  test_vendor_exit();
  test_queued_commands();
  test_swo();
  test_swo_ring_capacity();

  if (failures != 0) {
    printf("%d CMSIS-DAP core test(s) failed\n", failures);
    return 1;
  }

  printf("CMSIS-DAP core tests passed (host simulation only)\n");
  return 0;
}
