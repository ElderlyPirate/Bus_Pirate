/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_config.h
 *
 * @brief Free-DAP configuration and SWD physical layer for the Bus Pirate v4.
 *
 * The v4 header uses the normal bus pins:
 *
 * | Signal | Bus Pirate pin | PIC24FJ256GB106 pin |
 * |---|---|---|
 * | SWCLK  | CLK            | RD2                 |
 * | SWDIO  | MOSI           | RD1                 |
 * | nRESET | AUX            | RD5                 |
 * | SWO    | MISO           | RD3                 |
 *
 * nRESET is AUX rather than CS because CS is not otherwise used by SWD and
 * AUX is the conventional Bus Pirate reset/side signal.  SWO is an input only.
 * The CMSIS-DAP personality captures it with the UART2 receiver (dap_swo_hw.c);
 * the pin hook below remains for a future software decoder.
 *
 * All timing values live in the BP_CMSIS_DAP_TIMING_* block below.  They are
 * conservative estimates for FCY = 16 MHz, not calibrated measurements.  SWD
 * timing and the real clock ceiling remain bench-pending.
 *
 * This file must stay a header-only physical layer.  If a future change needs
 * out-of-line code, add swd_phy.c/h rather than growing this file.
 */

#ifndef BP_CMSIS_DAP_DAP_CONFIG_H
#define BP_CMSIS_DAP_DAP_CONFIG_H

#include "base.h"

/*
 * LAT aliases are present in the combined tree but not in the core family
 * base.  Supply the v4 bit aliases locally so the family stays buildable on
 * core; the combined image's definitions win when present.
 */
#ifndef BP_CLK_LAT
#define BP_CLK_LAT LATDbits.LATD2
#endif
#ifndef BP_MOSI_LAT
#define BP_MOSI_LAT LATDbits.LATD1
#endif
#ifndef BP_MISO_LAT
#define BP_MISO_LAT LATDbits.LATD3
#endif
#ifndef BP_AUX0_LAT
#define BP_AUX0_LAT LATDbits.LATD5
#endif

/*- Timing and pin constants ------------------------------------------------*/

/*
 * Free-DAP stores the requested SWD frequency in a plain int.  XC16 int is
 * 16 bits, so a raw 1 MHz request would truncate before dap_setup_clock()
 * sees it.  The wrapper scales DAP_SWJ_Clock requests by this factor:
 *
 *     scaled = frequency / BP_CMSIS_DAP_TIMING_CLOCK_SCALE
 *
 * and compensates with the delay constant below.  Keep the two values in
 * sync:
 *
 *     delay = (DAP_CONFIG_DELAY_CONSTANT * 1000) / scaled_frequency
 *           = (64000 * SCALE) / frequency
 *           = 2048000 / frequency
 *
 * One DAP_CONFIG_DELAY() iteration is intended to be about four instruction
 * cycles (250 ns at FCY = 16 MHz), so 1 MHz gives two iterations per half
 * period.  All of this is a bench-calibration starting point, not a measured
 * timing guarantee.  Bench: 1 MHz->357-370 kHz, 500 kHz->250 kHz, 250 kHz->
 * 156.25 kHz, 100 kHz->71.43 kHz; the GPIO bit-loop overhead dominates, so
 * the requested rate is not reached yet.
 */
#define BP_CMSIS_DAP_TIMING_CLOCK_SCALE 32U
#define BP_CMSIS_DAP_TIMING_DELAY_CONSTANT 64UL
#define BP_CMSIS_DAP_TIMING_MIN_SCALED_CLOCK 16U
/* 1 MHz until the delay calibration is measured; higher requests clamp here. */
#define BP_CMSIS_DAP_TIMING_MAX_SCALED_CLOCK 31250U

/*
 * Conservative initial rate.  DAP_CONFIG_DEFAULT_CLOCK is the scaled value
 * consumed by dap_init(), so 31250 corresponds to about 1 MHz.
 */
