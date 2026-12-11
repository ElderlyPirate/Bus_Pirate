/* Honken/JTR-derived USB device support, CC BY 3.0. */
/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#214 changes only)
 * SPDX-License-Identifier: CC-BY-3.0 AND Apache-2.0
 *
 * Original #214 interface rewrite only is an Apache-2.0 contribution; the
 * inherited Honken/JTR material retains CC BY 3.0. See ../NOTICE and
 * ../../LICENSES/Apache-2.0.txt.
 */
#ifndef USB_STACK_H
#define USB_STACK_H
#include "picusb.h"
#include "boot_config.h"
#define USB_DEVICE_DESCRIPTOR_TYPE 1u
#define USB_CONFIGURATION_DESCRIPTOR_TYPE 2u
#define USB_STRING_DESCRIPTOR_TYPE 3u
#define USB_INTERFACE_DESCRIPTOR_TYPE 4u
#define USB_ENDPOINT_DESCRIPTOR_TYPE 5u
#define LOWB(x) ((x) & 0xFFu)
#define HIGHB(x) ((x) >> 8)
extern BDentry usb_bdt[2];
void usb_init(void);
void usb_handler(void);
uint8_t usb_configured(void);
uint16_t usb_millis(void);
uint16_t usb_word(const uint8_t *p);
void usb_reply(const uint8_t *data, uint16_t length, uint16_t requested);
void usb_receive(uint8_t *,uint16_t);
uint8_t usb_control_idle(void);
#endif
