/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0. See
 * ../../LICENSES/Apache-2.0.txt and ../../NOTICE for terms and provenance.
 */

#ifndef BP_UART_BAUD_H
#define BP_UART_BAUD_H

#include <stdbool.h>
#include <stdint.h>

/* Fixed peripheral clock contract, NOT an oscillator reconfiguration API. */
#define BP_UART_CLOCK_HZ 16000000UL
#define BP_UART_DEFAULT_ERROR_PPM 10000UL
typedef enum {
  BP_UART_BAUD_OK, BP_UART_BAUD_INVALID, BP_UART_BAUD_RANGE,
  BP_UART_BAUD_ACCURACY
} bp_uart_baud_status_t;
typedef struct {
  uint32_t clock_hz, requested_baud, actual_baud, divisor;
  int32_t error_ppm;
  uint16_t brg;
  uint8_t brgh;
} bp_uart_baud_result_t;
typedef struct {
  uint32_t max_error_ppm;       /* Adapter budget, after reserving peer margin. */
  uint32_t clock_tolerance_ppm; /* Worst-case +/- clock uncertainty, not a trim. */
} bp_uart_baud_policy_t;

/* Pure, reentrant, no SFRs/FP/allocation. Both 4x and 16x modes, BRG 0..65535.
 * Requests outside the union of their exact rational ranges fail, never clamp.
 * Minimize |clock/divisor - requested| by exact reciprocal comparison. Ties
 * choose the slower rate, then 16x sampling. actual_baud and signed error_ppm
 * round to nearest (half away from zero); clock_hz/divisor is the EXACT rate.
 * Failure leaves output untouched. This does not qualify electrical timing. */
bp_uart_baud_status_t bp_uart_baud_solve(uint32_t clock_hz, uint32_t requested,
                                        bp_uart_baud_result_t *result);
/* Exact worst-case adapter frequency error INCLUDING clock uncertainty. The
 * acceptance comparison never uses rounded reports. Policy fields are bounded
 * to <1000000 ppm. worst_ppm rounds UP and is written on OK/ACCURACY only.
 * result must be an unmodified successful solver result. */
bp_uart_baud_status_t bp_uart_baud_check(const bp_uart_baud_result_t *result,
                                        const bp_uart_baud_policy_t *policy,
                                        uint32_t *worst_ppm);

#endif