#define BP_CMSIS_DAP_TIMING_DEFAULT_CLOCK_HZ 1000000UL
#define BP_CMSIS_DAP_TIMING_DEFAULT_CLOCK_SCALED \
  (BP_CMSIS_DAP_TIMING_DEFAULT_CLOCK_HZ / BP_CMSIS_DAP_TIMING_CLOCK_SCALE)

/*
 * Keep all requests on the slow (delay-counted) path.  The no-delay fast path
 * is compiled but not selected: the clamp is 31250, so no host request can
 * reach the uncalibrated fast path until it is measured.
 */
#define BP_CMSIS_DAP_TIMING_FAST_CLOCK_HZ 32768UL

/* DAP_ResetTarget drives nRESET low for this long, then releases it. */
#define BP_CMSIS_DAP_TIMING_RESET_PULSE_MS 10U
#define BP_CMSIS_DAP_TIMING_RESET_SETTLE_MS 10U

/*- Free-DAP configuration --------------------------------------------------*/

#define DAP_CONFIG_DEFAULT_PORT DAP_PORT_SWD
#define DAP_CONFIG_DEFAULT_CLOCK BP_CMSIS_DAP_TIMING_DEFAULT_CLOCK_SCALED

#define DAP_CONFIG_PACKET_SIZE 64
#define DAP_CONFIG_PACKET_COUNT 1

/*
 * DAP_CONFIG_PRODUCT_STR must contain "CMSIS-DAP" for the standard host
 * drivers.  Keep these strings in sync with the USB descriptors when the
 * bulk personality is linked.
 */
#define DAP_CONFIG_VENDOR_STR "Bus Pirate"
#define DAP_CONFIG_PRODUCT_STR "Bus Pirate CMSIS-DAP"
#define DAP_CONFIG_SER_NUM_STR "00000001"
#define DAP_CONFIG_CMSIS_DAP_VER_STR "2.1.0"
#define DAP_CONFIG_FW_VER_STR "9.0"

/* JTAG is deliberately not part of the SWD personality. */

/* No RAM function copy is needed on the PIC24; flash execution is fine. */
#define DAP_CONFIG_PERFORMANCE_ATTR

#define DAP_CONFIG_DELAY_CONSTANT BP_CMSIS_DAP_TIMING_DELAY_CONSTANT
#define DAP_CONFIG_FAST_CLOCK BP_CMSIS_DAP_TIMING_FAST_CLOCK_HZ

/*
 * DAP_Delay and the SWJ_Pins wait use microseconds.  The wrapper handles both
 * so they are independent of the SWD clock constant.
 */
#define DAP_CONFIG_DELAY_US(microseconds) bp_delay_us((uint16_t)(microseconds))

/*- Pin helpers -------------------------------------------------------------*/

/*
 * Outputs are written through LATx, not PORTx: a PORT write is a
 * read-modify-write whose read side samples the pin (see hardwarev4.h).
 * Inputs are read through PORTx.
 */

static inline void DAP_CONFIG_SWCLK_TCK_write(int value) {
  BP_CLK_LAT = value ? HIGH : LOW;
  BP_CLK_DIR = OUTPUT;
}

static inline void DAP_CONFIG_SWCLK_TCK_set(void) {
  BP_CLK_LAT = HIGH;
  BP_CLK_DIR = OUTPUT;
}

static inline void DAP_CONFIG_SWCLK_TCK_clr(void) {
  BP_CLK_LAT = LOW;
  BP_CLK_DIR = OUTPUT;
}

static inline int DAP_CONFIG_SWCLK_TCK_read(void) {
  return BP_CLK ? 1 : 0;
}

static inline void DAP_CONFIG_SWDIO_TMS_write(int value) {
  BP_MOSI_LAT = value ? HIGH : LOW;
  BP_MOSI_DIR = OUTPUT;
}

static inline int DAP_CONFIG_SWDIO_TMS_read(void) {
  return BP_MOSI ? 1 : 0;
}

static inline void DAP_CONFIG_SWDIO_TMS_in(void) {
  BP_MOSI_DIR = INPUT;
}

