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

#include "uart2.h"

#if defined(BP_ENABLE_UART_SUPPORT)

#include "base.h"

/* PPS Settings. */

#define UARTRX_PIN BP_MISO_RPIN
#define UARTTX_PIN BP_MOSI_RPOUT
#define UARTTX_ODC BP_MOSI_ODC

/*
 * Half-duplex single-wire selection (uart2_set_single_wire()).  Kept here,
 * outside the per-call setup parameters, so routine re-setups (bridge
 * macros and friends) cannot silently clobber the shared-wire mapping.
 */
static bool uart2_single_wire = false;
static bool uart2_break_held, uart2_async_tx;
static volatile bool uart2_echo_expected, uart2_echo_fault;
static volatile uint16_t uart2_echo_word;
static volatile uint16_t uart2_tx_progress;

#if defined(BUSPIRATEV4) && defined(BP_ENABLE_CMSIS_DAP_SUPPORT)
/*
 * CMSIS-DAP SWO capture takes over the UART2 receiver without touching the
 * UART2 transmitter or the SWDIO/MOSI pin.  The normal ring remains unused
 * while this handler is installed.
 */
static void (*uart2_rx_alt_handler)(void);
#endif

#ifdef BUSPIRATEV4
/* One foreground producer, one TX ISR consumer. Publication of head follows
 * all queue writes; UART interrupts remain enabled during foreground copies. */
static volatile uint16_t uart2_tx_buffer[256];
static volatile uint8_t uart2_tx_head, uart2_tx_tail;
static bool uart2_tx_running;
static bool uart2_service_active, uart2_service_armed;
static bool uart2_hd_streaming;
/* In HD mode the TX ring is also the expected-echo journal. Slots are freed
 * only by verified RX echoes, never merely by writes into the hardware FIFO. */
static volatile uint8_t uart2_hd_echo_tail;
static volatile uint16_t uart2_hd_echo_checked, uart2_hd_echo_mismatches, uart2_hd_echo_missing;
static uint8_t uart2_hd_max_outstanding;
static bool uart2_service_queue_empty = true;
static uint16_t uart2_service_last_tick, uart2_service_gap;

static void uart2_service_stop(void) {
  if (!uart2_service_active) return;
  IEC0bits.T2IE = OFF;
  T2CONbits.TON = OFF;
  IFS0bits.T2IF = OFF;
  uart2_service_active = uart2_service_armed = false;
  uart2_hd_streaming = false;
  uart2_service_queue_empty = true;
}
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
static volatile uint16_t uart2_tx_irq_starvations, uart2_tx_idle_resumes;
static volatile uint16_t uart2_tx_queue_kicks, uart2_tx_deadline_misses, uart2_tx_max_irq_gap;
static uint16_t uart2_tx_last_irq_tick, uart2_tx_deadline_ticks;
static volatile uint16_t uart2_tx_irqs;
static volatile uint16_t uart2_tx_queue_rejoins;
static volatile uint16_t uart2_hd_starve_queued;
#endif

static void uart2_tx_kick(void) {
  if (uart2_service_active) {
    /* The timer consumes published data independently. It also owns start
     * telemetry, avoiding an IRQ between head publication and this call. */
    return;
  }
  if (!IEC1bits.U2TXIE) {
    bool idle = U2STAbits.TRMT;
    uart2_tx_running = !idle;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    if (idle) ++uart2_tx_idle_resumes;
    ++uart2_tx_queue_kicks;
#ifndef BP_UART_OWNER_QUALIFICATION_ONLY
    uart2_tx_last_irq_tick = TMR1;
#endif
#endif
    IFS1bits.U2TXIF = ON;
    IEC1bits.U2TXIE = ON;
  }
}

static inline __attribute__((always_inline)) void uart2_tx_refill(void) {
  uint8_t slots = 5; /* Four FIFO words plus a possibly empty shift register. */
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  bool check_starvation = uart2_tx_running;
  ++uart2_tx_irqs;
#endif
  IFS1bits.U2TXIF = OFF;
  if (!U2MODEbits.UARTEN || !U2STAbits.UTXEN || uart2_break_held) {
    IEC1bits.U2TXIE = OFF;
    uart2_tx_running = false;
    uart2_service_armed = false;
    return;
  }
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  if (uart2_tx_running && uart2_tx_head != uart2_tx_tail) {
#ifndef BP_UART_OWNER_QUALIFICATION_ONLY
    uint16_t gap = (uint16_t)(TMR1 - uart2_tx_last_irq_tick);
    if (gap > uart2_tx_max_irq_gap) uart2_tx_max_irq_gap = gap;
    if (uart2_tx_deadline_ticks && gap > uart2_tx_deadline_ticks) ++uart2_tx_deadline_misses;
#endif
  }
#endif
  while (slots-- && uart2_tx_tail != uart2_tx_head && !U2STAbits.UTXBF) {
    uint8_t tail = uart2_tx_tail;
    uint16_t word = uart2_tx_buffer[tail];
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    /* Check immediately before the first write, including entry/refill delay. */
    if (check_starvation) {
      if (U2STAbits.TRMT) ++uart2_tx_irq_starvations;
      check_starvation = false;
    }
#endif
    U2TXREG = word;
    uart2_tx_tail = (uint8_t)(tail + 1);
    ++uart2_tx_progress;
    uart2_tx_running = true;
  }
  if (uart2_tx_tail == uart2_tx_head) {
    IEC1bits.U2TXIE = OFF;
    uart2_tx_running = false;
    uart2_service_armed = false;
  }
#if defined(BP_UART_OWNER_MEASUREMENT_ONLY) && !defined(BP_UART_OWNER_QUALIFICATION_ONLY)
  uart2_tx_last_irq_tick = TMR1;
#endif
}
void __attribute__((interrupt, no_auto_psv)) _U2TXInterrupt(void) { uart2_tx_refill(); }
#endif

