/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0. See
 * ../../LICENSES/Apache-2.0.txt and ../../NOTICE for terms and provenance.
 * USB protocol constants are not a relicensing of the linked USB stack.
 */

#include "configuration.h"
#ifdef BUSPIRATEV4
#include "base.h"
#include "core.h"
#include "uart_programming.h"
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
#include "uart2.h"
#include <stdio.h>
#endif

static cdc_io_status_t uart_last_result = CDC_IO_INVALID;

void uart_programming_report(void) {
  uart_bridge_status_t status;
  uart_bridge_status(&status);
  bp_write_line(uart_bridge_result_text(uart_last_result));
  bp_write_string("UART fault=");
  bp_write_dec_byte(status.error);
  bp_write_string(" abort=");
  bp_write_dec_byte(status.abort_reason);
  bpBR;
}

/* No oscillator tolerance/BOM/temperature qualification record is present in
 * this source tree. PRIPLL identifies a clock source, not its error bound.
 * Board-specific qualification builds must supply BOTH their evidence record
 * and its measured/specified total uncertainty; never borrow a fixture value. */
static bool uart_board_policy(bp_uart_baud_policy_t *policy) {
#if defined(BP_UART_V4_QUALIFICATION_RECORD) && defined(BP_UART_V4_CLOCK_TOLERANCE_PPM)
  policy->max_error_ppm = BP_UART_DEFAULT_ERROR_PPM;
  policy->clock_tolerance_ppm = BP_UART_V4_CLOCK_TOLERANCE_PPM;
  return BP_UART_V4_QUALIFICATION_RECORD[0] &&
         policy->clock_tolerance_ppm > 0 && policy->clock_tolerance_ppm < 1000000UL;
#else
  (void)policy;
  return false;
#endif
}

BYTE uart_programming_profiles(cdc_uart_profile_t *out) {
  static const struct { uint32_t rate; BYTE parity, stops; } tuples[] = {
    {9600,0,0}, {9600,1,0}, {9600,2,0}, {19200,2,0}, {57600,0,0}, {57600,2,0},
    {115200,0,0}, {115200,1,0}, {115200,2,0}, {115200,2,2},
    {250000,0,0}, {250000,2,2}, {500000,0,0}, {500000,2,2},
    {1000000,0,0}, {1000000,2,2}
  };
  bp_uart_baud_policy_t policy;
  bp_uart_baud_result_t plan;
  uint32_t worst;
  BYTE i, count = 0;
  if (!out || !uart_board_policy(&policy)) return 0;
  for (i = 0; i < sizeof(tuples) / sizeof(tuples[0]); ++i) {
    if (bp_uart_baud_solve(BP_UART_CLOCK_HZ, tuples[i].rate, &plan) != BP_UART_BAUD_OK ||
        bp_uart_baud_check(&plan, &policy, &worst) != BP_UART_BAUD_OK) continue;
    out[count].requested_baud = tuples[i].rate;
    out[count].data_bits = 8;
    out[count].parity = tuples[i].parity;
    out[count].stop_bits = tuples[i].stops;
    out[count++].accuracy = policy;
  }
  return count;
}

/* UART personality owns this descriptor; the default core terminal descriptor
 * remains unchanged. Re-enumeration is mandatory before advertising BREAK. */
static ROMPTR const BYTE uart_config_descriptor[] = {
  9,2,67,0,2,1,0,0x80,100,
  9,4,0,0,1,2,2,1,0,
  5,0x24,0,0x10,1,
  4,0x24,2,6,
  5,0x24,6,0,1,
  5,0x24,1,1,1,
  7,5,0x81,3,CDC_NOTICE_BUFFER_SIZE,0,64,
  9,4,1,0,2,0x0a,0,0,0,
  7,5,2,2,CDC_BUFFER_SIZE,0,0,
  7,5,0x82,2,CDC_BUFFER_SIZE,0,0
};
extern ROMPTR const BYTE cdc_device_descriptor[], cdc_config_descriptor[], cdc_str_descs[];

