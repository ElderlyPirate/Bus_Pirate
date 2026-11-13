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
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#209 additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Modified for the #209 core foundation. The inherited notice above applies
 * to the pre-existing material. Original new contributions are licensed under
 * Apache-2.0; see ../LICENSES/Apache-2.0.txt and ../NOTICE. Existing CC0
 * grants remain.
 */

#include "uart.h"

#ifdef BP_ENABLE_UART_SUPPORT

#include "base.h"
#include "binary_io.h"
#include "proc_menu.h"
#include "uart2.h"

extern mode_configuration_t mode_configuration;

#define UART_BAUD_RATE_CALCULATION_SAMPLES 25
#define UART_BAUD_POLL_TICKS 12
#define UART_BAUD_MIN_CLUSTER 3
#define UART_MACRO_MENU 0
#define UART_MACRO_TRANSPARENT_BRIDGE 1
#define UART_MACRO_RAW_UART 2
#define UART_MACRO_BRIDGE_WITH_FLOW_CONTROL 3
#define UART_MACRO_AUTO_BAUD_RATE_DETECTION 4

typedef struct {
  uint8_t databits_parity : 2;
  uint8_t stop_bits : 1;
  uint8_t half_duplex : 1;
  uint8_t receive_polarity : 1;
  uint8_t echo_uart : 1;
#ifdef BUSPIRATEV4
  uint8_t autobaud : 1;
#endif /* BUSPIRATEV4 */
} UARTSettings;

static UARTSettings uart_settings = {0};

static const uint32_t UART_COMMON_BAUD_RATES[] = {
    0,     300,   600,   1200,  2400,  4800,   9600,   14400,
    19200, 28800, 31250, 38400, 56000, 57600, 115200, 128000, 256000};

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

#ifdef BUSPIRATEV4
static uint16_t uart_baud_to_brg(const uint32_t baud_rate) {
  /* Callers validate nonzero baud. BRGH=1: DS39897C equation 17-2. */
  uint32_t divisor = (FCY / 4) / baud_rate;
  uint32_t remainder;
  if (divisor == 0) {
    return 0;
  }
  if (divisor >= 65536UL) {
    return 65535;
  }
  remainder = (FCY / 4) - baud_rate * divisor;
  /* Compare exact frequency errors at adjacent divisors, not rounded baud.
   * Both products are bounded by 2*(FCY/4); ties prefer the slower rate. */
  if (remainder * (divisor + 1) >= (baud_rate - remainder) * divisor) {
    ++divisor;
  }
  return (uint16_t)(divisor - 1);
}
#endif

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
  bp_write_dec_word((mode_configuration.speed == 9)
                        ? U2BRG
                        : UART_BRG_SPEED[mode_configuration.speed]);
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
  int speed, dbp, sb, rxp, output, hd;
  uint16_t brg = 0;
#ifdef BUSPIRATEV4
  unsigned long abd = 0;

  uart_settings.autobaud = OFF;