static inline void DAP_CONFIG_SWDIO_TMS_out(void) {
  BP_MOSI_DIR = OUTPUT;
}

static inline void DAP_CONFIG_nRESET_write(int value) {
  BP_AUX0_LAT = value ? HIGH : LOW;
  BP_AUX0_DIR = OUTPUT;
}

static inline int DAP_CONFIG_nRESET_read(void) {
  return BP_AUX0 ? 1 : 0;
}

/* JTAG signals are not connected in this personality. */
static inline void DAP_CONFIG_TDI_write(int value) {
  (void)value;
}

static inline void DAP_CONFIG_TDO_write(int value) {
  (void)value;
}

static inline void DAP_CONFIG_nTRST_write(int value) {
  (void)value;
}

static inline int DAP_CONFIG_TDI_read(void) {
  return 0;
}

static inline int DAP_CONFIG_TDO_read(void) {
  return 0;
}

static inline int DAP_CONFIG_nTRST_read(void) {
  return 0;
}

/**
 * @brief Samples the SWO input (MISO).
 *
 * The UART2 receiver owns MISO during SWO capture; this hook is unused by the
 * current capture path and remains for a future software decoder.
 */
static inline int BP_CMSIS_DAP_SWO_READ(void) {
  return BP_MISO ? 1 : 0;
}

/*- Pin-state transitions ---------------------------------------------------*/

static inline void bp_cmsis_dap_pins_release(void) {
  /* Do not drive a falling edge on nRESET or SWCLK while releasing them. */
  BP_AUX0_DIR = INPUT;
  BP_CLK_DIR = INPUT;
  BP_MOSI_DIR = INPUT;
  BP_MISO_DIR = INPUT;

  BP_CLK_ODC = PUSH_PULL;
  BP_MOSI_ODC = PUSH_PULL;
  BP_AUX_ODC = PUSH_PULL;

  BP_CLK_LAT = LOW;
  BP_MOSI_LAT = LOW;
  BP_AUX0_LAT = LOW;
  BP_MISO_LAT = LOW;
}

static inline void DAP_CONFIG_SETUP(void) {
  bp_cmsis_dap_pins_release();
}

static inline void DAP_CONFIG_DISCONNECT(void) {
  bp_cmsis_dap_pins_release();
}

static inline void DAP_CONFIG_CONNECT_SWD(void) {
  BP_CLK_ODC = PUSH_PULL;
  BP_MOSI_ODC = PUSH_PULL;
  BP_AUX_ODC = PUSH_PULL;

  /* Set the latches before changing direction, then idle all outputs high. */
  BP_CLK_LAT = HIGH;
  BP_CLK_DIR = OUTPUT;

  BP_MOSI_LAT = HIGH;
  BP_MOSI_DIR = OUTPUT;

  BP_AUX0_LAT = HIGH;
  BP_AUX0_DIR = OUTPUT;

  BP_MISO_DIR = INPUT;
}

/*- Optional Free-DAP hooks -------------------------------------------------*/

static inline void bp_cmsis_dap_reset_target(void) {
  BP_AUX0_LAT = LOW;
  BP_AUX0_DIR = OUTPUT;
  bp_delay_ms(BP_CMSIS_DAP_TIMING_RESET_PULSE_MS);

  BP_AUX0_LAT = HIGH;
  bp_delay_ms(BP_CMSIS_DAP_TIMING_RESET_SETTLE_MS);
}

#define DAP_CONFIG_RESET_TARGET_FN bp_cmsis_dap_reset_target

static inline void DAP_CONFIG_LED(int index, int state) {
  (void)index;
  (void)state;
}

/*- Delay -------------------------------------------------------------------*/

__attribute__((always_inline))
static inline void DAP_CONFIG_DELAY(uint32_t cycles) {
  while (cycles-- != 0U) {
    __asm__ volatile("nop");
  }
}

#endif /* !BP_CMSIS_DAP_DAP_CONFIG_H */
