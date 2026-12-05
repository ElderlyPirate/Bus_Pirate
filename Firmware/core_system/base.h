/*
 * This file is part of the Bus Pirate project
 * (http://code.google.com/p/the-bus-pirate/).
 *
 * Written and maintained by the Bus Pirate project.
 *
 * To the extent possible under law, the project has waived all copyright and
 * related or neighboring rights to Bus Pirate.  This work is published from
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
 * @file base.h
 *
 * @brief Base functions definition file.
 */

#ifndef BP_BASE_H
#define BP_BASE_H

/**
 * @brief MCU Operating Frequency, in Hz.
 */
#include "uart_baud.h"
#define FCY BP_UART_CLOCK_HZ

#include <libpic30.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xc.h>

#include "configuration.h"
#include "hardware.h"
#include "messages.h"
#include "types.h"
#include "programming.h"

/**
 * @brief Firmware version string, used at startup and for the 'i' command.
 */
#define _STRINGIFY(x) #x
#define STRINGIFY(x) _STRINGIFY(x)
#define BP_FIRMWARE_STRING "ElderlyPirate Firmware v8.0 - goo.gl/gCzQnW - " STRINGIFY(VERSION) " \r\n"

/**
 * @brief Current mode configuration settings structure.
 *
 * This is used to let protocol implementations to interact with the Bus Pirate
 * event loop.  Every time a mode is changed (a.k.a. a new protocol gets
 * activated) this structure is cleared.
 */
typedef struct {
  uint8_t speed;
  uint8_t numbits;

  /**
   * Which pin is currently used as the `AUX` I/O.
   */
  uint8_t alternate_aux : 2;

  uint8_t periodicService : 1;

  /**
   * Values that can be either big or little endian are forced to read as
   * little endian.
   */
  uint8_t little_endian : 1;

  /**
   * The device is in high impedance mode.
   */
  uint8_t high_impedance : 1;

  /**
   * Values are 16-bits wide.
   */
  uint8_t int16 : 1;

  /**
   * Each I/O write from the protocol must be followed by a read operation.
   */
  uint8_t write_with_read : 1;

  /**
   * The last command triggered an error.
   */
  uint8_t command_error : 1;

} __attribute__((packed)) mode_configuration_t;

/**
 * @brief Reverses the bits in the given value and returns it.
 *
 * @param[in] value the value whose bits should be reversed.
 * @param[in] bits width of the value to reverse, in bits.
 *
 * @return the value with reversed bits.
 */
uint16_t bp_reverse_integer(const uint16_t value, const uint8_t bits);

/**
 * @brief Reverses the bits in the given byte and returns it.
 *
 * @param[in] value the byte whose bits should be reversed.
 *
 * @return the value with reversed bits.
 */
uint8_t bp_reverse_byte(const uint8_t value);

/**
 * @brief Reverses the bits in the given word and returns it.
 *
 * @param[in] value the word whose bits should be reversed.
 *
 * @return the value with reversed bits.
 */
uint16_t bp_reverse_word(const uint16_t value);

#ifdef BP_USE_HARDWARE_DELAY_TIMER

/**
 * @brief Pauses execution for the given amount of microseconds, polling the
 * hardware delay timer directly.
 *
 * Unlike bp_delay_us(), these two helpers do not pick between a short and a
 * long path; callers that already know the delay size (e.g. the bit-bang
 * clock generation, whose delays come from the speed profiles) can use them
 * to skip that branch.
 *
 * @param[in] microseconds the amount of microseconds to wait.
 */
void delay_short(uint16_t microseconds);

/**
 * @brief The body of delay_short(), exposed as an inlined helper for hot
 * loops (e.g. the bit-bang clock generation).
 *
 * Semantics are identical to delay_short(): wait the given number of
 * microseconds (1..16384) by polling the hardware delay timer.  The
 * compiler can inline the whole poll loop, so callers in tight loops skip
 * the call and range-check overhead.
 *
 * @param[in] microseconds the amount of microseconds to wait.
 */
static inline void delay_short_inline(uint16_t microseconds) {
  uint16_t ticks;
  uint16_t start;

  if (microseconds == 0) {
    return;
  }

  ticks = (uint16_t)((microseconds << 1) - 1);
  start = TMR1;

  while ((uint16_t)(TMR1 - start) < ticks) {
  }
}

/**
 * @brief Pauses execution for the given amount of microseconds, for delays
 * that may exceed the range of delay_short().
 *
 * @param[in] microseconds the amount of microseconds to wait.
 */
void delay_long(uint32_t microseconds);

#endif /* BP_USE_HARDWARE_DELAY_TIMER */

/**
 * @brief Bring the board to a clean slate shortly before switching to a new
 * operational mode.
 */
void bp_reset_board_state(void);

/**
 * @brief Whether the foreground may use the ADC without interrupting feedback.
 *
 * On SMPS-enabled BPv4, AD1IE reserves the ADC until smps_stop() releases it.
 * This query never changes the ADC, interrupt or PWM state. Owners must not
 * clear AD1IE temporarily to bypass the policy. Other builds return true.
 */
