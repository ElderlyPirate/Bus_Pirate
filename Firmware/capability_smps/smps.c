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
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#212, #218 additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Original #212 changes are licensed under Apache-2.0; the inherited CC0
 * notice above applies to the pre-existing material. See
 * ../../LICENSES/Apache-2.0.txt and ../tool_basic/NOTICE. Earlier CC0 grants
 * remain; inherited core/third-party portions are not relicensed.
 * Modified for #218. Only original #218 additions are licensed under
 * Apache-2.0; earlier CC0 grants remain. See ../../LICENSES/Apache-2.0.txt
 * and ../protocol_binary/NOTICE.
 * Scope: the #212 feedback/lifecycle, scaling, sample snapshot/reset, AUX1
 * release/drive initialization and shared-OC5 ownership changes, plus the
 * #218 stale-feedback clearing and push-pull restoration.
 */

#include "smps.h"

#ifdef BP_ENABLE_SMPS_SUPPORT

#ifdef BUSPIRATEV4

#include <stdint.h>

#include "base.h"
#include "capability_aux/aux_pin.h"

/**
 * Switched power mode supply module state data holder.
 */
typedef struct {
  /**
   * The requested output voltage from the power supply.
   */
  uint16_t voltage_out;

  /**
   * The last voltage output reading coming in from the power supply adapter
   * module.
   */
  uint16_t voltage_reading;

  /**
   * The requested PWM duty cycle for performing the mode switching.
   */
  uint8_t pwm_duty_cycle;
} __attribute__((packed)) smps_state_t;

/**
 * The switched mode power supply module state.
 */
static volatile smps_state_t smps_state = {0};

void smps_start(unsigned int requested_voltage) {

  /* Reconfiguration must not race the feedback ISR or a pending conversion.
   * DS39897C register 22-1: ADON=0 retires the active ADC operation. */
  IEC0bits.AD1IE = OFF;
  AD1CON1bits.ADON = OFF;
  AD1CON1bits.ASAM = OFF;
  /* Do not expose a previous run's feedback before the first new conversion. */
  smps_state.voltage_reading = 0;
  OC5CON1 = 0;
  /* A previous AUX0 PWM/servo must not mirror the SMPS OC5 waveform. */
  bp_aux_pin_reset_state();
  BP_AUX1_DIR = INPUT;

  /* Get a 7-bits duty cycle value for switching operations. */
  smps_state.pwm_duty_cycle = 128 - (64000 / requested_voltage);

  /* Rescale the voltage to something appropriate for the ADC to compare
   * against. */
  smps_state.voltage_out = (uint32_t)requested_voltage * 45 / 58;

  /* Assign the AUX pin to Output Compare 5 */
  BP_AUX1_LAT = LOW;
  BP_AUX1_ODC = OFF;
  BP_AUX1_RPOUT = OC5_IO;
  BP_AUX1_DIR = OUTPUT;

  /* Set the ADC to read from the ADC pin. */
  AD1CHS = BP_ADC_PROBE;

  /* Clear ADC interrupt flag. */
  IFS0bits.AD1IF = OFF;

  /* Enable auto sampling. */
  AD1CON1bits.ASAM = ON;

  /* Set the duty cycle for the PWM. */
  OC5R = smps_state.pwm_duty_cycle;

  /* Set the time period for the PWM (currently 125kHz). */
  OC5RS = 0x7F;

  /*
   * Set the output comparator as its synchronization source to enter PWM mode
   * (SYNCSEL<4:0> set to 1).
   *
   * MSB
   * 0000xxx000011111
   * ||||   |||||||||
   * ||||   ||||+++++--- SYNCSELx - Trigger source is the same module.
   * ||||   |||+-------- OCTRIS   - Peripheral connected to pin.
   * ||||   ||+--------- TRIGSTAT - Timer source has not been triggered.
   * ||||   |+---------- OCTRIG   - Output Compare synchronized with SYNCSELx.
   * ||||   +----------- OC32     - Cascade module operation disabled.
   * |||+--------------- OCINV    - Output Compare result is not inverted.
   * ||+---------------- FLTTRIEN - pin I/O unaffected by a fault.
   * |+----------------- FLTOUT   - PWM output driven low on a fault.
   * +------------------ FLTMD    - fault mode maintained.
   */
  OC5CON2 = 0x001F;

  /*
   * Set the system timer as the clock source.
   *
   * MSB
   * xx0111xx0xx00110
   *   ||||  |  |||||
   *   ||||  |  ||+++--- OCM      - Edge-aligned PWM mode.
   *   ||||  |  |+------ TRIGMODE - TRIGSTAT cleared by software.
   *   ||||  |  +------- OCFLT0   - No PWM fault condition occurred.
   *   ||||  +---------- ENFLT0   - Fault 0 input disabled.
   *   |+++------------- OCTSEL   - Output Compare Timer is System Clock
   *   +---------------- OCSIDL   - Output Compare stops on idle.
   */
  OC5CON1 = 0x1C06;

  /* Reserve ADC ownership only after all ISR-visible state is ready. */
  IFS0bits.AD1IF = OFF;
  IEC0bits.AD1IE = ON;

  /* Turn ADC on. */
  AD1CON1bits.ADON = ON;
}

