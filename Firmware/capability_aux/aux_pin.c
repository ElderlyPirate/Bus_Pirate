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
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#212 additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Original #212 changes are licensed under Apache-2.0; the inherited
 * CC0 notice above applies to the pre-existing material. See ../../LICENSES/Apache-2.0.txt and
 * ../tool_basic/NOTICE. Earlier CC0 grants remain; inherited core/third-party portions
 * are not relicensed.
 * Scope: the #212 AUX state/CN helpers, fixed-point PWM/servo and period-capture changes, output initialization, ownership checks, duty encoding and whitespace/argument handling.
 */

/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#209 additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Modified for the #209 core foundation. The inherited notice above applies
 * to the pre-existing material. Original new contributions are licensed under
 * Apache-2.0; see ../LICENSES/Apache-2.0.txt and ../NOTICE. Existing CC0
 * grants remain.
 *
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#218 additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Modified for #218. The notice above applies to inherited CC0 material.
 * Only original #218 additions are licensed under Apache-2.0; earlier
 * CC0 grants remain. Inherited core/third-party portions are not relicensed.
 * See ../../LICENSES/Apache-2.0.txt and ../protocol_binary/NOTICE.
 */

/**
 * @file aux_pin.c
 *
 * @brief AUX pins handler implementation file.
 */
#include <stdint.h>

#include "aux_pin.h"
#include "base.h"
#include "proc_menu.h"

#define AUXPIN_DIR BP_AUX0_DIR
#define AUXPIN_RPIN BP_AUX_RPIN
#define AUXPIN_RPOUT BP_AUX_RPOUT

extern mode_configuration_t mode_configuration;

/**
 * @brief Possible modes for the AUX pins.
 */
typedef enum {
  /** The AUX pin is set in I/O mode. */
  AUX_MODE_IO = 0,
  /** The AUX pin is set in Frequency Counting mode. */
  AUX_MODE_FREQUENCY,
  /** The AUX pin is set in PWM Signal Generation mode. */
  AUX_MODE_PWM
} __attribute__((packed)) aux_mode_t;

/**
 * @brief Reads the AUX signal for one second, returning the detected frequency.
 *
 * @return the detected frequency on the AUX pin in the second spent sampling,
 * in Hz.
 */
static uint32_t poll_frequency_counter_value(void);

/**
 * @brief Gets the average frequency for the given samples count.
 *
 * @param count[in] the number of samples to obtain.
 *
 * @return the average frequency value, in Hz.
 */
static uint32_t average_sample_frequency(const uint16_t count);

/**
 * @brief Stops the two timers used in the PWM/frequency counting process.
 */
static inline void stop_timers(void);

/**
 * @brief AUX pins manager internal state variables container.
 */
typedef struct {
  /** The PWM frequency in use. */
  uint16_t pwm_frequency;
  /** The PWM duty cycle in use. */
  uint16_t pwm_duty_cycle;
  /** The AUX pin mode. */
  aux_mode_t mode;
} __attribute__((packed)) aux_state_t;

/**
 * @brief AUX pins manager state.
 */
static aux_state_t state = {0};

/**
 * @brief Sets up input clock prescaler and returns an appropriate divisor.
 *
 * Sets up Timer2's prescaler. The returned divisor is scaled for the terminal
 * g command's kHz input; bp_update_pwm() converts it for its Hz contract.
 *
 * @param[in] frequency the given frequency to set things up for.
 *
 * @return the appropriate PWM frequency divisor.
 */
static uint16_t setup_prescaler_divisor(const uint16_t frequency);

/**
 * @brief PWM frequency divisor for 1:256 prescaler.
 */
#define PWM_DIVISOR_PRESCALER_1_256 62

/**
 * @brief PWM frequency divisor for 1:64 prescaler.
 */
#define PWM_DIVISOR_PRESCALER_1_64 250

/**
 * @brief PWM frequency divisor for 1:8 prescaler.
 */
#define PWM_DIVISOR_PRESCALER_1_8 2000

/**
 * @brief PWM frequency divisor for 1:1 prescaler.
 */
#define PWM_DIVISOR_PRESCALER_1_1 16000

uint16_t setup_prescaler_divisor(const uint16_t frequency) {

  /* Use 1:256 prescaler. */

  if (frequency < 4) {
    T2CONbits.TCKPS1 = ON;
    T2CONbits.TCKPS0 = ON;

    return PWM_DIVISOR_PRESCALER_1_256;
  }

  /* Use 1:64 prescaler. */

  if (frequency < 31) {
    T2CONbits.TCKPS1 = ON;
    T2CONbits.TCKPS0 = OFF;

    return PWM_DIVISOR_PRESCALER_1_64;
  }

  /* Use 1:8 prescaler. */

  if (frequency < 245) {
    T2CONbits.TCKPS1 = OFF;
    T2CONbits.TCKPS0 = ON;

    return PWM_DIVISOR_PRESCALER_1_8;
  }

  /* Use 1:1 prescaler. */

  T2CONbits.TCKPS1 = OFF;
  T2CONbits.TCKPS0 = OFF;

  return PWM_DIVISOR_PRESCALER_1_1;
}

void bp_update_duty_cycle(const uint16_t duty_cycle) {
  bp_update_pwm(state.pwm_frequency, duty_cycle);
}

