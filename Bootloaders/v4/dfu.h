/* SPDX-License-Identifier: Apache-2.0 */
#ifndef DFU_H
#define DFU_H
#include <stdint.h>
#define LOADER_VERSION 0x0500u
#define DFU_TRANSFER 256u
#define APP_ADDRESS 0x2000UL
#define CONFIG_PAGE 0x2A800UL
#define IMAGE_ROWS (CONFIG_PAGE / 128u)
extern uint8_t dfu_restart;
void dfu_reset(void);
void dfu_bus_reset(void);
uint8_t dfu_setup(const uint8_t *s);
void dfu_received(void);
void dfu_control_error(void);
void dfu_status_complete(void);
void dfu_cancel_detach(void);
void dfu_detach_complete(void);
void dfu_poll(void);
uint8_t flash_erase(uint32_t address);
uint8_t flash_program(uint32_t address,const uint8_t *raw);
void flash_read(uint32_t address,uint8_t *raw);
uint8_t flash_target(void);
void usb_reply(const uint8_t *,uint16_t,uint16_t);
void usb_receive(uint8_t *,uint16_t);
uint8_t usb_control_idle(void);
uint16_t usb_word(const uint8_t *);
#endif