/*
 * UART2 receive buffer (both variants; the U2RX interrupt is available on
 * the v3 and v4 chips alike).
 *
 * The receive side must never depend on what the main loop is doing: the
 * host writes can block for a long time (USB CDC backpressure on the v4,
 * the UART1 transmitter on the v3), and the hardware FIFO (four deep, per
 * the UART chapter of the family datasheet) simply overruns when a
 * stalled loop leaves it full - the newly arriving characters are lost.
 * The RX interrupt drains everything the FIFO holds into this ring (up
 * to four characters per interrupt, see below), and the rest of the
 * firmware reads from the ring.  The parity/framing status of each
 * character is captured per byte as well: PERR/FERR are read-only status
 * bits for the character at the top of the FIFO, and the interrupt
 * consumes the characters the old code used to inspect.
 */
#define UART2_RX_BUFFER_SIZE 128 /* power of two */
static volatile uint16_t uart2_rx_buffer[UART2_RX_BUFFER_SIZE];
static volatile uint8_t uart2_rx_flag_buffer[UART2_RX_BUFFER_SIZE];
static volatile uint8_t uart2_rx_head = 0;
static volatile uint8_t uart2_rx_tail = 0;
static volatile uint8_t uart2_rx_last_flags = 0;
static volatile uint16_t uart2_rx_overruns = 0;
static volatile bool uart2_rx_discard = false;
static bool uart2_streaming_rx;
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
static volatile uint16_t uart2_rx_hw_overruns, uart2_rx_ring_drops, uart2_rx_irqs;
#endif

/* Called by the ISR, or with U2RXIE masked during single-wire turnaround. */
static inline __attribute__((always_inline)) void uart2_rx_drain(void) {
  uint8_t next;
  uint8_t budget = 4;

  if (uart2_streaming_rx) {
    /* The checked full-duplex owner is 8-bit and has no echo-discard mode.
     * Snapshot STATUS once before DATA, avoiding general terminal/9-bit and
     * single-wire branches on every received programming byte. */
    while (budget-- && U2STAbits.URXDA) {
      uint16_t status = U2STA;
      uint8_t head = uart2_rx_head;
      uint16_t word = U2RXREG;
      next = (uint8_t)((head + 1) & (UART2_RX_BUFFER_SIZE - 1));
      if (next != uart2_rx_tail) {
        uart2_rx_flag_buffer[head] = (uint8_t)(((status >> 3) & 1u) | ((status >> 1) & 2u));
        uart2_rx_buffer[head] = word & 0xffu;
        uart2_rx_head = next;
      } else {
        ++uart2_rx_overruns;
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
        ++uart2_rx_ring_drops;
#endif
      }
    }
    goto check_overrun;
  }

  /*
   * The receive FIFO is four deep.  "URXDA = 1" only guarantees that at
   * least one more character can be read, so drain it one character at a
   * time; doing that for every character the FIFO holds keeps the number
   * of interrupt entries at one per four received bytes at best, instead
   * of one per byte (URXISEL is set to interrupt on every character, so a
   * non-empty FIFO re-asserts the flag anyway).
   */
  while (budget-- && U2STAbits.URXDA) {
    uint8_t head;
    uint8_t flags = (uint8_t)((U2STAbits.PERR ? UART2_RX_FLAG_PARITY : 0) |
                              (U2STAbits.FERR ? UART2_RX_FLAG_FRAMING : 0));

    if (uart2_echo_expected) {
      uint16_t word = U2RXREG & 0x1ffu;
      uart2_echo_expected = false;
      if (!flags && word == uart2_echo_word) continue;
      /* Preserve an unexpected peer word and stop further TX; it must never
       * be silently treated as a valid local echo. */
      uart2_echo_fault = true;
      head = uart2_rx_head;
      next = (uint8_t)((head + 1) & (UART2_RX_BUFFER_SIZE - 1));
      if (next != uart2_rx_tail) {
        uart2_rx_flag_buffer[head] = flags;
        uart2_rx_buffer[head] = word;
        uart2_rx_head = next;
      } else {
        uart2_rx_overruns++;
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
        ++uart2_rx_ring_drops;
#endif
      }
      continue;
    }
    if (uart2_rx_discard) {
      (void)U2RXREG;
      continue;
    }

    head = uart2_rx_head;
    next = (uint8_t)((head + 1) & (UART2_RX_BUFFER_SIZE - 1));

    if (next != uart2_rx_tail) {
      uart2_rx_flag_buffer[head] = flags;
      uart2_rx_buffer[head] = U2RXREG & 0x1FF;
      uart2_rx_head = next;
    } else {
      /* Ring full: the byte is read and dropped. */
      (void)U2RXREG;
      uart2_rx_overruns++;
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
      ++uart2_rx_ring_drops;
#endif
    }
  }

  /* OERR clear resets FIFO/RSR: preserve buffered characters first (17-2). */
check_overrun:
  if (U2STAbits.OERR) {
    U2STAbits.OERR = OFF;
    uart2_rx_overruns++;
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
    ++uart2_rx_hw_overruns;
#endif
  }
}

