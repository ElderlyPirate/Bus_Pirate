/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file usb_cmsis_dap.c
 *
 * @brief CMSIS-DAP v2 personality - USB bulk transport.
 *
 * Vendor-class CMSIS-DAP v2 interface (VID/PID 04D8:FB01) with one bulk OUT
 * and one bulk IN endpoint on endpoint 2, 64-byte packets.  The re-enumeration
 * and endpoint 2 handling follow the AVRISP-MKII personality.
 */

#include "base.h"
#include "usb_cmsis_dap.h"

#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT

/* The CDC descriptor arrays are defined in descriptors.h, which is included
   by main.c.  Declaring them here avoids a second definition. */
extern ROMPTR const unsigned char cdc_device_descriptor[];
extern ROMPTR const unsigned char cdc_config_descriptor[];
extern ROMPTR const unsigned char cdc_str_descs[];
#define CMSIS_DAP_CDC_NUM_STRINGS 4u

/** Detach time for a USB re-enumeration, in milliseconds. */
#define CMSIS_DAP_USB_DETACH_MS 100

/** Bounded attach wait while the host may hold the bus in reset. */
#define CMSIS_DAP_USB_ATTACH_TIMEOUT_US 2000000UL

/** Bounded wait for the host to configure the restored CDC device. */
#define CMSIS_DAP_USB_BIND_TIMEOUT_US 120000000UL

/** Bounded wait for the host to read one IN packet. */
#define CMSIS_DAP_USB_IN_TIMEOUT_US 5000000UL

/* Device descriptor: vendor class at the interface, VID/PID 04D8:FB01. */
static ROMPTR const unsigned char cmsis_dap_device_descriptor[] = {
    0x12,                        /* bLength */
    1u,                          /* bDescriptorType (Device) */
    0x00, 0x02,                  /* bcdUSB 2.00 */
    0x00,                        /* bDeviceClass (defined per interface) */
    0x00,                        /* bDeviceSubClass */
    0x00,                        /* bDeviceProtocol */
    USB_EP0_BUFFER_SIZE,         /* bMaxPacketSize0 */
    LOWB(USB_CMSIS_DAP_VID),     /* idVendor */
    HIGHB(USB_CMSIS_DAP_VID),
    LOWB(USB_CMSIS_DAP_PID),     /* idProduct */
    HIGHB(USB_CMSIS_DAP_PID),
    LOWB(USB_DEV),               /* bcdDevice */
    HIGHB(USB_DEV),
    1u,                          /* iManufacturer */
    2u,                          /* iProduct */
    3u,                          /* iSerialNumber */
    1u                           /* bNumConfigurations */
};

/* Configuration: one vendor interface, bulk EP2 OUT + EP2 IN, 64 bytes. */
static ROMPTR const unsigned char cmsis_dap_config_descriptor[] = {
    0x09,                        /* bLength */
    2u,                          /* bDescriptorType (Configuration) */
    0x20, 0x00,                  /* wTotalLength (32) */
    1u,                          /* bNumInterfaces */
    1u,                          /* bConfigurationValue */
    0u,                          /* iConfiguration */
    0x80,                        /* bmAttributes (bus powered) */
    0x64,                        /* bMaxPower (200 mA) */

    0x09,                        /* bLength */
    4u,                          /* bDescriptorType (Interface) */
    0u,                          /* bInterfaceNumber */
    0u,                          /* bAlternateSetting */
    2u,                          /* bNumEndpoints */
    0xFF,                        /* bInterfaceClass (vendor specific) */
    0x00,                        /* bInterfaceSubClass */
    0x00,                        /* bInterfaceProtocol */
    4u,                          /* iInterface ("CMSIS-DAP") */

    0x07,                        /* bLength */
    5u,                          /* bDescriptorType (Endpoint) */
    0x02,                        /* bEndpointAddress (OUT 2) */
    0x02,                        /* bmAttributes (bulk) */
    LOWB(USB_CMSIS_DAP_PACKET_SIZE),
    HIGHB(USB_CMSIS_DAP_PACKET_SIZE),
    0x00,                        /* bInterval */

    0x07,                        /* bLength */
    5u,                          /* bDescriptorType (Endpoint) */
    0x82,                        /* bEndpointAddress (IN 2) */
    0x02,                        /* bmAttributes (bulk) */
    LOWB(USB_CMSIS_DAP_PACKET_SIZE),
    HIGHB(USB_CMSIS_DAP_PACKET_SIZE),
    0x00                         /* bInterval */
};

