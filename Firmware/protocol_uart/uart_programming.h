/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0. See
 * ../../LICENSES/Apache-2.0.txt and ../../NOTICE for terms and provenance.
 */

#ifndef BP_UART_PROGRAMMING_H
#define BP_UART_PROGRAMMING_H

#include "configuration.h"
#ifdef BUSPIRATEV4
#include "core_usb/usb_stack_globals.h"

typedef enum {
  UART_BRIDGE_NONE, UART_BRIDGE_OVERRUN, UART_BRIDGE_PARITY,
  UART_BRIDGE_FRAMING, UART_BRIDGE_TIMEOUT, UART_BRIDGE_USB,
  UART_BRIDGE_BREAK_DATA, UART_BRIDGE_ECHO
} uart_bridge_error_t;
typedef struct {
  bool single_wire, open_drain;
  uint16_t turnaround_us;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  bool measurement_tx_only;
#endif
} uart_bridge_options_t;
typedef struct {
  bool active, break_active;
  uart_bridge_error_t error;
  bp_abort_reason_t abort_reason;
  uint16_t overruns;
} uart_bridge_status_t;

/* No implied oscillator or transport qualification. The supplied exact tuples
 * must be backed by the caller's board/target qualification record. */
cdc_io_status_t uart_bridge_begin(const uart_bridge_options_t *options,
                                const cdc_uart_profile_t *profiles, BYTE count);
cdc_io_status_t uart_bridge_service(void);
cdc_io_status_t uart_bridge_end(void);
void uart_bridge_cancel(void);
void uart_bridge_status(uart_bridge_status_t *status);
const char *uart_bridge_result_text(cdc_io_status_t result);
BYTE uart_programming_profiles(cdc_uart_profile_t *profiles);
void uart_programming_run(bool single_wire);
void uart_programming_report(void);
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
typedef struct {
  uint32_t read_calls, read_batches, read_bytes;
  uint32_t burst_started_us;
  uint32_t burst_completed_us;
  uint32_t configuration_epoch;
  uint32_t received_words, forwarded_bytes;
  uint16_t parity_errors, framing_errors;
  uint16_t max_read_us, max_service_us;
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  uint32_t service_calls, cdc_tx_calls, cdc_tx_zero, cdc_tx_busy, cdc_in_owned;
  uint16_t rx_high_water, staged_high_water, max_service_gap_ticks, max_cdc_tx_ticks;
  uint16_t staged_at_abort, rx_pending_at_abort;
  uint16_t max_core_ticks, max_rx_copy_ticks, max_cdc_rx_ticks, max_uart_tx_ticks, max_outside_ticks;
  bool probe_recorded;
  uint32_t out_zero, out_zero_idle, rx_priority_skips, tx_gate_skips;
#endif
} uart_bridge_measurement_metrics_t;
void uart_measurement_run(void);
bool uart_bridge_measurement_progress(uint32_t *sent);
bool uart_bridge_measurement_boot_requested(void);
void uart_bridge_measurement_metrics(uart_bridge_measurement_metrics_t *metrics);
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
void uart_bridge_qualification_control(bool control);
void uart_bridge_qualification_counts(uint32_t *sent, uint32_t *received, uint32_t *forwarded);
void uart_bridge_qualification_probe_reset(bool enabled);
void uart_qualification_run(void);
#endif
#endif
#endif
#endif