void __attribute__((interrupt, no_auto_psv)) _U2RXInterrupt(void) {
  IFS1bits.U2RXIF = OFF;
#if defined(BUSPIRATEV4) && defined(BP_ENABLE_CMSIS_DAP_SUPPORT)
  if (uart2_rx_alt_handler != NULL) {
    uart2_rx_alt_handler();
    return;
  }
#endif
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
  ++uart2_rx_irqs;
#endif
  uart2_rx_drain();
}

void uart2_set_streaming_rx(bool enabled) {
  uart2_streaming_rx = enabled && !uart2_single_wire;
  /* DS39897C p204: 10 means three FIFO characters, not 01. The foreground
   * batch reader explicitly drains short tails that cannot reach this level. */
  U2STAbits.URXISEL = uart2_streaming_rx ? 2 : 0;
}

static void uart2_set_fifo_service(uint16_t period_ticks, bool half) {
#ifdef BUSPIRATEV4
  uart2_service_stop();
  U2STAbits.UTXISEL0 = 0;
  U2STAbits.UTXISEL1 = 0;
  IPC7bits.U2TXIP = 4;
  if (!period_ticks || uart2_single_wire != half || ((U2MODE >> _U2MODE_PDSEL_POSITION) & 3u) == 3u) {
    if (U2MODEbits.UARTEN && !uart2_break_held) IEC1bits.U2RXIE = ON;
    return;
  }
  /* DS39897C pp163-166: independent 16-bit Timer2, internal FCY/8.
   * This paired timer resource is reserved by the owner before configuration. */
  IEC1bits.U2RXIE = OFF; IEC1bits.U2TXIE = OFF;
  IEC0bits.T2IE = OFF; T2CON = 0; TMR2 = 0;
  PR2 = period_ticks - 1;
  T2CONbits.TCKPS = 1;
  IPC1bits.T2IP = 5;
  IFS0bits.T2IF = OFF;
  uart2_service_gap = 0; uart2_service_last_tick = TMR1;
  uart2_service_active = true; uart2_service_armed = false;
  uart2_hd_streaming = half;
  IEC0bits.T2IE = ON; T2CONbits.TON = ON;
#else
  (void)period_ticks;
  (void)half;
#endif
}

void uart2_set_duplex_service(uint16_t period_ticks) { uart2_set_fifo_service(period_ticks,false); }
void uart2_set_half_duplex_service(uint16_t period_ticks) { uart2_set_fifo_service(period_ticks,true); }

#ifdef BUSPIRATEV4
static inline __attribute__((always_inline)) void uart2_hd_store_rx(uint16_t word,uint16_t status) {
  uint8_t head=uart2_rx_head;
  uint8_t next=(uint8_t)((head+1)&(UART2_RX_BUFFER_SIZE-1));
  if (next!=uart2_rx_tail) {
    uart2_rx_buffer[head]=word;
    uart2_rx_flag_buffer[head]=(uint8_t)(((status>>3)&1u)|((status>>1)&2u));
    uart2_rx_head=next;
  } else {
    ++uart2_rx_overruns;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    ++uart2_rx_ring_drops;
#endif
  }
}

static inline __attribute__((always_inline)) void uart2_hd_fault_drain(uint8_t slots) {
  while (slots-- && U2STAbits.URXDA) {
    uint16_t status=U2STA;
    uint16_t word=U2RXREG&0xffu;
    uart2_hd_store_rx(word,status);
  }
  if (U2STAbits.OERR) {
    U2STAbits.OERR=OFF;++uart2_rx_overruns;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    ++uart2_rx_hw_overruns;
#endif
  }
}

static inline __attribute__((always_inline)) bool uart2_hd_receive(void) {
  uint8_t echo=uart2_hd_echo_tail, limit=uart2_tx_tail,slots=3;
  volatile uint16_t *expected=uart2_tx_buffer+echo;
  while (slots-- && U2STAbits.URXDA) {
    uint16_t status=U2STA;
    uint16_t word=U2RXREG&0xffu;
    if (echo!=limit) {
      if ((status&0x000cu) || word!=*expected) {
        uart2_hd_echo_tail=echo;
        uart2_echo_fault=true;++uart2_hd_echo_mismatches;
        uart2_hd_store_rx(word,status);
        uart2_hd_fault_drain(slots);
        return false;
      }
      ++uart2_hd_echo_checked;
      if (++echo==0) expected=uart2_tx_buffer;
      else ++expected;
    } else uart2_hd_store_rx(word,status); /* First real response, even if equal to last TX. */
  }
  uart2_hd_echo_tail=echo;
  if (U2STAbits.OERR) {
    U2STAbits.OERR=OFF;++uart2_rx_overruns;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    ++uart2_rx_hw_overruns;
#endif
  }
  return true;
}