/* String descriptors (index 0 is the language). */
static ROMPTR const unsigned char cmsis_dap_string_descriptors[] = {
    4, 3u, 0x09, 0x04,
    42, 3u, 'D', 0, 'a', 0, 'n', 0, 'g', 0, 'e', 0, 'r', 0, 'o', 0, 'u', 0,
           's', 0, ' ', 0, 'P', 0, 'r', 0, 'o', 0, 't', 0, 'o', 0, 't', 0,
           'y', 0, 'p', 0, 'e', 0, 's', 0,
    48, 3u, 'B', 0, 'u', 0, 's', 0, ' ', 0, 'P', 0, 'i', 0, 'r', 0, 'a', 0,
           't', 0, 'e', 0, ' ', 0, 'v', 0, '4', 0, ' ', 0, 'C', 0, 'M', 0,
           'S', 0, 'I', 0, 'S', 0, '-', 0, 'D', 0, 'A', 0, 'P', 0,
    18, 3u, '0', 0, '0', 0, '0', 0, '0', 0, '0', 0, '0', 0, '0', 0, '1', 0,
    20, 3u, 'C', 0, 'M', 0, 'S', 0, 'I', 0, 'S', 0, '-', 0, 'D', 0, 'A', 0,
           'P', 0
};

#define CMSIS_DAP_NUM_STRINGS 5

static uint8_t cmsis_dap_usb_out_buffer[USB_CMSIS_DAP_PACKET_SIZE];
static uint8_t cmsis_dap_usb_in_buffer[USB_CMSIS_DAP_PACKET_SIZE];
static volatile BDentry *volatile cmsis_dap_ep_out;
static volatile BDentry *volatile cmsis_dap_ep_in;

/** True while the CMSIS-DAP personality is enumerated. */
volatile bool cmsis_dap_usb_personality_active;

extern volatile uint8_t usb_device_state;

void usb_cmsis_dap_configure_endpoints(void) {
  usb_unset_in_handler(1);
  usb_unset_out_handler(1);
  usb_unset_in_handler(2);
  usb_unset_out_handler(2);

  USB_UEP1 = 0;
  USB_UEP2 = USB_EP_INOUT;

  cmsis_dap_ep_out = &usb_bdt[USB_CALC_BD(2, USB_DIR_OUT, USB_PP_EVEN)];
  cmsis_dap_ep_in = &usb_bdt[USB_CALC_BD(2, USB_DIR_IN, USB_PP_EVEN)];

  cmsis_dap_ep_out->BDADDR = cmsis_dap_usb_out_buffer;
  cmsis_dap_ep_out->BDCNT = USB_CMSIS_DAP_PACKET_SIZE;
  cmsis_dap_ep_out->BDSTAT = UOWN + DTSEN;

  cmsis_dap_ep_in->BDADDR = cmsis_dap_usb_in_buffer;
  cmsis_dap_ep_in->BDCNT = 0;
  cmsis_dap_ep_in->BDSTAT = DTS + DTSEN;
}

static bool usb_cmsis_dap_session_live(uint32_t session) {
  return usb_device_state == CONFIGURED_STATE &&
         usb_session_generation() == session;
}

/** Waits for the IN endpoint, bounded so a lost host cannot wedge mode. */
static bool usb_cmsis_dap_wait_in(uint32_t session) {
  uint32_t start = bp_timer_microseconds();

  while (usb_cmsis_dap_session_live(session)) {
    if (!(cmsis_dap_ep_in->BDSTAT & UOWN)) {
      return true;
    }
    if ((uint32_t)(bp_timer_microseconds() - start) >=
        CMSIS_DAP_USB_IN_TIMEOUT_US) {
      return false;
    }
  }
  return false;
}

bool usb_cmsis_dap_send_response(const uint8_t *buffer, uint16_t length,
                                 uint32_t session) {
  BYTE irq;
  bool sent = false;

  if (length == 0) {
    return true;
  }
  if (length > USB_CMSIS_DAP_PACKET_SIZE || !usb_cmsis_dap_wait_in(session)) {
    return false;
  }

  /* Do not publish an old response into descriptors reset by the USB ISR. */
  irq = TestGlobalUsbInterruptEnable();
  DisableGlobalUsbInterrupt();
  if (usb_cmsis_dap_session_live(session)) {
    memcpy(cmsis_dap_usb_in_buffer, buffer, length);
    cmsis_dap_ep_in->BDCNT = length;
    cmsis_dap_ep_in->BDSTAT =
        ((cmsis_dap_ep_in->BDSTAT ^ DTS) & DTS) | (UOWN + DTSEN);
    sent = true;
  }
  if (irq) EnableUsbGlobalInterrupt();
  return sent;
}

