/*
 * This file is part of the Bus Pirate project
 * (http://code.google.com/p/the-bus-pirate/).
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
 * Apache-2.0; see ../../LICENSES/Apache-2.0.txt and ../../NOTICE. Existing CC0
 * grants remain.
 */

/**
 * @file base.c
 *
 * @brief Base functions implementation file.
 */

#include "base.h"
#include "core.h"
#include "aux_pin.h"

#ifdef BUSPIRATEV4
#include "core_usb/cdc.h"
#ifdef BP_ENABLE_SMPS_SUPPORT
#include "smps.h"
#endif /* BP_ENABLE_SMPS_SUPPORT */
#endif /* BUSPIRATEV4 */

/**
 * @brief Prefix string for hexadecimal values in human-readable form.
 */
static const uint8_t HEX_PREFIX[] = {'0', 'x'};

/**
 * @brief Look-up table for hexadecimal to ASCII transformations.
 */
static const unsigned char HEX_ASCII_TABLE[] = {'0', '1', '2', '3', '4', '5',
                                                '6', '7', '8', '9', 'A', 'B',
                                                'C', 'D', 'E', 'F'};

extern bus_pirate_configuration_t bus_pirate_configuration;
extern mode_configuration_t mode_configuration;

#ifdef BUSPIRATEV3
#pragma config FNOSC = FRCPLL
#pragma config OSCIOFNC = ON
#pragma config POSCMOD = NONE
#pragma config I2C1SEL = PRI
#pragma config JTAGEN = OFF
#pragma config GCP = OFF
#pragma config GWRP = OFF
#pragma config FWDTEN = OFF
#pragma config ICS = PGx1
#endif /* BUSPIRATEV3 */

#ifdef BUSPIRATEV4
#pragma config JTAGEN = OFF
#pragma config GCP = OFF
#pragma config GWRP = OFF
#pragma config FWDTEN = OFF
#pragma config ICS = PGx2
#pragma config IESO = OFF
#pragma config FCKSM = CSDCMD
#pragma config OSCIOFNC = ON
#pragma config POSCMOD = HS
#pragma config FNOSC = PRIPLL
#pragma config PLLDIV = DIV3
#pragma config IOL1WAY = ON
#pragma config PLL_96MHZ = ON
#pragma config DISUVREG = OFF
#endif /* BUSPIRATEV4 */

#ifdef BUSPIRATEV4

/**
 * @brief Precomputed table with the reversed bit representation of all possible
 * 8-bits integers.
 *
 * On v4 boards flash space is not a concern, so we can speed things up a bit
 * without worrying too much about it.
 */
static const uint8_t REVERSED_BITS_TABLE[] = {
    0x00, 0x80, 0x40, 0xC0, 0x20, 0xA0, 0x60, 0xE0, 0x10, 0x90, 0x50, 0xD0,
    0x30, 0xB0, 0x70, 0xF0, 0x08, 0x88, 0x48, 0xC8, 0x28, 0xA8, 0x68, 0xE8,
    0x18, 0x98, 0x58, 0xD8, 0x38, 0xB8, 0x78, 0xF8, 0x04, 0x84, 0x44, 0xC4,
    0x24, 0xA4, 0x64, 0xE4, 0x14, 0x94, 0x54, 0xD4, 0x34, 0xB4, 0x74, 0xF4,
    0x0C, 0x8C, 0x4C, 0xCC, 0x2C, 0xAC, 0x6C, 0xEC, 0x1C, 0x9C, 0x5C, 0xDC,
    0x3C, 0xBC, 0x7C, 0xFC, 0x02, 0x82, 0x42, 0xC2, 0x22, 0xA2, 0x62, 0xE2,
    0x12, 0x92, 0x52, 0xD2, 0x32, 0xB2, 0x72, 0xF2, 0x0A, 0x8A, 0x4A, 0xCA,
    0x2A, 0xAA, 0x6A, 0xEA, 0x1A, 0x9A, 0x5A, 0xDA, 0x3A, 0xBA, 0x7A, 0xFA,
    0x06, 0x86, 0x46, 0xC6, 0x26, 0xA6, 0x66, 0xE6, 0x16, 0x96, 0x56, 0xD6,
    0x36, 0xB6, 0x76, 0xF6, 0x0E, 0x8E, 0x4E, 0xCE, 0x2E, 0xAE, 0x6E, 0xEE,
    0x1E, 0x9E, 0x5E, 0xDE, 0x3E, 0xBE, 0x7E, 0xFE, 0x01, 0x81, 0x41, 0xC1,
    0x21, 0xA1, 0x61, 0xE1, 0x11, 0x91, 0x51, 0xD1, 0x31, 0xB1, 0x71, 0xF1,
    0x09, 0x89, 0x49, 0xC9, 0x29, 0xA9, 0x69, 0xE9, 0x19, 0x99, 0x59, 0xD9,
    0x39, 0xB9, 0x79, 0xF9, 0x05, 0x85, 0x45, 0xC5, 0x25, 0xA5, 0x65, 0xE5,
    0x15, 0x95, 0x55, 0xD5, 0x35, 0xB5, 0x75, 0xF5, 0x0D, 0x8D, 0x4D, 0xCD,
    0x2D, 0xAD, 0x6D, 0xED, 0x1D, 0x9D, 0x5D, 0xDD, 0x3D, 0xBD, 0x7D, 0xFD,
    0x03, 0x83, 0x43, 0xC3, 0x23, 0xA3, 0x63, 0xE3, 0x13, 0x93, 0x53, 0xD3,
    0x33, 0xB3, 0x73, 0xF3, 0x0B, 0x8B, 0x4B, 0xCB, 0x2B, 0xAB, 0x6B, 0xEB,
    0x1B, 0x9B, 0x5B, 0xDB, 0x3B, 0xBB, 0x7B, 0xFB, 0x07, 0x87, 0x47, 0xC7,
    0x27, 0xA7, 0x67, 0xE7, 0x17, 0x97, 0x57, 0xD7, 0x37, 0xB7, 0x77, 0xF7,
    0x0F, 0x8F, 0x4F, 0xCF, 0x2F, 0xAF, 0x6F, 0xEF, 0x1F, 0x9F, 0x5F, 0xDF,
    0x3F, 0xBF, 0x7F, 0xFF,
};

