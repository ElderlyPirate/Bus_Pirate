/*
 * This file is part of the Bus Pirate project
 * (https://github.com/BusPirate/Bus_Pirate/).
 *
 * Written and maintained by the Bus Pirate project.
 *
 * To the extent possible under law, the project has waived all copyright and
 * related or neighboring rights to Bus Pirate. This work is published from
 * United States.
 *
 * For details see: http://creativecommons.org/publicdomain/zero/1.0/
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.
 */

/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#229 additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Modified for #229. The notice above applies to inherited CC0 material.
 * Original new contributions are licensed under Apache-2.0; see
 * ../../LICENSES/Apache-2.0.txt and ../../NOTICE. Existing CC0 grants remain.
 */

#ifndef BP_UART2_H
#define BP_UART2_H

#include "configuration.h"

#if defined(BP_ENABLE_UART_SUPPORT)

#include <stdbool.h>
#include <stdint.h>
#include "uart_baud.h"

/**
 * @def UART2_POLARITY_INVERT_YES
 *
 * Flag indicating that the UART2 idle states must be the opposite of what RS232
 * mandates.
 */
#define UART2_POLARITY_INVERT_YES ON

/**
 * @def UART2_POLARITY_INVERT_NO
 *
 * Flag indicating that the UART2 idle states must follow the RS232
 * specifications.
 */
#define UART2_POLARITY_INVERT_NO OFF

/**
 * @def UART2_9_N
 *
 * Flag indicating that the port will send 9 bits per character, with no parity
 * bit.
 */
#define UART2_9_N 0b11

/**
 * @def UART2_8_N
 *
 * Flag indicating that the port will send 8 bits per character, using
 * odd-numbered bits for calculating the parity bit.
 */
#define UART2_8_O 0b10

/**
 * @def UART2_8_N
 *
 * Flag indicating that the port will send 8 bits per character, using
 * even-numbered bits for calculating the parity bit.
 */
#define UART2_8_E 0b01

/**
 * @def UART2_8_N
 *
 * Flag indicating that the port will send 8 bits per character, with no parity
 * bit.
 */
#define UART2_8_N 0b00

/**
 * @def UART2_1_S
 *
 * Flag indicating that the port needs to send one stop bit after every
 * character.
 */
#define UART2_1_S OFF

/**
 * @def UART2_2_S
 *
 * Flag indicating that the port needs to send two stop bits after every
 * character.
 */
#define UART2_2_S ON

/**
 * @def UART2_PUSH_PULL
 *
 * Flag indicating that the port needs to work in push-pull mode.
 */
#define UART2_PUSH_PULL PUSH_PULL

/**
 * @def UART2_OPEN_DRAIN
 *
 * Flag indicating that the port needs to work in open drain mode.
 */
#define UART2_OPEN_DRAIN OPEN_DRAIN

/**
 * @def UART2_SINGLE_WIRE
 *
 * Flag indicating that the port works in half-duplex single-wire mode: the
 * receiver listens on the TX pin and the transmit path discards the
 * self-echo heard during its own bytes.  The bus relies on an external
 * pull-up (open-drain output is forced).
 */
#define UART2_SINGLE_WIRE ON

/**
 * @def UART2_FULL_DUPLEX
 *
 * Flag indicating separate TX and RX pins (the default, RS232-style).
 */
#define UART2_FULL_DUPLEX OFF

/**
 * Selects half-duplex single-wire operation for subsequent uart2_setup_plan()
 * calls: the receiver input is mapped to the TX pin and the TX pin is
 * forced open-drain.  The selection persists across uart2_setup_plan() calls
 * until uart2_disable() or another call here.
 *
 * @param[in] single_wire UART2_SINGLE_WIRE for a shared TX/RX wire,
 * UART2_FULL_DUPLEX for separate pins.
 *
 * @see UART2_SINGLE_WIRE
 * @see UART2_FULL_DUPLEX
 */
void uart2_set_single_wire(const bool single_wire);

#if defined(BUSPIRATEV4) && defined(BP_ENABLE_CMSIS_DAP_SUPPORT)
/**
 * Takes over UART2 RX for CMSIS-DAP SWO capture.
 *
 * The receiver is mapped to MISO/RD3 and the RX interrupt calls @p handler
 * instead of the normal UART ring.  The SWDIO/MOSI pin and its PPS output are
 * left untouched so SWD transfers keep working while trace is captured.
 *
 * @param[in] brg UART2 baud-rate generator value.
 * @param[in] brgh Non-zero for 4x (high-speed) sampling.
 * @param[in] handler UART2 RX interrupt handler; must drain U2RXREG.
 */
void uart2_swo_start(uint16_t brg, uint8_t brgh, void (*handler)(void));

/** Stops SWO capture and releases the UART2 receiver. */
void uart2_swo_stop(void);
#endif

