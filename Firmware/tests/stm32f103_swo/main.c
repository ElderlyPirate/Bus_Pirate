/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Minimal STM32F103RBT6 SWO/ITM test image.
 *
 * It does not use a vendor HAL or libc.  The image frees PB3/TRACESWO from
 * JTAG, enables asynchronous trace, and writes "BP-SWO-OK\r\n" to ITM
 * stimulus port 0 forever.  OpenOCD or pyOCD configures the TPIU and ITM
 * registers through SWD; the image also programs the reset defaults so the
 * pin is usable as soon as the debugger attaches.
 */

#include <stdint.h>

#define REG32(address) (*(volatile uint32_t *)(address))

#define RCC_APB2ENR 0x40021018UL
#define AFIO_MAPR 0x40010004UL
#define GPIOB_CRL 0x40010C00UL
#define DBGMCU_CR 0xE0042004UL

#define DEMCR 0xE000EDFCUL
#define ITM_LAR 0xE0000FB0UL
#define ITM_TCR 0xE0000E80UL
#define ITM_TPR 0xE0000E40UL
#define ITM_TER 0xE0000E00UL
#define ITM_PORT0 0xE0000000UL

#define TPIU_ACPR 0xE0040010UL
#define TPIU_SPPR 0xE00400F0UL
#define TPIU_FFCR 0xE0040304UL

#define ITM_TCR_ITMENA (1UL << 0)
#define ITM_TCR_SYNCENA (1UL << 2)
#define ITM_TCR_TXENA (1UL << 3)
#define ITM_TCR_SWOENA (1UL << 4)
#define ITM_TCR_TRACEBUSID (1UL << 16)

#define DEMCR_TRCENA (1UL << 24)
#define DBGMCU_CR_TRACE_IOEN (1UL << 5)
#define AFIO_SWJ_SWD_ONLY (2UL << 24)

static void delay(void) {
  volatile uint32_t count;

  for (count = 0; count < 200000UL; count++) {
    __asm__ volatile("nop");
  }
}

static void itm_putc(uint8_t byte) {
  uint32_t spin;

  /* Bounded so a board without a debugger attached still runs. */
  for (spin = 0; spin < 100000UL; spin++) {
    if ((REG32(ITM_PORT0) & 1UL) != 0UL) {
      break;
    }
  }
  *(volatile uint8_t *)ITM_PORT0 = byte;
}

static void itm_puts(const char *text) {
  while (*text != '\0') {
    itm_putc((uint8_t)*text++);
  }
}

int main(void) {
  static const char message[] = "BP-SWO-OK\r\n";

  /* The AFIO clock must be enabled before SWJ_CFG is written. */
  REG32(RCC_APB2ENR) |= 1UL;
  REG32(AFIO_MAPR) =
      (REG32(AFIO_MAPR) & ~(7UL << 24)) | AFIO_SWJ_SWD_ONLY;

  /* PB3 is TRACESWO; keep it a floating input when the trace block owns it. */
  REG32(GPIOB_CRL) =
      (REG32(GPIOB_CRL) & ~(0xFUL << 12)) | (0x4UL << 12);

  /* The debugger must have set C_DEBUGEN for the DBGMCU write to stick. */
  REG32(DEMCR) |= DEMCR_TRCENA;
  REG32(DBGMCU_CR) = DBGMCU_CR_TRACE_IOEN; /* asynchronous trace */

  REG32(ITM_LAR) = 0xC5ACCE55UL;
  REG32(ITM_TCR) = ITM_TCR_ITMENA | ITM_TCR_SYNCENA | ITM_TCR_TXENA |
                   ITM_TCR_SWOENA | ITM_TCR_TRACEBUSID;
  REG32(ITM_TPR) = 0;
  REG32(ITM_TER) = 1UL;

  /* HSI is 8 MHz at reset: 8 MHz / (7 + 1) = 1 Mbaud, NRZ. */
  REG32(TPIU_SPPR) = 2UL;
  REG32(TPIU_ACPR) = 7UL;
  REG32(TPIU_FFCR) = 0x100UL;

  for (;;) {
    itm_puts(message);
    delay();
  }
}