#endif /* BUSPIRATEV4 */

/**
 * @brief Clear configuration on mode change.
 */
static void clear_mode_configuration(void);

/**
 * @brief Prints the given value to the serial port as a decimal number.
 *
 * @warning the denominator must be 10^(digits - 1), the highest position.
 *
 * @param[in] value the value to print.
 * @param[in] denominator the divisor to use when printing the value.
 * @param[in] digits how many digits to print.
 */
static void print_decimal(const uint32_t value, const uint32_t denominator,
                          const uint8_t digits);

#ifdef BP_USE_HARDWARE_DELAY_TIMER

/**
 * @brief Pauses execution for the given amount of microseconds.
 *
 * Unlike delay_short, this function handles delays longer than 16384
 * microseconds.
 *
 * @param[in] microseconds the amount of microseconds to wait.
 *
 * @see delay_short
 */
void delay_long(uint32_t microseconds);

/**
 * @brief Pauses execution for the given amount of microseconds.
 *
 * This function can delay execution up to 16384 microseconds.  For longer
 * delays, use delay_long.
 *
 * @param[in] microseconds the amount of microseconds to wait.
 *
 * @see delay_long
 */
void delay_short(uint16_t microseconds);

#endif /* BP_USE_HARDWARE_DELAY_TIMER */

void clear_mode_configuration(void) {
  mode_configuration.numbits = 8;
  mode_configuration.int16 = NO;
  mode_configuration.write_with_read = NO;
  mode_configuration.command_error = NO;
  mode_configuration.high_impedance = OFF;
  mode_configuration.speed = 0;
  mode_configuration.periodicService = OFF;
  mode_configuration.alternate_aux = 0;
  mode_configuration.little_endian = NO;
}

void bp_enable_pullup(void) {
  BP_PULLUP_LAT = LOW;
  BP_PULLUP_DIR = INPUT;
  /* Do not make readback depend on incidental console-output delays (#246). */
  bp_delay_ms(2);
}