#endif /* BUSPIRATEV4 */

  consumewhitechars();
  speed = getint();
  if (speed == 10) {
    consumewhitechars();
    brg = getint();
#ifdef BUSPIRATEV4
    /* BRGH=1: slower rates cannot fit the 16-bit BRG (DS39897C 17.1). */
    if (brg < 62) {
      speed = 0;
    }
#else
    /* Match the V3 raw-BRG prompt rather than interpreting it as baud. */
    if (brg == 0 || brg > 32767) {
      speed = 0;
    }
#endif
  }
  consumewhitechars();
  dbp = getint();
  consumewhitechars();
  sb = getint();
  consumewhitechars();
  rxp = getint();
  consumewhitechars();
  output = getint();
  consumewhitechars();
  hd = cmdbuf[cmdstart] == 0 ? 1 : getint();

  if ((speed > 0) && (speed <= 10)) {
    mode_configuration.speed = speed - 1;
  } else {
    speed = 0; // when speed is 0 we ask the user
  }

  if ((dbp > 0) && (dbp <= 4)) {
    uart_settings.databits_parity = dbp - 1;
  } else {
    speed = 0; // when speed is 0 we ask the user
  }

  if ((sb > 0) && (sb <= 2)) {
    uart_settings.stop_bits = sb - 1;
  } else {
    speed = 0; // when speed is 0 we ask the user
  }

  if ((rxp > 0) && (rxp <= 2)) {
    uart_settings.receive_polarity = rxp - 1;
  } else {
    speed = 0; // when speed is 0 we ask the user
  }

  if ((output > 0) && (output <= 2)) {
    mode_configuration.high_impedance = ~(output - 1);
  } else {
    speed = 0; // when speed is 0 we ask the user
  }

  if ((hd > 0) && (hd <= 2)) {
    uart_settings.half_duplex = hd - 1;
  } else {
    speed = 0; // when speed is 0 we ask the user
  }

  /* A released open-drain shared bus must idle HIGH, not be held LOW. */
  if (uart_settings.half_duplex && uart_settings.receive_polarity) {
    speed = 0;
  }

  if (speed == 0) {
    mode_configuration.command_error = NO;

    MSG_UART_SET_PORT_SPEED;

#if defined(BUSPIRATEV4)
    // BPv4 Mode; has custom BAUD entry and auto-baud detection

    mode_configuration.speed = getnumber(1, 1, 11, 0) - 1; // get user reply

    if (mode_configuration.speed == 10) {
      mode_configuration.speed = 8; // Set to 115200 for now
      abd = 1;                      // trigger to run baud detection
      uart_settings.autobaud = ON;
      MSG_BAUD_DETECTION_SELECTED;
    }

    if (mode_configuration.speed == 9) {
      MSG_UART_CUSTOM_BAUD_RATE_PROMPT;
      abd = getlong(115200, 62, 999999, 0); // get a representable baud rate
      abd = uart_baud_to_brg(abd);
      brg = abd;                           // set BRG
      abd = 0; // set abd to 0; so 'Auto Baud Detection' routine isnt ran below
      // hack hack hakc
      U2BRG = brg; // passing the brg variable to U2BRG so the UARTsetup_exc can
                   // use it to start UART2setup..
    }
#else
    // Normal mode; input BRG and no autobaud detection
    mode_configuration.speed = getnumber(1, 1, 10, 0) - 1; // get user reply

    if (mode_configuration.speed == 9) {
      MSG_UART_RAW_BRG_PROMPT;
      brg = getnumber(34, 1, 32767, 0);
      // hack hack hack
      U2BRG = brg; // passing the brg variable to U2BRG so the UARTsetup_exc can
                   // use it to start UART2setup..
    }
#endif /* BUSPIRATEV4 */

    MSG_UART_BITS_PARITY_PROMPT;
    uart_settings.databits_parity = getnumber(1, 1, 4, 0) - 1;

    MSG_UART_BITS_STOP_PROMPT;
    uart_settings.stop_bits = getnumber(1, 1, 2, 0) - 1;

    MSG_UART_POLARITY_PROMPT;
    uart_settings.receive_polarity = getnumber(1, 1, 2, 0) - 1;

    MSG_PIN_OUTPUT_TYPE_PROMPT;
    mode_configuration.high_impedance = ~(getnumber(1, 1, 2, 0) - 1);

    MSG_UART_DUPLEX_PROMPT;
    uart_settings.half_duplex =
        getnumber(1, 1, uart_settings.receive_polarity ? 1 : 2, 0) - 1;
  } else {
    if (mode_configuration.speed == 9) {
#ifdef BUSPIRATEV4
      abd = brg;
      abd = uart_baud_to_brg(abd);
      brg = abd;                          // set BRG
      abd = 0; // set abd to 0; so 'Auto Baud Detection' routine isnt ran below
#endif
      // hack hack hakc
      U2BRG = brg; // passing the brg variable to U2BRG so the UARTsetup_exc can
                   // use it to start UART2setup..
    }
  }

  /* Match the stored output type to the driver's forced shared-wire ODC. */
  if (uart_settings.half_duplex) {
    mode_configuration.high_impedance = ON;
  }
  if (speed != 0) {
    UARTsettings();
  }
}

