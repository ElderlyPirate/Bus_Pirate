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
 * Copyright (c) 2026 Bus Pirate contributors (#202 additions only).
 * Copyright (c) 2026 Bus Pirate contributors (#204 additions only).
 * Copyright (c) 2026 Bus Pirate contributors (#226 additions only).
 * Copyright (c) 2026 Bus Pirate contributors (#227 additions only).
 * Copyright (c) 2026 Bus Pirate contributors (#242 additions only).
 * Original #202 changes only: Apache-2.0; see ../LICENSES/Apache-2.0.txt and
 * protocol_i2c/NOTICE.
 * Original #204 changes only: Apache-2.0; see ../LICENSES/Apache-2.0.txt and
 * protocol_spi/NOTICE.
 * Original #226 changes only: Apache-2.0; see ../LICENSES/Apache-2.0.txt and
 * protocol_wire/NOTICE.
 * Original #227 changes only: Apache-2.0; see ../LICENSES/Apache-2.0.txt and
 * protocol_jtag/NOTICE.
 * Original #242 changes only: Apache-2.0; see ../LICENSES/Apache-2.0.txt and
 * protocol_dio/NOTICE.
 * Scope: the #202 I2C, #204 SPI, #226 1-Wire/raw-wire, #227 JTAG/OpenOCD,
 * #229 UART and #242 DIO mode dispatch integration only, not inherited core
 * code.
 * Boundary: core 5c1c42642be7b06d651f4cb26c485033dac284f7; all inherited
 * portions retain their existing terms.
 */

/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#209 core and #229 UART additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Modified for the #209 core foundation and #229 UART source grouping. The
 * inherited notice above applies to the pre-existing material. Original new
 * contributions are licensed under Apache-2.0; see ../../LICENSES/Apache-2.0.txt
 * and ../../NOTICE. Existing CC0 grants remain.
 */

#include "configuration.h"

#include "base.h"
#include "core.h"
#include "bitbang.h"

#ifdef BP_ENABLE_1WIRE_SUPPORT
#include "protocol_wire/1wire.h"
#endif /* BP_ENABLE_1WIRE_SUPPORT */

#ifdef BP_ENABLE_UART_SUPPORT
#include "protocol_uart/uart.h"
#endif /* BP_ENABLE_UART_SUPPORT */

#ifdef BP_ENABLE_I2C_SUPPORT
#include "protocol_i2c/i2c.h"
#endif /* BP_ENABLE_I2C_SUPPORT */

#ifdef BP_ENABLE_SPI_SUPPORT
#include "protocol_spi/spi.h"
#endif /* BP_ENABLE_SPI_SUPPORT */

#ifdef BP_ENABLE_JTAG_SUPPORT
#include "protocol_jtag/jtag.h"
#endif /* BP_ENABLE_JTAG_SUPPORT */

#ifdef BP_ENABLE_RAW_2WIRE_SUPPORT
#include "protocol_wire/raw2wire.h"
#endif /* BP_ENABLE_RAW_2WIRE_SUPPORT */

#ifdef BP_ENABLE_RAW_3WIRE_SUPPORT
#include "protocol_wire/raw3wire.h"
#endif /* BP_ENABLE_RAW_3WIRE_SUPPORT */

#ifdef BP_ENABLE_PC_AT_KEYBOARD_SUPPORT
#include "pc_at_keyboard.h"
#endif /* BP_ENABLE_PC_AT_KEYBOARD_SUPPORT */

#ifdef BP_ENABLE_HD44780_SUPPORT
#include "hd44780.h"
#endif /* BP_ENABLE_HD44780_SUPPORT */

#ifdef BP_ENABLE_PIC_SUPPORT
#include "pic.h"
#endif /* BP_ENABLE_PIC_SUPPORT */

#ifdef BP_ENABLE_DIO_SUPPORT
#include "protocol_dio/dio.h"
#endif /* BP_ENABLE_DIO_SUPPORT */

#if defined(BP_ENABLE_RAW_2WIRE_SUPPORT) || defined(BP_ENABLE_RAW_3WIRE_SUPPORT)
#include "protocol_wire/raw_common.h"
#endif /* BP_ENABLE_RAW_2WIRE_SUPPORT || BP_ENABLE_RAW_3WIRE_SUPPORT */

/**
 * Predefined "print settings" callback for protocols that do not have any
 * settings to begin with.
 *
 * Given the circumstances, all this function does is to print a CR+LF character
 * pair to the serial port.
 */
static void empty_print_settings_implementation(void);

/**
 * Prints the state of the pins for the high impedance mode.
 */
static void hiz_print_pins_state(void);

/**
 * Resets the current mode configuration to 8-bits data.
 */
static void reset_mode_to_8_bits(void);

/**
 * Predefined callback for running a protocol macro when there are none.
 *
 * All it does is print an appropriate error message to the serial port, and
 * flag an error condition.
 *
 * @param[in] value the macro to run, currently unused.
 */
static void null_macro_callback(uint16_t value);

/**
 * Predefined callback for running an operation without any expected I/O.
 *
 * All it does is print an appropriate error message to the serial port, and
 * flag an error condition.
 */
static void null_operation_callback(void);

/**
 * Predefined callback for sending data when no I/O is available.
 *
 * All it does is print an appropriate error message to the serial port, and
 * flag an error condition.
 *
 * @param[in] data the data to be sent, currently ignored.
 *
 * @return 0x0100, indicating an error condition?
 */
static uint16_t null_send_callback(uint16_t data);

/**
 * Predefined callback for reading data when no I/O is available.
 *
 * All it does is print an appropriate error message to the serial port, and
 * flag an error condition.
 *
 * @return dummy data, 0 in this case.
 */
static uint16_t null_data_read_callback(void);

/**
 * Predefined callback for reading a bit when no I/O is available.
 *
 * All it does is print an appropriate error message to the serial port, and
 * flag an error condition.
 *
 * @return dummy bit, OFF in this case.
 */
static bool null_bit_read_callback(void);

#ifdef BP_ENABLE_DIO_SUPPORT

/**
 * Predefined callback for running an operation without any expected I/O.
 */
static void silent_null_operation_callback(void);

#endif /* BP_ENABLE_DIO_SUPPORT */

extern bus_pirate_configuration_t bus_pirate_configuration;
extern mode_configuration_t mode_configuration;

static bus_pirate_protocol_t enabled_protocols[ENABLED_PROTOCOLS_COUNT] = {
    {.start = null_operation_callback,
     .start_with_read = null_operation_callback,
     .stop = null_operation_callback,
     .stop_from_read = null_operation_callback,
     .send = null_send_callback,
     .read = null_data_read_callback,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = null_operation_callback,
     .data_low = null_operation_callback,
     .data_state = null_data_read_callback,
     .clock_pulse = null_operation_callback,
     .read_bit = null_bit_read_callback,
     .periodic_update = null_bit_read_callback,
     .run_macro = null_macro_callback,
     .setup_prepare = reset_mode_to_8_bits,
     .setup_execute = reset_mode_to_8_bits,
     .cleanup = reset_mode_to_8_bits,
     .print_pins_state = hiz_print_pins_state,
     .print_settings = empty_print_settings_implementation,
     .name = "HiZ"}

#ifdef BP_ENABLE_1WIRE_SUPPORT
    ,
    {.start = onewire_reset,
     .start_with_read = onewire_reset,
     .stop = null_operation_callback,
     .stop_from_read = null_operation_callback,
     .send = onewire_write,
     .read = onewire_read,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = onewire_data_high,
     .data_low = onewire_data_low,
     .data_state = onewire_data_state,
     .clock_pulse = onewire_clock_pulse,
     .read_bit = onewire_read_bit,
     .periodic_update = null_bit_read_callback,
     .run_macro = onewire_run_macro,
     .setup_prepare = onewire_setup_prepare,
     .setup_execute = onewire_setup_execute,
     .cleanup = reset_mode_to_8_bits,
     .print_pins_state = onewire_pins_state,
     .print_settings = empty_print_settings_implementation,
     .name = "1WIRE"}
#endif /* BP_ENABLE_1WIRE_SUPPORT */

#ifdef BP_ENABLE_UART_SUPPORT
    ,
    {.start = uart_start,
     .start_with_read = uart_start,
     .stop = uart_stop,
     .stop_from_read = uart_stop,
     .send = uart_write,
     .read = uart_read,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = null_operation_callback,
     .data_low = null_operation_callback,
     .data_state = null_data_read_callback,
     .clock_pulse = null_operation_callback,
     .read_bit = null_bit_read_callback,
     .periodic_update = uart_periodic_callback,
     .run_macro = uart_run_macro,
     .setup_prepare = uart_setup_prepare,
     .setup_execute = uart_setup_execute,
     .cleanup = uart_cleanup,
     .print_pins_state = uart_pins_state,
     .print_settings = UARTsettings,
     .name = "UART"}
#endif /* BP_ENABLE_UART_SUPPORT */

#ifdef BP_ENABLE_I2C_SUPPORT
    ,
    {.start = i2c_start,
     .start_with_read = i2c_start,
     .stop = i2c_stop,
     .stop_from_read = i2c_stop,
     .send = i2c_write,
     .read = i2c_read,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = null_operation_callback,
     .data_low = null_operation_callback,
     .data_state = null_data_read_callback,
     .clock_pulse = null_operation_callback,
     .read_bit = null_bit_read_callback,
     .periodic_update = null_bit_read_callback,
     .run_macro = i2c_macro,
     .setup_prepare = i2c_setup_prepare,
     .setup_execute = i2c_setup_execute,
     .cleanup = i2c_cleanup,
     .print_pins_state = i2c_pins_state,
     .print_settings = i2c_print_settings,
     .name = "I2C"}
#endif /* BP_ENABLE_I2C_SUPPORT */

#ifdef BP_ENABLE_SPI_SUPPORT
    ,
    {.start = spi_start,
     .start_with_read = spi_start_with_read,
     .stop = spi_stop,
     .stop_from_read = spi_stop,
     .send = spi_write,
     .read = spi_read,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = null_operation_callback,
     .data_low = null_operation_callback,
     .data_state = null_data_read_callback,
     .clock_pulse = null_operation_callback,
     .read_bit = null_bit_read_callback,
     .periodic_update = null_bit_read_callback,
     .run_macro = spi_run_macro,
     .setup_prepare = spi_setup_prepare,
     .setup_execute = spi_setup_execute,
     .cleanup = spi_cleanup,
     .print_pins_state = spi_print_pins_state,
     .print_settings = spi_print_settings,
     .name = "SPI"}
#endif /* BP_ENABLE_SPI_SUPPORT */

#ifdef BP_ENABLE_RAW_2WIRE_SUPPORT
    ,
    {.start = raw2wire_start,
     .start_with_read = raw2wire_start,
     .stop = raw2wire_stop,
     .stop_from_read = raw2wire_stop,
     .send = raw2wire_write,
     .read = raw2wire_read,
     .clock_high = raw_set_clock_high,
     .clock_low = raw_set_clock_low,
     .data_high = raw_set_data_high,
     .data_low = raw_set_data_low,
     .data_state = raw_read_pin,
     .clock_pulse = raw_advance_clock,
     .clock_pulses = bitbang_advance_clock_ticks,
     .read_bit = raw_read_bit,
     .periodic_update = null_bit_read_callback,
     .run_macro = raw2wire_run_macro,
     .setup_prepare = raw2wire_setup_prepare,
     .setup_execute = raw2wire_setup_execute,
     .cleanup = reset_mode_to_8_bits,
     .print_pins_state = raw2wire_print_pins_state,
     .print_settings = raw2wire_print_settings,
     .name = "2WIRE"}
#endif /* BP_ENABLE_RAW_2WIRE_SUPPORT */

#ifdef BP_ENABLE_RAW_3WIRE_SUPPORT
    ,
    {.start = raw3wire_start,
     .start_with_read = raw3wire_start_with_read,
     .stop = raw3wire_stop,
     .stop_from_read = raw3wire_stop,
     .send = raw3wire_write,
     .read = raw3wire_read,
     .clock_high = raw_set_clock_high,
     .clock_low = raw_set_clock_low,
     .data_high = raw_set_data_high,
     .data_low = raw_set_data_low,
     .data_state = raw_read_pin,
     .clock_pulse = raw_advance_clock,
     .clock_pulses = bitbang_advance_clock_ticks,
     .read_bit = raw_read_bit,
     .periodic_update = null_bit_read_callback,
     .run_macro = null_macro_callback,
     .setup_prepare = raw3wire_setup_prepare,
     .setup_execute = raw3wire_setup_execute,
     .cleanup = reset_mode_to_8_bits,
     .print_pins_state = raw3wire_print_pins_state,
     .print_settings = raw3wire_print_settings,
     .name = "3WIRE"}
#endif /* BP_ENABLE_RAW_3WIRE_SUPPORT */

#ifdef BP_ENABLE_PC_AT_KEYBOARD_SUPPORT
    ,
    {.start = null_operation_callback,
     .start_with_read = null_operation_callback,
     .stop = null_operation_callback,
     .stop_from_read = null_operation_callback,
     .send = pc_at_keyboard_send,
     .read = pc_at_keyboard_read,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = null_operation_callback,
     .data_low = null_operation_callback,
     .data_state = null_data_read_callback,
     .clock_pulse = null_operation_callback,
     .read_bit = null_bit_read_callback,
     .periodic_update = null_bit_read_callback,
     .run_macro = pc_at_keyboard_run_macro,
     .setup_prepare = pc_at_keyboard_prepare,
     .setup_execute = pc_at_keyboard_execute,
     .cleanup = reset_mode_to_8_bits,
     .print_pins_state = hiz_print_pins_state,
     .print_settings = empty_print_settings_implementation,
     .name = "KEYB"}
#endif /* BP_ENABLE_PC_AT_KEYBOARD_SUPPORT */

#ifdef BP_ENABLE_HD44780_SUPPORT
    ,
    {.start = LCDstart,
     .start_with_read = LCDstart,
     .stop = LCDstop,
     .stop_from_read = LCDstop,
     .send = LCDwrite,
     .read = null_data_read_callback,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = null_operation_callback,
     .data_low = null_operation_callback,
     .data_state = null_data_read_callback,
     .clock_pulse = null_operation_callback,
     .read_bit = null_bit_read_callback,
     .periodic_update = null_bit_read_callback,
     .run_macro = LCDmacro,
     .setup_prepare = LCDsetup,
     .setup_execute = LCDsetup_exc,
     .cleanup = hd44780_cleanup,
     .print_pins_state = LCDpins,
     .print_settings = empty_print_settings_implementation,
     .name = "LCD"}
#endif /* BP_ENABLE_HD44780_SUPPORT */

#ifdef BP_ENABLE_PIC_SUPPORT
    ,
    {.start = pic_start,
     .start_with_read = pic_start,
     .stop = pic_stop,
     .stop_from_read = pic_stop,
     .send = pic_write,
     .read = pic_read,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = null_operation_callback,
     .data_low = null_operation_callback,
     .data_state = null_data_read_callback,
     .clock_pulse = null_operation_callback,
     .read_bit = null_bit_read_callback,
     .periodic_update = null_bit_read_callback,
     .run_macro = pic_run_macro,
     .setup_prepare = pic_setup_prepare,
     .setup_execute = pic_setup_execute,
     .cleanup = pic_cleanup,
     .print_pins_state = pic_print_pins_state,
     .print_settings = empty_print_settings_implementation,
     .name = "PIC"}
#endif /* BP_ENABLE_PIC_SUPPORT */

#ifdef BP_ENABLE_DIO_SUPPORT
    ,
    {.start = null_operation_callback,
     .start_with_read = null_operation_callback,
     .stop = null_operation_callback,
     .stop_from_read = null_operation_callback,
     .send = dio_write,
     .read = dio_read,
     .clock_high = null_operation_callback,
     .clock_low = null_operation_callback,
     .data_high = null_operation_callback,
     .data_low = null_operation_callback,
     .data_state = null_data_read_callback,
     .clock_pulse = null_operation_callback,
     .read_bit = null_bit_read_callback,
     .periodic_update = null_bit_read_callback,
     .run_macro = null_macro_callback,
     .setup_prepare = dio_setup_prepare,
     .setup_execute = silent_null_operation_callback,
     .cleanup = dio_cleanup,
     .print_pins_state = hiz_print_pins_state,
     .print_settings = empty_print_settings_implementation,
     .name = "DIO"}
#endif /* BP_ENABLE_DIO_SUPPORT */
};

void null_operation_callback(void) {
  MSG_COMMAND_HAS_NO_EFFECT;
  mode_configuration.command_error = true;
}

uint16_t null_send_callback(uint16_t data) {
  MSG_COMMAND_HAS_NO_EFFECT;
  mode_configuration.command_error = true;
  return 0x100;
}

uint16_t null_data_read_callback(void) {
  MSG_COMMAND_HAS_NO_EFFECT;
  mode_configuration.command_error = true;
  return 0;
}

bool null_bit_read_callback(void) {
  MSG_COMMAND_HAS_NO_EFFECT;
  mode_configuration.command_error = true;
  return OFF;
}

void null_macro_callback(uint16_t value) {
  MSG_COMMAND_HAS_NO_EFFECT;
  mode_configuration.command_error = true;
}

void empty_print_settings_implementation(void) { bpBR; }

#ifdef BP_ENABLE_HD44780_SUPPORT

/* The LCD family can replace this safe standalone-core cleanup with its hook. */
void __attribute__((weak)) hd44780_cleanup(void) {
  IODIR |= MOSI | CLK | MISO | CS;
  spi_disable_interface();
  reset_mode_to_8_bits();
}

#endif /* BP_ENABLE_HD44780_SUPPORT */

#ifdef BP_ENABLE_DIO_SUPPORT

/* Keep the standalone core safe until the DIO family supplies its strong hook. */
void __attribute__((weak)) dio_cleanup(void) {
  IODIR |= AUX | MOSI | CLK | MISO | CS;
  bp_disable_pullup();
#ifdef BUSPIRATEV4
  /* Release both software-selectable VPU sources. */
  bp_disable_3v3_pullup();
#endif /* BUSPIRATEV4 */
  IOLAT &= ~(AUX | MOSI | CLK | MISO | CS);
  reset_mode_to_8_bits();
}

void silent_null_operation_callback(void) {
  mode_configuration.command_error = false;
}

#endif /* BP_ENABLE_DIO_SUPPORT */

void hiz_print_pins_state(void) { MSG_SPI_PINS_STATE; }

void reset_mode_to_8_bits(void) {
  /* Sets the mode configuration to 8 bits. */

  mode_configuration.numbits = 8;
  mode_configuration.int16 = NO;
}


const bus_pirate_protocol_t *bp_current_protocol(void) {
  return &enabled_protocols[bus_pirate_configuration.bus_mode];
}

const bus_pirate_protocol_t *bp_protocol_by_index(uint8_t index) {
  return &enabled_protocols[index];
}