void bp_reset_board_state(void) {
  if (bp_program_active() && !bp_program_foreground()) return;
  bp_program_abort(BP_ABORT_BOARD_RESET);
  BP_MOSI_DIR = INPUT;
  BP_CLK_DIR = INPUT;
  BP_MISO_DIR = INPUT;
  BP_CS_DIR = INPUT;
  BP_AUX0_DIR = INPUT;
#ifdef BUSPIRATEV4
  /* Release GPIO before removing peripheral ownership or clearing latches. */
  BP_AUX1_DIR = INPUT;
  BP_AUX2_DIR = INPUT;
#ifdef BP_ENABLE_SMPS_SUPPORT
  /* Stop feedback/PWM before resetting the shared ADC configuration. */
  smps_stop();
#endif /* BP_ENABLE_SMPS_SUPPORT */
  BP_AUX1_RPOUT = NULL_IO;
  BP_AUX2_RPOUT = NULL_IO;
  BP_AUX1_ODC = OFF;
  BP_AUX1_LAT = LOW;
  BP_AUX2_LAT = LOW;
#endif /* BUSPIRATEV4 */
  bp_disable_mode_led();
  bp_enable_usb_led();
#ifdef BUSPIRATEV4
  BPV4_HWI2CPINS_SETUP();
  BP_BUTTON_SETUP();
  bp_disable_3v3_pullup();
  eeprom_initialize();
#endif /* BUSPIRATEv4 */

  /* Retire Timer2 without changing its pairing or an independent Timer3. */
  T2CONbits.TON = OFF;

  /* Detach source from the currently-set AUX pin. */
  bp_aux_pin_reset_state();

  bus_pirate_configuration.bus_mode = BP_HIZ;
  clear_mode_configuration();
  bp_disable_pullup();
  bp_disable_voltage_regulator();
  bp_adc_pin_setup();

  /* Configure the ADC. */

  /* Enable automatic sample conversion. */
  AD1CON1bits.SSRC = 0b111;

  /*
   * AD1CSSL : A/D INPUT SCAN SELECT REGISTER
   *
   * MSB
   * 0--0000000000000
   * |  |||||||||||||
   * |  +++++++++++++-- CSSL{12:0}: Omit A/D input pins from scan.
   * +----------------- CSSL15:     Band gap voltage reference not scanned.
   */
  AD1CSSL = 0x0000;

  /*
   * AD1CON3 : A/D CONTROL REGISTER 3
   *
   * MSB
   * 0--1111100000010
   * |  |||||||||||||
   * |  |||||++++++++-- ADCS: A/D conversion clock is 3 * Tcy.
   * |  +++++---------- SAMC: Sample time is 31 * Tad (Tad = 3 * Tcy).
   * +----------------- ADRC: Clock is derived from system clock.
   */
  AD1CON3 = 0x1F02;

  /*
   * AD1CON2 : A/D CONTROL REGISTER 2
   *
   * MSB
   * 000--0--x-000000
   * |||  |    ||||||
   * |||  |    |||||+-- ALTS:  Use MUX A input settings.
   * |||  |    ||||+--- BUFM:  Buffer is one single 16-bits word.
   * |||  |    ++++---- SMPI:  Interrupt on each sample conversion completion.
   * |||  +------------ CSCNA: Do not scan inputs.
   * +++--------------- VCFG:  VR+ is AVdd and VR- is AVss.
   */
  AD1CON2 = 0x0000;
}

bool bp_adc_foreground_available(void) {
#if defined(BUSPIRATEV4) && defined(BP_ENABLE_SMPS_SUPPORT)
  /* Feedback retains ownership even with zero duty or an ADC fault state. */
  return IEC0bits.AD1IE == OFF;
#else
  return true;
#endif
}

bool bp_adc_check_foreground(void) {
  if (!bp_adc_foreground_available()) {
    bp_write_line("ADC busy: SMPS feedback active; command rejected.");
    mode_configuration.command_error = YES;
    return false;
  }
  return true;
}

uint16_t bp_read_adc(const uint16_t channel) {
  /* Retire the previous owner's transaction before selecting a new input. */
  AD1CON1bits.ADON = OFF;
  AD1CHS = channel;
  AD1CON1bits.DONE = OFF;
  AD1CON1bits.ADON = ON;

  /* DS39705B 17.4.5: analog startup precedes sampling (300ns typical).
   * Five cycles provide at least 312.5ns at the maximum 16MHz FCY. */
  Nop();
  Nop();
  Nop();
  Nop();
  Nop();
  AD1CON1bits.SAMP = ON;

  /* A prior DONE is not completion of this input's acquisition. */
  while (AD1CON1bits.SAMP == ON) {
  }

  /* Wait for conversion to finish. */
  while (AD1CON1bits.DONE == OFF) {
  }

  /* Return value. */
  return ADC1BUF0;
}

void bp_adc_probe(void) {
  if (!bp_adc_check_foreground()) {
    return;
  }

  /* Turn the ADC on. */
  bp_enable_adc();

  /* Perform the measurement. */
  uint16_t measurement = bp_read_adc(BP_ADC_PROBE);
  bp_write_voltage(measurement);
  MSG_VOLTAGE_UNIT;

  /* Turn the ADC off. */
  bp_disable_adc();

  /* Report the raw ADC value alongside the conversion, as asked for in
     issue #148. */
  bp_write_string(" (raw ");
  bp_write_dec_word(measurement);
  bp_write_string(")");
}

void bp_adc_continuous_probe(void) {
  uint16_t measurement;

  if (!bp_adc_check_foreground()) {
    return;
  }

  MSG_ADC_VOLTMETER_MODE;
  MSG_ANY_KEY_TO_EXIT_PROMPT;
  MSG_ADC_VOLTAGE_PROBE_HEADER;
  bp_write_voltage(0);
  MSG_VOLTAGE_UNIT;

  /* Perform ADC probes until a character is sent to the serial port. */
  while (!user_serial_ready_to_read()) {
    /* Turn the ADC on. */
    AD1CON1bits.ADON = ON;

    /* Perform the measurement. */
    measurement = bp_read_adc(BP_ADC_PROBE);

    /* Turn the ADC off. */
    AD1CON1bits.ADON = OFF;

    /* Erase previous measurement. */
    bp_write_string("\x08\x08\x08\x08\x08");

    /* Print new measurement. */
    bp_write_voltage(measurement);
    MSG_VOLTAGE_UNIT;
  }

  /* Flush the incoming serial buffer. */
  user_serial_read_byte();
  bpBR;
}

