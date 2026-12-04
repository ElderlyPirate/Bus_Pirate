/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0. See
 * ../../LICENSES/Apache-2.0.txt and ../../NOTICE for terms and provenance.
 */

#include "configuration.h"
#ifdef BUSPIRATEV4
#include "base.h"
#include "uart2.h"
#include "uart_programming.h"

/* Reset/boot are active-low, open-drain CS/CLK. Released safe state is input;
 * target pull-ups, I/O voltage and reset/boot interpretation belong to the
 * selected target fixture, never to USB's logical DTR/RTS definitions. */
static struct {
  bp_program_lease_t lease;
  uint32_t session, quiet_since, blocked_since;
  uint32_t rx_batch_started;
  uint32_t tx_stage_started;
  uart_bridge_options_t options;
  uart_bridge_status_t status;
  uint8_t host_pending, target_pending, host_offset, target_offset;
  bool tx_busy, control_waiting, configured;
  bool batch_rx;
  bool tx_staging;
  bool fence_pending, fence_done, blocked;
  BYTE host_bytes[128], target_bytes[64];
  uint16_t last_tx_progress;
  cdc_tx_fence_t fence;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  uint32_t measurement_sent;
  bool measurement_boot_requested;
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  bool qualification_control;
  bool qualification_probe;
  uint16_t qualification_last_service;
  uint8_t qualification_host_reads;
  uint16_t qualification_host_counts[8],qualification_host_ticks[8];
  uint16_t qualification_host_ages[8];
  uint16_t qualification_last_end;
#endif
  uart_bridge_measurement_metrics_t metrics;
#endif
} bridge;

static bool bridge_rx_pending(void) {
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  if (bridge.options.measurement_tx_only) return false;
#endif
  return uart2_rx_ready();
}

static bool bridge_rx_idle(void) {
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  if (bridge.options.measurement_tx_only) {
    uart2_measurement_rx_retire();
    return true;
  }
#endif
  return uart2_rx_idle();
}

static uint32_t elapsed(uint32_t since) {
  return (bp_timer_microseconds() - since) & 0x7fffffffUL;
}

static bool bridge_foreground(void) {
  return bp_program_foreground() && TestGlobalUsbInterruptEnable() && !usb_handler_active;
}

static void bridge_aborted(bp_abort_reason_t reason, void *context) {
  (void)context;
  bridge.status.active = false;
  bridge.status.break_active = false;
  bridge.status.abort_reason = reason;
  bridge.host_pending = bridge.target_pending = bridge.tx_busy = false;
  bridge.control_waiting = bridge.fence_pending = bridge.fence_done = false;
  bridge.configured = false;
  uart2_retire();
}

static cdc_io_status_t bridge_fail(uart_bridge_error_t error) {
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  bridge.metrics.staged_at_abort = bridge.target_pending;
  bridge.metrics.rx_pending_at_abort = uart2_rx_pending();
#endif
  bridge.status.error = error;
  bp_program_abort(BP_ABORT_CONTROL_FAILED);
  cdc_foreground_service();
  return CDC_IO_CANCELLED;
}