static uint16_t pwm_duty_register(uint16_t period, uint16_t percent) {
  uint16_t counts = ((uint32_t)(period + 1UL) * percent) / 100;
#if defined(BUSPIRATEV4)
  /* Dedicated OC timer, synchronized to Timer2: the falling comparison takes
   * effect on the next clock (DS39723A 35.3.3.1, Figures 35-14/15).
   * R=0 remains the special 0% case; an unrepresentable one-count pulse
   * rounds down. The old v3 OC uses the high-count value directly. */
  if (counts != 0) {
    counts--;
  }
#endif
  return counts;
}

void bp_update_pwm(const uint16_t frequency, const uint16_t duty_cycle) {
  uint16_t period;
  uint16_t cycle;
  uint32_t timer_frequency;

  /* The SMPS owns OC5 as well as the ADC, including zero-duty intervals. */
  if (!bp_adc_foreground_available()) {
    return;
  }

  state.pwm_frequency = frequency;
  state.pwm_duty_cycle = duty_cycle > 100 ? 100 : duty_cycle;

  stop_timers();
#if defined(BUSPIRATEV4)
  /*
   * OC5CON1
   *
   * MSB
   * --0000--0--00000
   *   ||||  |  |||||
   *   ||||  |  ||+++-- OCM:      Output compare is disabled.
   *   ||||  |  |+----- TRIGMODE: TRIGSTAT is only cleared by software.
   *   ||||  |  +------ OCFLT0:   No PWM fault condition.
   *   ||||  +--------- ENFLT0:   Fault 0 input disabled.
   *   |+++------------ OCTSEL:   Output compare with Timer 2.
   *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
   */
  OC5CON = 0x0000;
  OC5CON2 = 0x000C; /* Synchronize legacy PWM to Timer2, not a prior SMPS. */
#else
  /*
   * OC5CON
   *
   * MSB
   * --0--------00000
   *   |        |||||
   *   |        ||+++-- OCM:    Output compare is disabled.
   *   |        |+----- OCTSEL: Output compare with Timer 2.
   *   |        +------ OCFLT:  No PWM fault condition.
   *   +--------------- OCSIDL: Output Compare continues in CPU idle mode.
   */
  OC5CON = 0x0000;
#endif /* BUSPIRATEV4 */

  /* Detach the AUX pin from the PWM generator if no PWM signal is needed. */
  if (frequency == 0) {
    AUXPIN_RPOUT = 0;
    state.mode = AUX_MODE_IO;
    return;
  }

  timer_frequency = (uint32_t)setup_prescaler_divisor(frequency) * 1000;
  /* g uses kHz-scaled divisors; 16 MHz / 256 is exactly 62500 Hz,
   * not the truncated 62 kHz table entry. DS39897C Eq. 14-1:
   * PR2 + 1 = FCY / (prescale * frequency_in_Hz). */
  if (frequency < 4) {
    timer_frequency = 62500;
  }
  period = (timer_frequency / frequency) - 1;
  PR2 = period;
  cycle = pwm_duty_register(period, state.pwm_duty_cycle);

  /* Attach the AUX pin to the PWM generator. */
  AUXPIN_RPOUT = OC5_IO;
  AUXPIN_DIR = OUTPUT;

  /* Setup the PWM generator. */
  OC5R = cycle;
  OC5RS = cycle;
#if defined(BUSPIRATEV4)
  /*
   * OC5CON1
   *
   * MSB
   * --0000--0--00110
   *   ||||  |  |||||
   *   ||||  |  ||+++-- OCM:      Edge-aligned PWM mode.
   *   ||||  |  |+----- TRIGMODE: TRIGSTAT is only cleared by software.
   *   ||||  |  +------ OCFLT0:   No PWM fault condition.
   *   ||||  +--------- ENFLT0:   Fault 0 input disabled.
   *   |+++------------ OCTSEL:   Output compare with Timer 2.
   *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
   */
  OC5CON =
      (0b110 << _OC5CON1_OCM_POSITION) | (OFF << _OC5CON1_TRIGMODE_POSITION) |
      (OFF << _OC5CON1_OCFLT0_POSITION) | (OFF << _OC5CON1_ENFLT0_POSITION) |
      (OFF << _OC5CON1_OCTSEL_POSITION) | (OFF << _OC5CON1_OCSIDL_POSITION);
#else
  /*
   * OC5CON
   *
   * MSB
   * --0--------00110
   *   |        |||||
   *   |        ||+++-- OCM:    Edge-aligned PWM mode.
   *   |        |+----- OCTSEL: Output compare with Timer 2.
   *   |        +------ OCFLT:  No PWM fault condition.
   *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
   */
  OC5CON = (0b110 << _OC5CON_OCM_POSITION) | (OFF << _OC5CON_OCTSEL_POSITION) |
           (OFF << _OC5CON_OCFLT_POSITION) | (OFF << _OC5CON_OCSIDL_POSITION);
#endif /* BUSPIRATEV4 */
  TMR2 = 0;
  T2CONbits.TON = ON;
  state.mode = AUX_MODE_PWM;
}