void bp_write_formatted_integer(const uint16_t value) {
  uint16_t integer;

  integer = (mode_configuration.numbits < 16)
                ? value & ((1u << mode_configuration.numbits) - 1u)
                : value;

  switch (bus_pirate_configuration.display_mode) {
  case HEX:
    if (mode_configuration.int16 == YES) {
      bp_write_hex_word(integer);
    } else {
      bp_write_hex_byte(integer);
    }
    break;

  case DEC:
    if (mode_configuration.int16 == YES) {
      bp_write_dec_word(integer);
    } else {
      bp_write_dec_byte(integer);
    }
    break;

  case BIN:
    if (mode_configuration.int16 == YES) {
      bp_write_bin_byte(integer >> 8);
      bpSP;
    }
    bp_write_bin_byte(integer & 0xFF);
    break;

  case RAW:
    if (mode_configuration.int16 == YES) {
      user_serial_transmit_character(integer >> 8);
    }
    user_serial_transmit_character(integer & 0xFF);
    break;
  }
}

inline uint8_t bp_reverse_byte(const uint8_t value) {
#ifdef BUSPIRATEV4
  return REVERSED_BITS_TABLE[value];
#else
  return bp_reverse_integer(value, 8);
#endif /* BUSPIRATEV4 */
}

inline uint16_t bp_reverse_word(const uint16_t value) {
#ifdef BUSPIRATEV4
  return ((uint16_t)REVERSED_BITS_TABLE[value & 0xFF] << 8) |
         REVERSED_BITS_TABLE[value >> 8];
#else
  return bp_reverse_integer(value, 16);
#endif /* BUSPIRATEV4 */
}

uint16_t bp_reverse_integer(const uint16_t value, const uint8_t bits) {
#ifdef BUSPIRATEV4
  /* The complete expression must stay unsigned: PIC24 must use LSR, not ASR. */
  return (((uint16_t)REVERSED_BITS_TABLE[value & 0xFF] << 8) |
          REVERSED_BITS_TABLE[value >> 8]) >>
         ((sizeof(uint16_t) * 8) - bits);
#else
  uint16_t reversed;

  /* No flash table on v3: reverse by mask/shift stages - swap adjacent
     bits, then pairs, nibbles and bytes (DS70000157G has no bit-reverse
     instruction; this is the branchless equivalent). */
  reversed = value;
  reversed = (uint16_t)(((reversed & 0x5555u) << 1) |
                        ((reversed >> 1) & 0x5555u));
  reversed = (uint16_t)(((reversed & 0x3333u) << 2) |
                        ((reversed >> 2) & 0x3333u));
  reversed = (uint16_t)(((reversed & 0x0F0Fu) << 4) |
                        ((reversed >> 4) & 0x0F0Fu));
  reversed = (uint16_t)((reversed << 8) | (reversed >> 8));

  return reversed >> ((sizeof(uint16_t) * 8) - bits);
#endif /* BUSPIRATEV4 */
}

void bp_write_buffer(const uint8_t *buffer, const size_t length) {
#ifdef BUSPIRATEV4
  /* Bulk CDC path: bounded packet copies, not per-byte USB calls. Programming
   * owners use cdc_tx_submit directly to retain cancellation/completion status. */
  cdc_tx_fence_t fence;
  if (cdc_owner_active()) return; /* Console output cannot enter an owner's stream. */
  /* The checked submit path stops on reset, even after rapid re-enumeration;
   * it cannot leak the tail of an old stream into a new host session. */
  (void)cdc_tx_submit(usb_session_generation(), buffer, length, &fence);
#else
  size_t offset;

  for (offset = 0; offset < length; offset++) {
    user_serial_transmit_character(buffer[offset]);
  }
#endif /* BUSPIRATEV4 */
}

void bp_write_string(const char *string) {
  char character;
  while ((character = *string++)) {
    user_serial_transmit_character(character);
  }
}

void bp_write_line(const char *string) {
  bp_write_string(string);

  user_serial_transmit_character(0x0D);
  user_serial_transmit_character(0x0A);
}

void bp_write_bin_byte(const uint8_t value) {
  uint8_t mask = 0x80;
  size_t index;

  MSG_BINARY_NUMBER_PREFIX;

  for (index = 0; index < 8; index++) {
    user_serial_transmit_character((value & mask) ? '1' : '0');
    mask >>= 1;
  }
}

