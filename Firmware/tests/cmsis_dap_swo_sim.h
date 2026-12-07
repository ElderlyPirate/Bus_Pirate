/* SPDX-License-Identifier: Apache-2.0 */

#ifndef BP_CMSIS_DAP_SWO_SIM_H
#define BP_CMSIS_DAP_SWO_SIM_H

#include <stdbool.h>
#include <stdint.h>

/** Clears the simulated capture hardware and its counters. */
void sim_swo_reset(void);

/** Selects whether DAP_SWO_Baudrate accepts the requested rate. */
void sim_swo_set_supported(bool supported);

/** Feeds captured bytes into the protocol ring. */
void sim_swo_inject(const uint8_t *data, int length);

/** Raises the SWO stream-error status bit. */
void sim_swo_inject_error(void);

/** Raises the SWO buffer-overrun status bit. */
void sim_swo_inject_overrun(void);

bool sim_swo_is_started(void);
uint32_t sim_swo_starts(void);
uint32_t sim_swo_stops(void);
uint32_t sim_swo_last_baud(void);

#endif /* !BP_CMSIS_DAP_SWO_SIM_H */