static inline __attribute__((always_inline)) void uart2_hd_service(void) {
  uint8_t head,tail,echo,written=0,slots=4;
  volatile uint16_t *words;
  if (uart2_echo_fault) { uart2_hd_fault_drain(3);return; }
  /* RX first retires echoes before more expected words are published. */
  if (!uart2_hd_receive()) return;
  head=uart2_tx_head;tail=uart2_tx_tail;echo=uart2_hd_echo_tail;
  if (echo!=tail && U2STAbits.TRMT && !U2STAbits.URXDA) {
    uart2_echo_fault=true;++uart2_hd_echo_missing;return;
  }
  if (head==tail) {
    if (echo==tail && U2STAbits.TRMT) uart2_tx_running=uart2_service_armed=false;
    return;
  }
  words=uart2_tx_buffer+tail;
  if (!uart2_service_armed) {
    bool idle=U2STAbits.TRMT;
    uart2_service_armed=true;uart2_tx_running=!idle;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    ++uart2_tx_queue_kicks;if (idle) ++uart2_tx_idle_resumes;
#endif
  }
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  {
    bool check=uart2_tx_running;
#endif
    while (tail!=head && slots-- && (uint8_t)(tail-echo)<8 && !U2STAbits.UTXBF) {
      uint16_t word=*words++;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
      if (check) {if (U2STAbits.TRMT) {
        ++uart2_tx_irq_starvations;uart2_hd_starve_queued=(uint8_t)(head-tail);
      }check=false;}
#endif
      U2TXREG=word;
      ++written;
      if (++tail==0) words=uart2_tx_buffer;
    }
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  }
#endif
  uart2_tx_tail=tail;uart2_tx_progress+=written;
  if ((uint8_t)(tail-echo)>uart2_hd_max_outstanding) uart2_hd_max_outstanding=(uint8_t)(tail-echo);
  /* Empty-ring service or the completion API closes an acknowledged idle run. */
  if (written) uart2_tx_running=true;
}

void __attribute__((interrupt, no_auto_psv)) _T2Interrupt(void) {
  uint16_t tick = TMR1, gap = (uint16_t)(tick - uart2_service_last_tick);
  uint8_t tx_head = uart2_tx_head, tx_tail = uart2_tx_tail;
  IFS0bits.T2IF = OFF;
  uart2_service_last_tick = tick;
  if ((tx_head!=tx_tail || (uart2_hd_streaming && uart2_hd_echo_tail!=tx_tail) || U2STAbits.URXDA || U2STAbits.OERR) && gap>uart2_service_gap)
    uart2_service_gap = gap;
  if (!U2MODEbits.UARTEN || !U2STAbits.UTXEN || uart2_break_held) return;
  if (uart2_hd_streaming) { uart2_hd_service();return; }
  /* Foreground cannot change these SPSC indices during this non-nesting ISR;
   * the two UART IRQs are disabled. Snapshot once and publish once per FIFO.
   * This path is exclusively 8-bit full duplex, never terminal/echo mode. */
  {
    uint8_t head = tx_head, tail = tx_tail, written = 0, slots = 5;
    volatile uint16_t *words = uart2_tx_buffer + tail;
    if (head != tail && !uart2_service_armed) {
      bool idle = U2STAbits.TRMT;
      uart2_service_armed = true;
      uart2_tx_running = !idle;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
      ++uart2_tx_queue_kicks;
      if (idle) ++uart2_tx_idle_resumes;
#endif
    }
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    else if (head != tail && uart2_service_queue_empty) ++uart2_tx_queue_rejoins;
#endif
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    bool check_starvation = uart2_tx_running;
    if (head != tail) ++uart2_tx_irqs;
#endif
    while (tail != head && slots-- && !U2STAbits.UTXBF) {
      uint16_t word = *words++;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
      if (check_starvation) {
        if (U2STAbits.TRMT) ++uart2_tx_irq_starvations;
        check_starvation = false;
      }
#endif
      U2TXREG = word;
      ++written;
      if (++tail == 0) words = uart2_tx_buffer;
    }
    uart2_tx_tail = tail;
    uart2_tx_progress += written;
    uart2_service_queue_empty = tail == head;
    if (tail == head && U2STAbits.TRMT) uart2_tx_running = uart2_service_armed = false;
    else if (written) uart2_tx_running = true;
  }
  {
    uint8_t head = uart2_rx_head, tail = uart2_rx_tail, slots = 4;
    volatile uint16_t *words = uart2_rx_buffer + head;
    volatile uint8_t *errors = uart2_rx_flag_buffer + head;
    while (slots-- && U2STAbits.URXDA) {
      uint16_t status = U2STA;
      uint16_t word = U2RXREG;
      uint8_t next = (uint8_t)((head + 1) & (UART2_RX_BUFFER_SIZE - 1));
      if (next != tail) {
        *words++ = word & 0xffu;
        *errors++ = (uint8_t)(((status >> 3) & 1u) | ((status >> 1) & 2u));
        head = next;
        if (!head) { words = uart2_rx_buffer; errors = uart2_rx_flag_buffer; }
      } else {
        ++uart2_rx_overruns;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
        ++uart2_rx_ring_drops;
#endif
      }
    }
    uart2_rx_head = head;
    if (U2STAbits.OERR) {
      U2STAbits.OERR = OFF;
      ++uart2_rx_overruns;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
      ++uart2_rx_hw_overruns;
#endif
    }
  }
}
#endif

void uart2_set_single_wire(const bool single_wire) {
  uart2_single_wire = single_wire;
}

