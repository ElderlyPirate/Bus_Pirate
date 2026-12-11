/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0. See
 * ../../LICENSES/Apache-2.0.txt and ../../NOTICE for terms and provenance.
 */

#ifndef BP_PROGRAMMING_H
#define BP_PROGRAMMING_H

#include <stdbool.h>
#include <stdint.h>

/* Exclusive foreground lease. Timer1, USB and the BP's own ICSP pins are never
 * leasable. Legacy modes must be left through their normal cleanup first. */
typedef struct { uint32_t id; } bp_program_lease_t;
enum {
  BP_RES_UART2 = 1u, BP_RES_SPI1 = 2u, BP_RES_I2C = 4u,
  BP_RES_TIMER23 = 8u, BP_RES_TIMER45 = 16u, BP_RES_OC5 = 32u,
  BP_RES_ADC = 64u, BP_RES_BUFFER = 128u,
  BP_RES_PULLUPS = 256u, BP_RES_POWER = 512u
};
typedef enum {
  BP_ABORT_RELEASE, BP_ABORT_BOARD_RESET, BP_ABORT_USB_RESET,
  BP_ABORT_USB_DECONFIGURED, BP_ABORT_USB_RECONFIGURED,
  BP_ABORT_CONTROL_FAILED, BP_ABORT_CRITICAL_OVERRUN
} bp_abort_reason_t;
typedef struct {
  uint16_t outputs; /* Other leased pins are inputs. */
  uint16_t high;    /* Explicit safe output latch intent, not PORT readback. */
  uint16_t open_drain;
} bp_pin_config_t;
typedef void (*bp_program_abort_fn)(bp_abort_reason_t reason, void *context);

/* Foreground/IPL0 only; returns false without mutation on invalid/conflicting
 * claims. The safe policy is mandatory, including for a buffer-only lease.
 * Claim quiesces just the requested resources/pins. Abort invalidates the lease,
 * stops those peripherals, detaches PPS, applies the safe policy, then notifies
 * the owner in foreground. The callback must not block or reconfigure pins.
 * VPP/power switches need external fail-safe bias and must be leased pins.
 * PULLUPS includes V4 VPU selection; POWER includes the switched regulator.
 * These resources are turned OFF on claim, full prepare and abort, only when
 * explicitly leased. With POWER, safe/full-prepare push-pull HIGH outputs are rejected to
 * avoid back-powering an unpowered target. The owner must manage run-state
 * electrical compatibility, including external supplies and pull-up voltage.
 * Callback/context must remain alive through release/abort notification. */
bool bp_program_claim(uint16_t pins, uint16_t resources,
                      const bp_pin_config_t *safe, bp_program_abort_fn abort,
                      void *context, bp_program_lease_t *lease);
bool bp_program_valid(bp_program_lease_t lease);
bool bp_program_active(void);
bool bp_program_prepare(bp_program_lease_t lease, const bp_pin_config_t *state);
/* Prepare only a leased GPIO subset (e.g. reset/boot pins), leaving unrelated
 * UART/SPI pins and peripherals running. The subset is released/detached first;
 * callers changing peripheral DATA pins must stop that peripheral themselves. */
bool bp_program_prepare_pins(bp_program_lease_t lease, uint16_t pins, const bp_pin_config_t *state);
bool bp_program_release(bp_program_lease_t lease);
bool bp_program_abort(bp_abort_reason_t reason);
bool bp_program_has(bp_program_lease_t lease, uint16_t resources);
uint8_t *bp_program_buffer(bp_program_lease_t lease, uint16_t *length);

/* At most 1000 us with priority 1..6 interrupts deferred, including USB. Never
 * call CDC, callbacks, variable-duration waits or host I/O inside this window.
 * The budget starts INSIDE enter (setup/return consume it); a 1-us budget may
 * have expired before return. DISICNT expires in hardware even if the caller
 * misses its budget. Loading it adds a fixed two-instruction bootstrap interval
 * to the masking bound in the XC16 builds. Priority-7
 * interrupts/traps are NOT masked. Check remaining and always leave. Leave
 * restores interrupt service, revokes the lease to its safe policy on overrun, and
 * reports false. Nesting, ISR entry, DISI and a stopped Timer1 are rejected.
 * The absolute Timer1 masked-service bound remains <32768 us. Timer1 must keep
 * running at FCY/8 with PR1=FFFF and T1IE enabled; owners may not alter this shared clock. DISI
 * expiration restores IRQ service, NOT safe pins: always leave, then service
 * CDC promptly. No software API can make pins safe after a wedged/powered-off
 * CPU; external fail-safe circuitry remains mandatory. The window must remain
 * alive and unmodified through leave. This is NOT a UART-safe blackout budget:
 * the owner must also ensure target silence or enough RX FIFO/latency margin.
 * Four 8N1 bytes at 1 Mbaud take only 40 us; a 1000-us mask can lose UART data
 * even though it meets the CPU/Timer1 bound. A finite RX ring cannot cover
 * unbounded host backpressure; pacing/error recovery remain owner contracts. */
#define BP_PROGRAM_CRITICAL_MAX_US 1000u
typedef struct {
  uint32_t lease_id;
  uint16_t start_ticks, budget_ticks, saved_ipl;
} bp_critical_t;
bool bp_program_critical_enter(bp_program_lease_t lease, bp_critical_t *window,
                               uint16_t budget_us);
uint16_t bp_program_critical_remaining(const bp_critical_t *window);
bool bp_program_critical_leave(bp_critical_t *window);
bool bp_program_foreground(void);
bool bp_program_clock_ready(void);

#endif