static void uart_usb_personality(bool programming) {
  DisableGlobalUsbInterrupt();
  U1OTGCONbits.DPPULUP = 0;
  U1CONbits.USBEN = 0;
  /* No owner/target transmission exists during this disconnect interval. */
  bp_delay_ms(100);
  initCDC();
  usb_init(cdc_device_descriptor,
           programming ? uart_config_descriptor : cdc_config_descriptor,
           cdc_str_descs, 4);
  usb_start();
  EnableUsbGlobalInterrupt();
}

#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
/* These caller-owned tuples are ONLY for an isolated clock measurement.
 * T=0 means nominal mathematics, NOT a qualified/perfect oscillator. They
 * never enter uart_programming_profiles or a production qualification record. */
static const cdc_uart_profile_t uart_measurement_profiles[] = {
  {115200,8,0,0,{10000,0}}, {250000,8,0,0,{10000,0}},
  {500000,8,0,0,{10000,0}}, {1000000,8,0,0,{10000,0}}
};

#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
static const cdc_uart_profile_t uart_qualification_profiles[] = {
  {115200,8,0,0,{10000,0}}, {250000,8,0,0,{10000,0}},
  {500000,8,0,0,{10000,0}}, {1000000,8,0,0,{10000,0}},
  {115200,8,2,0,{10000,0}}, {250000,8,2,0,{10000,0}},
  {500000,8,2,0,{10000,0}}, {1000000,8,2,0,{10000,0}},
  {115200,8,1,0,{10000,0}}, {250000,8,1,0,{10000,0}},
  {500000,8,1,0,{10000,0}}, {1000000,8,1,0,{10000,0}},
  {115200,8,0,2,{10000,0}}, {250000,8,0,2,{10000,0}},
  {500000,8,0,2,{10000,0}}, {1000000,8,0,2,{10000,0}}
};
#endif

static void uart_measurement_bootloader(void) {
  uart_bridge_cancel();
  usb_register_vendor_setup_handler(0);
  bp_reset_board_state();
  /* Same persistent flag as proc_menu.c '$', consumed by resident V4 5.0.
   * Its storage is already reserved by the unchanged core, so do not allocate
   * another persistent object at the same address. main.c sets the signature. */
  *(volatile bool *)0x47FA = true;
  DisableGlobalUsbInterrupt();
  U1OTGCONbits.DPPULUP = 0;
  U1CONbits.USBEN = 0;
  bp_delay_ms(100);
  __asm__ volatile("RESET");
  for (;;) {}
}

#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
extern bool uart_qualification_recovery_needed(void);
extern void uart_qualification_session(uint32_t session, void (*boot)(void), bool recovery);
void uart_qualification_run(void) {
  uart_bridge_options_t options = {false, false, 100, false};
  bp_disable_voltage_regulator(); bp_disable_pullup(); bp_disable_3v3_pullup();
  for (;;) {
    uint32_t session;
    cdc_io_status_t result;
    options.measurement_tx_only = uart_qualification_recovery_needed();
    uart_usb_personality(true);
    while (usb_device_state != CONFIGURED_STATE) cdc_foreground_service();
    session = usb_session_generation();
    do {
      result = uart_bridge_begin(&options, uart_qualification_profiles, 16);
      cdc_foreground_service();
    } while ((result == CDC_IO_BUSY || result == CDC_IO_UNSUPPORTED) && session == usb_session_generation());
    if (result != CDC_IO_OK) continue;
    uart_bridge_qualification_control(true);
    usb_register_vendor_setup_handler(cdc_uart_query_setup);
    uart_qualification_session(session, uart_measurement_bootloader, options.measurement_tx_only);
    uart_bridge_cancel();
    usb_register_vendor_setup_handler(0);
  }
}
#endif

