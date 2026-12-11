/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_swo_hw.c
 *
 * @brief PIC24 UART2 receiver for CMSIS-DAP SWO capture.
 *
 * SWO NRZ is an asynchronous serial stream: 8 data bits, no parity, one stop
 * bit, LSB first.  UART2 already has MISO/RD3 as its receive input, so the
 * receiver is configured for RX only.  The transmitter and the SWDIO/MOSI pin
 * stay owned by the SWD physical layer; this is important because UART2 TX
 * normally shares MOSI.
 */

#include "base.h"

#if defined(BP_ENABLE_CMSIS_DAP_SUPPORT) && defined(BUSPIRATEV4)

#include "dap_swo.h"
#include "uart2.h"
#include "uart_baud.h"

static void dap_swo_rx_isr(void) {
  uint8_t budget = 4;

  /*
   * The UART RX FIFO is four deep.  Snapshot the status before reading the
   * data register: FERR/PERR describe the character at the top of the FIFO.
   */
  while (budget-- != 0U && U2STAbits.URXDA) {
    uint16_t status = U2STA;
    uint8_t byte = U2RXREG;

    if ((status & 0x000CU) != 0U) {
      /* Drop framed/parity-damaged SWO bytes and report a stream error. */
      dap_swo_rx_error(true);
      continue;
    }

    dap_swo_rx_byte(byte);
  }

  if (U2STAbits.OERR) {
    U2STAbits.OERR = OFF;
    dap_swo_rx_overrun();
  }
}

uint32_t dap_swo_hw_baudrate(uint32_t requested) {
  bp_uart_baud_result_t plan;

  if (requested == 0U) {
    return 0;
  }
  if (bp_uart_baud_solve(BP_UART_CLOCK_HZ, requested, &plan) != BP_UART_BAUD_OK) {
    return 0;
  }

  return plan.actual_baud;
}

bool dap_swo_hw_start(uint32_t requested, uint32_t *actual) {
  bp_uart_baud_result_t plan;

  if (requested == 0U || actual == NULL) {
    return false;
  }
  if (bp_uart_baud_solve(BP_UART_CLOCK_HZ, requested, &plan) != BP_UART_BAUD_OK) {
    return false;
  }

  uart2_swo_start(plan.brg, plan.brgh, dap_swo_rx_isr);
  *actual = plan.actual_baud;

  return true;
}

void dap_swo_hw_stop(void) {
  uart2_swo_stop();
}

#endif /* BP_ENABLE_CMSIS_DAP_SUPPORT && BUSPIRATEV4 */