void uart_setup_execute(void) {
#ifdef BUSPIRATEV4
  if (uart_settings.autobaud == ON) {
    uint32_t detected;

    uart_settings.autobaud = OFF; // detect once, not on every subsequent W
    uart2_disable();
    bpBR;
    detected = uart_get_closest_common_rate(uart_get_baud_rate(false));
    bpBR;
    if (detected == 0) {
      mode_configuration.speed = 8; // 115200 fallback
    } else {
      mode_configuration.speed = 9;
      U2BRG = uart_baud_to_brg(detected);
    }
  }
#endif /* BUSPIRATEV4 */

  uart2_set_single_wire(uart_settings.half_duplex == 1);
  uart2_setup(mode_configuration.speed == 9
                  ? U2BRG
                  : UART_BRG_SPEED[mode_configuration.speed],
              mode_configuration.high_impedance, uart_settings.receive_polarity,
              uart_settings.databits_parity, uart_settings.stop_bits);

  mode_configuration.numbits = uart_settings.databits_parity == UART2_9_N ? 9 : 8;
  mode_configuration.int16 = uart_settings.databits_parity == UART2_9_N;

  uart2_enable();

#ifdef BUSPIRATEV3
  if (U2BRG < U1BRG) {
    MSG_UART_POSSIBLE_OVERFLOW;
  }
#endif /* BUSPIRATEV4 */
}

inline void uart_cleanup(void) { uart2_disable(); }

