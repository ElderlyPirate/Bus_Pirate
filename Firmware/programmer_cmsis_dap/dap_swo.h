/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file dap_swo.h
 *
 * @brief CMSIS-DAP SWO trace command surface and capture ring.
 *
 * The protocol state lives here so the same code can be exercised by the
 * host-native harness.  dap_swo_hw.c owns the PIC24 UART2 receiver and feeds
 * bytes into the ring through dap_swo_rx_byte().
 */

#ifndef BP_CMSIS_DAP_SWO_H
#define BP_CMSIS_DAP_SWO_H

#include <stdbool.h>
#include <stdint.h>

/** Trace ring advertised in DAP_Info(SWO_BUF_SIZE).  Power of two. */
#define DAP_SWO_BUFFER_SIZE 512U

/**
 * @brief Processes an SWO command or the SWO buffer-size DAP_Info request.
 *
 * @return response bytes, 0 when @p req is not an SWO command, or -1 when the
 *         command is malformed.
 */
int dap_swo_process(uint8_t *req, int req_len, uint8_t *resp, int resp_max);

/** Clears the protocol state and the capture ring. */
void dap_swo_init(void);

/** Stops capture and releases the receiver. */
void dap_swo_shutdown(void);

/** @return DAP_SWO_BUFFER_SIZE for DAP_Info(SWO_BUF_SIZE). */
uint32_t dap_swo_buffer_size(void);

/*
 * Producer interface used by the UART2 receive interrupt.  These functions
 * are safe to call from an ISR: they only publish a 16-bit head and
 * update the sticky error flags.
 */
void dap_swo_rx_byte(uint8_t byte);
void dap_swo_rx_error(bool framing_or_parity);
void dap_swo_rx_overrun(void);

/*
 * Hardware interface implemented by dap_swo_hw.c for the firmware and by
 * cmsis_dap_swo_sim.c for the host-native tests.
 */
uint32_t dap_swo_hw_baudrate(uint32_t requested);
bool dap_swo_hw_start(uint32_t requested, uint32_t *actual);
void dap_swo_hw_stop(void);

#endif /* !BP_CMSIS_DAP_SWO_H */
