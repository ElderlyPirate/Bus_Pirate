/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Native-only simulated SWD target for the CMSIS-DAP core tests.
 *
 * This is not a PIC24 simulator and not a hardware validation.  It decodes the
 * bit-banged SWD stream produced by the imported Free-DAP core through the
 * mock dap_config.h, so the command layer, request framing and queued-command
 * handling can be exercised on a host.
 */

#ifndef BP_CMSIS_DAP_SIM_H
#define BP_CMSIS_DAP_SIM_H

#include <stdint.h>

#define SIM_IDCODE 0x2BA01477UL

void sim_reset(void);

void sim_setup(void);
void sim_disconnect(void);
void sim_connect_swd(void);
void sim_led(int index, int state);

void sim_swclk_write(int value);
void sim_swclk_set(void);
void sim_swclk_clr(void);
int sim_swclk_read(void);

void sim_swdio_write(int value);
int sim_swdio_read(void);
void sim_swdio_in(void);
void sim_swdio_out(void);

void sim_nreset_write(int value);
int sim_nreset_read(void);
void sim_reset_target(void);
void sim_delay_ms(uint32_t milliseconds);
void sim_delay_us(uint32_t microseconds);

uint32_t sim_selected_target(void);
uint32_t sim_last_abort(void);
uint32_t sim_last_output_bits(void);
unsigned sim_output_clocks(void);
uint32_t sim_line_resets(void);
uint32_t sim_parity_errors(void);
uint32_t sim_reset_targets(void);
uint32_t sim_delay_ms_total(void);
uint32_t sim_delay_us_total(void);

uint32_t sim_memory_read(uint32_t address);
void sim_memory_write(uint32_t address, uint32_t value);

#endif /* !BP_CMSIS_DAP_SIM_H */