void uart_run_macro(const uint16_t macro) {
  uint16_t overruns = uart2_rx_overrun_count();

  switch (macro) {
  case UART_MACRO_MENU:
    MSG_UART_MACRO_MENU;
    break;

  case UART_MACRO_BRIDGE_WITH_FLOW_CONTROL:
#ifdef BUSPIRATEV3
    /* FTDI CTS and RTS setup. */
    FTDI_CTS_DIR = OUTPUT;
    FTDI_RTS_DIR = INPUT;

    /* External CTS and RTS setup. */
    BP_CS_DIR = INPUT;
    BP_CLK_DIR = OUTPUT;
#else
/* Do nothing for v4? */
#endif /* BUSPIRATEV3 */

  /* Intentional fall-through. */

  case UART_MACRO_TRANSPARENT_BRIDGE:
    MSG_UART_BRIDGE;
    MSG_UART_BRIDGE_EXIT;

    if (!agree()) {
      break;
    }

    /* Make terminal speed match target speed to avoid overruns? */

    for (;;) {
#ifdef BUSPIRATEV4
      if (BP_BUTTON_ISDOWN()) {
        break;
      }

      if (uart2_rx_ready() && getInReady()) {
        user_serial_transmit_character(uart2_rx());
      }
#else
      if (uart2_rx_ready() && (U1STAbits.UTXBF == OFF)) {
        U1TXREG = uart2_rx();
      }
#endif /* BUSPIRATEV4 */

      if (user_serial_ready_to_read() && (U2STAbits.UTXBF == OFF)) {
        uart2_tx(user_serial_read_byte());
      }

#ifdef BUSPIRATEV3
      if (uart2_rx_overrun_count() != overruns || U1STAbits.OERR) {
        U1STAbits.OERR = OFF;
        overruns = uart2_rx_overrun_count();
        bp_disable_mode_led();
      }
#else
      if (uart2_rx_overrun_count() != overruns) {
        overruns = uart2_rx_overrun_count();
        bp_disable_mode_led();
      }
#endif /* BUSPIRATEV3 */

#ifdef BUSPIRATEV3
      if (macro == UART_MACRO_BRIDGE_WITH_FLOW_CONTROL) {
        /* Relay flow control bits. */
        BP_CLK = FTDI_RTS;
        FTDI_CTS = BP_CS;
      }
#endif /* BUSPIRATEV3 */
    }
    break;

  case UART_MACRO_RAW_UART:
    MSG_UART_RAW_UART_INPUT;
    MSG_ANY_KEY_TO_EXIT_PROMPT;

    for (;;) {
      if (uart2_rx_overrun_count() != overruns) {
        overruns = uart2_rx_overrun_count();
        bp_disable_mode_led();
      }
#ifdef BUSPIRATEV4
      if (BP_BUTTON_ISDOWN()) {
        break;
      }

      if (uart2_rx_ready() && getInReady()) {
        user_serial_transmit_character(uart2_rx());
      }
#else
      if (uart2_rx_ready() && (U1STAbits.UTXBF == OFF)) {
        U1TXREG = uart2_rx();
      }
#endif /* BUSPIRATEV4 */

      if (user_serial_ready_to_read()) {
        volatile uint16_t dummy;

        dummy = user_serial_read_byte();
        break;
      }
    }
    break;

  case UART_MACRO_AUTO_BAUD_RATE_DETECTION: {
    bool enabled = U2MODEbits.UARTEN;
    uart2_disable();
    uart_get_baud_rate(false);
    if (enabled) {
      uart_setup_execute();
    }
#ifdef BUSPIRATEV3
    if (U2BRG < U1BRG) {
      MSG_UART_POSSIBLE_OVERFLOW;
    }
#endif /* BUSPIRATEV3 */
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

/*
databits and parity (2bits)
1. 8, NONE *default \x0D\x0A 2. 8, EVEN \x0D\x0A 3. 8, ODD \x0D\x0A 4. 9, NONE
Stop bits:\x0D\x0A 1. 1 *default\x0D\x0A 2. 2 \x0D\x0A
Receive polarity:\x0D\x0A 1. Idle 1 *default\x0D\x0A 2. Idle 0\x0D\x0A
output type (hiz or regular
peripheral settings

# 00000000//reset to BBIO
# 00000001 � mode version string (ART1)
# 00000010 � UART start echo uart RX
# 00000011 � UART stop echo uart RX
# 00000111 - UART speed manual config, 2 bytes (BRGH, BRGL)
# 00001111 - bridge mode (reset to exit)
# 0001xxxx � Bulk transfer, send 1-16 bytes (0=1byte!)
# 0100wxyz � Set peripheral w=power, x=pullups, y=AUX, z=CS
# 0101wxyz � read peripherals
# 0110xxxx - Set speed,0000=300,0001=1200,10=2400,4800,9600,19200,31250,
38400,57600,1010=115200,
# 0111xxxx - Read speed,
# 100wxxyz � config, w=output type, xx=databits and parity, y=stop bits, z=rx
polarity (default :00000)
# 101wxxyz � read config
*/

static void uart_binary_service_rx(void) {
  /* Bound service to this snapshot so continuous RX cannot starve commands.
   * Keep RX output between commands, never inside a bulk command's ACKs. */
  uint8_t pending = uart2_rx_pending();
  while (pending--) {
#ifdef BUSPIRATEV4
    /* One ready write cannot block: SOF can only flush/reset the partial
     * buffer before putc_cdc locks it, never fill it (core CDC contract). */
    if (uart_settings.echo_uart && !getInReady()) {
      break;
    }
#else
    if (uart_settings.echo_uart && U1STAbits.UTXBF) {
      break;
    }
#endif
    uint16_t character = uart2_rx();
    if (uart_settings.echo_uart) {
      user_serial_transmit_character(character);
    }
  }
}

void binUART(void) {
  uint16_t brg_value;

  uart_settings.databits_parity = 0;
  uart_settings.stop_bits = 0;
  uart_settings.receive_polarity = 0;
  mode_configuration.high_impedance = ON;
  brg_value = UART_BRG_SPEED[0]; // start at 300bps
  uart_settings.echo_uart = OFF;
  uart_settings.half_duplex = 0; // binary UART stays full duplex
  uart2_set_single_wire(false);  // (uart2_disable() also clears this)
  uart2_setup(brg_value, mode_configuration.high_impedance,
              uart_settings.receive_polarity, uart_settings.databits_parity,
              uart_settings.stop_bits);
  uart2_enable();
  MSG_UART_MODE_IDENTIFIER;

  for (;;) {
    uint8_t input_byte;

    uart_binary_service_rx();
    
    if (!user_serial_ready_to_read()) {
      continue;
    }

    input_byte = user_serial_read_byte();

    switch (input_byte & 0xF0) {
    case 0:
      switch (input_byte) {
      case 0:
        uart2_disable();
        return;

      case 1:
        MSG_UART_MODE_IDENTIFIER;
        break;
        
      case 2:
        REPORT_IO_SUCCESS();
        uart_settings.echo_uart = ON;
        break;
        
      case 3:
        uart_settings.echo_uart = OFF;
        REPORT_IO_SUCCESS();
        break;
        
      case 7:
        REPORT_IO_SUCCESS();
        uart2_disable();
        brg_value = (uint16_t)user_serial_read_byte() << 8;
        REPORT_IO_SUCCESS();
        brg_value |= user_serial_read_byte();
        uart2_setup(brg_value, mode_configuration.high_impedance,
                    uart_settings.receive_polarity,
                    uart_settings.databits_parity, uart_settings.stop_bits);
        uart2_enable();
        REPORT_IO_SUCCESS();
        break;
        
      case 15: {
        uint16_t overruns = uart2_rx_overrun_count();
        REPORT_IO_SUCCESS();
        for (;;) {
          if (uart2_rx_overrun_count() != overruns) {
            overruns = uart2_rx_overrun_count();
            bp_disable_mode_led();
          }

#ifdef BUSPIRATEV4
          /*
           * Escape hatch, like the other bridge loops: the button leaves
           * the bridge so the port can be recovered without a power cycle
           * (this loop would otherwise forward every host byte to the UART
           * forever, with no way out).
           */
          if (BP_BUTTON_ISDOWN()) {
            break;
          }

          if (uart2_rx_ready() && getInReady()) {
            user_serial_transmit_character(uart2_rx());
          }
#else
          if (uart2_rx_ready() && (U1STAbits.UTXBF == 0)) {
            U1TXREG = uart2_rx();
          }
#endif /* BUSPIRATEV4 */
          
          if (user_serial_ready_to_read() && (U2STAbits.UTXBF == 0)) {
            uart2_tx(user_serial_read_byte());
          }
        }
        break;
      }
        
      default:
        REPORT_IO_FAILURE();
        break;
      }
      break;
      
    case 0b00010000: {
      size_t counter;
        
      input_byte &= 0b00001111;
      input_byte++;
      REPORT_IO_SUCCESS();

      for (counter = 0; counter < input_byte; counter++) {
        uart2_tx(user_serial_read_byte());
        REPORT_IO_SUCCESS();
      }
      break;
    }
      
    case 0b01000000:
      bp_binary_io_peripherals_set(input_byte);
      REPORT_IO_SUCCESS();
      break;

#ifdef BUSPIRATEV4
    case 0b01010000:
      user_serial_transmit_character(bp_binary_io_pullup_control(input_byte));
      break;
#endif /* BUSPIRATEV4 */
      
    case 0b01100000:
      input_byte &= 0b00001111;
      if (input_byte >= sizeof(UART_BRG_SPEED) / sizeof(UART_BRG_SPEED[0])) {
        REPORT_IO_FAILURE();
        break;
      }
      brg_value = UART_BRG_SPEED[input_byte];
      uart2_disable();
      uart2_setup(brg_value, mode_configuration.high_impedance,
                  uart_settings.receive_polarity, uart_settings.databits_parity,
                  uart_settings.stop_bits);
      uart2_enable();
      REPORT_IO_SUCCESS();
      break;
      
    case 0b10000000:
    case 0b10010000:
      uart_settings.databits_parity = 0;
      uart_settings.stop_bits = 0;
      uart_settings.receive_polarity = 0;
      mode_configuration.high_impedance = OFF;
      if (input_byte & 0b1000) {
        uart_settings.databits_parity |= 0b10;
      }
      if (input_byte & 0b100) {
        uart_settings.databits_parity |= 0b1;
      }
      if (input_byte & 0b10) {
        uart_settings.stop_bits = 1;
      }
      if (input_byte & 0b1) {
        uart_settings.receive_polarity = 1;
      }
      if ((input_byte & 0b10000) == 0) {
        mode_configuration.high_impedance = ON;
      }
      uart2_disable();
      uart2_setup(brg_value, mode_configuration.high_impedance,
                  uart_settings.receive_polarity, uart_settings.databits_parity,
                  uart_settings.stop_bits);
      uart2_enable();
      REPORT_IO_SUCCESS();
      break;

    default:
      REPORT_IO_FAILURE();
      break;
    }
  }
}

#endif /* BP_ENABLE_UART_SUPPORT */
