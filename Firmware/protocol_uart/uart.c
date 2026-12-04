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
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#209 core and #229 UART additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Modified for the #209 core foundation and #229 UART/HDUART work. The
 * inherited notice above applies to the pre-existing material. Original new
 * contributions are licensed under Apache-2.0; see ../../LICENSES/Apache-2.0.txt
 * and ../../NOTICE. Existing CC0 grants remain.
 *
 * Copyright (c) 2026 Bus Pirate contributors (#212, #218 integration additions).
 * The #229 UART entry retirement superseded the earlier grouped include path
 * and AUX wait adapter in this file; the binary UART personality and the
 * generic AUX wait dispatch now live in protocol_binary/binary_io.c. The
 * original #212/#218 contributions retain their Apache-2.0 grant.
 */

#include "uart.h"

#ifdef BP_ENABLE_UART_SUPPORT

#include "base.h"
#include "protocol_binary/binary_io.h"
#include "proc_menu.h"
#include "uart2.h"
#include "uart_baud.h"
#ifdef BUSPIRATEV4
#include "uart_programming.h"
#endif

extern mode_configuration_t mode_configuration;

#define UART_BAUD_RATE_CALCULATION_SAMPLES 25
#define UART_BAUD_POLL_TICKS 12
#define UART_BAUD_MIN_CLUSTER 3
#define UART_MACRO_MENU 0
#define UART_MACRO_AUTO_BAUD_RATE_DETECTION 4
#define UART_MACRO_PROGRAMMING_BRIDGE 5
#define UART_MACRO_PROGRAMMING_SINGLE_WIRE 6
#define UART_MACRO_PROGRAMMING_STATUS 7

typedef struct {
  bp_uart_baud_result_t plan;
  uint8_t databits_parity : 2;
  uint8_t stop_bits : 1;
  uint8_t half_duplex : 1;
  uint8_t receive_polarity : 1;
  uint8_t echo_uart : 1;
} UARTSettings;

static UARTSettings uart_settings;

static const uint32_t UART_COMMON_BAUD_RATES[] = {
    0,     300,   600,   1200,  2400,  4800,   9600,   14400,
    19200, 28800, 31250, 38400, 56000, 57600, 115200, 128000, 256000};

/* Also consumed by the core's legacy V3 UART1 terminal ABI (BRGH=1).
 * UART2 nominal setup below does not use this raw-divisor table. */
const uint16_t UART_BRG_SPEED[] = {
    13332, /* 300 bps */
    3332,  /* 1200 bps */
    1666,  /* 2400 bps */
    832,   /* 4800 bps */
    416,   /* 9600 bps */
    207,   /* 19200 bps */
    103,   /* 38400 bps */
    68,    /* 57600 bps */
    34,    /* 115200 bps */
    127    /* 31250 bps */
};

static const uint32_t UART_PRESET_BAUD[] = {
    300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 31250};

/* Console rate selection is a nominal-mathematics check, not a declaration
 * of board/target qualification. Programming profiles supply their own
 * justified clock uncertainty and reserved adapter budget. */
static bool uart_plan_baud(uint32_t baud, bp_uart_baud_result_t *plan) {
  const bp_uart_baud_policy_t nominal = {BP_UART_DEFAULT_ERROR_PPM, 0};
  uint32_t worst;
  return bp_uart_baud_solve(BP_UART_CLOCK_HZ, baud, plan) == BP_UART_BAUD_OK &&
         bp_uart_baud_check(plan, &nominal, &worst) == BP_UART_BAUD_OK;
}

/**
 * Obtains the closest-matching common rate for the given baud rate.
 *
 * @param[in] baud_rate the baud rate to get a match for.
 *
 * @return the closest common baud rate for the given value, or 0 if there was
 * no match.
 */
static uint32_t uart_get_closest_common_rate(const uint32_t baud_rate);

/**
 * Calculates the UART baud rate from detected activity on the port.
 *
 * @param[in] quiet true if no messages should be printed on the console, false
 * if no verbose reporting is needed.
 *
 * @return the calculated baud rate.
 */
static uint32_t uart_get_baud_rate(const bool quiet);

uint16_t uart_read(void) {
  if (uart2_rx_ready()) {
    uint16_t character;
    uint8_t flags;

    character = uart2_rx();
    flags = uart2_rx_flags();

    /* Parity error on this character? */
    if (flags & UART2_RX_FLAG_PARITY) {
      MSG_UART_PARITY_ERROR;
    }

    /* Framing error on this character? */
    if (flags & UART2_RX_FLAG_FRAMING) {
      MSG_UART_FRAMING_ERROR;
    }

    /*
     * Overruns are detected and cleared by the receive interrupt (fast
     * enough that the old here-and-now OERR check no longer applies);
     * the cumulative count is available via uart2_rx_overrun_count().
     */

    return character;
  }

  MSG_UART_FAILED_NO_DATA;
  return 0;
}

inline uint16_t uart_write(const uint16_t character) {
  uart2_tx(character);
  return 0;
}

void UARTsettings(void) {
  MSG_UART_MODE_HEADER;
  bp_write_dec_byte(mode_configuration.speed);
  bpSP;
  bp_write_dec_word(uart_settings.plan.brg);
  bpSP;
  bp_write_dec_byte(uart_settings.databits_parity);
  bpSP;
  bp_write_dec_byte(uart_settings.stop_bits);
  bpSP;
  bp_write_dec_byte(uart_settings.receive_polarity);
  bpSP;
  bp_write_dec_byte(mode_configuration.high_impedance);
  bpSP;
  bp_write_dec_byte(uart_settings.half_duplex);
  MSG_MODE_HEADER_END;
}

void uart_setup_prepare(void) {
  int speed = getint_with_spaces();
  int dbp = getint_with_spaces(), sb = getint_with_spaces();
  int rxp = getint_with_spaces(), output = getint_with_spaces();
  int hd;
  consumewhitechars();
  hd = cmdbuf[cmdstart] == 0 ? 1 : getint();
  if (speed > 10 || (speed == 10 && dbp > 4)) {
    bp_reset_board_state();
    mode_configuration.command_error = YES;
    bp_write_line("Custom/raw UART setup removed; board left in HiZ. No programming fallback.");
    return;
  }
  if (speed < 1 || speed > 10 || dbp < 1 || dbp > 4 || sb < 1 || sb > 2 ||
      rxp < 1 || rxp > 2 || output < 1 || output > 2 || hd < 1 || hd > 2 ||
      (hd == 2 && rxp == 2)) {
    mode_configuration.command_error = NO;
    bp_write_line("Terminal UART presets only: 1=300 2=1200 3=2400 4=4800 5=9600");
    bp_write_line("6=19200 7=38400 8=57600 9=115200 10=31250. No custom/raw BRG or programming fallback.");
    speed = getnumber(1, 1, 10, 0);
    MSG_UART_BITS_PARITY_PROMPT;
    dbp = getnumber(1, 1, 4, 0);
    MSG_UART_BITS_STOP_PROMPT;
    sb = getnumber(1, 1, 2, 0);
    MSG_UART_POLARITY_PROMPT;
    rxp = getnumber(1, 1, 2, 0);
    MSG_PIN_OUTPUT_TYPE_PROMPT;
    output = getnumber(1, 1, 2, 0);
    MSG_UART_DUPLEX_PROMPT;
    hd = getnumber(1, 1, rxp == 2 ? 1 : 2, 0);
  }
  mode_configuration.speed = speed - 1;
  uart_settings.databits_parity = dbp - 1;
  uart_settings.stop_bits = sb - 1;
  uart_settings.receive_polarity = rxp - 1;
  uart_settings.half_duplex = hd - 1;
  mode_configuration.high_impedance = (output == 1) || (hd == 2);
  if (!uart_plan_baud(UART_PRESET_BAUD[mode_configuration.speed], &uart_settings.plan))
    mode_configuration.command_error = YES;
  UARTsettings();
}

void uart_setup_execute(void) {
  if (mode_configuration.speed >= sizeof(UART_PRESET_BAUD) / sizeof(UART_PRESET_BAUD[0]) ||
      !uart_plan_baud(UART_PRESET_BAUD[mode_configuration.speed], &uart_settings.plan)) {
    mode_configuration.command_error = YES;
    return;
  }
  uart2_set_single_wire(uart_settings.half_duplex == 1);
  uart2_setup_plan(&uart_settings.plan, mode_configuration.high_impedance,
                    uart_settings.receive_polarity, uart_settings.databits_parity,
                    uart_settings.stop_bits);
  mode_configuration.numbits = uart_settings.databits_parity == UART2_9_N ? 9 : 8;
  mode_configuration.int16 = uart_settings.databits_parity == UART2_9_N;
  uart2_enable();
#ifdef BUSPIRATEV3
  if (((uint32_t)U2BRG + 1) * (U2MODEbits.BRGH ? 4 : 16) <
      ((uint32_t)U1BRG + 1) * 4) MSG_UART_POSSIBLE_OVERFLOW;
#endif
}

inline void uart_cleanup(void) { uart2_disable(); }

void uart_run_macro(const uint16_t macro) {
  switch (macro) {
  case UART_MACRO_MENU:
    bp_write_line("Terminal UART: 4=passive baud estimate. Raw bridge/monitor and ART1 removed.");
#ifdef BUSPIRATEV4
    bp_write_line("Programming owner: 5=full duplex, 6=single wire, 7=last status.");
#endif
    break;
  case 1:
  case 2:
  case 3:
    uart_cleanup();
    bp_reset_board_state();
    bp_write_line("Legacy UART programming path removed; board left in HiZ. Use the programming owner.");
    break;
#ifdef BUSPIRATEV4
  case UART_MACRO_PROGRAMMING_BRIDGE:
  case UART_MACRO_PROGRAMMING_SINGLE_WIRE:
    uart_programming_run(macro == UART_MACRO_PROGRAMMING_SINGLE_WIRE);
    break;
  case UART_MACRO_PROGRAMMING_STATUS:
    uart_programming_report();
    break;
#endif
  case UART_MACRO_AUTO_BAUD_RATE_DETECTION: {
    bool enabled = U2MODEbits.UARTEN;
    uart2_disable();
    uart_get_baud_rate(false);
    if (enabled) uart_setup_execute();
    break;
  }
  default:
    MSG_UNKNOWN_MACRO_ERROR;
    break;
  }
}

void uart_start(void) {
  /* Enable UART echo on the console. */
  uart_settings.echo_uart = ON;

  /* Start periodic service calls. */
  mode_configuration.periodicService = ON;

  MSG_UART_LIVE_DISPLAY_START;
}

void uart_stop(void) {
  /* Disable UART echo on the console. */
  uart_settings.echo_uart = OFF;

  /* Stop periodic service calls. */
  mode_configuration.periodicService = OFF;

  MSG_UART_LIVE_DISPLAY_STOP;
}

bool uart_periodic_callback(void) {
  bool handled;

  handled = false;
  while (uart2_rx_ready()) {
    uint8_t flags;

    handled = true;

    if (!uart_settings.echo_uart) {
      /* Clear RX queue. */
      uart2_rx();
      continue;
    }

    bpBR;
    MSG_READ_HEADER;

    bp_write_formatted_integer(uart2_rx());
    flags = uart2_rx_flags();

    /* Parity error on this character? */
    if (flags & UART2_RX_FLAG_PARITY) {
      MSG_UART_PARITY_ERROR;
    }

    /* Framing error on this character? */
    if (flags & UART2_RX_FLAG_FRAMING) {
      MSG_UART_FRAMING_ERROR;
    }

    bpBR;
  }

  return handled;
}

inline void uart_pins_state(void) { MSG_UART_PINS_STATE; }

uint32_t uart_get_closest_common_rate(const uint32_t baud_rate) {
  size_t counter;

  for (counter = 1;
       counter < sizeof(UART_COMMON_BAUD_RATES) / sizeof(UART_COMMON_BAUD_RATES[0]);
       counter++) {
    if (baud_rate <= UART_COMMON_BAUD_RATES[counter]) {
      uint32_t lower;
      uint32_t upper;

      lower = UART_COMMON_BAUD_RATES[counter - 1];
      upper = UART_COMMON_BAUD_RATES[counter];

      return (baud_rate > lower + (upper - lower) / 2) ? upper : lower;
    }
  }

  return 0;
}

static inline bool uart_rx_level(void) {
  return uart_settings.half_duplex ? BP_MOSI : BP_MISO;
}

static bool uart_wait_rx_level(const bool level, const uint32_t started) {
  uint8_t polls = 0;

  while (uart_rx_level() != level) {
    /* Keep timestamp/host checks out of the per-edge fast path. */
    if (++polls != 0) {
      continue;
    }
    if (user_serial_ready_to_read()) {
      (void)user_serial_read_byte();
      return false;
    }
    if (((bp_timer_microseconds() - started) & 0x7FFFFFFFUL) >= 5000000UL) {
      return false;
    }
  }
  return true;
}

static uint32_t uart_sample_ticks(void) {
  /* Reading the low word latches the high word in 32-bit mode (chapter 12). */
  uint16_t low = TMR4;
  return ((uint32_t)TMR5HLD << 16) | low;
}

static uint32_t uart_baud_sample_ticks(uint32_t *samples, const uint8_t count) {
  uint8_t poll_ticks = UART_BAUD_POLL_TICKS;
#ifdef BUSPIRATEV3
  if (uart_settings.half_duplex) {
    ++poll_ticks;
  }
#endif
  if (count < UART_BAUD_MIN_CLUSTER) {
    return 0;
  }
  for (uint8_t i = 1; i < count; ++i) {
    uint32_t value = samples[i];
    uint8_t j = i;
    while (j && samples[j - 1] > value) {
      samples[j] = samples[j - 1];
      --j;
    }
    samples[j] = value;
  }
  /* GPIO cadence is 12 FCY ticks, or 13 for V3 single-wire (XC16 -O1).
   * Average the shortest recurring pulse across that quantization band;
   * isolated short IRQ-delayed timestamps must not set the rate alone. */
  for (uint8_t i = 0; i < count; ++i) {
    uint32_t sum = 0;
    uint8_t j = i;
    while (j < count && samples[j] - samples[i] <= poll_ticks) {
      sum += samples[j++];
    }
    uint8_t matches = j - i;
    if (matches >= UART_BAUD_MIN_CLUSTER) {
      /* All intervals fit inside the five-second acquisition: 32 bits suffice. */
      return (sum + matches / 2) / matches;
    }
  }
  return 0;
}

uint32_t uart_get_baud_rate(const bool quiet) {
  uint16_t saved_control, saved_low, saved_high, saved_pr4, saved_pr5;
  uint32_t started, bit_sample = 0, detected = 0;
  uint32_t bit_samples[UART_BAUD_RATE_CALCULATION_SAMPLES];
  uint8_t valid_samples = 0;
  bool idle = uart_settings.receive_polarity ? LOW : HIGH;
  size_t samples;

  /* Do not steal a running or interrupt-owned timer from another client. */
  if (T4CONbits.TON || T5CONbits.TON || IEC1bits.T4IE || IEC1bits.T5IE) {
    if (!quiet) {
      MSG_UART_EARLY_EXIT;
    }
    return 0;
  }

  saved_control = T4CON;
  saved_low = TMR4;
  saved_high = TMR5;
  saved_pr4 = PR4;
  saved_pr5 = PR5;
  T4CON = 1 << _T4CON_T32_POSITION;
  PR5 = 0xFFFF;
  PR4 = 0xFFFF;
  TMR5HLD = 0;
  TMR4 = 0;
  if (uart_settings.half_duplex) {
    BP_MOSI_DIR = INPUT;
  } else {
    BP_MISO_DIR = INPUT;
  }

  if (!quiet) {
    MSG_UART_WAITING_ACTIVITY;
  }
  started = bp_timer_microseconds();
  T4CONbits.TON = ON;

  /* Synchronise to activity before timing complete idle-level pulses. */
  if (!uart_wait_rx_level(!idle, started)) {
    goto done;
  }
  for (samples = 0; samples < UART_BAUD_RATE_CALCULATION_SAMPLES; ++samples) {
    uint32_t first, elapsed;

    if (!uart_wait_rx_level(idle, started)) {
      goto done;
    }
    first = uart_sample_ticks();
    if (!uart_wait_rx_level(!idle, started)) {
      goto done;
    }
    elapsed = uart_sample_ticks() - first;
    if (elapsed) {
      bit_samples[valid_samples++] = elapsed;
    }
  }
  bit_sample = uart_baud_sample_ticks(bit_samples, valid_samples);
  if (bit_sample) {
    detected = FCY / bit_sample;
  }

done:
  /* The idle timer's configuration/counts survive success, timeout or cancel. */
  T4CON = 0;
  TMR5 = saved_high;
  TMR4 = saved_low;
  PR5 = saved_pr5;
  PR4 = saved_pr4;
  T4CON = saved_control;

  if (!quiet) {
    if (!detected) {
      MSG_UART_EARLY_EXIT;
    } else if (detected > 150000) {
      MSG_UART_BAUD_OVERFLOW;
    } else {
      MSG_UART_BAUD_ESTIMATED;
      bp_write_dec_dword(detected);
      MSG_UART_BPS_MARKER;
      MSG_UART_BAUD_CALCULATED;
      bp_write_dec_dword(uart_get_closest_common_rate(detected));
      MSG_UART_BPS_MARKER;
    }
  }
  return detected;
}

#endif /* BP_ENABLE_UART_SUPPORT */