void bp_pwm_setup(void) {
  uint16_t pwm_period;
  uint16_t pwm_duty_cycle;
  uint16_t pwm_frequency;
  uint16_t pwm_divisor;
  uint16_t pwm_duty;
  uint16_t argument;
  bool valid_arguments;

  if (!bp_adc_check_foreground()) {
    return;
  }

  stop_timers();
#if defined(BUSPIRATEV4)
  /*
   * OC5CON1
   *
   * MSB
   * --0000--0--00000
   *   ||||  |  |||||
   *   ||||  |  ||+++-- OCM:      Output compare is disabled.
   *   ||||  |  |+----- TRIGMODE: TRIGSTAT is only cleared by software.
   *   ||||  |  +------ OCFLT0:   No PWM fault condition.
   *   ||||  +--------- ENFLT0:   Fault 0 input disabled.
   *   |+++------------ OCTSEL:   Output compare with Timer 2.
   *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
   */
  OC5CON = 0x0000;
  OC5CON2 = 0x000C;
#else
  /*
   * OC5CON
   *
   * MSB
   * --0--------00000
   *   |        |||||
   *   |        ||+++-- OCM:    Output compare is disabled.
   *   |        |+----- OCTSEL: Output compare with Timer 2.
   *   |        +------ OCFLT:  No PWM fault condition.
   *   +--------------- OCSIDL: Output Compare continues in CPU idle mode.
   */
  OC5CON = 0x0000;
#endif /* BUSPIRATEV4 */

  /* Look ahead without consuming the command; trailing spaces are not operands. */
  argument = (cmdstart + 1) & CMDLENMSK;
  while (cmdbuf[argument] == ' ') {
    argument = (argument + 1) & CMDLENMSK;
  }

  /* Stop PWM mode if it is engaged. */
  if (state.mode == AUX_MODE_PWM) {
    /* Detach AUX pin from output source. */
    AUXPIN_RPOUT = 0;
    BPMSG1028;
    state.mode = AUX_MODE_IO;

    if (cmdbuf[argument] == 0x00) {
      /* No arguments, quit. */
      return;
    }
  }

  /* Get parameters. */
  cmdstart = (cmdstart + 1) & CMDLENMSK;
  pwm_frequency = getint_with_spaces();
  pwm_duty = getint_with_spaces();

  valid_arguments = !mode_configuration.command_error &&
                    ((pwm_frequency > 0) && (pwm_frequency <= 4000) &&
                     (pwm_duty < 100));

  if (!valid_arguments) {
    mode_configuration.command_error = NO;
    BPMSG1029;
    BPMSG1030;
    pwm_frequency = getnumber(50, 1, 4000, 0);
  }

  pwm_divisor = setup_prescaler_divisor(pwm_frequency);
  pwm_period = (pwm_divisor / pwm_frequency) - 1;

  if (!valid_arguments) {
    BPMSG1033;
    pwm_duty = getnumber(50, 0, 99, 0);
  }

  /* PR2+1 determines the high-count budget; the OC register encoding differs
   * between the v3 timer comparator and the v4 dedicated OC timer. */
  pwm_duty_cycle = pwm_duty_register(pwm_period, pwm_duty);

  /* Assign output source to AUX pin. */
  AUXPIN_RPOUT = OC5_IO;
  AUXPIN_DIR = OUTPUT;

  OC5R = pwm_duty_cycle;
  OC5RS = pwm_duty_cycle;

#if defined(BUSPIRATEV4)
  /*
   * OC5CON1
   *
   * MSB
   * --0000--0--00110
   *   ||||  |  |||||
   *   ||||  |  ||+++-- OCM:      Edge-aligned PWM mode.
   *   ||||  |  |+----- TRIGMODE: TRIGSTAT is only cleared by software.
   *   ||||  |  +------ OCFLT0:   No PWM fault condition.
   *   ||||  +--------- ENFLT0:   Fault 0 input disabled.
   *   |+++------------ OCTSEL:   Output compare with Timer 2.
   *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
   */
  OC5CON =
      (0b110 << _OC5CON1_OCM_POSITION) | (OFF << _OC5CON1_TRIGMODE_POSITION) |
      (OFF << _OC5CON1_OCFLT0_POSITION) | (OFF << _OC5CON1_ENFLT0_POSITION) |
      (OFF << _OC5CON1_OCTSEL_POSITION) | (OFF << _OC5CON1_OCSIDL_POSITION);
#else
  /*
   * OC5CON
   *
   * MSB
   * --0--------00110
   *   |        |||||
   *   |        ||+++-- OCM:    Edge-aligned PWM mode.
   *   |        |+----- OCTSEL: Output compare with Timer 2.
   *   |        +------ OCFLT:  No PWM fault condition.
   *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
   */
  OC5CON = (0b110 << _OC5CON_OCM_POSITION) | (OFF << _OC5CON_OCTSEL_POSITION) |
           (OFF << _OC5CON_OCFLT_POSITION) | (OFF << _OC5CON_OCSIDL_POSITION);
#endif /* BUSPIRATEV4 */

  PR2 = pwm_period;
  TMR2 = 0;
  T2CONbits.TON = ON;

  BPMSG1034;
  state.mode = AUX_MODE_PWM;
}