static cdc_io_status_t bridge_apply(cdc_control_kind_t kind,
                                  const cdc_control_state_t *state,
                                  const cdc_uart_capability_t *cap,
                                  void *context) {
  bp_pin_config_t controls = {CS | CLK, 0, CS | CLK};
  uint8_t parity;
  (void)context;
  if (!cap || !bridge.status.active || !bp_program_valid(bridge.lease))
    return CDC_IO_CANCELLED;
  bridge.control_waiting = true;
  if (bridge.host_pending || bridge.target_pending || bridge.tx_busy ||
      (bridge.configured && (!uart2_tx_complete() || !bridge_rx_idle())) || !bridge.fence_done ||
      elapsed(bridge.quiet_since) < bridge.options.turnaround_us)
    return CDC_IO_PENDING;

  if (kind == CDC_CONTROL_SYNC || kind == CDC_CONTROL_LINE) {
    /* Core's immutable per-event plan is authoritative; never re-solve the
     * newest accepted coding or change format before the drain barrier. */
    parity = cap->profile.parity == 1 ? UART2_8_O :
             cap->profile.parity == 2 ? UART2_8_E : UART2_8_N;
    uart2_set_single_wire(bridge.options.single_wire);
    uart2_setup_plan(&cap->baud, bridge.options.open_drain, false,
                     parity, cap->profile.stop_bits == 2);
    uart2_enable();
    uart2_set_streaming_rx(!bridge.options.single_wire && cap->profile.requested_baud >= 500000UL);
    bridge.batch_rx = cap->profile.requested_baud >= 500000UL;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    if ((bridge.batch_rx || bridge.options.single_wire) && !bridge.options.measurement_tx_only) {
#else
    if (bridge.batch_rx || bridge.options.single_wire) {
#endif
      uint32_t bits = 1u + 8u + (cap->profile.parity ? 1u : 0u) +
                      (cap->profile.stop_bits == 2 ? 2u : 1u);
      uint16_t period=(uint16_t)(cap->baud.divisor * bits / 4u);
      /* HD needs the echo/idle-retirement path too:2.4 characters leaves
       * instruction runway while three RX/four TX slots exceed the wire rate. */
      if (bridge.options.single_wire) uart2_set_half_duplex_service((uint16_t)((uint32_t)period*6u/5u));
      else uart2_set_duplex_service(period);
    }
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    if (bridge.options.measurement_tx_only) uart2_measurement_rx_retire();
    ++bridge.metrics.configuration_epoch;
#endif
    bridge.status.overruns = uart2_rx_overrun_count();
    bridge.last_tx_progress = uart2_tx_progress_count();
    bridge.configured = true;
  }
  if (kind == CDC_CONTROL_SYNC || kind == CDC_CONTROL_LINES) {
    if (!(state->lines & 1)) controls.high |= CS;
    if (!(state->lines & 2)) controls.high |= CLK;
    if (!bp_program_prepare_pins(bridge.lease, CS | CLK, &controls))
      return CDC_IO_INVALID;
  }
  if (kind == CDC_CONTROL_SYNC || kind == CDC_CONTROL_BREAK) {
    uart2_set_break(state->break_ms != 0);
    bridge.status.break_active = state->break_ms != 0;
  }
  bridge.control_waiting = bridge.fence_done = false;
  return CDC_IO_OK;
}

cdc_io_status_t uart_bridge_begin(const uart_bridge_options_t *options,
                                const cdc_uart_profile_t *profiles, BYTE count) {
  const bp_pin_config_t safe = {0, CS | CLK, CS | CLK};
  cdc_owner_t owner;
  cdc_io_status_t result;
  uint16_t resources = BP_RES_UART2;
  if (!bridge_foreground()) return CDC_IO_CONTEXT;
  if (!options || !profiles || !count || count > CDC_UART_MAX_PROFILES ||
      options->turnaround_us > 60000u) return CDC_IO_INVALID;
  if (bridge.status.active || bp_program_active()) return CDC_IO_BUSY;
  memset(&bridge, 0, sizeof(bridge));
  bridge.options = *options;
  bridge.options.open_drain |= options->single_wire;
  bridge.session = usb_session_generation();
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  if (!options->measurement_tx_only)
#endif
    resources |= BP_RES_TIMER23;
  if (!bp_program_claim(MOSI | MISO | CS | CLK, resources, &safe,
                        bridge_aborted, 0, &bridge.lease)) return CDC_IO_BUSY;
  uart2_disable();
  owner.lease = bridge.lease;
  owner.profiles = profiles;
  owner.profile_count = count;
  owner.break_supported = true;
  owner.apply = bridge_apply;
  owner.context = 0;
  result = cdc_owner_attach(&owner);
  if (result != CDC_IO_OK) {
    bp_program_release(bridge.lease);
    return result;
  }
  bridge.quiet_since = bp_timer_microseconds();
  bridge.status.active = true;
  bridge.status.overruns = uart2_rx_overrun_count();
  /* The caller owns the personality's vendor mux and BREAK-capable ACM
   * descriptor. This API never replaces a different personality's handler. */
  return CDC_IO_OK;
}

static cdc_io_status_t bridge_service_rx(uint32_t now) {
  cdc_io_status_t result;
  uint16_t count;
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  uint16_t phase_tick;
#endif
  if (!bridge.target_pending) bridge.target_offset = 0;
  if (!bridge.target_offset && bridge.target_pending < sizeof(bridge.target_bytes)) {
    uint8_t flags = 0;
    uint16_t newly_received = 0;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    if (!bridge.options.measurement_tx_only)
#endif
    {
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
      phase_tick=TMR1;
#endif
      newly_received=uart2_rx_try_read(bridge.target_bytes+bridge.target_pending,
                          sizeof(bridge.target_bytes)-bridge.target_pending,&flags);
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
      if (bridge.qualification_probe) {
        uint16_t duration=(uint16_t)(TMR1-phase_tick);
        if (duration>bridge.metrics.max_rx_copy_ticks) bridge.metrics.max_rx_copy_ticks=duration;
      }
#endif
      if (newly_received && !bridge.target_pending) bridge.rx_batch_started=now;
      bridge.target_pending+=(uint8_t)newly_received;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
      bridge.metrics.received_words+=newly_received;
      if (flags & UART2_RX_FLAG_PARITY) ++bridge.metrics.parity_errors;
      if (flags & UART2_RX_FLAG_FRAMING) ++bridge.metrics.framing_errors;
#endif
      if (flags & UART2_RX_FLAG_PARITY) return bridge_fail(UART_BRIDGE_PARITY);
      if (flags & UART2_RX_FLAG_FRAMING) return bridge_fail(UART_BRIDGE_FRAMING);
      if (bridge.target_pending) bridge.fence_done=false;
    }
    if (newly_received) bridge.quiet_since=bp_timer_microseconds();
  }
  if (bridge.target_pending && (!bridge.batch_rx || bridge.target_pending>=32 ||
      bridge.target_offset || bridge.control_waiting || ((now-bridge.rx_batch_started)&0x7fffffffUL)>=500UL)) {
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
    uint16_t tick=TMR1;
#endif
    result=cdc_tx_try_write(bridge.session,bridge.target_bytes+bridge.target_offset,bridge.target_pending,&count);
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
    if (bridge.qualification_probe) {
      uint16_t duration=(uint16_t)(TMR1-tick);
      ++bridge.metrics.cdc_tx_calls;
      if (!count) {
        ++bridge.metrics.cdc_tx_zero;
        if (result==CDC_IO_BUSY) ++bridge.metrics.cdc_tx_busy;
        if (!getInReady()) ++bridge.metrics.cdc_in_owned;
      }
      if (duration>bridge.metrics.max_cdc_tx_ticks) bridge.metrics.max_cdc_tx_ticks=duration;
    }
#endif
    bridge.target_offset+=count;bridge.target_pending-=count;
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    bridge.metrics.forwarded_bytes+=count;
#endif
    if (result!=CDC_IO_OK && result!=CDC_IO_PENDING && result!=CDC_IO_BUSY) return bridge_fail(UART_BRIDGE_USB);
  }
  return CDC_IO_OK;
}

cdc_io_status_t uart_bridge_service(void) {
  cdc_io_status_t result;
  uint16_t count, overruns;
  uint32_t now;
  bool rx_urgent;
  bool progress = false;
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  uint16_t phase_tick = 0;
#endif
#if defined(BP_UART_OWNER_MEASUREMENT_ONLY) && !defined(BP_UART_OWNER_QUALIFICATION_ONLY)
  uint32_t service_started = bp_timer_microseconds();
#endif
  if (!bridge_foreground()) return CDC_IO_CONTEXT;
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  if (bridge.qualification_probe) {
    uint16_t tick = TMR1;
    uint16_t gap = (uint16_t)(tick - bridge.qualification_last_service);
    uint16_t pending = uart2_rx_pending();
    uint16_t outside = (uint16_t)(tick - bridge.qualification_last_end);
    bridge.qualification_last_service = tick;
    ++bridge.metrics.service_calls;
    if (gap > bridge.metrics.max_service_gap_ticks) bridge.metrics.max_service_gap_ticks = gap;
    if (pending > bridge.metrics.rx_high_water) bridge.metrics.rx_high_water = pending;
    if (bridge.target_pending > bridge.metrics.staged_high_water) bridge.metrics.staged_high_water = bridge.target_pending;
    if (outside > bridge.metrics.max_outside_ticks) bridge.metrics.max_outside_ticks = outside;
    phase_tick = tick;
  }
#endif
  cdc_foreground_service();
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  if (bridge.qualification_probe) {
    uint16_t duration = (uint16_t)(TMR1-phase_tick);
    if (duration > bridge.metrics.max_core_ticks) bridge.metrics.max_core_ticks = duration;
  }
#endif
  now = bp_timer_microseconds();
  if (!bridge.status.active) return CDC_IO_CANCELLED;
  if (bridge.session != usb_session_generation() || !bp_program_valid(bridge.lease))
    return bridge_fail(UART_BRIDGE_USB);
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
  if (bridge.options.measurement_tx_only) uart2_measurement_rx_retire();
#endif
  overruns = uart2_rx_overrun_count();
  if (overruns != bridge.status.overruns) {
    bridge.status.overruns = overruns;
    return bridge_fail(UART_BRIDGE_OVERRUN);
  }
  if (bridge.tx_busy && uart2_tx_complete()) {
    bridge.tx_busy = false;
    bridge.quiet_since = bp_timer_microseconds();
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    if (bridge.measurement_sent && !(bridge.measurement_sent & 4095UL))
      bridge.metrics.burst_completed_us = bridge.quiet_since;
#endif
    progress = true;
  }
  if (uart2_tx_fault()) return bridge_fail(UART_BRIDGE_ECHO);
  {
    uint16_t transferred = uart2_tx_progress_count();
    if (transferred != bridge.last_tx_progress) {
      bridge.last_tx_progress = transferred;
      progress = true;
    }
  }
  result=bridge_service_rx(now);
  if (result!=CDC_IO_OK) return result;
  if (bridge.control_waiting && !bridge.target_pending && !bridge_rx_pending()) {
    if (!bridge.fence_pending && !bridge.fence_done) {
      result = cdc_tx_fence_begin(&bridge.fence);
      if (result == CDC_IO_OK) bridge.fence_pending = true;
      else if (result != CDC_IO_BUSY) return bridge_fail(UART_BRIDGE_USB);
    }
  }
  if (bridge.fence_pending) {
    result = cdc_tx_fence_poll(&bridge.fence);
    if (result == CDC_IO_OK) {
      bridge.fence_pending = false;
      bridge.fence_done = !bridge.target_pending && !bridge_rx_pending();
    } else if (result != CDC_IO_PENDING) return bridge_fail(UART_BRIDGE_USB);
  }
  /* configured is published only by a successful hardware callback. The
   * checked RX API services session/control changes and limits this batch to
   * the old-format OUT boundary; no per-byte status/capability scan is needed. */
  /* Do not hold a completed OUT packet behind the current UART enqueue.
   * Two bounded CDC packets can be staged independently of the UART ring.
   * The public readiness hint never replaces checked payload/session I/O. */
  rx_urgent = bridge.batch_rx && uart2_rx_pending() >= 64 && uart2_tx_free() < 128;
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  if (rx_urgent) ++bridge.metrics.rx_priority_skips;
#endif
  if (bridge.configured && bridge.host_pending < sizeof(bridge.host_bytes) && !rx_urgent &&
      (cdc_Out_len || getOutReady())
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
      && !bridge.qualification_control
#endif
      ) {
    uint8_t write_offset = (uint8_t)((bridge.host_offset + bridge.host_pending) & 127);
    uint16_t space = sizeof(bridge.host_bytes) - bridge.host_pending;
    if (space > sizeof(bridge.host_bytes) - write_offset) space = sizeof(bridge.host_bytes) - write_offset;
    if (space > 64) space = 64;
#if defined(BP_UART_OWNER_MEASUREMENT_ONLY) && !defined(BP_UART_OWNER_QUALIFICATION_ONLY)
    uint32_t started = bp_timer_microseconds();
    uint32_t duration;
    ++bridge.metrics.read_calls;
#endif
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
    phase_tick=TMR1;
#endif
    result = cdc_rx_try_read(bridge.session, bridge.host_bytes + write_offset, space, &count);
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
    if (count && bridge.qualification_host_reads<8) {
      uint8_t n=bridge.qualification_host_reads++;
      bridge.qualification_host_counts[n]=count;bridge.qualification_host_ticks[n]=TMR1;
      bridge.qualification_host_ages[n]=(uint16_t)elapsed(now);
    }
    if (bridge.qualification_probe) {
      uint16_t duration=(uint16_t)(TMR1-phase_tick);
      if (duration > bridge.metrics.max_cdc_rx_ticks) bridge.metrics.max_cdc_rx_ticks = duration;
    }
#endif
#if defined(BP_UART_OWNER_MEASUREMENT_ONLY) && !defined(BP_UART_OWNER_QUALIFICATION_ONLY)
    duration = elapsed(started);
    if (duration > bridge.metrics.max_read_us)
      bridge.metrics.max_read_us = duration > 65535UL ? 65535u : (uint16_t)duration;
#endif
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
    ++bridge.metrics.read_calls;
    if (!count) {
      ++bridge.metrics.out_zero;
      if (uart2_tx_free()==255 && uart2_tx_complete()) ++bridge.metrics.out_zero_idle;
    }
#endif
    /* Lab-only control at a completed burst boundary, never a production raw
     * escape. A payload byte or a command during pending TX cannot reset us. */
    if (bridge.options.measurement_tx_only && result == CDC_IO_OK && count == 1 &&
        bridge.host_bytes[write_offset] == '$' && !bridge.host_pending && !(bridge.measurement_sent & 4095UL) &&
        !bridge.tx_busy && uart2_tx_complete()) {
      bridge.measurement_boot_requested = true;
      return CDC_IO_OK;
    }
    if (count) { ++bridge.metrics.read_batches; bridge.metrics.read_bytes += count; }
#endif
    if (result == CDC_IO_OK && count) {
      /* Do not deadlock a STOP BREAK ordered behind host payload, or silently
       * transmit that payload later. Sending during BREAK is a protocol fault. */
      if (bridge.status.break_active) return bridge_fail(UART_BRIDGE_BREAK_DATA);
      if (bridge.options.single_wire && !bridge.tx_busy && !bridge.host_pending) {
        bridge.tx_staging=true;bridge.tx_stage_started=bp_timer_microseconds();
      }
      bridge.host_pending += (uint8_t)count;
    }
    else if (result != CDC_IO_PENDING && result != CDC_IO_BUSY)
      return bridge_fail(UART_BRIDGE_USB);
  }
  /* At HD run start gather two host packets before consuming them. A short
   * burst starts after a bounded2ms hold; an active run never waits here.
   * This absorbs USB packet handoff jitter without a per-byte delay. */
  if (bridge.tx_staging && (bridge.host_pending==sizeof(bridge.host_bytes) ||
      elapsed(bridge.tx_stage_started)>=2000UL)) bridge.tx_staging=false;
  if (bridge.host_pending && !bridge.tx_staging && !rx_urgent && (!bridge.batch_rx ||
      uart2_tx_free() >= (bridge.host_pending < 32 ? bridge.host_pending : 32))) {
    uint16_t amount = bridge.host_pending;
    if (!bridge.options.single_wire && amount > sizeof(bridge.host_bytes) - bridge.host_offset)
      amount = sizeof(bridge.host_bytes) - bridge.host_offset;
    {
      uint16_t quantum = bridge.batch_rx && uart2_tx_free()<128 ? 32 : 64;
      if (amount > quantum) amount=quantum;
    }
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
    uint32_t enqueue_started = 0;
    if (!(bridge.measurement_sent & 4095UL)) enqueue_started = bp_timer_microseconds();
#endif
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
    phase_tick=TMR1;
#endif
    if (amount > sizeof(bridge.host_bytes) - bridge.host_offset) {
      BYTE words[64];
      uint16_t first=sizeof(bridge.host_bytes)-bridge.host_offset;
      /* Publish one complete bounded quantum even across the host ring wrap.
       * Publishing a short first span can start the wire before the remaining
       * already-staged bytes survive another foreground/USB service turn. */
      memcpy(words,bridge.host_bytes+bridge.host_offset,first);
      memcpy(words+first,bridge.host_bytes,amount-first);
      count=uart2_tx_try_write(words,amount);
    } else count = uart2_tx_try_write(bridge.host_bytes + bridge.host_offset, amount);
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
    if (bridge.qualification_probe) {
      uint16_t duration=(uint16_t)(TMR1-phase_tick);
      if (duration > bridge.metrics.max_uart_tx_ticks) bridge.metrics.max_uart_tx_ticks = duration;
    }
#endif
    if (count) {
#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
      if (!(bridge.measurement_sent & 4095UL)) bridge.metrics.burst_started_us = enqueue_started;
      bridge.measurement_sent += count;
#endif
      bridge.host_offset = (uint8_t)((bridge.host_offset + count) & 127);
      bridge.host_pending -= count;
      bridge.tx_busy = true;
      /* tx_busy prevents reconfiguration; the precise quiet timestamp is
       * published when TRMT completion is observed, not per queued byte. */
      progress = true;
    }
  }
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  else if (bridge.host_pending) ++bridge.metrics.tx_gate_skips;
#endif
  /* At most one extra RX quantum after host/TX work. Avoid making a full RX
   * ring wait through another outer-loop/control scan before it is drained. */
  if (bridge.batch_rx && uart2_rx_pending()>=24) {
    result=bridge_service_rx(now);
    if (result!=CDC_IO_OK) return result;
  }
  /* Host backpressure itself is not a timeout. Target FIFO/turnaround waits
   * are bounded so missing single-wire echo cannot wedge foreground cleanup. */
  if (bridge.host_pending || bridge.tx_busy) {
    if (!bridge.blocked || progress) bridge.blocked_since = now;
    bridge.blocked = true;
    if (((now-bridge.blocked_since)&0x7fffffffUL) >= 5000000UL) return bridge_fail(UART_BRIDGE_TIMEOUT);
  } else bridge.blocked = false;
#if defined(BP_UART_OWNER_MEASUREMENT_ONLY) && !defined(BP_UART_OWNER_QUALIFICATION_ONLY)
  {
    uint32_t duration = elapsed(service_started);
    if (duration > bridge.metrics.max_service_us)
      bridge.metrics.max_service_us = duration > 65535UL ? 65535u : (uint16_t)duration;
  }
#endif
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
  if (bridge.qualification_probe) bridge.qualification_last_end=TMR1;
#endif
  return bridge.status.active ? CDC_IO_OK : CDC_IO_CANCELLED;
}

cdc_io_status_t uart_bridge_end(void) {
  if (!bridge_foreground()) return CDC_IO_CONTEXT;
  if (!bridge.status.active) return CDC_IO_INVALID;
  if (bridge.host_pending || bridge.target_pending || bridge.tx_busy ||
      !uart2_tx_complete() || !bridge_rx_idle()) return CDC_IO_BUSY;
  return cdc_owner_detach();
}

void uart_bridge_cancel(void) {
  if (bridge_foreground() && bridge.status.active)
    (void)bridge_fail(UART_BRIDGE_NONE);
}

void uart_bridge_status(uart_bridge_status_t *status) {
  if (status) *status = bridge.status;
}

#ifdef BP_UART_OWNER_MEASUREMENT_ONLY
bool uart_bridge_measurement_progress(uint32_t *sent) {
  if (!bridge_foreground() || !sent) return false;
  *sent = bridge.measurement_sent;
  return bridge.status.active && !bridge.host_pending && !bridge.target_pending &&
         !bridge.tx_busy && !bridge_rx_pending() && uart2_tx_complete();
}
bool uart_bridge_measurement_boot_requested(void) {
  return bridge_foreground() && bridge.status.active && bridge.measurement_boot_requested;
}
void uart_bridge_measurement_metrics(uart_bridge_measurement_metrics_t *metrics) {
  if (bridge_foreground() && metrics) *metrics = bridge.metrics;
}
#ifdef BP_UART_OWNER_QUALIFICATION_ONLY
void uart_bridge_qualification_control(bool control) {
  bridge.qualification_control = control;
  if (control) bridge.qualification_probe = false;
}
void uart_bridge_qualification_probe_reset(bool enabled) {
  bridge.qualification_host_reads=0;
  memset(bridge.qualification_host_counts,0,sizeof(bridge.qualification_host_counts));
  memset(bridge.qualification_host_ticks,0,sizeof(bridge.qualification_host_ticks));
  memset(bridge.qualification_host_ages,0,sizeof(bridge.qualification_host_ages));
  bridge.metrics.service_calls = bridge.metrics.cdc_tx_calls = bridge.metrics.cdc_tx_zero = 0;
  bridge.metrics.cdc_tx_busy = bridge.metrics.cdc_in_owned = 0;
  bridge.metrics.rx_high_water = bridge.metrics.staged_high_water = 0;
  bridge.metrics.max_service_gap_ticks = bridge.metrics.max_cdc_tx_ticks = 0;
  bridge.metrics.staged_at_abort = bridge.metrics.rx_pending_at_abort = 0;
  bridge.metrics.out_zero = bridge.metrics.out_zero_idle = 0;
  bridge.metrics.rx_priority_skips = bridge.metrics.tx_gate_skips = 0;
  bridge.metrics.max_core_ticks = bridge.metrics.max_rx_copy_ticks = bridge.metrics.max_cdc_rx_ticks = 0;
  bridge.metrics.max_uart_tx_ticks = bridge.metrics.max_outside_ticks = 0;
  bridge.qualification_last_service = TMR1;
  bridge.qualification_last_end = TMR1;
  bridge.metrics.probe_recorded = enabled;
  bridge.qualification_probe = enabled;
}
void uart_bridge_qualification_counts(uint32_t *sent, uint32_t *received, uint32_t *forwarded) {
  *sent = bridge.metrics.read_bytes; *received = bridge.metrics.received_words;
  *forwarded = bridge.metrics.forwarded_bytes;
}
#endif
#endif

const char *uart_bridge_result_text(cdc_io_status_t result) {
  switch (result) {
    case CDC_IO_OK: return "UART owner ready";
    case CDC_IO_PENDING: return "UART drain/turnaround pending";
    case CDC_IO_BUSY: return "UART/CDC queues or lease busy";
    case CDC_IO_UNSUPPORTED: return "UART tuple not in qualified profile set";
    case CDC_IO_ACCURACY: return "UART clock/error budget rejected";
    case CDC_IO_CONTEXT: return "UART requires foreground with USB interrupts";
    case CDC_IO_CANCELLED: return "UART cancelled; inspect fault and reconnect";
    default: return "UART invalid configuration or transport failure";
  }
}
#endif