static void uart2_setup_clock(const bool brgh,
                 const uint16_t baud_rate_generator_prescaler,
                 const bool open_drain_output, const bool invert_polarity,
                 const uint8_t databits_and_parity, const bool stop_bits) {
  IEC1bits.U2RXIE = OFF;
#ifdef BUSPIRATEV4
  uart2_service_stop();
  IEC1bits.U2TXIE = OFF;
  IFS1bits.U2TXIF = OFF;
  /* DS39897C 17.2 / IPC7 (p104): explicitly configure the peripheral's
   * nonzero POR priority, without changing core's global nesting policy. */
  IPC7bits.U2TXIP = 4;
  uart2_tx_head = uart2_tx_tail = 0;
  uart2_hd_echo_tail=0;
  uart2_tx_running = false;
#endif
  /* Do not expose a stale GPIO latch while UART/PPS ownership changes. */
  if (!uart2_break_held) BP_MOSI_DIR = INPUT;
  U2MODEbits.UARTEN = OFF;

  /*
   * Set the output mode.  Single-wire operation forces open drain: the
   * shared wire relies on an external pull-up for its idle level.
   */
  UARTTX_ODC = ((open_drain_output == UART2_OPEN_DRAIN) || uart2_single_wire)
                   ? OPEN_DRAIN
                   : PUSH_PULL;

  /*
   * Map UART TX to the MOSI pin.  In single-wire mode the receiver listens
   * on that same pin (the PPS input and output paths are independent).
   */
  RPINR19bits.U2RXR = uart2_single_wire ? BP_MOSI_RPIN : UARTRX_PIN;
  UARTTX_PIN = uart2_break_held ? 0 : U2TX_IO;

  /* Set UART2 baud rate generator prescaler. */
  U2BRG = baud_rate_generator_prescaler;

  /*
   * U2MODE - UART2 MODE REGISTER
   *
   * MSB
   * 0x000x00000C1BBA
   * | ||| ||||||||||
   * | ||| |||||||||+-- STSEL:  One or two stop bits.
   * | ||| |||||||++--- PDSEL:  Data bits and parity.
   * | ||| ||||||+----- BRGH:   High speed mode (baud clock from Fcy/4).
   * | ||| |||||+------ RXINV:  RX Idle state high/low.
   * | ||| ||||+------- ABAUD:  Baud rate measurement disabled.
   * | ||| |||+-------- LPBACK: Loopback mode disabled.
   * | ||| ||+--------- WAKE:   No wake-up enabled.
   * | ||| ++---------- UEN:    CTS and RTS controlled by port latches.
   * | ||+------------- RTSMD:  RTS pin in Flow Control mode.
   * | |+-------------- IREN:   IrDA encoder/decoder disabled.
   * | +--------------- USIDL:  Continue module operation in Idle mode.
   * +----------------- UARTEN: Disable port.
   */
  U2MODE = (MASKBOTTOM8(stop_bits, 1) << _U2MODE_STSEL_POSITION) |
           (MASKBOTTOM8(databits_and_parity, 2) << _U2MODE_PDSEL_POSITION) |
           (brgh ? _U2MODE_BRGH_MASK : 0) |
           (MASKBOTTOM8(invert_polarity, 1) << _U2MODE_RXINV_POSITION);

  /*
   * U2STA - UART2 STATUS REGISTER
   *
   * MSB
   * 0A0x00--000---0-
   * ||| ||  |||   |
   * ||| ||  |||   +--- OERR:    Clear overrun error status bit.
   * ||| ||  ||+------- ADDEN:   Address detect mode disabled.
   * ||| ||  ++-------- URXISEL: RX Interrupt on every incoming byte.
   * ||| |+------------ UTXEN:   Transmission disabled.
   * ||| +------------- UTXBRK:  Sync break transmission disabled.
   * +-+--------------- UTXISEL: TX Interrupt on every outgoing byte.
   *  +---------------- UTXINV:  TX Idle state high/low.
   */
  U2STA = MASKBOTTOM8(invert_polarity, 1) << _U2STA_UTXINV_POSITION;
}



void uart2_setup_plan(const bp_uart_baud_result_t *plan, bool open_drain,
                     bool inverted, uint8_t format, bool stops) {
  uart2_setup_clock(plan->brgh != 0, plan->brg, open_drain, inverted, format, stops);
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
  {
    uint32_t bits = 1u + (format == UART2_9_N ? 9u : 8u) +
                    ((format == UART2_8_O || format == UART2_8_E) ? 1u : 0u) + (stops ? 2u : 1u);
    /* Read-only Timer1 instrumentation, FCY/8. Refill within three character
     * times, leaving one full FIFO character of interrupt-entry/write margin. */
    uint32_t ticks = plan->divisor * bits * 3u / 8u;
    uart2_tx_deadline_ticks = ticks < 65536UL ? (uint16_t)ticks : 0;
  }
#endif
}

void uart2_enable(void) {
#ifdef BUSPIRATEV4
  uart2_service_stop();
#endif
  IEC1bits.U2RXIE = OFF;
#ifdef BUSPIRATEV4
  IEC1bits.U2TXIE = OFF;
  IFS1bits.U2TXIF = OFF;
  uart2_tx_head = uart2_tx_tail = 0;
  uart2_hd_echo_tail=0;
  uart2_hd_echo_checked=uart2_hd_echo_mismatches=uart2_hd_echo_missing=0;
  uart2_hd_max_outstanding=0;
  uart2_tx_running = false;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  uart2_tx_irq_starvations = uart2_tx_idle_resumes = 0;
  uart2_tx_irqs = 0;
  uart2_tx_queue_rejoins = 0;
  uart2_hd_starve_queued = 0;
  uart2_tx_queue_kicks = uart2_tx_deadline_misses = uart2_tx_max_irq_gap = 0;
  uart2_tx_last_irq_tick = TMR1;
#endif
#endif
  uart2_tx_progress = 0;
  uart2_streaming_rx = false;
  U2STAbits.URXISEL = 0;
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
  uart2_rx_hw_overruns = uart2_rx_ring_drops = uart2_rx_irqs = 0;
#endif
  /* Initialise the queue before the receiver or its interrupt can publish. */
  uart2_rx_head = 0;
  uart2_rx_tail = 0;
  uart2_rx_last_flags = 0;
  uart2_rx_overruns = 0;
  uart2_rx_discard = false;
  uart2_async_tx = uart2_echo_expected = false;
  uart2_echo_fault = false;

  /* Clear UART2 interrupt flag and enable the RX interrupt. */
  IFS1bits.U2RXIF = OFF;
  IEC1bits.U2RXIE = !uart2_break_held;

  U2MODEbits.UARTEN = !uart2_break_held;
  U2STAbits.UTXEN = !uart2_break_held;

  /*
   * Tristate bits are ignored by the PPS peripheral, and are set here only to
   * allow the 'v' command to report the right direction.
   */
  BP_MOSI_DIR = OUTPUT;
}