void bp_write_dec_dword_friendly(const uint32_t value) {
  unsigned long int temp;
  int mld, mil;
  uint32_t number;

  number = value;
  mld = 0;
  mil = 0;
  temp = 0;

  if (number >= 1000000) {
    temp = number / 1000000;
    bp_write_dec_word(temp);
    user_serial_transmit_character(',');
    number %= 1000000;
    if (number < 1000)
      bp_write_string("000,");
    mld = 1;
    mil = 1;
  }
  if (number >= 1000) {
    temp = number / 1000;
    if (temp >= 100) {
      bp_write_dec_word(temp);
    } else if (mld) {
      if (temp >= 10) {
        user_serial_transmit_character('0'); // 1 leading zero
      } else {
        bp_write_string("00");
      }
      bp_write_dec_word(temp);
    } else
      bp_write_dec_word(temp);
    user_serial_transmit_character(',');
    number %= 1000;
    mil = 1;
  }
  if (number >= 100) {
    bp_write_dec_word(number);
  } else if (mil) {
    if (number >= 10) {
      user_serial_transmit_character('0'); // 1 leading zero
    } else {
      bp_write_string("00");
    }
    bp_write_dec_word(number);
  } else
    bp_write_dec_word(number);
}

void print_decimal(const uint32_t value, const uint32_t denominator,
                   const uint8_t digits) {
  uint32_t number;
  uint32_t divisor;
  uint32_t current;
  uint8_t digit;
  bool first;

  first = false;
  number = value;
  divisor = denominator;

  if (!value) {
    user_serial_transmit_character('0');
    return;
  }

  for (digit = 0; digit < digits; digit++) {
    current = number / divisor;
    if (first || (current > 0)) {
      user_serial_transmit_character(current + '0');
      number -= (current * divisor);
      first = true;
    }

    divisor /= 10;
  }
}

void bp_write_dec_dword(const uint32_t value) {
  print_decimal(value, 1000000000UL, 10);
}

void bp_write_dec_word(const uint16_t number) {
  char digits[5];
  uint8_t count;
  uint16_t remaining;

  if (number == 0) {
    user_serial_transmit_character('0');
    return;
  }

  /* Least significant digit first - /10 and %10 are literal-divisor
     operations, each folded to a multiply+shift. */
  count = 0;
  remaining = number;
  while (remaining) {
    digits[count++] = '0' + (uint8_t)(remaining % 10);
    remaining /= 10;
  }

  while (count) {
    user_serial_transmit_character(digits[--count]);
  }
}

void bp_write_dec_byte(const uint8_t value) { bp_write_dec_word(value); }

void bp_write_hex_byte(const uint8_t value) {
  MSG_HEXADECIMAL_NUMBER_PREFIX;
  user_serial_transmit_character(HEX_ASCII_TABLE[(value >> 4) & 0x0F]);
  user_serial_transmit_character(HEX_ASCII_TABLE[value & 0x0F]);
}

void bp_write_hex_byte_to_ringbuffer(const uint8_t value) {
  user_serial_ringbuffer_append(HEX_PREFIX[0]);
  user_serial_ringbuffer_append(HEX_PREFIX[1]);
  user_serial_ringbuffer_append(HEX_ASCII_TABLE[(value >> 4) & 0x0F]);
  user_serial_ringbuffer_append(HEX_ASCII_TABLE[value & 0x0F]);
}

void bp_write_hex_word(const uint16_t value) {
  MSG_HEXADECIMAL_NUMBER_PREFIX;
  user_serial_transmit_character(HEX_ASCII_TABLE[(value >> 12) & 0x0F]);
  user_serial_transmit_character(HEX_ASCII_TABLE[(value >> 8) & 0x0F]);
  user_serial_transmit_character(HEX_ASCII_TABLE[(value >> 4) & 0x0F]);
  user_serial_transmit_character(HEX_ASCII_TABLE[value & 0x0F]);
}

void bp_write_voltage(const uint16_t adc) {
  /*
   * Input voltage is divided by two and compared to 3.3v.  With:
   *
   * volts      = adc / 1024 * 3.3v * 2
   * centivolts = volts * 100
   *
   * approximation is (adc * 165) / 256.  After simplification, the ratio can
   * be written as (adc * 29) / 45, making the final calculation result fit
   * inside an unsigned 16 bits integer.  The measurement error is less than
   * 1mV.
   *
   * Avoid the iterative divider/helper (DS70000157G) by carrying the
   * exact ratio as a multiply+shift: with M = 42235 and s = 16,
   * floor(adc * M / 2^16) equals floor(adc * 29 / 45) for every 10-bit
   * ADC value 0..1023 (verified exhaustively), and the multiply is a
   * single 16x16 -> 32 mul.uu whose high word is the result.
   */
  const uint16_t centivolts = (uint16_t)(((uint32_t)adc * 42235UL) >> 16);

  uint8_t value;

  bp_write_dec_byte(centivolts / 100);
  user_serial_transmit_character('.');
  value = centivolts % 100;
  if (value < 10) {
    user_serial_transmit_character('0');
  }
  bp_write_dec_byte(value);
}