void smps_stop(void) {
  /* Release the pad before peripheral/latch changes (DS39897C 10.1).
   * Also safe at startup, when no SMPS session has been started. */
  BP_AUX1_DIR = INPUT;
  /* Disable ADC interrupts. */
  IEC0bits.AD1IE = OFF;

  /* Turn the ADC off before releasing auto-sampling state. */
  AD1CON1bits.ADON = OFF;

  /* Disable auto sampling. */
  AD1CON1bits.ASAM = OFF;
  IFS0bits.AD1IF = OFF;

  /* Set 0% as the PWM duty cycle. */
  OC5R = 0;

  /* Set 0Hz as the PWM period. */
  OC5RS = 0;

  /*
   * Remove module synchronization source.
   *
   * MSB
   * 0000xxx000000000
   * ||||   |||||||||
   * ||||   ||||+++++--- SYNCSELx - Not synchronized with any other module.
   * ||||   |||+-------- OCTRIS   - Peripheral connected to pin.
   * ||||   ||+--------- TRIGSTAT - Timer source has not been triggered.
   * ||||   |+---------- OCTRIG   - Output Compare synchronized with SYNCSELx.
   * ||||   +----------- OC32     - Cascade module operation disabled.
   * |||+--------------- OCINV    - Output Compare result is not inverted.
   * ||+---------------- FLTTRIEN - pin I/O unaffected by a fault.
   * |+----------------- FLTOUT   - PWM output driven low on a fault.
   * +------------------ FLTMD    - fault mode maintained.
   */
  OC5CON2 = 0;

  /*
   * Disable the Output Compare channel.
   *
   * MSB
   * xx0000xx0xx00000
   *   ||||  |  |||||
   *   ||||  |  ||+++--- OCM      - Output Compare channel disabled.
   *   ||||  |  |+------ TRIGMODE - TRIGSTAT cleared by software.
   *   ||||  |  +------- OCFLT0   - No PWM fault condition occurred.
   *   ||||  +---------- ENFLT0   - Fault 0 input disabled.
   *   |+++------------- OCTSEL   - Output Compare Timer is Timer #2.
   *   +---------------- OCSIDL   - Output Compare stops on idle.
   */
  OC5CON1 = 0;

  /* Free the AUX pin from the Output Comparator unit #5. */
  BP_AUX1_RPOUT = NULL_IO;
  BP_AUX1_LAT = LOW;
}

void smps_adc(void) {
  const uint16_t measurement = smps_state.voltage_reading;

  /* Writes the last reading to the serial port. */

  user_serial_transmit_character(measurement >> 8);
  user_serial_transmit_character(measurement);
}

void __attribute__((interrupt, no_auto_psv)) _ADC1Interrupt() {
  uint16_t measurement;

  /* Clear ADC interrupt flag. */
  IFS0bits.AD1IF = OFF;

  /* Read data from the ADC. */
  measurement = ADC1BUF0;
  smps_state.voltage_reading = measurement;

  /* Turn PWM off if it goes out of spec. */
  OC5R = (measurement > smps_state.voltage_out) ? 0 : smps_state.pwm_duty_cycle;
}

#endif /* BUSPIRATEV4 */

#endif /* BP_ENABLE_SMPS_SUPPORT */