void bp_frequency_counter_setup(void) {
  uint64_t frequency;
  uint64_t period;

  if (state.mode == AUX_MODE_PWM) {
    BPMSG1037;
    return;
  }

  BPMSG1038;
  stop_timers();

  /* Connect Timer2 clock to AUX. */
  AUXPIN_DIR = INPUT;
  RPINR3bits.T2CKR = AUXPIN_RPIN;

  /*
   * T2CON
   *
   * MSB
   * 0-0------111-1-
   * | |      ||| |
   * | |      ||| +--- TCS:   Internal clock.
   * | |      ||+----- T32:   TIMER2 is bound with TIMER3 for 32 bit mode.
   * | |      ++------ TCKPS: 1:256 Prescaler.
   * | +-------------- TSIDL: Continue module operation in idle mode.
   * +---------------- TON:   Timer OFF.
   */
  T2CON = (ON << _T2CON_TCS_POSITION) | (ON << _T2CON_T32_POSITION) |
          (ON << _T2CON_TCKPS0_POSITION) | (ON << _T2CON_TCKPS1_POSITION);

  /* Can measure up to 67MHz (26 bits). */
  frequency = poll_frequency_counter_value();

  if (frequency > 0x3FFF) {
    /* Adjust for prescaler. */
    frequency *= 256;
  } else {
    /* Use a less aggressive prescaler, set to 1:1. */
    BPMSG1245;
    T2CONbits.TCKPS0 = OFF;
    T2CONbits.TCKPS1 = OFF;
    frequency = poll_frequency_counter_value();
  }

  if (frequency > 3999) {
    bp_write_dec_dword_friendly(frequency);
    MSG_PWM_HZ_MARKER;
  } else {
    if (frequency > 0) {
      BPMSG1245;
      period = average_sample_frequency(frequency);
      if (period == 0) {
        MSG_PWM_FREQUENCY_TOO_LOW;
        goto frequency_done;
      }
      if (period > 400000) {
        frequency = 1600000000000ULL / period;
        bp_write_dec_dword_friendly(frequency / 100000);
        user_serial_transmit_character('.');
        frequency = frequency % 100000;
        if (frequency < 10000) {
          user_serial_transmit_character('0');
        }
        if (frequency < 1000) {
          user_serial_transmit_character('0');
        }
        if (frequency < 100) {
          user_serial_transmit_character('0');
        }
        if (frequency < 10) {
          user_serial_transmit_character('0');
        }
        bp_write_dec_dword(frequency);
        goto write_marker;
      }

      if (period > 126491) {
        frequency = 160000000000ULL / period;
        bp_write_dec_dword_friendly(frequency / 10000);
        user_serial_transmit_character('.');
        frequency = frequency % 10000;
        if (frequency < 1000) {
          user_serial_transmit_character('0');
        }
        if (frequency < 100) {
          user_serial_transmit_character('0');
        }
        if (frequency < 10) {
          user_serial_transmit_character('0');
        }
        bp_write_dec_word(frequency);
        goto write_marker;
      }

      if (period > 40000) {
        frequency = 16000000000ULL / period;
        bp_write_dec_dword_friendly(frequency / 1000);
        user_serial_transmit_character('.');
        frequency = frequency % 1000;
        if (frequency < 100) {
          user_serial_transmit_character('0');
        }
        if (frequency < 10) {
          user_serial_transmit_character('0');
        }
        bp_write_dec_word(frequency);
        goto write_marker;
      }

      if (period > 12649) {
        frequency = 1600000000ULL / period;
        bp_write_dec_dword_friendly(frequency / 100);
        user_serial_transmit_character('.');
        frequency = frequency % 100;
        if (frequency < 10) {
          user_serial_transmit_character('0');
        }
        bp_write_dec_byte(frequency);
        goto write_marker;
      }

      frequency = 160000000ULL / period;
      bp_write_dec_dword_friendly(frequency / 10);
      user_serial_transmit_character('.');
      bp_write_dec_byte(frequency % 10);

    write_marker:
      MSG_PWM_HZ_MARKER;
    } else {
      MSG_PWM_FREQUENCY_TOO_LOW;
    }
  }

frequency_done:
  /* Detach Timer2 Clock signal from the AUX pin. */
  RPINR3bits.T2CKR = 0b11111;
  stop_timers();
}

uint32_t bp_measure_frequency(void) {
  uint32_t frequency;

  stop_timers();
  AUXPIN_DIR = INPUT;

  /* Set timer 2 clock input pin. */
  RPINR3bits.T2CKR = AUXPIN_RPIN;

  /* Finish timer 2 setup. */

  /*
   * T2CON
   *
   * MSB
   * 0-0------111-1-
   * | |      ||| |
   * | |      ||| +--- TCS:   Internal clock.
   * | |      ||+----- T32:   TIMER2 is bound with TIMER3 for 32 bit mode.
   * | |      ++------ TCKPS: 1:256 Prescaler.
   * | +-------------- TSIDL: Continue module operation in idle mode.
   * +---------------- TON:   Timer OFF.
   */
  T2CON = (ON << _T2CON_TCS_POSITION) | (ON << _T2CON_T32_POSITION) |
          (ON << _T2CON_TCKPS0_POSITION) | (ON << _T2CON_TCKPS1_POSITION);

  frequency = poll_frequency_counter_value();
  if (frequency > 0xFF) {
    /* Adjust for prescaler. */
    frequency *= 256;
  } else {
    /* Use a less aggressive prescaler, set to 1:1. */
    T2CONbits.TCKPS0 = OFF;
    T2CONbits.TCKPS1 = OFF;
    frequency = poll_frequency_counter_value();
  }

  /* Remove clock input pin assignment. */
  RPINR3bits.T2CKR = 0b011111;

  stop_timers();

  return frequency;
}

uint32_t poll_frequency_counter_value(void) {
  uint32_t counter_low;
  uint32_t counter_high;

  /* Set 32-bits period register for timer #2 (0xFFFFFFFF). */
  PR3 = 0xFFFF;
  PR2 = 0xFFFF;

  /* Clear timer #2 counter. */
  TMR3HLD = 0;
  TMR2 = 0;

  /* Clear timer #4 counter. */
  TMR5HLD = 0;
  TMR4 = 0;

  /* Set timer #4 as 32 bits. */
  T4CONbits.T32 = YES;

  /* Set 32-bits period register for timer #4 (0x00F42400, one second). */
  PR5 = 0x00F4;
  PR4 = 0x2400;

  /* Clear timer #4 interrupt flag (32 bits mode). */
  IFS1bits.T5IF = OFF;

  /* Start timer #4. */
  T4CONbits.TON = ON;

  /* Start timer #2. */
  T2CONbits.TON = ON;

  /* Wait for timer #4 interrupt to occur. */
  while (IFS1bits.T5IF == 0) {
  }

  /* Stop timers. */
  T2CONbits.TON = OFF;
  T4CONbits.TON = OFF;

  /* Timer #2 now contains the frequency value. */
  counter_low = TMR2;
  counter_high = TMR3HLD;

  return (counter_high << 16) + counter_low;
}