uint16_t bp_read_from_flash(const uint16_t page, const uint16_t address) {
  const uint16_t old_page = TBLPAG;
  uint16_t word;

  TBLPAG = page;
  /* TBLRDL already returns bits 15:0; TBLRDH is the separate upper byte. */
  word = __builtin_tblrdl(address);
  TBLPAG = old_page;

  return word;
}

#ifdef BP_USE_HARDWARE_DELAY_TIMER
static volatile uint32_t timer_overflows;
#endif

void bp_initialise_delay_timer(void) {
#ifdef BP_USE_HARDWARE_DELAY_TIMER

  /*
   * DS39897C 11.0: TCS=0 selects internal FOSC/2, TCKPS=01 divides by 8.
   * At FCY=16 MHz this is two ticks/us. TON=0 initially; TSIDL, TGATE
   * and TSYNC are clear. Timer1 has no T32 bit.
   */
  T1CON = 0x0010;

  /* Reset Timer #1 counter. */
  TMR1 = 0x0000;

  /* Free-running Timer #1. */
  PR1 = 0xFFFF;

  /* Start Timer #1. */
  T1CONbits.TON = ON;

  /* Count overflows so full 32-bit microsecond timestamps can be built. */
  timer_overflows = 0;
  IFS0bits.T1IF = OFF;
  IPC0bits.T1IP = 1; /* Give the overflow interrupt a priority level. */
  IEC0bits.T1IE = ON;

#endif /* BP_USE_HARDWARE_DELAY_TIMER */
}

#ifdef BP_USE_HARDWARE_DELAY_TIMER

void delay_long(uint32_t microseconds) {
  if (microseconds == 0) {
    return;
  }

  uint32_t ticks = (microseconds << 1) - 1;
  uint16_t timer_start = TMR1;

  for (;;) {
    uint16_t timer_value = TMR1;
    uint16_t ticks_delta = timer_value - timer_start;

    if ((uint32_t)ticks_delta >= ticks) {
      return;
    }

    if (ticks_delta >= 0x7FFF) {
      ticks -= (uint32_t)ticks_delta;
      timer_start = timer_value;
    }
  }
}

void delay_short(uint16_t microseconds) {
  /* Single implementation, shared with the inlined hot-path variant. */
  delay_short_inline(microseconds);
}

void bp_delay_ms(uint16_t milliseconds) {
  /* Carry the existing #208/a94ebc7 fix: PIC24 int arithmetic is 16-bit. */
  delay_long((uint32_t)milliseconds * 1000UL);
}

void bp_delay_us(uint16_t microseconds) {
  if (microseconds < 0x3FFF) {
    delay_short(microseconds);
    return;
  }

  delay_long(microseconds);
}

#pragma interrupt _T1Interrupt
void __attribute__((interrupt, no_auto_psv)) _T1Interrupt() {
  uint16_t saved_ipl;
  /* A higher-priority timestamp reader must not see the flag retired before
   * the software count is published (or count the same wrap twice). */
  SET_AND_SAVE_CPU_IPL(saved_ipl, 7);
  IFS0bits.T1IF = OFF;
  timer_overflows++;
  RESTORE_CPU_IPL(saved_ipl);
}

uint32_t bp_timer_microseconds(void) {
  uint32_t overflows;
  uint16_t ticks;
  bool pending, pending_after;

  /*
   * Take a consistent snapshot: if the counter changed between the two
   * reads, an overflow happened in between - repeat the read.
   */
  do {
    overflows = timer_overflows;
    pending = IFS0bits.T1IF;
    ticks = TMR1;
    pending_after = IFS0bits.T1IF;
  } while (overflows != timer_overflows || pending != pending_after);

  /* The ISR may be deferred by IPL/another ISR. Never clear its flag here. */
  if (pending) ++overflows;

  return ((overflows << 16) | ticks) >> 1;
}

void bp_timer_print(void) {
  /* Ten digits cover the full 32-bit microsecond range. */
  print_decimal(bp_timer_microseconds(), 1000000000L, 10);
}

void bp_timer_reset(void) {
  if (bp_program_active()) return; /* Leased engines share this time base. */
  /* Keep the reset atomic with respect to the overflow interrupt. */
  IEC0bits.T1IE = OFF;
  timer_overflows = 0;
  TMR1 = 0x0000;
  IFS0bits.T1IF = OFF;
  IEC0bits.T1IE = ON;
}

#endif /* BP_USE_HARDWARE_DELAY_TIMER */

#ifdef BUSPIRATEV3

/**
 * @brief User-facing serial ring buffer write pointer.
 */
static uint16_t user_serial_ringbuffer_write;

