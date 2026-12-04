/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0. See
 * ../../LICENSES/Apache-2.0.txt and ../../NOTICE for terms and provenance.
 */

#include "uart_baud.h"

static uint64_t difference(uint64_t a, uint64_t b) {
  return a > b ? a - b : b - a;
}

bp_uart_baud_status_t bp_uart_baud_solve(uint32_t clock_hz, uint32_t requested,
                                        bp_uart_baud_result_t *result) {
  bp_uart_baud_result_t best = {0};
  uint64_t best_error = 0;
  uint32_t best_divisor = 0;
  uint8_t mode;
  if (!clock_hz || !requested || !result) return BP_UART_BAUD_INVALID;
  if ((uint64_t)requested * 4 > clock_hz ||
      (uint64_t)requested * 1048576UL < clock_hz) return BP_UART_BAUD_RANGE;
  for (mode = 0; mode < 2; ++mode) {
    uint32_t sampling = mode ? 4u : 16u;
    uint64_t period = (uint64_t)requested * sampling;
    uint32_t n;
    uint8_t adjacent;
    n = (uint32_t)(clock_hz / period);
    /* A 4x-mode lower-bound candidate is also representable in 16x mode. */
    if (n > 65536UL) continue;
    for (adjacent = 0; adjacent < 2; ++adjacent, ++n) {
      uint32_t divisor;
      uint64_t error, lhs, rhs;
      if (!n || n > 65536UL) continue;
      divisor = n * sampling;
      error = difference(clock_hz, (uint64_t)requested * divisor);
      /* Even the 16x upper-edge candidate has numerator <= 3*clock_hz.
       * Products fit 54 bits for UINT32_MAX inputs on a 16-bit PIC24. */
      lhs = error * best_divisor;
      rhs = best_error * divisor;
      if (!best_divisor || lhs < rhs || (lhs == rhs && divisor > best_divisor)) {
        best_divisor = divisor; best_error = error;
        best.brg = (uint16_t)(n - 1); best.brgh = mode;
      }
    }
  }
  if (!best_divisor) return BP_UART_BAUD_RANGE;
  best.clock_hz = clock_hz; best.requested_baud = requested;
  best.divisor = best_divisor;
  best.actual_baud = (uint32_t)(((uint64_t)clock_hz + best_divisor / 2) / best_divisor);
  {
    uint64_t target = (uint64_t)requested * best_divisor;
    int32_t ppm = (int32_t)((best_error * 1000000UL + target / 2) / target);
    best.error_ppm = clock_hz < target ? -ppm : ppm;
  }
  *result = best;
  return BP_UART_BAUD_OK;
}

bp_uart_baud_status_t bp_uart_baud_check(const bp_uart_baud_result_t *result,
                                        const bp_uart_baud_policy_t *policy,
                                        uint32_t *worst_ppm) {
  uint64_t target, error, period;
  uint32_t sampling;
  if (!result || !policy || !worst_ppm || !result->clock_hz || !result->requested_baud ||
      result->brgh > 1 || policy->max_error_ppm >= 1000000UL ||
      policy->clock_tolerance_ppm >= 1000000UL) return BP_UART_BAUD_INVALID;
  sampling = result->brgh ? 4u : 16u;
  if (result->divisor != ((uint32_t)result->brg + 1) * sampling) return BP_UART_BAUD_INVALID;
  target = (uint64_t)result->requested_baud * result->divisor;
  period = (uint64_t)result->requested_baud * sampling;
  /* Reject forged/non-adjacent results before the ppm multiplication. */
  if ((uint64_t)result->requested_baud * 4 > result->clock_hz ||
      (uint64_t)result->requested_baud * 1048576UL < result->clock_hz ||
      difference(result->clock_hz, target) > period ||
      difference(result->clock_hz, target) > result->clock_hz) return BP_UART_BAUD_INVALID;
  error = difference(result->clock_hz, target) * 1000000UL +
          (uint64_t)result->clock_hz * policy->clock_tolerance_ppm;
  {
    bool accepted = error <= target * policy->max_error_ppm;
    *worst_ppm = (uint32_t)((error + target - 1) / target);
    return accepted ? BP_UART_BAUD_OK : BP_UART_BAUD_ACCURACY;
  }
}