#if defined(BUSPIRATEV4)
#define IC1ICBNE IC1CON1bits.ICBNE
#define IC2ICBNE IC2CON1bits.ICBNE
#else
#define IC1ICBNE IC1CONbits.ICBNE
#define IC2ICBNE IC2CONbits.ICBNE
#endif /* BUSPIRATEV4 */

uint32_t average_sample_frequency(const uint16_t count) {
  uint32_t current_low, counter_low, current_high, counter_high, total_samples;
  uint16_t index;
  /* The timestamp API wraps at 2^31 us (32 half-us ticks shifted right).
   * Bound the complete acquisition, including FIFO drains and lost input. */
  const uint32_t started = bp_timer_microseconds();
  bool complete = false;

  if (count == 0) {
    return 0;
  }

  total_samples = 0;

  /* Clear input capture interrupts. */
  IFS0bits.IC2IF = OFF;
  IFS0bits.IC1IF = OFF;

  /* Assign input capture pin. */
  RPINR7bits.IC2R = AUXPIN_RPIN;
  RPINR7bits.IC1R = AUXPIN_RPIN;

#if defined(BUSPIRATEV4)

  /* Setup timer 4 for interval measurement. */
  TMR5HLD = 0x0000;
  TMR4 = 0x0000;

  /* Start timer 4. */

  /*
   * T4CON
   *
   * MSB
   * 1-0------001-0-
   * | |      ||| |
   * | |      ||| +--- TCS:   External clock from pin.
   * | |      ||+----- T32:   TIMER4 is bound with TIMER5 for 32 bit mode.
   * | |      ++------ TCKPS: 1:1 Prescaler.
   * | +-------------- TSIDL: Continue module operation in idle mode.
   * +---------------- TON:   Timer ON.
   */
  T4CON = (ON << _T4CON_TON_POSITION) | (ON << _T4CON_T32_POSITION);

  /* Setup input capture 2. */

  /*
   * IC2CON1
   *
   * MSB
   * --0011---00--011
   *   ||||   ||  |||
   *   ||||   ||  +++-- ICM:    Simple capture mode, on every rising edge.
   *   ||||   ++------- ICI:    Interrupt on every capture event.
   *   |+++------------ ICTSEL: Use input capture timer 5.
   *   +--------------- ICSIDL: Input capture continues on CPU idle mode.
   */
  IC2CON1 = (0b011 << _IC2CON1_ICM_POSITION) | (0b00 << _IC2CON1_ICI_POSITION) |
            (0b011 << _IC2CON1_ICTSEL_POSITION) |
            (OFF << _IC2CON1_ICSIDL_POSITION);

  /*
   * IC2CON2
   *
   * MSB
   * -------000-10100
   *        ||| |||||
   *        ||| +++++-- SYNCSEL:  Use Input Capture 2 as trigger.
   *        ||+-------- TRIGSTAT: Timer source has not been triggered.
   *        |+--------- ICTRIG:   Synchronize input capture with SYNCSEL source.
   *        +---------- IC32:     Do not cascade input capture units.
   */
  IC2CON2 = (0b10100 << _IC2CON2_SYNCSEL_POSITION) |
            (OFF << _IC2CON2_TRIGSTAT_POSITION) |
            (OFF << _IC2CON2_ICTRIG_POSITION) | (OFF << _IC2CON2_IC32_POSITION);

  /* Setup input capture 1. */

  /*
   * IC1CON1
   *
   * --0010---00--011
   *   ||||   ||  |||
   *   ||||   ||  +++-- ICM:    Simple capture mode, on every rising edge.
   *   ||||   ++------- ICI:    Interrupt on every capture event.
   *   |+++------------ ICTSEL: Use input capture timer 4.
   *   +--------------- ICSIDL: Input capture continues on CPU idle mode.
   */
  IC1CON1 = (0b011 << _IC1CON1_ICM_POSITION) | (0b00 << _IC1CON1_ICI_POSITION) |
            (0b010 << _IC1CON1_ICTSEL_POSITION) |
            (OFF << _IC1CON1_ICSIDL_POSITION);

  /*
   * IC1CON2
   *
   * MSB
   * -------000-10100
   *        ||| |||||
   *        ||| +++++-- SYNCSEL:  Use Input Capture 2 as trigger.
   *        ||+-------- TRIGSTAT: Timer source has not been triggered.
   *        |+--------- ICTRIG:   Synchronize input capture with SYNCSEL source.
   *        +---------- IC32:     Do not cascade input capture units.
   */
  IC1CON2 = (0b10100 << _IC1CON2_SYNCSEL_POSITION) |
            (OFF << _IC1CON2_TRIGSTAT_POSITION) |
            (OFF << _IC1CON2_ICTRIG_POSITION) | (OFF << _IC1CON2_IC32_POSITION);

#else

  /* Setup timer 2 for interval measurement. */
  TMR3HLD = 0x0000;
  TMR2 = 0x0000;

  /* Start timer 2. */

  /*
   * T2CON
   *
   * MSB
   * 1-0------001-0-
   * | |      ||| |
   * | |      ||| +--- TCS:   External clock from pin.
   * | |      ||+----- T32:   TIMER2 is bound with TIMER3 for 32 bit mode.
   * | |      ++------ TCKPS: 1:1 Prescaler.
   * | +-------------- TSIDL: Continue module operation in idle mode.
   * +---------------- TON:   Timer ON.
   */
  T2CON = (ON << _T2CON_TON_POSITION) | (ON << _T2CON_T32_POSITION);

  /* Setup Input Capture 2. */

  /*
   * IC2CON
   *
   * MSB
   * --0-----000--011
   *   |     |||  |||
   *   |     |||  +++-- ICM:    Capture every rising edge.
   *   |     |++------- ICI:    Interrupt on every capture event.
   *   |     +--------- ICTMR:  TMR3 contents are captured on event.
   *   +--------------- ICSIDL: Input capture continues on CPU idle.
   */
  IC2CON = (0b011 << _IC2CON_ICM_POSITION) | (0b00 << _IC2CON_ICI_POSITION) |
           (OFF << _IC2CON_ICTMR_POSITION) | (OFF << _IC2CON_ICSIDL_POSITION);

  /* Setup Input Capture 1. */

  /*
   * IC1CON
   *
   * MSB
   * --0-----100--011
   *   |     |||  |||
   *   |     |||  +++-- ICM:    Capture every rising edge.
   *   |     |++------- ICI:    Interrupt on every capture event.
   *   |     +--------- ICTMR:  TMR2 contents are captured on event.
   *   +--------------- ICSIDL: Input capture continues on CPU idle.
   */
  IC1CON = (0b011 << _IC2CON_ICM_POSITION) | (0b00 << _IC2CON_ICI_POSITION) |
           (ON << _IC2CON_ICTMR_POSITION) | (OFF << _IC2CON_ICSIDL_POSITION);

#endif /* BUSPIRATEV4 */

  /* Flush IC1. */
  while (IC1ICBNE == ON) {
    current_low = IC1BUF;
    if (((bp_timer_microseconds() - started) & 0x7FFFFFFFUL) >= 5000000UL) {
      goto capture_done;
    }
  }

  /* Flush IC2. */
  while (IC2ICBNE == ON) {
    counter_low = IC2BUF;
    if (((bp_timer_microseconds() - started) & 0x7FFFFFFFUL) >= 5000000UL) {
      goto capture_done;
    }
  }

  while (IC1ICBNE == OFF) {
    if (((bp_timer_microseconds() - started) & 0x7FFFFFFFUL) >= 5000000UL) {
      goto capture_done;
    }
  }

  counter_low = IC1BUF;
  counter_high = IC2BUF;

  for (index = 0; index < count; index++) {
    /* Wait for signal. */
    while (IC1ICBNE == OFF) {
      if (((bp_timer_microseconds() - started) & 0x7FFFFFFFUL) >= 5000000UL) {
        goto capture_done;
      }
    }

    current_low = IC1BUF;
    current_high = IC2BUF;
    total_samples +=
        ((current_high - counter_high) << 16) + (current_low - counter_low);
    counter_high = current_high;
    counter_low = current_low;
  }
  complete = true;

capture_done:
#if defined(BUSPIRATEV4)

  /* Stop input capture units. */

  /*
   * IC1CON1
   *
   * --0000---00--000
   *   ||||   ||  |||
   *   ||||   ||  +++-- ICM:    Input capture module turned off.
   *   ||||   ++------- ICI:    Interrupt on every capture event.
   *   |+++------------ ICTSEL: Use input capture timer 3.
   *   +--------------- ICSIDL: Input capture continues on CPU idle mode.
   */
  IC1CON1 = 0x0000;

  /*
   * IC2CON1
   *
   * --0000---00--000
   *   ||||   ||  |||
   *   ||||   ||  +++-- ICM:    Input capture module turned off.
   *   ||||   ++------- ICI:    Interrupt on every capture event.
   *   |+++------------ ICTSEL: Use input capture timer 3.
   *   +--------------- ICSIDL: Input capture continues on CPU idle mode.
   */
  IC2CON1 = 0x0000;

  /* Stop timer 4. */
  T4CONbits.TON = OFF;

#else

  /* Stop Input Capture 1. */

  /*
   * IC1CON
   *
   * MSB
   * --0-----000--000
   *   |     |||  |||
   *   |     |||  +++-- ICM:    Capture module turned off.
   *   |     |++------- ICI:    Interrupt on every capture event.
   *   |     +--------- ICTMR:  TMR3 contents are captured on event.
   *   +--------------- ICSIDL: Input capture continues on CPU idle.
   */
  IC1CON = 0x0000;

  /* Stop Input Capture 2. */

  /*
   * IC2CON
   *
   * MSB
   * --0-----000--000
   *   |     |||  |||
   *   |     |||  +++-- ICM:    Capture module turned off.
   *   |     |++------- ICI:    Interrupt on every capture event.
   *   |     +--------- ICTMR:  TMR3 contents are captured on event.
   *   +--------------- ICSIDL: Input capture continues on CPU idle.
   */
  IC2CON = 0x0000;

  /* Stop timer 2. */
  T2CONbits.TON = OFF;

#endif /* BUSPIRATEV4 */

  RPINR7bits.IC1R = 0b11111;
  RPINR7bits.IC2R = 0b11111;
  return complete ? total_samples / count : 0;
}