void uart2_disable(void) {
#ifdef BUSPIRATEV4
  uart2_service_stop();
  IEC1bits.U2TXIE = OFF;
  IFS1bits.U2TXIF = OFF;
  uart2_tx_head = uart2_tx_tail = 0;
  uart2_hd_echo_tail=0;
  uart2_tx_running = false;
#endif
  /* Disable the RX interrupt before touching the port. */
  IEC1bits.U2RXIE = OFF;

  /* Release GPIO before the peripheral stops overriding TRIS. */
  BP_MOSI_DIR = INPUT;

  /* Disable UART port. */
  U2MODEbits.UARTEN = OFF;

  /* Disable data transmission. */
  U2STAbits.UTXEN = OFF;

  /* RX and its ISR are stopped: do not expose queued words after disable. */
  uart2_rx_head = 0;
  uart2_rx_tail = 0;
  uart2_rx_last_flags = 0;

  /* Map pin RB7 as UART2 RX. */
  RPINR19bits.U2RXR = 0b11111;

  /* Remove PPS assignment. */
  UARTTX_PIN = OFF;
  UARTTX_ODC = OFF;

  /* Drop any single-wire selection with the port. */
  uart2_single_wire = false;
  uart2_break_held = uart2_async_tx = uart2_echo_expected = false;
  uart2_echo_fault = false;

}

#if defined(BUSPIRATEV4) && defined(BP_ENABLE_CMSIS_DAP_SUPPORT)
void uart2_swo_start(uint16_t brg, uint8_t brgh, void (*handler)(void)) {
  /* Stop the normal TX/RX owners without touching the SWDIO/MOSI pin. */
  IEC1bits.U2RXIE = OFF;
  uart2_service_stop();
  IEC1bits.U2TXIE = OFF;
  IFS1bits.U2TXIF = OFF;
  uart2_tx_head = uart2_tx_tail = 0;
  uart2_hd_echo_tail = 0;
  uart2_tx_running = false;

  U2MODEbits.UARTEN = OFF;
  U2STAbits.UTXEN = OFF;

  /* Remove any UART2 transmitter PPS assignment from MOSI/SWDIO. */
  UARTTX_PIN = 0;

  /*
   * Receive-only 8N1 on MISO/RD3.  U2STA is written to zero so UTXEN stays
   * off, the RX interrupt fires on every character and OERR is cleared.
   */
  U2BRG = brg;
  U2MODE = brgh ? _U2MODE_BRGH_MASK : 0;
  U2STA = 0;

  RPINR19bits.U2RXR = UARTRX_PIN;
  BP_MISO_ODC = PUSH_PULL;
  BP_MISO_DIR = INPUT;

  uart2_rx_alt_handler = handler;
  uart2_rx_head = uart2_rx_tail = 0;
  uart2_rx_overruns = 0;
  uart2_single_wire = false;
  uart2_break_held = uart2_async_tx = uart2_echo_expected = false;
  uart2_echo_fault = false;

  IFS1bits.U2RXIF = OFF;
  IEC1bits.U2RXIE = ON;
  U2MODEbits.UARTEN = ON;
}

void uart2_swo_stop(void) {
  IEC1bits.U2RXIE = OFF;
  uart2_rx_alt_handler = NULL;

  U2MODEbits.UARTEN = OFF;
  U2STAbits.UTXEN = OFF;
  UARTTX_PIN = 0;
  RPINR19bits.U2RXR = 0x1F;
  BP_MISO_DIR = INPUT;

  IFS1bits.U2RXIF = OFF;
}
#endif

void uart2_retire(void) {
#ifdef BUSPIRATEV4
  uart2_service_stop();
  uart2_tx_head = uart2_tx_tail = 0;
  uart2_hd_echo_tail=0;
  uart2_tx_running = false;
#endif
  uart2_single_wire = uart2_break_held = uart2_async_tx = uart2_echo_expected = false;
  uart2_echo_fault = false;
  uart2_rx_head = uart2_rx_tail = uart2_rx_last_flags = 0;
  uart2_rx_discard = false;
}

#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
void uart2_measurement_rx_retire(void) {
  uint8_t i;
  IEC1bits.U2RXIE = OFF;
  uart2_rx_head = uart2_rx_tail = uart2_rx_last_flags = 0;
  for (i = 0; i < 4 && U2STAbits.URXDA; ++i) (void)U2RXREG;
  U2STAbits.OERR = OFF;
}
#endif

bool uart2_tx_complete(void) {
  bool irq;
#ifdef BUSPIRATEV4
  if (uart2_tx_head != uart2_tx_tail) return false;
  if (uart2_hd_streaming) {
    if (uart2_echo_fault || uart2_hd_echo_tail!=uart2_tx_tail || !U2STAbits.TRMT) return false;
    uart2_tx_running=uart2_service_armed=false;
    return true;
  }
#endif
  if (uart2_break_held) return true;
  if (uart2_echo_fault) return false;
  if (!U2STAbits.TRMT) return false;
  if (uart2_async_tx) {
    irq = IEC1bits.U2RXIE;
    IEC1bits.U2RXIE = OFF;
    uart2_rx_drain();
    if (irq) IEC1bits.U2RXIE = ON;
    /* A missing local echo is an electrical failure, not permission to drop
     * the first peer response. The application bounds this wait. */
    if (uart2_echo_expected || uart2_echo_fault) return false;
    uart2_async_tx = false;
  }
  return true;
}