/**
 * @brief User-facing serial ring buffer read pointer.
 */
static uint16_t user_serial_ringbuffer_read;

#ifndef BP_ENABLE_UART_SUPPORT

/**
 * @brief UART baud rate generator speed values, included here if UART support
 * is disabled.
 */
static const uint16_t UART_BRG_SPEED[] = {
    13332, /* 300 bps */
    3332,  /* 1200 bps */
    1666,  /* 2400 bps */
    832,   /* 4800 bps */
    416,   /* 9600 bps */
    207,   /* 19200 bps */
    103,   /* 38400 bps */
    68,    /* 57600 bps */
    34     /* 115200 bps */
};
#else
extern const uint16_t UART_BRG_SPEED[];
#endif /* !BP_ENABLE_UART_SUPPORT */

void user_serial_initialise(void) {
  if (bus_pirate_configuration.terminal_speed != 9) {
    U1BRG = UART_BRG_SPEED[bus_pirate_configuration.terminal_speed];
  }

  /*
   * U1MODE - UART1 MODE REGISTER
   *
   * MSB
   * 1-000-0000001000
   * | ||| ||||||||||
   * | ||| |||||||||+-- STSEL:  One stop bit.
   * | ||| |||||||++--- PDSEL:  8-bit data, no parity.
   * | ||| ||||||+----- BRGH:   4x baud clock, high-speed mode.
   * | ||| |||||+------ RXINV:  Idle state high.
   * | ||| ||||+------- ABAUD:  Baud rate measurement disabled.
   * | ||| |||+-------- LPBACK: Loopback mode disabled.
   * | ||| ||+--------- WAKE:   No wake-up enabled.
   * | ||| ++---------- UEN:    CTS and RTS are controlled via PORT latches.
   * | ||+------------- RTSMD:  RTS pin in flow control mode.
   * | |+-------------- IREN:   IrDA encoder and decoder disabled.
   * | +--------------- USIDL:  Continue module operation in idle mode.
   * +----------------- UARTEN: UART1 enabled.
   */
  U1MODE = 0x8008;

  /*
   * U1STA - UART1 STATUS AND CONTROL REGISTER
   *
   * MSB
   * 000-01xx000xxx0x
   * ||| ||  |||   |
   * ||| ||  |||   +-- OERR:    Overflow flag cleared.
   * ||| ||  ||+------ ADDEN:   Address detect mode disabled.
   * ||| ||  ++------- URXISEL: Interrupt on any incoming character.
   * ||| |+----------- UTXEN:   Enable transmission.
   * ||| +------------ UTXBRK:  Sync break transmission disabled.
   * +|+-------------- UTXISEL: Interrupt on each outgoing character.
   *  +--------------- UTXINV:  Idle state high (IrDA is disabled).
   */
  U1STA = 0x0400;

  IFS0bits.U1RXIF = NO;

  /* FTDI CTS setup. */
  FTDI_CTS_DIR = OUTPUT;
}

bool user_serial_transmit_done(void) { return U1STAbits.TRMT; }

bool user_serial_ready_to_read(void) { return U1STAbits.URXDA; }

void user_serial_ringbuffer_setup(void) {
  user_serial_ringbuffer_read = 0;
  user_serial_ringbuffer_write = 1;
  bus_pirate_configuration.overflow = NO;
}

void user_serial_ringbuffer_process(void) {
  uint16_t index;

  /* No free slots? */
  if (U1STAbits.UTXBF == YES) {
    return;
  }
  index = user_serial_ringbuffer_read + 1;

  /* Wrap around if needed. */
  if (index == BP_TERMINAL_BUFFER_SIZE) {
    index = 0;
  }

  /* Nothing to do. */
  if (index == user_serial_ringbuffer_write) {
    return;
  }

  /* Send character to port. */
  user_serial_ringbuffer_read = index;
  U1TXREG =
      bus_pirate_configuration.terminal_input[user_serial_ringbuffer_read];
}

void user_serial_ringbuffer_flush(void) {
  uint16_t index;

  for (;;) {
    index = user_serial_ringbuffer_read + 1;

    /* Wrap around if needed. */
    if (index == BP_TERMINAL_BUFFER_SIZE) {
      index = 0;
    }

    /* Nothing to do. */
    if (index == user_serial_ringbuffer_write) {
      return;
    }

    /* Send character. */
    if (U1STAbits.UTXBF == NO) {
      user_serial_ringbuffer_read = index;
      U1TXREG =
          bus_pirate_configuration.terminal_input[user_serial_ringbuffer_read];
    }
  }
}

void user_serial_ringbuffer_append(const char character) {
  if (user_serial_ringbuffer_write == user_serial_ringbuffer_read) {
    BP_LEDMODE_LAT = LOW;
    bus_pirate_configuration.overflow = YES;
    return;
  }

  bus_pirate_configuration.terminal_input[user_serial_ringbuffer_write] =
      character;
  user_serial_ringbuffer_write++;
  if (user_serial_ringbuffer_write == BP_TERMINAL_BUFFER_SIZE) {
    user_serial_ringbuffer_write = 0;
  }
}

