/*
 * Derived from Honken/JTR CDC, CC BY 3.0; see COPYING-USB.txt.
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#214 changes only)
 * SPDX-License-Identifier: CC-BY-3.0 AND Apache-2.0
 *
 * Original #214 interface rewrite only is an Apache-2.0 contribution; the
 * inherited Honken/JTR material retains CC BY 3.0. See ../NOTICE and
 * ../../LICENSES/Apache-2.0.txt.
 */
#ifndef CDC_H
#define CDC_H
#include <stdint.h>
void cdc_init(void);
void cdc_configure(void);
void cdc_reset(void);
uint8_t cdc_setup(const uint8_t *setup);
uint8_t cdc_line_data(const uint8_t *data, uint8_t length);
uint8_t cdc_get(uint8_t *byte);
uint8_t cdc_send(const uint8_t *data, uint8_t length);
uint8_t cdc_tx_ready(void);
uint8_t cdc_session_changed(void);
#endif