bool bp_adc_foreground_available(void);

/**
 * @brief Reject a conflicting terminal ADC operation with status and error flag.
 *
 * Call before any ADC, VPU, PSU, prompt or input-consumption side effect.
 * Foreground start/stop is serialized by the command loop; this is not a lock
 * against an arbitrary interrupt starting a new ADC owner.
 */
bool bp_adc_check_foreground(void);

/**
 * @brief Reads a value from the ADC on the given channel.
 *
 * @warning Requires an initialized, foreground-owned manual ADC, with no
 *          concurrent auto-sampling/interrupt owner. The converter is restarted
 *          internally to retire pending results and select the requested input
 *          before sampling. It remains enabled on return; the caller disables
 *          it when the manual measurement session is complete.
 *          Callers must check bp_adc_foreground_available() before enabling or
 *          disabling the ADC; terminal clients use bp_adc_check_foreground().
 *
 * @param[in] channel the channel to read data from.
 * @return the value read from the channel.
 */
uint16_t bp_read_adc(const uint16_t channel);

/**
 * @brief Takes one single ADC measurement and prints it to the serial port.
 */
void bp_adc_probe(void);

/**
 * @brief Takes ADC measurements and prints them to the serial port until a byte
 * is sent to the serial port.
 */
void bp_adc_continuous_probe(void);

/**
 * @brief Prints the given value to the user terminal according to the format
 * settings specified by bus_pirate_configuration_t.display_mode.
 *
 * @param[in] value the value to print to the serial port.
 */
void bp_write_formatted_integer(const uint16_t value);

#ifndef BP_USE_HARDWARE_DELAY_TIMER

/**
 * @brief Pauses execution for the given amount of milliseconds.
 *
 * @param[in] milliseconds the amount of milliseconds to wait.
 */
#define bp_delay_ms(milliseconds) __delay_ms(milliseconds)

/**
 * @brief Pauses execution for the given amount of microseconds.
 *
 * @param[in] microseconds the amount of microseconds to wait.
 */
#define bp_delay_us(microseconds) __delay_us(microseconds)

#else

/**
 * @brief Pauses execution for the given amount of milliseconds.
 *
 * @param[in] milliseconds the amount of milliseconds to wait.
 */
void bp_delay_ms(uint16_t milliseconds);

/**
 * @brief Pauses execution for the given amount of microseconds.
 *
 * @param[in] microseconds the amount of microseconds to wait.
 */
void bp_delay_us(uint16_t microseconds);

#endif /* !BP_USE_HARDWARE_DELAY_TIMER */

/**
 * @brief Writes the given buffer to the serial port.
 *
 * @param[in] buffer the data to write.
 * @param[in] length how many bytes to write.
 */
void bp_write_buffer(const uint8_t *buffer, const size_t length);

/**
 * Writes the given NULL-terminated string to the serial port.
 *
 * @param[in] string the string to write.
 */
void bp_write_string(const char *string);

/**
 * @brief Writes the given NULL-terminated string to the serial port, followed
 * by a line break.
 *
 * @param[in] string the string to write.
 */
void bp_write_line(const char *string);

/**
 * @brief Writes the given 8-bits value to the serial port in hexadecimal form.
 *
 * @param[in] value the value to write.
 */
void bp_write_hex_byte(const uint8_t value);

/**
 * @brief Writes the given 16-bits value to the serial port in hexadecimal form.
 *
 * @param[in] value the value to write.
 */
void bp_write_hex_word(const uint16_t value);

/**
 * @brief Writes the given 8-bits value to the serial port in binary form.
 *
 * @param[in] value the value to write.
 */
void bp_write_bin_byte(const uint8_t value);

/**
 * @brief Writes the given 8-bits value to the serial port in decimal form.
 *
 * @param[in] value the value to write.
 */
void bp_write_dec_byte(const uint8_t value);

/**
 * @brief Writes the given 16-bits value to the serial port in decimal form.
 *
 * @param[in] value the value to write.
 */
void bp_write_dec_word(const uint16_t value);

/**
 * @brief Writes the given 32-bits value to the serial port in decimal form.
 *
 * @param[in] value the value to write.
 */
void bp_write_dec_dword(const uint32_t value);

/**
 * @brief Writes the given 32-bits value to the serial port in decimal form,
 * using thousand separators.
 *
 * @param[in] value the value to write.
 */
void bp_write_dec_dword_friendly(const uint32_t value);

/**
 * @brief Writes the given ADC reading to the serial port in human-readable
 * form.
 *
 * @param[in] adc the ADC reading to print.
 */
void bp_write_voltage(const uint16_t adc);

/**
 * @brief Reads the lower 16 bits of the given flash memory address.
 *
 * @param[in] page the memory page index.
 * @param[in] address the address inside the memory page.
 *
 * @return the lower 16 bits of the 24 bits word at the given address.
 */
uint16_t bp_read_from_flash(const uint16_t page, const uint16_t address);