void uart_measurement_run(void) {
  uart_bridge_options_t options = {false, false, 100, true};
  char message[384];
  bp_disable_voltage_regulator();
  bp_disable_pullup();
  bp_disable_3v3_pullup();
  /* The measurement build's main wrapper calls here instead of serviceuser.
   * No legacy UART mode, parser, raw-BRG command or automatic TX generator. */
  for (;;) {
    cdc_io_status_t result;
    uint32_t session, last_ready = 0, last_rate = 0, last_done = 0;
    uint16_t length = 0, offset = 0;
    uart_usb_personality(true);
    while (usb_device_state != CONFIGURED_STATE) cdc_foreground_service();
    session = usb_session_generation();
    do {
      result = uart_bridge_begin(&options, uart_measurement_profiles, 4);
      cdc_foreground_service();
    } while ((result == CDC_IO_BUSY || result == CDC_IO_UNSUPPORTED) &&
             session == usb_session_generation());
    if (result != CDC_IO_OK) continue;
    usb_register_vendor_setup_handler(cdc_uart_query_setup);
    while (session == usb_session_generation()) {
      cdc_uart_status_t status;
      cdc_control_state_t applied;
      cdc_uart_capability_t capability;
      uint32_t sent = 0, rate, now;
      uint16_t written;
      bool idle, found = false;
      BYTE i;
      if (BP_BUTTON_ISDOWN()) {
        uart_bridge_cancel();
        /* Restart the measurement session after cancellation; bootloader entry
         * is the explicit idle '$' command, not this button. */
        break;
      }
      if (uart_bridge_service() != CDC_IO_OK) break;
      if (uart_bridge_measurement_boot_requested()) uart_measurement_bootloader();
      idle = uart_bridge_measurement_progress(&sent);
      /* Even a pending READY fragment waits until TRMT and a complete burst.
       * A partial USB batch can be idle without ending the measured burst. */
      if (!idle || (sent != last_done && (sent & 4095UL))) continue;
      if (length) {
        result = cdc_tx_try_write(session, (const BYTE *)message + offset,
                                  length - offset, &written);
        offset += written;
        if (offset == length) length = offset = 0;
        if (result != CDC_IO_OK && result != CDC_IO_PENDING && result != CDC_IO_BUSY) break;
        continue;
      }
      /* Formatting and metadata scans are strictly outside the measured burst. */
      if (cdc_uart_status(&status) != CDC_IO_OK || !status.applied_valid) continue;
      cdc_control_snapshot(0, &applied);
      rate = (uint32_t)applied.line_coding[0] | ((uint32_t)applied.line_coding[1] << 8) |
             ((uint32_t)applied.line_coding[2] << 16) | ((uint32_t)applied.line_coding[3] << 24);
      for (i = 0; i < 4; ++i) {
        if (cdc_uart_capability(i, &capability) != CDC_IO_OK) break;
        if (capability.profile.requested_baud == rate) { found = true; break; }
      }
      if (!found) continue;
      now = bp_timer_microseconds();
      if (idle && sent != last_done && sent % 4096UL == 0) {
        uart_bridge_measurement_metrics_t metrics;
        uart_bridge_measurement_metrics(&metrics);
        length = (uint16_t)snprintf(message, sizeof(message),
          "UART_OWNER_MEASUREMENT_ONLY_V4 DONE total=%lu TRMT=1 batches=%lu bytes=%lu rxmax_us=%u svcmax_us=%u irq_starves=%u resumes=%u elapsed_us=%lu epoch=%lu fifo=%u kicks=%u deadline_misses=%u max_irq_gap_ticks=%u build=" STRINGIFY(VERSION) "\r\n",
          (unsigned long)sent, (unsigned long)metrics.read_batches,
          (unsigned long)metrics.read_bytes, metrics.max_read_us, metrics.max_service_us,
          uart2_tx_irq_starvation_count(), uart2_tx_idle_resume_count(),
          (unsigned long)((metrics.burst_completed_us-metrics.burst_started_us)&0x7fffffffUL),
          (unsigned long)metrics.configuration_epoch, uart2_tx_progress_count(),
          uart2_tx_queue_kick_count(), uart2_tx_irq_deadline_miss_count(), uart2_tx_max_irq_gap_ticks());
        last_done = sent;
      } else if (idle && (rate != last_rate || ((now - last_ready) & 0x7fffffffUL) >= 500000UL)) {
        uart_bridge_measurement_metrics_t metrics;
        uart_bridge_measurement_metrics(&metrics);
        length = (uint16_t)snprintf(message, sizeof(message),
          "UART_OWNER_MEASUREMENT_ONLY_V4 READY requested=%lu brgh=%u brg=%u total=%lu CLOCK_MATH_ONLY RX_UNCONNECTED epoch=%lu fifo=%u irq_starves=%u resumes=%u kicks=%u deadline_misses=%u boot=DOLLAR build=" STRINGIFY(VERSION) "\r\n",
          (unsigned long)rate, capability.baud.brgh, capability.baud.brg, (unsigned long)sent,
          (unsigned long)metrics.configuration_epoch, uart2_tx_progress_count(),
          uart2_tx_irq_starvation_count(), uart2_tx_idle_resume_count(),
          uart2_tx_queue_kick_count(), uart2_tx_irq_deadline_miss_count());
        last_rate = rate;
        last_ready = now;
      }
      if (length >= sizeof(message)) break;
    }
    uart_bridge_cancel();
    usb_register_vendor_setup_handler(0);
  }
}
#endif