/* Apply both fields of a validated core plan while UART2 is disabled. */
void uart2_setup_plan(const bp_uart_baud_result_t *plan,
                     bool open_drain_output, bool invert_polarity,
                     uint8_t databits_and_parity, bool stop_bits);

/**
 * Enables the UART #2 port for normal RX/TX operations.
 */
void uart2_enable(void);

/**
 * Disables the UART #2 port, stopping any ongoing RX/TX operations.
 */
void uart2_disable(void);

/**
 * Sends the given character on UART #2.
 *
 * @warning this function will bring the CPU into a busy loop until UART #2's TX
 * buffer empties.
 *
 * @param[in] character the character to send.
 */
void uart2_tx(const uint16_t character);

/* Foreground nonblocking programming path. Complete includes the shift
 * register and single-wire echo retirement, not just FIFO space. */
bool uart2_try_tx(uint16_t character);
/* Bounded foreground submission. Accepted bytes may still be queued; only
 * uart2_tx_complete reports queue/FIFO/shift-register completion. */
uint16_t uart2_tx_try_write(const uint8_t *data, uint16_t size);
uint8_t uart2_tx_free(void);
bool uart2_tx_complete(void);
bool uart2_tx_fault(void);
uint16_t uart2_tx_progress_count(void);
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
uint16_t uart2_tx_irq_starvation_count(void);
uint16_t uart2_tx_idle_resume_count(void);
uint16_t uart2_tx_queue_kick_count(void);
uint16_t uart2_tx_irq_deadline_miss_count(void);
uint16_t uart2_tx_max_irq_gap_ticks(void);
#endif
bool uart2_rx_idle(void);
void uart2_set_break(bool asserted);
/* Software-only retirement after core has already stopped UART2 and applied
 * safe pins. Suitable for a programming lease's nonblocking abort callback. */
void uart2_retire(void);
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
/* Lab TX-only policy: MISO is deliberately unconnected. Not an RX test. */
void uart2_measurement_rx_retire(void);
#endif

/**
 * Checks if the UART #2 RX buffer is not empty.
 *
 * @return true if there are characters to read, false otherwise.
 */
bool uart2_rx_ready(void);

/** Returns a snapshot of queued words; only the foreground consumer may call. */
uint8_t uart2_rx_pending(void);

/**
 * Reads a character from UART #2.
 *
 * @warning this function will bring the CPU into a busy loop until UART #2's RX
 * buffer fills up.
 *
 * @return the character being read from UART #2.
 */
uint16_t uart2_rx(void);

/**
 * @def UART2_RX_FLAG_PARITY
 *
 * uart2_rx_flags() bit: the character returned by the last uart2_rx() had
 * a parity error.
 */
#define UART2_RX_FLAG_PARITY 0x01

/**
 * @def UART2_RX_FLAG_FRAMING
 *
 * uart2_rx_flags() bit: the character returned by the last uart2_rx() had
 * a framing error.
 */
#define UART2_RX_FLAG_FRAMING 0x02

/**
 * Returns the parity/framing flags of the character returned by the most
 * recent uart2_rx() call.  The receiver is drained by its interrupt, so
 * the PERR/FERR status registers themselves no longer describe the
 * characters the caller reads.
 *
 * @return UART2_RX_FLAG_PARITY and/or UART2_RX_FLAG_FRAMING, or zero.
 */
uint8_t uart2_rx_flags(void);

/**
 * Returns the number of receiver overruns observed since the port was last
 * enabled (a hardware overrun or a full receive ring).
 *
 * @return the overrun count.
 */
uint16_t uart2_rx_overrun_count(void);
/* Checked owner fast path; flags are the OR of the consumed character flags. */
uint16_t uart2_rx_try_read(uint8_t *data, uint16_t capacity, uint8_t *flags);
void uart2_set_streaming_rx(bool enabled);
/* Caller must own BP_RES_TIMER23; zero disables the high-rate combined service. */
void uart2_set_duplex_service(uint16_t period_ticks);
/* Checked8-bit HD owner: same leased timer, bounded FIFO/expected-echo engine. */
void uart2_set_half_duplex_service(uint16_t period_ticks);
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
uint16_t uart2_rx_hardware_overrun_count(void);
uint16_t uart2_rx_ring_drop_count(void);
uint16_t uart2_rx_irq_count(void);
uint16_t uart2_tx_irq_count(void);
uint16_t uart2_tx_queue_rejoin_count(void);
uint16_t uart2_service_period(void);
uint16_t uart2_service_max_gap(void);
uint16_t uart2_half_service_active(void);
uint16_t uart2_half_echo_checked(void);
uint16_t uart2_half_echo_pending(void);
uint16_t uart2_half_echo_mismatches(void);
uint16_t uart2_half_echo_missing(void);
uint16_t uart2_half_echo_high_water(void);
uint16_t uart2_half_starve_queued(void);
void uart2_service_observe(void);
#endif

#endif /* BP_ENABLE_UART_SUPPORT */

#endif /* !BP_UART2_H */