bool usb_cmsis_dap_flush_response(uint32_t session) {
  return usb_cmsis_dap_wait_in(session) && usb_cmsis_dap_session_live(session);
}

usb_cmsis_dap_read_result_t usb_cmsis_dap_read_request(
    uint8_t *buffer, uint16_t capacity, uint16_t *length, uint32_t session) {
  BYTE irq = TestGlobalUsbInterruptEnable();
  usb_cmsis_dap_read_result_t result = USB_CMSIS_DAP_READ_EMPTY;

  *length = 0;
  DisableGlobalUsbInterrupt();
  if (usb_cmsis_dap_session_live(session) && !(cmsis_dap_ep_out->BDSTAT & UOWN)) {
    uint16_t packet_length = cmsis_dap_ep_out->BDCNT;
    if (packet_length <= capacity) {
      memcpy(buffer, cmsis_dap_usb_out_buffer, packet_length);
      *length = packet_length;
      result = USB_CMSIS_DAP_READ_OK;
    } else {
      result = USB_CMSIS_DAP_READ_OVERSIZE;
    }
    cmsis_dap_ep_out->BDCNT = USB_CMSIS_DAP_PACKET_SIZE;
    cmsis_dap_ep_out->BDSTAT =
        ((cmsis_dap_ep_out->BDSTAT ^ DTS) & DTS) | (UOWN + DTSEN);
  }
  if (irq) EnableUsbGlobalInterrupt();
  return result;
}

static void usb_cmsis_dap_detach(void) {
  DisableGlobalUsbInterrupt();
  U1CONbits.USBEN = 0;
  bp_delay_ms(CMSIS_DAP_USB_DETACH_MS);
}

/* usb_start() has an unbounded SE0 wait.  Keep USB IRQs masked until the
   line leaves reset, but bound a host-held reset with the delay timer. */
static bool usb_cmsis_dap_attach(void) {
  uint32_t start;

  EnableUsb();
  usb_device_state = ATTACHED_STATE;
  start = bp_timer_microseconds();
  while (SingleEndedZeroIsSet()) {
    if ((uint32_t)(bp_timer_microseconds() - start) >=
        CMSIS_DAP_USB_ATTACH_TIMEOUT_US) {
      return false;
    }
  }
  usb_device_state = DEFAULT_STATE;
  EnableUsbGlobalInterrupt();
  return true;
}

bool usb_cmsis_dap_switch_to_dap(void) {
  usb_cmsis_dap_detach();
  cmsis_dap_usb_personality_active = true;
  cmsis_dap_ep_out = NULL;
  cmsis_dap_ep_in = NULL;
  usb_init(cmsis_dap_device_descriptor, cmsis_dap_config_descriptor,
           cmsis_dap_string_descriptors, CMSIS_DAP_NUM_STRINGS);
  return usb_cmsis_dap_attach();
}

void usb_cmsis_dap_restore_cdc(void) {
  for (;;) {
    uint32_t start;

    usb_cmsis_dap_detach();
    cmsis_dap_usb_personality_active = false;
    cmsis_dap_ep_out = NULL;
    cmsis_dap_ep_in = NULL;
    usb_init(cdc_device_descriptor, cdc_config_descriptor, cdc_str_descs,
             CMSIS_DAP_CDC_NUM_STRINGS);
    initCDC();
    if (!usb_cmsis_dap_attach()) {
      continue;
    }

    /* A slow or restarted host gets a fresh detach/attach, not a wait
       that never ends. */
    start = bp_timer_microseconds();
    while (usb_device_state < CONFIGURED_STATE) {
      if ((uint32_t)(bp_timer_microseconds() - start) >=
          CMSIS_DAP_USB_BIND_TIMEOUT_US) {
        break;
      }
      bp_delay_ms(1);
    }
    if (usb_device_state >= CONFIGURED_STATE) {
      return;
    }
  }
}

#endif /* BP_ENABLE_CMSIS_DAP_SUPPORT */