uint8_t user_serial_read_byte(void) {
  while (U1STAbits.URXDA == NO) {
  }

  return LO8(U1RXREG);
}

void user_serial_transmit_character(const char character) {
  /* Do not transmit if the board should be quiet. */
  if (bus_pirate_configuration.quiet) {
    return;
  }

  /* Wait until transmission can take place. */
  while (U1STAbits.UTXBF == ON) {
  }

  U1TXREG = character;
}

bool user_serial_wait_transmission_done(void) {
  if (!bp_program_foreground()) return false;
  while (U1STAbits.TRMT == NO) {
  }
  return true;
}

void user_serial_set_baud_rate(const uint16_t rate) { U1BRG = rate; }

bool user_serial_check_overflow(void) { return U1STAbits.OERR; }

void user_serial_clear_overflow(void) { U1STAbits.OERR = NO; }

/* interrupt transfer related stuff */
unsigned char __attribute__((section(".bss.filereg"))) * volatile UART1RXBuf;
volatile unsigned int __attribute__((section(".bss.filereg"))) UART1RXToRecv;
volatile unsigned int __attribute__((section(".bss.filereg"))) UART1RXRecvd;
unsigned char __attribute__((section(".bss.filereg"))) * volatile UART1TXBuf;
volatile unsigned int __attribute__((section(".bss.filereg"))) UART1TXSent;
volatile unsigned int __attribute__((section(".bss.filereg"))) UART1TXAvailable;

void user_serial_process_transmission_interrupt() {
  /* Quit early if there is nothing to transmit. */
  if ((IEC0bits.U1TXIE == ON) || !UART1TXBuf || (UART1TXAvailable <= UART1TXSent)) {
    return;
  }

  /* Wait until there is some space in the transmission queue. */
  while (U1STAbits.UTXBF == ON) {
  }

  /* Clear interrupt flag. */
  IFS0bits.U1TXIF = OFF;

  /* Enable interrupt. */
  IEC0bits.U1TXIE = ON;

  /* Append character to transmission queue. */
  U1TXREG = UART1TXBuf[UART1TXSent];
}

void __attribute__((interrupt, no_auto_psv)) _U1RXInterrupt(void) {
  uint8_t received = U1RXREG;
  if (UART1RXBuf && UART1RXRecvd < UART1RXToRecv)
    UART1RXBuf[UART1RXRecvd++] = received;

  if (!UART1RXBuf || UART1RXRecvd >= UART1RXToRecv) {
    IEC0bits.U1RXIE = NO;
  }

  IFS0bits.U1RXIF = OFF;
}

void __attribute__((interrupt, no_auto_psv)) _U1TXInterrupt(void) {
  if (UART1TXSent < UART1TXAvailable) UART1TXSent++;
  if (!UART1TXBuf || UART1TXSent >= UART1TXAvailable) {
    IEC0bits.U1TXIE = NO;
  } else {
    U1TXREG = UART1TXBuf[UART1TXSent];
  }

  IFS0bits.U1TXIF = OFF;
}

#endif /* BUSPIRATEV3 */

#if defined(BUSPIRATEV4)

void user_serial_transmit_character(const char character) {
  if (bus_pirate_configuration.quiet) {
    return;
  }

  putc_cdc(character);
}

void user_serial_ringbuffer_append(const char character) {
  user_serial_transmit_character(character);
}

bool user_serial_ready_to_read(void) { return cdc_rx_available(); }

uint8_t user_serial_read_byte(void) { return getc_cdc(); }

void user_serial_ringbuffer_flush(void) { CDC_Flush_In_Now(); }

void user_serial_ringbuffer_setup(void) {}

void user_serial_ringbuffer_process(void) {}

void user_serial_initialise(void) {}

bool user_serial_wait_transmission_done(void) { return cdc_tx_drain() == CDC_IO_OK; }

bool user_serial_check_overflow(void) { return NO; }

void user_serial_clear_overflow(void) {}

void user_serial_set_baud_rate(const uint16_t rate __attribute__((unused))) {}

bool user_serial_transmit_done(void) { return cdc_tx_idle(); }

#endif /* BUSPIRATEV4 */

uint16_t user_serial_read_big_endian_word(void) {
  uint16_t value = ((uint16_t)user_serial_read_byte()) << 8;

  return value | ((uint16_t)user_serial_read_byte());
}

uint32_t user_serial_read_big_endian_long_word(void) {
  uint32_t value = ((uint32_t)user_serial_read_big_endian_word()) << 16;

  return value | ((uint32_t)user_serial_read_big_endian_word());
}