void uart_programming_run(bool single_wire) {
  cdc_uart_profile_t profiles[CDC_UART_MAX_PROFILES];
  uart_bridge_options_t options = {false, false, 100};
  cdc_io_status_t result;
  uint32_t started;
  BYTE count = uart_programming_profiles(profiles);
  options.single_wire = single_wire;
  /* Selecting programming always retires the manual terminal to HiZ, even
   * when qualification/attachment is refused. There is no legacy fallback. */
  bp_current_protocol()->cleanup();
  bp_reset_board_state();
  if (!count) {
    uart_last_result = CDC_IO_ACCURACY;
    bp_write_line("UART programming unavailable: no qualified V4 clock/transport profile record.");
    return;
  }
  bp_write_line("UART programming: reconnect COM after enumeration; NORMAL cancels to HiZ.");
  bp_write_line("CS=DTR#, CLK=RTS# (open drain); verify target voltage/pull-ups first.");
  if (!agree()) return;
  result = cdc_tx_drain();
  if (result != CDC_IO_OK) return;
  uart_usb_personality(true);
  started = bp_timer_microseconds();
  result = CDC_IO_PENDING;
  while (!BP_BUTTON_ISDOWN() &&
         ((bp_timer_microseconds() - started) & 0x7fffffffUL) < 10000000UL) {
    cdc_foreground_service();
    if (usb_device_state != CONFIGURED_STATE) continue;
    result = uart_bridge_begin(&options, profiles, count);
    if (result == CDC_IO_OK) break;
    if (result != CDC_IO_BUSY && result != CDC_IO_UNSUPPORTED) break;
  }
  if (result == CDC_IO_OK) {
    usb_register_vendor_setup_handler(cdc_uart_query_setup);
    while (!BP_BUTTON_ISDOWN()) {
      result = uart_bridge_service();
      if (result != CDC_IO_OK) break;
    }
    uart_bridge_cancel();
    if (result == CDC_IO_OK) result = CDC_IO_CANCELLED;
  }
  usb_register_vendor_setup_handler(0);
  uart_usb_personality(false);
  uart_last_result = result;
  /* The host may not have reopened yet. Macro 7 replays this retained result
   * once the terminal session is ready, without injecting text into raw data. */
}
#endif