void bp_aux_pin_set_high_impedance(void) {
#ifdef BUSPIRATEV3
  if (mode_configuration.alternate_aux == 0) {
    BP_AUX0_DIR = INPUT;
  } else {
    BP_CS_DIR = INPUT;
  }
#else
  switch (mode_configuration.alternate_aux) {
  case 0:
    BP_AUX0_DIR = INPUT;
    break;

  case 1:
    BP_CS_DIR = INPUT;
    break;

  case 2:
    BP_AUX1_DIR = INPUT;
    break;

  case 3:
    BP_AUX2_DIR = INPUT;
    break;

  default:
    break;
  }
#endif /* BUSPIRATEV3 */

  BPMSG1039;
}

void bp_aux_pin_set_high(void) {
#ifdef BUSPIRATEV3
  if (mode_configuration.alternate_aux == 0) {
    BP_AUX0_LAT = HIGH;
    BP_AUX0_DIR = OUTPUT;
  } else {
    BP_CS_LAT = HIGH;
    BP_CS_DIR = OUTPUT;
  }
#else
  switch (mode_configuration.alternate_aux) {
  case 0:
    BP_AUX0_LAT = HIGH;
    BP_AUX0_DIR = OUTPUT;
    break;

  case 1:
    BP_CS_LAT = HIGH;
    BP_CS_DIR = OUTPUT;
    break;

  case 2:
    BP_AUX1_LAT = HIGH;
    BP_AUX1_DIR = OUTPUT;
    break;

  case 3:
    BP_AUX2_LAT = HIGH;
    BP_AUX2_DIR = OUTPUT;
    break;

  default:
    break;
  }
#endif /* BUSPIRATEV3 */

  BPMSG1040;
}