bool uart2_tx_fault(void) { return uart2_echo_fault; }
uint16_t uart2_tx_progress_count(void) { return uart2_tx_progress; }
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
uint16_t uart2_tx_irq_starvation_count(void) { return uart2_tx_irq_starvations; }
uint16_t uart2_tx_idle_resume_count(void) { return uart2_tx_idle_resumes; }
uint16_t uart2_tx_queue_kick_count(void) { return uart2_tx_queue_kicks; }
uint16_t uart2_tx_irq_deadline_miss_count(void) { return uart2_tx_deadline_misses; }
uint16_t uart2_tx_max_irq_gap_ticks(void) { return uart2_tx_max_irq_gap; }
uint16_t uart2_tx_irq_count(void) { return uart2_tx_irqs; }
uint16_t uart2_tx_queue_rejoin_count(void) { return uart2_tx_queue_rejoins; }
uint16_t uart2_service_period(void) { return uart2_service_active ? PR2+1 : 0; }
uint16_t uart2_service_max_gap(void) { return uart2_service_gap; }
uint16_t uart2_half_service_active(void) { return uart2_hd_streaming; }
uint16_t uart2_half_echo_checked(void) { return uart2_hd_echo_checked; }
uint16_t uart2_half_echo_pending(void) { return (uint8_t)(uart2_tx_tail-uart2_hd_echo_tail); }
uint16_t uart2_half_echo_mismatches(void) { return uart2_hd_echo_mismatches; }
uint16_t uart2_half_echo_missing(void) { return uart2_hd_echo_missing; }
uint16_t uart2_half_echo_high_water(void) { return uart2_hd_max_outstanding; }
uint16_t uart2_half_starve_queued(void) { return uart2_hd_starve_queued; }
void uart2_service_observe(void) { uart2_service_gap=0; }
#endif

bool uart2_try_tx(uint16_t character) {
  bool irq;
  if (uart2_break_held || !U2MODEbits.UARTEN || uart2_echo_fault) return false;
#ifdef BUSPIRATEV4
  if (!uart2_single_wire || uart2_hd_streaming) {
    uint8_t head = uart2_tx_head, next = (uint8_t)(head + 1);
    if (next == (uart2_hd_streaming?uart2_hd_echo_tail:uart2_tx_tail)) return false;
    uart2_tx_buffer[head] = character & 0x1ffu;
    uart2_tx_head = next;
    uart2_tx_kick();
    return true;
  }
#endif
  if (U2STAbits.UTXBF) return false;
  if (uart2_single_wire) {
    if (!uart2_tx_complete()) return false;
    irq = IEC1bits.U2RXIE;
    IEC1bits.U2RXIE = OFF;
    uart2_rx_drain();
    uart2_echo_word = character & 0x1ffu;
    uart2_echo_expected = true;
    uart2_async_tx = true;
    U2TXREG = character & 0x1ffu;
    ++uart2_tx_progress;
    if (irq) IEC1bits.U2RXIE = ON;
    return true;
  }
  U2TXREG = character & 0x1ffu;
  ++uart2_tx_progress;
  return true;
}

uint16_t uart2_tx_try_write(const uint8_t *data, uint16_t size) {
  uint16_t accepted = 0;
  if (!data || !size || uart2_break_held || !U2MODEbits.UARTEN || uart2_echo_fault) return 0;
#ifdef BUSPIRATEV4
  if (!uart2_single_wire || uart2_hd_streaming) {
    uint8_t head = uart2_tx_head;
    uint16_t free = (uint8_t)((uart2_hd_streaming?uart2_hd_echo_tail:uart2_tx_tail) - head - 1);
    uint16_t remaining;
    accepted = size < free ? size : free;
    remaining = accepted;
    /* Snapshot the available work once. Do not extend this foreground quantum
     * as the interrupt consumer frees additional slots during the copy. */
    while (remaining) {
      uint16_t span = 256u - head;
      volatile uint16_t *out = uart2_tx_buffer + head;
      if (span > remaining) span = remaining;
      remaining -= span;
      head = (uint8_t)(head + span);
      while (span--) *out++ = *data++;
    }
    uart2_tx_head = head;
    if (accepted) uart2_tx_kick();
    return accepted;
  }
#endif
  if (uart2_try_tx(data[0])) accepted = 1;
  return accepted;
}

uint8_t uart2_tx_free(void) {
#ifdef BUSPIRATEV4
  return (uint8_t)((uart2_hd_streaming?uart2_hd_echo_tail:uart2_tx_tail) - uart2_tx_head - 1);
#else
  return U2STAbits.UTXBF ? 0 : 1;
#endif
}

bool uart2_rx_idle(void) {
#ifdef BUSPIRATEV4
  if (uart2_service_active) return !uart2_rx_ready() && !U2STAbits.URXDA && U2STAbits.RIDLE;
#endif
  bool irq = IEC1bits.U2RXIE;
  bool idle;
  IEC1bits.U2RXIE = OFF;
  if (!uart2_break_held) uart2_rx_drain();
  idle = !uart2_rx_ready() && (uart2_break_held || U2STAbits.RIDLE);
  if (irq) IEC1bits.U2RXIE = ON;
  return idle;
}

