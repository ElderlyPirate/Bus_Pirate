/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Host-native dap_config.h for the CMSIS-DAP core conformance tests.
 *
 * The Python driver copies this file into the test build directory as
 * dap_config.h.  The pin operations drive cmsis_dap_sim.c, which decodes the
 * SWD bit stream instead of touching PIC24 registers.
 */

#ifndef BP_CMSIS_DAP_MOCK_CONFIG_H
#define BP_CMSIS_DAP_MOCK_CONFIG_H

#include <stdint.h>

#include "cmsis_dap_sim.h"

#define DAP_CONFIG_DEFAULT_PORT 1 /* DAP_PORT_SWD */
#define DAP_CONFIG_DEFAULT_CLOCK (1000000UL / 32UL)

#define DAP_CONFIG_PACKET_SIZE 64
#define DAP_CONFIG_PACKET_COUNT 1

#define BP_CMSIS_DAP_TIMING_CLOCK_SCALE 32U
#define BP_CMSIS_DAP_TIMING_MIN_SCALED_CLOCK 16U
#define BP_CMSIS_DAP_TIMING_MAX_SCALED_CLOCK 32767U

#define DAP_CONFIG_VENDOR_STR "Bus Pirate"
#define DAP_CONFIG_PRODUCT_STR "Bus Pirate CMSIS-DAP"
#define DAP_CONFIG_CMSIS_DAP_VER_STR "2.1.0"
#define DAP_CONFIG_FW_VER_STR "9.0"

#define DAP_CONFIG_PERFORMANCE_ATTR
#define DAP_CONFIG_DELAY_CONSTANT 64
#define DAP_CONFIG_FAST_CLOCK 1000000

#define DAP_CONFIG_DELAY_US(microseconds) sim_delay_us(microseconds)

static inline void DAP_CONFIG_SWCLK_TCK_write(int value) {
  sim_swclk_write(value);
}

static inline void DAP_CONFIG_SWCLK_TCK_set(void) {
  sim_swclk_set();
}

static inline void DAP_CONFIG_SWCLK_TCK_clr(void) {
  sim_swclk_clr();
}

static inline int DAP_CONFIG_SWCLK_TCK_read(void) {
  return sim_swclk_read();
}

static inline void DAP_CONFIG_SWDIO_TMS_write(int value) {
  sim_swdio_write(value);
}

static inline int DAP_CONFIG_SWDIO_TMS_read(void) {
  return sim_swdio_read();
}

static inline void DAP_CONFIG_SWDIO_TMS_in(void) {
  sim_swdio_in();
}

static inline void DAP_CONFIG_SWDIO_TMS_out(void) {
  sim_swdio_out();
}

static inline void DAP_CONFIG_TDI_write(int value) {
  (void)value;
}

static inline void DAP_CONFIG_TDO_write(int value) {
  (void)value;
}

static inline int DAP_CONFIG_TDI_read(void) {
  return 0;
}

static inline int DAP_CONFIG_TDO_read(void) {
  return 0;
}

static inline void DAP_CONFIG_nTRST_write(int value) {
  (void)value;
}

static inline int DAP_CONFIG_nTRST_read(void) {
  return 0;
}

static inline void DAP_CONFIG_nRESET_write(int value) {
  sim_nreset_write(value);
}

static inline int DAP_CONFIG_nRESET_read(void) {
  return sim_nreset_read();
}

static inline void DAP_CONFIG_SETUP(void) {
  sim_setup();
}

static inline void DAP_CONFIG_DISCONNECT(void) {
  sim_disconnect();
}

static inline void DAP_CONFIG_CONNECT_SWD(void) {
  sim_connect_swd();
}

static inline void DAP_CONFIG_LED(int index, int state) {
  sim_led(index, state);
}

static inline void DAP_CONFIG_DELAY(uint32_t cycles) {
  (void)cycles;
}

#define DAP_CONFIG_RESET_TARGET_FN sim_reset_target

#endif /* !BP_CMSIS_DAP_MOCK_CONFIG_H */