/**
 * @brief Writes the given value in hexadecimal format into the user-facing
 * serial port ringbuffer.
 *
 * @param[in] value the value to write into the ringbuffer.
 */
void bp_write_hex_byte_to_ringbuffer(const uint8_t value);

/**
 * @brief Initialises the hardware timer used to calculate delays, if the
 * current configuration requests its usage.
 */
void bp_initialise_delay_timer(void);

/* Accepted #216 Timer1 timestamp API; wraps after about 35 minutes. */
/* Wraps at 2^31 us. Timer1 overflow service must never be deferred for a full
 * 32768 us counter period: one pending overflow is recoverable, two are not.
 * Usable in bounded masked sections/ISRs, not traps; the Timer1 ISR publishes
 * count/flag atomically at IPL7. The reader neither clears T1IF nor changes IPL. */
uint32_t bp_timer_microseconds(void);
void bp_timer_print(void);
void bp_timer_reset(void);

/**
 * @brief Shortcut for writing an empty line to the user-facing serial port.
 */
#define bpBR bp_write_line("")

/**
 * @brief Shortcut for writing a space to the user-facing serial port.
 */
#define bpSP user_serial_transmit_character(' ')

#if defined(BP_JTAG_OPENOCD_SUPPORT)

#define UART_NORMAL_SPEED 34
#define UART_FAST_SPEED 3

#endif /* BP_JTAG_OPENOCD_SUPPORT */

#if defined(BUSPIRATEV3)

extern uint8_t * volatile UART1RXBuf;
extern volatile uint16_t UART1RXToRecv;
extern volatile uint16_t UART1RXRecvd;
extern uint8_t * volatile UART1TXBuf;
extern volatile uint16_t UART1TXSent;
extern volatile uint16_t UART1TXAvailable;

#endif /* BUSPIRATEV3 */

/**
 * @defgroup user_serial User-facing serial port functions.
 * @{
 */

/**
 * @brief Initialise the user-facing serial port.
 */
void user_serial_initialise(void);

/**
 * @brief Checks whether the transmission queue is empty or not.
 *
 * @return YES if the transmission queue is empty, NO otherwise.
 */
bool user_serial_transmit_done(void);

/**
 * @brief Checks whether the reception queue is full or not.
 *
 * @return YES if the reception queue is not full, NO otherwise.
 */
bool user_serial_ready_to_read(void);

/**
 * @brief Clears the user-facing serial port overflow error flag.
 */
void user_serial_clear_overflow(void);

/**
 * @brief Returns the user-facing serial port overflow error flag.
 *
 * @return YES if an overflow error was detected, NO otherwise.
 */
bool user_serial_check_overflow(void);

/**
 * @brief Set the baud rate for the user-facing serial port.
 *
 * @param[in] rate the rate for the serial port, as a frequency counter for the
 * baud rate generator circuitry.
 */
void user_serial_set_baud_rate(const uint16_t rate);

/**
 * @brief Blocks execution until the user-facing serial port transmission queue
 * is empty.
 */
/* False on cancellation or a context that cannot wait. V4 callers needing
 * detailed status, timeout or a stable submitted boundary use CDC fences. */
bool user_serial_wait_transmission_done(void);

/**
 * @brief Blocks execution until a byte arrives on the user-facing serial port
 * and returns said value.
 *
 * @return the byte read from the serial port.
 */
uint8_t user_serial_read_byte(void);

/**
 * @brief Blocks execution until two bytes arrive on the user-facing serial port
 * and returns said value.
 *
 * The 16-bits value is read in big-endian format (MSB first).
 *
 * @return the word read from the serial port.
 */
uint16_t user_serial_read_big_endian_word(void);

/**
 * @brief Blocks execution until four bytes arrive on the user-facing serial
 * port and returns said value.
 *
 * The 32-bits value is read in big-endian format (MSB first).
 *
 * @return the long word read from the serial port.
 */
uint32_t user_serial_read_big_endian_long_word(void);

/**
 * @brief Writes the first available byte from the transmission queue into the
 * serial port transmission buffer register.
 */
void user_serial_process_transmission_interrupt(void);

/**
 * @brief Writes the given character to the user-facing serial port, blocking
 * until the transmission completes.
 *
 * @param[in] character the character to write.
 */
void user_serial_transmit_character(const char character);

/**
 * @}
 */

/**
 * @defgroup user_serial_ringbuffer User-facing serial port ringbuffer
 * functions.
 * @{
 */

/**
 * @brief Sets up the user-facing serial port ringbuffer.
 */
void user_serial_ringbuffer_setup(void);

/**
 * @brief Flushes the user-facing serial port ringbuffer.
 */
void user_serial_ringbuffer_flush(void);

/**
 * @brief Appends the given character to the user-facing serial port ringbuffer,
 * blocking until there is enough space.
 *
 * @param[in] character the character to append.
 */
void user_serial_ringbuffer_append(const char character);

/**
 * @brief Transmits the first available character from the ringbuffer.
 */
void user_serial_ringbuffer_process(void);

/**
 * @}
 */

#endif /* !BP_BASE_H */
