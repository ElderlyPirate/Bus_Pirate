/*
 * Derived from the Honken/JTR Bus Pirate boot configuration, CC BY 3.0;
 * see COPYING-USB.txt.
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#214 changes only)
 * SPDX-License-Identifier: CC-BY-3.0 AND Apache-2.0
 *
 * Original #214 configuration rewrite only is an Apache-2.0 contribution;
 * the inherited material retains CC BY 3.0. See ../NOTICE and
 * ../../LICENSES/Apache-2.0.txt.
 */
#ifndef BOOT_CONFIG_H
#define BOOT_CONFIG_H
#define USB_VID 0x04D8u
#define USB_PID 0xFAFFu
#define USB_DEV 0x0002u
#define USB_NUM_CONFIGURATIONS 1u
#define USB_NUM_INTERFACES 2u
#define USB_NUM_STRINGS 4u
#define USB_EP0_BUFFER_SIZE 8u
#define CDC_BUFFER_SIZE 64u
#define CDC_NOTICE_BUFFER_SIZE 10u
#endif
