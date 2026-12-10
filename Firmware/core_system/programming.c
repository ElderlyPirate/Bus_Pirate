/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0. See
 * ../../LICENSES/Apache-2.0.txt and ../../NOTICE for terms and provenance.
 */

#include "base.h"
#include "core.h"
#include "programming.h"

extern bus_pirate_configuration_t bus_pirate_configuration;
static uint32_t serial;
static bp_program_lease_t active;
static uint16_t claimed_pins, claimed_resources;
static bp_pin_config_t safe_pins;
static bp_program_abort_fn abort_handler;
static void *abort_context;
static bp_critical_t *critical;
static bool notifying;

bool bp_program_foreground(void) {
  return SRbits.IPL == 0 && DISICNT == 0 && !critical;
}

bool bp_program_clock_ready(void) {
  return T1CONbits.TON && T1CONbits.TCKPS == 1 && !T1CONbits.TCS &&
         PR1 == 0xffffu && IEC0bits.T1IE;
}

static uint16_t allowed_pins(void) {
#ifdef BUSPIRATEV4
  return MOSI | CLK | MISO | CS | AUX0 | AUX1 | AUX2;
#else
  return MOSI | CLK | MISO | CS | AUX;
#endif
}

static void detach(uint16_t pins) {
  if (pins & MOSI) BP_MOSI_RPOUT = NULL_IO;
  if (pins & CLK) BP_CLK_RPOUT = NULL_IO;
  if (pins & MISO) BP_MISO_RPOUT = NULL_IO;
  if (pins & CS) BP_CS_RPOUT = NULL_IO;
  if (pins & AUX) BP_AUX_RPOUT = NULL_IO;
#ifdef BUSPIRATEV4
  if (pins & AUX1) BP_AUX1_RPOUT = NULL_IO;
  if (pins & AUX2) BP_AUX2_RPOUT = NULL_IO;
#endif
}

static void stop_resources(uint16_t resources) {
  if (resources & BP_RES_UART2) {
    IEC1bits.U2RXIE = OFF; IEC1bits.U2TXIE = OFF;
    IEC4bits.U2ERIE = OFF;
    U2STAbits.UTXBRK = OFF; U2STAbits.UTXEN = OFF;
    U2MODEbits.UARTEN = OFF;
    IFS1bits.U2RXIF = OFF; IFS1bits.U2TXIF = OFF;
    IFS4bits.U2ERIF = OFF;
  }
  if (resources & BP_RES_SPI1) {
    IEC0bits.SPI1IE = OFF; SPI1STATbits.SPIEN = OFF;
    IFS0bits.SPI1IF = OFF;
  }
  if (resources & BP_RES_I2C) {
#ifdef BUSPIRATEV4
    IEC5bits.MI2C3IE = OFF;
    IEC5bits.SI2C3IE = OFF;
    I2C3CONbits.I2CEN = OFF;
    IFS5bits.MI2C3IF = OFF;
    IFS5bits.SI2C3IF = OFF;
    BPV4_HWI2CPINS_SETUP();
#else
    IEC1bits.MI2C1IE = OFF;
    IEC1bits.SI2C1IE = OFF;
    I2C1CONbits.I2CEN = OFF;
    IFS1bits.MI2C1IF = OFF;
    IFS1bits.SI2C1IF = OFF;
#endif
  }
  if (resources & BP_RES_TIMER23) {
    IEC0bits.T2IE = OFF; IEC0bits.T3IE = OFF;
    T2CONbits.TON = OFF; T3CONbits.TON = OFF;
    IFS0bits.T2IF = OFF; IFS0bits.T3IF = OFF;
  }
  if (resources & BP_RES_TIMER45) {
    IEC1bits.T4IE = OFF; IEC1bits.T5IE = OFF;
    T4CONbits.TON = OFF; T5CONbits.TON = OFF;
    IFS1bits.T4IF = OFF; IFS1bits.T5IF = OFF;
  }
  if (resources & BP_RES_OC5) {
    IEC2bits.OC5IE = OFF;
#ifdef BUSPIRATEV4
    OC5CON1 = 0; OC5CON2 = 0;
#else
    OC5CON = 0;
#endif
    IFS2bits.OC5IF = OFF;
  }
  if (resources & BP_RES_ADC) {
    IEC0bits.AD1IE = OFF; AD1CON1bits.ADON = OFF;
    AD1CON1bits.ASAM = OFF;
    IFS0bits.AD1IF = OFF;
  }
  if (resources & BP_RES_PULLUPS) {
    bp_disable_pullup();
#ifdef BUSPIRATEV4
    bp_disable_3v3_pullup();
#endif
  }
  if (resources & BP_RES_POWER) bp_disable_voltage_regulator();
}

static bool valid_state(uint16_t pins, const bp_pin_config_t *state) {
  return state && !((state->outputs | state->high | state->open_drain) & ~pins);
}

static void pin_state(uint16_t pins, const bp_pin_config_t *state) {
  /* The output driver must be released before changing peripheral/latch/ODC
   * ownership. GPIO high/low intent is never derived from loaded PORT levels. */
  IODIR |= pins;
  detach(pins);
  IOLAT = (IOLAT & ~pins) | state->high;
#ifdef BUSPIRATEV4
  ODCD = (ODCD & ~pins) | state->open_drain;
#else
  ODCB = (ODCB & ~pins) | state->open_drain;
#endif
  IODIR = (IODIR & ~pins) | (pins & ~state->outputs);
}