void uart2_set_break(bool asserted) {
  if (asserted == uart2_break_held) return;
  /* Caller has drained TX and old-format RX. GPIO holds a continuous LOW;
   * UTXBRK's fixed 13-bit sync break cannot implement CDC indefinite BREAK. */
  IEC1bits.U2RXIE = OFF;
  if (asserted) {
    IOLAT &= ~MOSI;
    U2STAbits.UTXEN = OFF;
    U2MODEbits.UARTEN = OFF;
    UARTTX_PIN = 0;
    BP_MOSI_DIR = OUTPUT;
  } else {
    BP_MOSI_DIR = INPUT;
    UARTTX_PIN = U2TX_IO;
    IFS1bits.U2RXIF = OFF;
    U2MODEbits.UARTEN = ON;
    U2STAbits.UTXEN = ON;
    BP_MOSI_DIR = OUTPUT;
    IEC1bits.U2RXIE =
#ifdef BUSPIRATEV4
      !uart2_service_active;
#else
      ON;
#endif
  }
  uart2_break_held = asserted;
}

void uart2_tx(const uint16_t character) {
  bool rx_interrupt_enabled = false;

  /* UTXBF=0 guarantees space for one character, not an empty FIFO. */
  while (U2STAbits.UTXBF == ON) {
  }

  if (uart2_single_wire) {
    rx_interrupt_enabled = IEC1bits.U2RXIE;
    IEC1bits.U2RXIE = OFF;
    /* Preserve already completed peer characters, even with a pending ISR. */
    uart2_rx_drain();
    uart2_rx_discard = true;
    if (rx_interrupt_enabled) {
      IEC1bits.U2RXIE = ON;
    }
  }

  U2TXREG = character;
  ++uart2_tx_progress;

  if (uart2_single_wire) {
    /*
     * Wait for the byte to leave the shift register before trusting the
     * receiver again (the line is shared with the peer).
     */
    while (U2STAbits.TRMT == NO) {
    }

    /* Retire pending self-echo before reopening RX, including a delayed ISR. */
    IEC1bits.U2RXIE = OFF;
    uart2_rx_drain();
    uart2_rx_discard = false;
    if (rx_interrupt_enabled) {
      IEC1bits.U2RXIE = ON;
    }
  }
}

uint16_t uart2_rx(void) {
  uint16_t character;
  uint8_t tail = uart2_rx_tail;

  /* Wait until a character is available in the ring. */
  while (uart2_rx_head == tail) {
  }

  character = uart2_rx_buffer[tail];
  uart2_rx_last_flags = uart2_rx_flag_buffer[tail];
  uart2_rx_tail = (uint8_t)((tail + 1) & (UART2_RX_BUFFER_SIZE - 1));
  return character;
}

inline bool uart2_rx_ready(void) { return uart2_rx_head != uart2_rx_tail; }

uint8_t uart2_rx_pending(void) {
  uint8_t head = uart2_rx_head;
  return (uint8_t)((head - uart2_rx_tail) & (UART2_RX_BUFFER_SIZE - 1));
}

uint8_t uart2_rx_flags(void) { return uart2_rx_last_flags; }

uint16_t uart2_rx_overrun_count(void) { return uart2_rx_overruns; }

uint16_t uart2_rx_try_read(uint8_t *data, uint16_t capacity, uint8_t *flags) {
  uint16_t count, remaining;
  uint8_t combined = 0;
  uint8_t last_flags = 0;
  uint8_t tail;
  if (!data || !flags) return 0;
  if (!capacity) { *flags = 0; return 0; }
  if (uart2_streaming_rx && U2MODEbits.UARTEN && U2STAbits.URXDA
#ifdef BUSPIRATEV4
      && !uart2_service_active
#endif
      ) {
    bool irq = IEC1bits.U2RXIE;
    IEC1bits.U2RXIE = OFF;
    IFS1bits.U2RXIF = OFF;
    uart2_rx_drain();
    if (irq) IEC1bits.U2RXIE = ON;
  }
  tail = uart2_rx_tail;
  count = (uint8_t)((uart2_rx_head - tail) & (UART2_RX_BUFFER_SIZE - 1));
  if (count > capacity) count = capacity;
  remaining = count;
  while (remaining) {
    uint16_t span = UART2_RX_BUFFER_SIZE - tail;
    volatile uint16_t *words = uart2_rx_buffer + tail;
    volatile uint8_t *errors = uart2_rx_flag_buffer + tail;
    if (span > remaining) span = remaining;
    remaining -= span;
    while (span--) {
      *data++ = (uint8_t)*words++;
      last_flags = *errors++;
      combined |= last_flags;
      /* Release each consumed slot even while the bounded span is copied. */
      tail = (uint8_t)((tail + 1) & (UART2_RX_BUFFER_SIZE - 1));
      uart2_rx_tail = tail;
    }
  }
  if (count) uart2_rx_last_flags = last_flags;
  *flags = combined;
  return count;
}
#if defined(BUSPIRATEV4) && defined(BP_UART_OWNER_MEASUREMENT_ONLY)
uint16_t uart2_rx_hardware_overrun_count(void) { return uart2_rx_hw_overruns; }
uint16_t uart2_rx_ring_drop_count(void) { return uart2_rx_ring_drops; }
uint16_t uart2_rx_irq_count(void) { return uart2_rx_irqs; }
#endif

#endif /* BP_ENABLE_UART_SUPPORT */
