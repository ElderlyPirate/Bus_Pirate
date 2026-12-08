/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Minimal STM32F103RBT6 image for the GDB source-level session.
 *
 * The variables and the noinline add() call give GDB stable symbols, a
 * breakpoint target, a call stack and printable values.  It does not touch
 * any peripheral.
 */

#include <stdint.h>

volatile uint32_t g_counter;
volatile uint32_t g_result;

__attribute__((noinline)) static void delay(volatile uint32_t count) {
  while (count-- != 0U) {
    __asm__ volatile("nop");
  }
}

__attribute__((noinline)) static uint32_t add(uint32_t left, uint32_t right) {
  return left + right;
}

int main(void) {
  g_counter = 0;
  g_result = 0;

  for (;;) {
    g_counter++;
    g_result = add(g_counter, 7U);
    delay(1000U);
  }
}