bool bp_program_claim(uint16_t pins, uint16_t resources,
                      const bp_pin_config_t *safe, bp_program_abort_fn abort,
                      void *context, bp_program_lease_t *lease) {
  if (!bp_program_foreground() || notifying || active.id || !lease || !abort ||
      (pins & ~allowed_pins()) || (resources & ~1023u) || !(pins | resources) ||
      !valid_state(pins, safe) || bus_pirate_configuration.bus_mode != BP_HIZ ||
      !bp_adc_foreground_available()) return false;
  if ((resources & BP_RES_POWER) && (safe->outputs & safe->high & ~safe->open_drain)) return false;
  if ((resources & (BP_RES_UART2 | BP_RES_SPI1)) &&
      (pins & (MOSI | MISO)) != (MOSI | MISO)) return false;
  if ((resources & (BP_RES_SPI1 | BP_RES_I2C)) &&
      (pins & (MOSI | CLK)) != (MOSI | CLK)) return false;
  /* Never expose a stale output while taking over a dormant legacy resource. */
  IODIR |= pins;
  stop_resources(resources);
  claimed_pins = pins; claimed_resources = resources; safe_pins = *safe;
  abort_handler = abort; abort_context = context;
  if (++serial == 0) ++serial;
  active.id = serial; *lease = active;
  pin_state(pins, safe);
  return true;
}

bool bp_program_valid(bp_program_lease_t lease) {
  return lease.id && lease.id == active.id;
}

bool bp_program_active(void) { return active.id != 0; }

bool bp_program_has(bp_program_lease_t lease, uint16_t resources) {
  return bp_program_valid(lease) && (claimed_resources & resources) == resources;
}

bool bp_program_prepare(bp_program_lease_t lease, const bp_pin_config_t *state) {
  if (!bp_program_foreground() || critical || !bp_program_valid(lease) ||
      !valid_state(claimed_pins, state)) return false;
  if ((claimed_resources & BP_RES_POWER) && (state->outputs & state->high & ~state->open_drain)) return false;
  IODIR |= claimed_pins;
  stop_resources(claimed_resources);
  pin_state(claimed_pins, state);
  return true;
}

bool bp_program_prepare_pins(bp_program_lease_t lease, uint16_t pins, const bp_pin_config_t *state) {
  if (!bp_program_foreground() || !bp_program_valid(lease) || !pins ||
      (pins & ~claimed_pins) || !valid_state(pins, state)) return false;
  pin_state(pins, state);
  return true;
}

bool bp_program_abort(bp_abort_reason_t reason) {
  bp_program_abort_fn handler;
  void *context;
  if (!bp_program_foreground() || critical) return false;
  if (!active.id) return true;
  handler = abort_handler; context = abort_context;
  active.id = 0;
  IODIR |= claimed_pins;
  stop_resources(claimed_resources);
  pin_state(claimed_pins, &safe_pins);
  claimed_pins = claimed_resources = 0;
  abort_handler = 0; abort_context = 0;
  notifying = true;
  handler(reason, context);
  notifying = false;
  return true;
}

bool bp_program_release(bp_program_lease_t lease) {
  if (!bp_program_foreground() || critical || !bp_program_valid(lease)) return false;
  bp_program_abort(BP_ABORT_RELEASE);
  return true;
}

uint8_t *bp_program_buffer(bp_program_lease_t lease, uint16_t *length) {
  if (!length || !bp_program_valid(lease) || !(claimed_resources & BP_RES_BUFFER)) return 0;
  *length = BP_TERMINAL_BUFFER_SIZE;
  return bus_pirate_configuration.terminal_input;
}

bool bp_program_critical_enter(bp_program_lease_t lease, bp_critical_t *window,
                               uint16_t budget_us) {
  if (!bp_program_foreground() || critical || !bp_program_valid(lease) || !window ||
      !budget_us || budget_us > BP_PROGRAM_CRITICAL_MAX_US || !bp_program_clock_ready()) return false;
  __builtin_disi(0x3FFF);
  DISICNT = budget_us * (FCY / 1000000UL);
  window->saved_ipl = SRbits.IPL;
  window->lease_id = lease.id; window->start_ticks = TMR1;
  window->budget_ticks = budget_us * 2u;
  critical = window;
  return true;
}

uint16_t bp_program_critical_remaining(const bp_critical_t *window) {
  uint16_t elapsed, cpu_remaining, timer_remaining;
  if (!window || critical != window || window->lease_id != active.id) return 0;
  cpu_remaining = DISICNT / (FCY / 1000000UL);
  elapsed = (uint16_t)(TMR1 - window->start_ticks);
  timer_remaining = elapsed >= window->budget_ticks ? 0 : (window->budget_ticks - elapsed) / 2u;
  return cpu_remaining < timer_remaining ? cpu_remaining : timer_remaining;
}

bool bp_program_critical_leave(bp_critical_t *window) {
  bool within;
  if (!window || critical != window || SRbits.IPL != window->saved_ipl) return false;
  within = DISICNT && (uint16_t)(TMR1 - window->start_ticks) <= window->budget_ticks;
  critical = 0;
  __builtin_disi(0);
  window->lease_id = 0;
  if (!within) bp_program_abort(BP_ABORT_CRITICAL_OVERRUN);
  return within;
}