void bp_aux_pin_set_low(void) {
#ifdef BUSPIRATEV3
  if (mode_configuration.alternate_aux == 0) {
    BP_AUX0_LAT = LOW;
    BP_AUX0_DIR = OUTPUT;
  } else {
    BP_CS_LAT = LOW;
    BP_CS_DIR = OUTPUT;
  }
#else
  switch (mode_configuration.alternate_aux) {
  case 0:
    BP_AUX0_LAT = LOW;
    BP_AUX0_DIR = OUTPUT;
    break;

  case 1:
    BP_CS_LAT = LOW;
    BP_CS_DIR = OUTPUT;
    break;

  case 2:
    BP_AUX1_LAT = LOW;
    BP_AUX1_DIR = OUTPUT;
    break;

  case 3:
    BP_AUX2_LAT = LOW;
    BP_AUX2_DIR = OUTPUT;
    break;

  default:
    break;
  }
#endif /* BUSPIRATEV3 */

  BPMSG1041;
}

bool bp_aux_pin_read(void) {
#ifdef BUSPIRATEV3
  if (mode_configuration.alternate_aux == 0) {
    BP_AUX0_DIR = INPUT;
    Nop();
    Nop();
    return BP_AUX0;
  }

  BP_CS_DIR = INPUT;
  Nop();
  Nop();
  return BP_CS;
#else
  switch (MASKBOTTOM8(mode_configuration.alternate_aux, 2)) {
  case 0:
    BP_AUX0_DIR = INPUT;
    Nop();
    Nop();
    return BP_AUX0;

  case 1:
    BP_CS_DIR = INPUT;
    Nop();
    Nop();
    return BP_CS;

  case 2:
    BP_AUX1_DIR = INPUT;
    Nop();
    Nop();
    return BP_AUX1;

  case 3:
    BP_AUX2_DIR = INPUT;
    Nop();
    Nop();
    return BP_AUX2;

  default:
    /* Should not happen. */
    return LOW;
  }
#endif /* BUSPIRATEV3 */
}

bool bp_aux_pin_state_get(void) {
#ifdef BUSPIRATEV3
  if (mode_configuration.alternate_aux == 0) {
    return BP_AUX0;
  }

  return BP_CS;
#else
  switch (MASKBOTTOM8(mode_configuration.alternate_aux, 2)) {
  case 0:
    return BP_AUX0;

  case 1:
    return BP_CS;

  case 2:
    return BP_AUX1;

  case 3:
    return BP_AUX2;

  default:
    /* Should not happen. */
    return LOW;
  }
#endif /* BUSPIRATEV3 */
}

void bp_aux_pin_set_change_notification(const bool state) {
#ifdef BUSPIRATEV3
  if (mode_configuration.alternate_aux == 0) {
    BP_AUX0_CN = state;
  } else {
    BP_CS_CN = state;
  }
#else
  switch (MASKBOTTOM8(mode_configuration.alternate_aux, 2)) {
  case 0:
    BP_AUX0_CN = state;
    break;

  case 1:
    BP_CS_CN = state;
    break;

  case 2:
    BP_AUX1_CN = state;
    break;

  case 3:
    BP_AUX2_CN = state;
    break;

  default:
    break;
  }
#endif /* BUSPIRATEV3 */
}

void bp_servo_setup(void) {
  uint16_t period;
  uint16_t duty_cycle;
  uint16_t argument;
  bool keep_asking;
  int16_t position;

  if (!bp_adc_check_foreground()) {
    return;
  }

  stop_timers();

  /* Reset output comparator. */

#if defined(BUSPIRATEV4)
  /*
   * OC5CON1
   *
   * MSB
   * --0000--0--00000
   *   ||||  |  |||||
   *   ||||  |  ||+++-- OCM:      Output compare is disabled.
   *   ||||  |  |+----- TRIGMODE: TRIGSTAT is only cleared by software.
   *   ||||  |  +------ OCFLT0:   No PWM fault condition.
   *   ||||  +--------- ENFLT0:   Fault 0 input disabled.
   *   |+++------------ OCTSEL:   Output compare with Timer 2.
   *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
   */
  OC5CON = 0x0000;
  OC5CON2 = 0x000C;
#else
  /*
   * OC5CON
   *
   * MSB
   * --0--------00000
   *   |        |||||
   *   |        ||+++-- OCM:    Output compare is disabled.
   *   |        |+----- OCTSEL: Output compare with Timer 2.
   *   |        +------ OCFLT:  No PWM fault condition.
   *   +--------------- OCSIDL: Output Compare continues in CPU idle mode.
   */
  OC5CON = 0x0000;
#endif /* BUSPIRATEV4 */

  argument = (cmdstart + 1) & CMDLENMSK;
  while (cmdbuf[argument] == ' ') {
    argument = (argument + 1) & CMDLENMSK;
  }
  if ((state.mode == AUX_MODE_PWM) && (cmdbuf[argument] == 0x00)) {
    AUXPIN_RPOUT = 0;
    BPMSG1028;
    state.mode = AUX_MODE_IO;
    return;
  }

  keep_asking = false;

  cmdstart = (cmdstart + 1) & CMDLENMSK;
  position = getint_with_spaces();
  if ((mode_configuration.command_error == YES) || (position < 0) ||
      (position > 180)) {
    mode_configuration.command_error = NO;
    BPMSG1254;
    position = getnumber(90, 0, 180, 0);
    keep_asking = true;
  }

  do {
    T2CONbits.TCKPS1 = ON;
    T2CONbits.TCKPS0 = ON;
    period = 1250;
    /*
     * Pulse width for the 20 ms frame (1250+1 ticks at 16 us): the
     * position in degrees maps to the classic 1..2 ms servo pulse as
     * duty = period * position / 3500 + 62, which reduces to
     * position * 5 / 14 + 62 in exact integer maths (no float).
     */
    duty_cycle = ((position * 5) / 14) + 62;
    AUXPIN_RPOUT = OC5_IO;
    AUXPIN_DIR = OUTPUT;
    OC5R = duty_cycle;
    OC5RS = duty_cycle;

#if defined(BUSPIRATEV4)
    /*
     * OC5CON1
     *
     * MSB
     * --0000--0--00110
     *   ||||  |  |||||
     *   ||||  |  ||+++-- OCM:      Edge-aligned PWM mode.
     *   ||||  |  |+----- TRIGMODE: TRIGSTAT is only cleared by software.
     *   ||||  |  +------ OCFLT0:   No PWM fault condition.
     *   ||||  +--------- ENFLT0:   Fault 0 input disabled.
     *   |+++------------ OCTSEL:   Output compare with Timer 2.
     *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
     */
    OC5CON =
        (0b110 << _OC5CON1_OCM_POSITION) | (OFF << _OC5CON1_TRIGMODE_POSITION) |
        (OFF << _OC5CON1_OCFLT0_POSITION) | (OFF << _OC5CON1_ENFLT0_POSITION) |
        (OFF << _OC5CON1_OCTSEL_POSITION) | (OFF << _OC5CON1_OCSIDL_POSITION);
#else
    /*
     * OC5CON
     *
     * MSB
     * --0--------00110
     *   |        |||||
     *   |        ||+++-- OCM:    Edge-aligned PWM mode.
     *   |        |+----- OCTSEL: Output compare with Timer 2.
     *   |        +------ OCFLT:  No PWM fault condition.
     *   +--------------- OCSIDL:   Output Compare continues in CPU idle mode.
     */
    OC5CON = (0b110 << _OC5CON_OCM_POSITION) |
             (OFF << _OC5CON_OCTSEL_POSITION) |
             (OFF << _OC5CON_OCFLT_POSITION) | (OFF << _OC5CON_OCSIDL_POSITION);
#endif /* BUSPIRATEV4 */

    PR2 = period;

    /* Start timer 2. */
    TMR2 = 0;
    T2CONbits.TON = ON;
    BPMSG1255;
    state.mode = AUX_MODE_PWM;

    if (keep_asking) {
      position = getnumber(-1, 0, 180, 1);
      if (position < 0) {
        bpBR;
        return;
      }
    }
  } while (keep_asking == true);
}

void stop_timers(void) {

  /*
   * T4CON
   *
   * MSB
   * 0-0------000-0-
   * | |      ||| |
   * | |      ||| +--- TCS:   External clock from pin.
   * | |      ||+----- T32:   TIMER4 is not bound with TIMER5 for 32 bit mode.
   * | |      ++------ TCKPS: 1:1 Prescaler.
   * | +-------------- TSIDL: Continue module operation in idle mode.
   * +---------------- TON:   Timer OFF.
   */
  T4CON = 0x0000;

  /*
   * T2CON
   *
   * MSB
   * 0-0------000-0-
   * | |      ||| |
   * | |      ||| +--- TCS:   External clock from pin.
   * | |      ||+----- T32:   TIMER2 is not bound with TIMER3 for 32 bit mode.
   * | |      ++------ TCKPS: 1:1 Prescaler.
   * | +-------------- TSIDL: Continue module operation in idle mode.
   * +---------------- TON:   Timer OFF.
   */
  T2CON = 0x0000;
}


void bp_aux_pin_reset_state(void) {
  /* Detach any output source and clear the matching mode flag, so a board
     reset leaves a consistent idle AUX state instead of a phantom PWM. */
  AUXPIN_RPOUT = OFF;
  state.mode = AUX_MODE_IO;
}
