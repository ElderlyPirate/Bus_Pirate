/*
This work is licensed under the Creative Commons Attribution 3.0 Unported License.
To view a copy of this license, visit http://creativecommons.org/licenses/by/3.0/
or send a letter to
        Creative Commons,
        171 Second Street,
        Suite 300,
        San Francisco,
        California,
        94105,
        USA.
 */

/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#209 additions)
 * SPDX-License-Identifier: CC-BY-3.0 AND Apache-2.0
 *
 * Modified for the #209 core foundation. The inherited CC BY 3.0 notice above
 * applies to the pre-existing USB stack material. Original new contributions
 * are licensed under Apache-2.0; see ../../LICENSES/Apache-2.0.txt and
 * ../../NOTICE. The inherited grant is not replaced or withdrawn.
 */

// JTR V0.1a
// JTR v0.1b
// JTR v0.1c	// tidy up added code line code handler to set the SPBRG based on line coding.
// JTR V0.2a   // 26th Jan 2012

#include "usb_stack_globals.h"    // USB stack only defines Not function related.

#include <string.h>
#include "../configuration.h"

#ifdef BP_ENABLE_AVRISP_MKII_SUPPORT
#include "../programmer_avrisp/avrisp_mkii.h"
#endif
#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT
#include "../programmer_cmsis_dap/usb_cmsis_dap.h"
#endif

/* CDC PSTN 1.2 Table 17: seven wire bytes, not a native enum/struct ABI. */
static BYTE line_coding[7];
static const BYTE default_line[7] = {0, 0xc2, 1, 0, 0, 0, 8};
static volatile bool cdc_configured, owner_attached, owner_failed;
static bool servicing;
static cdc_owner_t owner;
static cdc_uart_capability_t uart_capabilities[CDC_UART_MAX_PROFILES];
static cdc_control_reject_t last_reject;
static BYTE rejected_line[7];
static bool applied_valid;
static uint32_t capability_revision;
static uint32_t owner_session, rx_consumed;
static volatile uint32_t fence_serial, fence_done;
static volatile bool fence_pending;
static bp_abort_reason_t lost_reason;
static cdc_control_state_t accepted_control, applied_control, staged_control;
typedef struct {
    cdc_control_state_t state;
    uint32_t boundary;
    cdc_control_kind_t kind;
} cdc_control_event_t;
#define CDC_CONTROL_QUEUE 8u
static cdc_control_event_t controls[CDC_CONTROL_QUEUE];
static volatile BYTE control_head, control_count;
static volatile bool control_staged;
static bool control_receiving;
static uint32_t staged_boundary;
static cdc_control_kind_t staged_kind;
static bool break_timed, break_expiring;
static uint32_t break_started;
static uint16_t break_duration;
extern uint32_t bp_timer_microseconds(void);
static void cdc_tx_progress(void);
static bool cdc_writer_ready(void);
static bool cdc_can_wait(void);
static bool cdc_stage_control(cdc_control_kind_t kind, const cdc_control_state_t *state);
static void cdc_commit_control(void);
static void cdc_capabilities_changed(void) {
    if (++capability_revision == 0) ++capability_revision;
}
static void cdc_reject(cdc_control_reject_t reason, const BYTE *line) {
    last_reject = reason;
    if (line) memcpy(rejected_line, line, 7);
    else memset(rejected_line, 0, 7);
}
/* Buffer bytes, descriptor addresses and queue entries precede ownership. */
static inline void cdc_publish_barrier(void) { __asm__ volatile("" ::: "memory"); }


#pragma udata usb_data
BYTE cdc_acm_in_buffer[CDC_NOTICE_BUFFER_SIZE]; //JTR NEWLY defined NOTICE BUFFER SIZE and increased from 8 to 10 bytes in usb_config.h

#pragma udata usb_data3
BYTE cdc_In_bufferA[CDC_BUFFER_SIZE];
BYTE cdc_In_bufferB[CDC_BUFFER_SIZE];
BYTE cdc_Out_bufferA[CDC_BUFFER_SIZE];
BYTE cdc_Out_bufferB[CDC_BUFFER_SIZE];

#pragma udata

/*
 * The variables below are shared between the USB start-of-frame interrupt
 * handler (CDCFlushOnTimeout(), called through sof_handler) and the
 * foreground code, so they must be volatile.  Marking them volatile is what
 * makes the compiler re-read them on every access instead of caching them in
 * a register, which is the same class of bug that was fixed for BDSTAT in
 * issue #11.
 */
volatile BYTE cdc_In_len; // total cdc In length
volatile BYTE cdc_Out_len; // total cdc out length
volatile BYTE IsInBufferA;
volatile BYTE IsOutBufferA;
BYTE * volatile InPtr;
BYTE * volatile OutPtr;
volatile BYTE cdc_timeout_count = 0;
volatile BYTE ZLPpending = 0;
volatile BYTE lock = 0;

BDentry *CDC_Outbdp, *CDC_Inbdp;

void initCDC(void) {

    // JTR The function usb_init() is now called from main.c prior to anything else belonging to the CDC CLASS
    // If we have multiple functions we want the USB initialization to be in only one consistant place.
    // The sort of things we would do in InitCDC would be to setup I/O pins and the HARDWARE UART so it
    // is not transmitting junk between a RESET and the device being enumerated. Hardware CTS/RTS
    // would also be setup here if being used.

    line_coding[0] = 0x00; /* 115200, little endian */
    line_coding[1] = 0xc2;
    line_coding[2] = 0x01;
    line_coding[3] = 0x00;
    line_coding[4] = 0; /* one stop bit */
    line_coding[5] = 0; /* no parity */
    line_coding[6] = 8;
    memcpy(accepted_control.line_coding, line_coding, 7);
    usb_register_class_setup_handler(cdc_setup);
}

void user_configured_init(void) {
#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT
    if (cmsis_dap_usb_personality_active) {
        usb_cmsis_dap_configure_endpoints();
        return;
    }
#endif
#ifdef BP_ENABLE_AVRISP_MKII_SUPPORT
    if (avrisp_usb_personality_active) {
        avrisp_usb_configure_endpoints();
        return;
    }
#endif
    // JTR NEW FUNCTION
    // After the device is enumerated and configured then we set up non EP0 endpoints.
    // We only enable the endpoints we are using, not all of them.
    // Prior to this they are held in a disarmed state.

    // This function belongs to the current USB function and IS NOT generic. This is CLASS specific
    // and will vary from implementation to implementation.

    usb_unset_in_handler(1);
    usb_unset_in_handler(2);
    usb_unset_out_handler(2);

    USB_UEP1 = USB_EP_IN;
    USB_UEP2 = USB_EP_INOUT;

    /* Configure buffer descriptors */
#if USB_PP_BUF_MODE == 0
    // JTR Setup CDC LINE_NOTICE EP (Interrupt IN)
    usb_bdt[USB_CALC_BD(1, USB_DIR_IN, USB_PP_EVEN)].BDCNT = 0;
    usb_bdt[USB_CALC_BD(1, USB_DIR_IN, USB_PP_EVEN)].BDADDR = cdc_acm_in_buffer;
    usb_bdt[USB_CALC_BD(1, USB_DIR_IN, USB_PP_EVEN)].BDSTAT = DTS + DTSEN; // Set DTS => First packet inverts, ie. is Data0
#else
    // TODO: Implement Ping-Pong buffering setup.
#error "PP Mode not implemented yet"
#endif

    usb_register_class_setup_handler(cdc_setup);
    usb_register_sof_handler(CDCFlushOnTimeout);
    cdc_timeout_count = 0;
    ZLPpending = 0;
    CDC_Outbdp = &usb_bdt[USB_CALC_BD(2, USB_DIR_OUT, USB_PP_EVEN)];
    CDC_Inbdp = &usb_bdt[USB_CALC_BD(2, USB_DIR_IN, USB_PP_EVEN)];

    IsInBufferA = 0xFF;
    InPtr = cdc_In_bufferA;
    cdc_In_len = 0;
    CDC_Inbdp->BDADDR = &cdc_In_bufferA[0];
    CDC_Inbdp->BDCNT = 0;
    CDC_Inbdp->BDSTAT = DTS + DTSEN;

    cdc_Out_len = 0;
    IsOutBufferA = 0xFF;
    OutPtr = cdc_Out_bufferA;
    CDC_Outbdp->BDCNT = CDC_BUFFER_SIZE;
    CDC_Outbdp->BDADDR = &cdc_Out_bufferA[0];
    cdc_publish_barrier();
    CDC_Outbdp->BDSTAT = UOWN + DTSEN;
    cdc_configured = true;
}

void cdc_setup(void) {
    BYTE *packet;
    size_t reply_len;
    packet = EP0_Outbdp->BDADDR;

    if (packet[USB_wIndex] != 0 || packet[USB_wIndexHigh] != 0) {
        usb_RequestError(); /* ACM requests belong to the control interface. */
        return;
    }

    switch (packet[USB_bmRequestType] & (USB_bmRequestType_TypeMask | USB_bmRequestType_RecipientMask)) {
        case (USB_bmRequestType_Class | USB_bmRequestType_Interface):
            switch (packet[USB_bRequest]) {

                    //JTR This is just a dummy, nothing defined to do for CDC ACM
                case CDC_SEND_ENCAPSULATED_COMMAND:
                    usb_ack_dat1(0);
                    break;

                    //JTR This is just a dummy, nothing defined to do for CDC ACM
                case CDC_GET_ENCAPSULATED_RESPONSE:
                    //usb_ack_zero(rbdp);
                    usb_ack_dat1(0);
                    break;

                case CDC_SET_COMM_FEATURE: // Optional
                case CDC_GET_COMM_FEATURE: // Optional
                case CDC_CLEAR_COMM_FEATURE: // Optional
                    usb_RequestError(); // Not advertised in ACM functional descriptor
                    break;

                case CDC_SET_LINE_CODING: // Optional, strongly recomended
                    if (packet[USB_bmRequestType] != 0x21 ||
                            packet[USB_wValue] || packet[USB_wValueHigh] ||
                            packet[USB_wLength] != sizeof(line_coding) || packet[USB_wLengthHigh]) {
                        cdc_reject(CDC_REJECT_MALFORMED, 0);
                        usb_RequestError();
                        break;
                    }
                    control_receiving = true;
                    usb_set_out_handler(0, cdc_set_line_coding_data); // Register out handler function
                    break;

                case CDC_GET_LINE_CODING: // Optional, strongly recomended
                    // JTR reply length (7) is always going to be less than minimum EP0 size (8)

                    if (packet[USB_bmRequestType] != 0xa1 ||
                            packet[USB_wValue] || packet[USB_wValueHigh]) {
                        usb_RequestError();
                        break;
                    }
                    reply_len = packet[USB_wLength] | ((unsigned int)packet[USB_wLengthHigh] << 8);
                    if (sizeof(line_coding) < reply_len)
                        reply_len = sizeof(line_coding);
                    memcpy(EP0_Inbdp->BDADDR, line_coding, reply_len);
                    usb_ack_dat1(reply_len); // JTR common addition for STD and CLASS ACK
                    usb_set_in_handler(0, cdc_get_line_coding);
                    break;

                case CDC_SET_CONTROL_LINE_STATE: // Optional
                    if (packet[USB_bmRequestType] != 0x21 ||
                            (packet[USB_wValue] & ~3u) || packet[USB_wValueHigh] ||
                            packet[USB_wLength] || packet[USB_wLengthHigh]) {
                        cdc_reject(CDC_REJECT_MALFORMED, 0);
                        usb_RequestError();
                        break;
                    }
                    staged_control = accepted_control;
                    staged_control.lines = packet[USB_wValue];
                    if (!cdc_stage_control(CDC_CONTROL_LINES, &staged_control)) {
                        usb_RequestError(); break;
                    }
                    usb_set_in_handler(0, cdc_set_control_line_state_status); // JTR why bother?
                    usb_ack_dat1(0); // JTR common addition for STD and CLASS ACK
                    break;

                case CDC_SEND_BREAK: // Optional
                    if (!owner_attached || !owner.break_supported || owner_failed ||
                            packet[USB_bmRequestType] != 0x21 ||
                            packet[USB_wLength] || packet[USB_wLengthHigh]) {
                        cdc_reject(CDC_REJECT_BREAK, 0);
                        usb_RequestError(); break;
                    }
                    staged_control = accepted_control;
                    staged_control.break_ms = packet[USB_wValue] | ((uint16_t)packet[USB_wValueHigh] << 8);
                    if (!cdc_stage_control(CDC_CONTROL_BREAK, &staged_control)) {
                        usb_RequestError(); break;
                    }
                    usb_set_in_handler(0, cdc_set_break_status);
                    usb_ack_dat1(0);
                    break;
                default:
                    usb_RequestError();
            }
            break;
        default:
            usb_RequestError();
    }
}

void cdc_get_line_coding(void) {
    usb_unset_in_handler(0); // Unregister IN handler;
}

void cdc_set_line_coding_data(void) { // JTR handling an OUT token In the CDC stack this is the only function that handles an OUT data stage.
    BYTE *data = EP0_Outbdp->BDADDR;
    control_receiving = false;
    if (EP0_Outbdp->BDCNT != sizeof(line_coding) || data[4] > 2 || data[5] > 4 ||
            !(data[6] == 5 || data[6] == 6 || data[6] == 7 || data[6] == 8 || data[6] == 16)) {
        cdc_reject(CDC_REJECT_MALFORMED, EP0_Outbdp->BDCNT == 7 ? data : 0);
        usb_RequestError();
        return;
    }
    /* Virtual COM metadata must not divide by a host value or touch UART1. */
    staged_control = accepted_control;
    memcpy(staged_control.line_coding, data, sizeof(line_coding));
    if (!cdc_stage_control(CDC_CONTROL_LINE, &staged_control)) {
        usb_RequestError(); return;
    }

    usb_unset_out_handler(0); // Unregister OUT handler; JTR serious bug fix in macro!
    usb_set_in_handler(0, cdc_set_line_coding_status); // JTR why bother?
    usb_ack_dat1(0); // JTR common addition for STD and CLASS ACK

    // JTR This part of the USB-CDC stack is worth highlighting
    // This is the only place that we have an OUT DATA packet on
    // EP0. At this point it has been completed. This stack unlike
    // the microchip stack does not have a common IN or OUT data
    // packet complete tail and therefore it is the responsibility
    // of each section to ensure that EP0 is set-up correctly for
    // the next setup packet.


    //  Force EP0 OUT to the DAT0 state
    //  after we have all our data packets.
    EP0_Outbdp->BDCNT = USB_EP0_BUFFER_SIZE;
    EP0_Outbdp->BDSTAT = UOWN | DTSEN;
}

inline void cdc_set_line_coding_status(void) {
    cdc_commit_control();
    usb_unset_in_handler(0);
}

inline void cdc_set_control_line_state_status(void) {
    cdc_commit_control();
    usb_unset_in_handler(0);
}

inline void WaitOutReady(void) {
    uint32_t session = usb_session_generation();
    while (usb_device_state == CONFIGURED_STATE && (CDC_Outbdp->BDSTAT & UOWN)) {
        if (!cdc_can_wait() || session != usb_session_generation()) return;
        cdc_foreground_service();
    }
}

inline void WaitInReady(void) {
    uint32_t session = usb_session_generation();
    while (usb_device_state == CONFIGURED_STATE && (CDC_Inbdp->BDSTAT & UOWN)) {
        if (!cdc_can_wait() || session != usb_session_generation()) return;
    }
}

/******************************************************************************/
inline BYTE getOutReady(void) {
    BYTE irq = TestGlobalUsbInterruptEnable();
    BYTE ready = 0;
    DisableGlobalUsbInterrupt();
    if (usb_device_state == CONFIGURED_STATE && !(CDC_Outbdp->BDSTAT & UOWN)) {
        if (CDC_Outbdp->BDCNT && CDC_Outbdp->BDCNT <= CDC_BUFFER_SIZE)
            ready = 1;
        /* A ZLP is not an application byte, but must be recycled to avoid NAKing
         * every subsequent OUT. Treat an invalid DMA count the same way. */
        else getda_cdc();
    }
    if (irq) EnableUsbGlobalInterrupt();
    return ready;
}

/******************************************************************************/
inline BYTE getInReady(void) {

    return usb_device_state == CONFIGURED_STATE && !(CDC_Inbdp->BDSTAT & UOWN);
}

/******************************************************************************/
BYTE getda_cdc(void) {
    BYTE irq;
    uint32_t session = usb_session_generation();
    WaitOutReady();
    irq = TestGlobalUsbInterruptEnable();
    DisableGlobalUsbInterrupt();
    if (session != usb_session_generation() || usb_device_state != CONFIGURED_STATE || (CDC_Outbdp->BDSTAT & UOWN)) {
        if (irq) EnableUsbGlobalInterrupt();
        return 0;
    }

    if ((IsOutBufferA & 1)) {
        OutPtr = &cdc_Out_bufferA[0];
        CDC_Outbdp->BDADDR = &cdc_Out_bufferB[0];
    } else {
        OutPtr = &cdc_Out_bufferB[0];
        CDC_Outbdp->BDADDR = &cdc_Out_bufferA[0];
    }
    IsOutBufferA ^= 0xFF;
    cdc_Out_len = CDC_Outbdp->BDCNT;
    if (cdc_Out_len > CDC_BUFFER_SIZE)
        cdc_Out_len = 0;
    CDC_Outbdp->BDCNT = CDC_BUFFER_SIZE;
    cdc_publish_barrier();
    CDC_Outbdp->BDSTAT = ((CDC_Outbdp->BDSTAT ^ DTS) & DTS) | UOWN | DTSEN;
    if (irq) EnableUsbGlobalInterrupt();
#ifndef USB_INTERRUPTS
    usb_handler();
#endif
    return cdc_Out_len;
}//end getCDC_Out_ArmNext

static void putda_cdc(BYTE count) {
    BYTE irq;
    uint32_t session = usb_session_generation();
    WaitInReady();
    irq = TestGlobalUsbInterruptEnable();
    DisableGlobalUsbInterrupt();
    if (session != usb_session_generation() || usb_device_state != CONFIGURED_STATE || (CDC_Inbdp->BDSTAT & UOWN)) {
        if (irq) EnableUsbGlobalInterrupt();
        return;
    }

    if (IsInBufferA) {
        CDC_Inbdp->BDADDR = cdc_In_bufferA;
        InPtr = cdc_In_bufferB;
    } else {
        CDC_Inbdp->BDADDR = cdc_In_bufferB;
        InPtr = cdc_In_bufferA;
    }

    CDC_Inbdp->BDCNT = count;
    cdc_publish_barrier();
    CDC_Inbdp->BDSTAT = ((CDC_Inbdp->BDSTAT ^ DTS) & DTS) | UOWN | DTSEN;
    IsInBufferA ^= 0xFF;
    if (irq) EnableUsbGlobalInterrupt();
#ifndef USB_INTERRUPTS
    usb_handler();
#endif
}

void SendZLP(void) {
    uint32_t session = usb_session_generation();
    BYTE irq;
    WaitInReady();
    irq = TestGlobalUsbInterruptEnable();
    DisableGlobalUsbInterrupt();
    if (session != usb_session_generation() || usb_device_state != CONFIGURED_STATE || (CDC_Inbdp->BDSTAT & UOWN)) {
        if (irq) EnableUsbGlobalInterrupt();
        return;
    }

    CDC_Inbdp->BDCNT = 0;
    cdc_publish_barrier();
    CDC_Inbdp->BDSTAT = ((CDC_Inbdp->BDSTAT ^ DTS) & DTS) | UOWN | DTSEN;

#ifndef USB_INTERRUPTS
    usb_handler();
#endif
    ZLPpending = 0;
    cdc_timeout_count = 0;
    if (irq) EnableUsbGlobalInterrupt();
}

/******************************************************************************/
void CDC_Flush_In_Now(void) {
    if (!cdc_can_wait()) return;
    BYTE was_locked = lock;
    lock = 1;
    if (cdc_In_len > 0) {
        putda_cdc(cdc_In_len);
        if (cdc_In_len == CDC_BUFFER_SIZE) {
            ZLPpending = 1;
        } else {
            ZLPpending = 0;
        }
        cdc_In_len = 0;
        cdc_timeout_count = 0;
    }
    lock = was_locked;
}

/******************************************************************************/
void CDCFlushOnTimeout(void) {
    if (fence_pending) { cdc_tx_progress(); return; }

    if (cdc_timeout_count >= CDC_FLUSH_MS) { // For timeout value see: cdc_config.h -> [hardware] -> CDC_FLUSH_MS

        if (cdc_In_len > 0) {
            if ((lock == 0) && getInReady()) {
                putda_cdc(cdc_In_len);
                if (cdc_In_len == CDC_BUFFER_SIZE) {
                    ZLPpending = 1;
                } else {
                    ZLPpending = 0;
                }
                cdc_In_len = 0;
                cdc_timeout_count = 0;
            }
        } else if (ZLPpending && (lock == 0) && getInReady()) {
            /* Never race a locked writer or wait for IN completion in the ISR. */
            SendZLP();
        }
    } else {
        cdc_timeout_count++;
    }
}

void setLock(void)
{
    lock = 1;
}

void freeLock(void)
{
    CDC_Flush_In_Now();
    lock = 0;
}

BYTE* getinbuf_cdc(uint16_t* bufsize)
{
    if (!cdc_writer_ready()) { *bufsize = 0; return InPtr; }
    BYTE irq = TestGlobalUsbInterruptEnable();
    BYTE *ret;
    DisableGlobalUsbInterrupt();
    *bufsize = CDC_BUFFER_SIZE - cdc_In_len;
    ret = InPtr;
    if (irq) EnableUsbGlobalInterrupt();
    return ret;
}

void write_cdc(uint16_t count)
{
    if (!cdc_writer_ready()) return;
    BYTE irq = TestGlobalUsbInterruptEnable();
    DisableGlobalUsbInterrupt();
    if (count > CDC_BUFFER_SIZE - cdc_In_len) {
        if (irq) EnableUsbGlobalInterrupt();
        return; /* The caller may commit only the span returned by getinbuf_cdc. */
    }
    if (cdc_In_len + count == CDC_BUFFER_SIZE) {
        if (irq) EnableUsbGlobalInterrupt();
        putda_cdc(CDC_BUFFER_SIZE); // This will stall tranfers if both buffers are full then return when a buffer is available.
        cdc_In_len = 0;
        /* A full final packet needs a short-packet terminator on timeout. */
        ZLPpending = 1;
    }
    else
    {
        cdc_In_len += count;
        InPtr += count;
        if (irq) EnableUsbGlobalInterrupt();
    }
    cdc_timeout_count = 0; //setup timer to throw data if the buffer doesn't fill
}

/******************************************************************************/
void putc_cdc(BYTE c) {
    if (!cdc_writer_ready()) return;
    BYTE irq = TestGlobalUsbInterruptEnable();
    BYTE count;
    BYTE was_locked = lock;
    DisableGlobalUsbInterrupt();
    lock = 1; // Stops CDCFlushOnTimeout() from sending per chance it is on interrupts.
    *InPtr++ = c;
    cdc_In_len++;
    count = cdc_In_len;
    if (irq) EnableUsbGlobalInterrupt();
    if (count == CDC_BUFFER_SIZE) {
        putda_cdc(count); // Wait only outside the critical section.
        cdc_In_len = 0;
        ZLPpending = 1; // timeout handled in the SOF handler below.
    }
    cdc_timeout_count = 0; //setup timer to throw data if the buffer doesn't fill
    lock = was_locked;
}

/******************************************************************************/
// Waits for a byte to be available and returns that byte as a
// function return value. The byte is removed from the CDC OUT queue.
// No return count is required as this function always returns one byte.

BYTE getc_cdc(void) { // Must be used only in double buffer mode.
    BYTE irq, c;
    if (!cdc_can_wait() || owner_attached || owner_failed) return 0;
    for (;;) {
        while (cdc_Out_len == 0)
            getda_cdc();
        irq = TestGlobalUsbInterruptEnable();
        DisableGlobalUsbInterrupt();
        if (cdc_Out_len) {
            c = *OutPtr++;
            cdc_Out_len--;
            if (irq) EnableUsbGlobalInterrupt();
            return c;
        }
        if (irq) EnableUsbGlobalInterrupt();
    }
}

BYTE* getoutbuf_cdc(uint16_t* bufsize)
{
    BYTE irq;
    BYTE *ret;
    if (!cdc_can_wait() || owner_attached || owner_failed) { *bufsize = 0; return OutPtr; }
    if (*bufsize == 0)
        return OutPtr;
    for (;;) {
        while (cdc_Out_len == 0) /* Skip ZLPs; all waits keep interrupts enabled. */
            getda_cdc();
        irq = TestGlobalUsbInterruptEnable();
        DisableGlobalUsbInterrupt();
        if (cdc_Out_len)
            break;
        if (irq) EnableUsbGlobalInterrupt();
    }
    ret = OutPtr;
    if (*bufsize > cdc_Out_len)
        *bufsize = cdc_Out_len;

    cdc_Out_len -= *bufsize;
    OutPtr += *bufsize;
    if (irq) EnableUsbGlobalInterrupt();
    return ret;
}

uint16_t read_cdc(BYTE* data, uint16_t len)    // Must be used only in double buffer mode.
{
    BYTE *data_in = getoutbuf_cdc(&len);
    memcpy(data, data_in, len);
    return len;
}

/******************************************************************************/
// Checks to see if there is a byte available in the CDC buffer.
// If so, it returns that byte at the dereferenced pointer *C
// and the function returns a count of 1. The byte is effectively
// removed from the queue.
// IF no byte is available function returns immediately with a count of zero.

BYTE poll_getc_cdc(BYTE * c) { // Must be used only in double buffer mode.
    if (owner_attached || owner_failed) return 0;
    BYTE irq = TestGlobalUsbInterruptEnable();
    DisableGlobalUsbInterrupt();
    if (!cdc_Out_len && getOutReady())
        getda_cdc();
    if (cdc_Out_len) { // Do we have a byte waiting?
        *c = *OutPtr; // pass it on and adjust OutPtr and count
        OutPtr++;
        cdc_Out_len--;
        if (irq) EnableUsbGlobalInterrupt();
        return 1; // Return byte count, always one.
    }
    if (irq) EnableUsbGlobalInterrupt();
    return 0;
}

/******************************************************************************/
// Checks (PEEKS) to see if there is a byte available in the CDC buffer.
// If so, it returns that byte at the dereferenced pointer *C
// and the function returns a count of 1. The byte however is NOT
// removed from the queue and can still be read with the poll_getc_cdc()
// and getc_cdc() functions that will remove it from the queue.
// IF no byte is available function returns immediately with a count of zero.

BYTE peek_getc_cdc(BYTE * c) { // Must be used only in double buffer mode.
    if (owner_attached || owner_failed) return 0;
    BYTE irq = TestGlobalUsbInterruptEnable();
    DisableGlobalUsbInterrupt();
    if (!cdc_Out_len && getOutReady())
        getda_cdc();
    if (cdc_Out_len) {
        *c = *OutPtr;
        if (irq) EnableUsbGlobalInterrupt();
        return 1;
    }
    if (irq) EnableUsbGlobalInterrupt();
    return 0;
}

/* Programming data/control plane. All public operations either return without
 * waiting or explicitly reject a context that cannot service USB interrupts. */
static bool cdc_can_wait(void) {
    return bp_program_foreground() && !usb_handler_active && !servicing && TestGlobalUsbInterruptEnable();
}

static cdc_io_status_t cdc_session_status(uint32_t session) {
    if (session != usb_session_generation() || !cdc_configured ||
        usb_device_state != CONFIGURED_STATE || owner_failed ||
        (owner_attached && owner_session != session)) return CDC_IO_CANCELLED;
    return CDC_IO_OK;
}

static cdc_io_status_t cdc_tx_session_status(uint32_t session) {
    cdc_io_status_t status = cdc_session_status(session);
    if (status == CDC_IO_OK && (CDC_Inbdp->BDSTAT & (UOWN | BSTALL)) == (UOWN | BSTALL)) return CDC_IO_HALTED;
    return status;
}

void cdc_session_lost(bp_abort_reason_t reason) {
    /* Called only after stack endpoint retirement; no GPIO/callback here. */
    cdc_configured = false; lost_reason = reason;
    cdc_In_len = cdc_Out_len = 0;
    InPtr = cdc_In_bufferA; OutPtr = cdc_Out_bufferA;
    ZLPpending = lock = cdc_timeout_count = 0;
    fence_pending = false; fence_serial = fence_done = 0;
    control_count = control_head = 0; control_staged = control_receiving = false;
    break_timed = break_expiring = false;
    applied_valid = false;
    cdc_capabilities_changed();
    cdc_reject(CDC_REJECT_NONE, 0);
    memset(&accepted_control, 0, sizeof(accepted_control));
    memcpy(line_coding, default_line, 7);
    memcpy(accepted_control.line_coding, default_line, 7);
    /* A lost owner remains attached until foreground applies its safe policy. */
    if (!owner_attached) owner_failed = false;
}

static void cdc_publish(BYTE count) {
    /* USB interrupt excluded; endpoint already free. No wait is permitted. */
    if (IsInBufferA) {
        CDC_Inbdp->BDADDR = cdc_In_bufferA; InPtr = cdc_In_bufferB;
    } else {
        CDC_Inbdp->BDADDR = cdc_In_bufferB; InPtr = cdc_In_bufferA;
    }
    CDC_Inbdp->BDCNT = count;
    cdc_publish_barrier();
    CDC_Inbdp->BDSTAT = ((CDC_Inbdp->BDSTAT ^ DTS) & DTS) | UOWN | DTSEN;
    IsInBufferA ^= 0xff;
    cdc_In_len = 0; cdc_timeout_count = 0;
}

static void cdc_tx_progress(void) {
    BYTE irq = TestGlobalUsbInterruptEnable();
    DisableGlobalUsbInterrupt();
    if (fence_pending && cdc_tx_session_status(usb_session_generation()) == CDC_IO_OK &&
        !(CDC_Inbdp->BDSTAT & UOWN)) {
        if (cdc_In_len) {
            BYTE count = cdc_In_len;
            cdc_publish(count);
            ZLPpending = count == CDC_BUFFER_SIZE;
        } else if (ZLPpending) {
            cdc_publish(0); ZLPpending = 0;
        } else {
            fence_done = fence_serial; fence_pending = false;
        }
    }
    if (irq) EnableUsbGlobalInterrupt();
}

static bool cdc_writer_ready(void) {
    uint32_t session = usb_session_generation();
    if (!cdc_can_wait() || owner_attached || owner_failed) return false; /* Console is not binary data. */
    while (fence_pending) {
        if (!cdc_can_wait() || cdc_session_status(session) != CDC_IO_OK) return false;
        cdc_tx_progress();
    }
    return cdc_session_status(session) == CDC_IO_OK;
}

cdc_io_status_t cdc_tx_try_write(uint32_t session, const BYTE *data, uint16_t size, uint16_t *written) {
    BYTE irq;
    uint16_t space, count;
    cdc_io_status_t status;
    if (!written || (!data && size)) return CDC_IO_INVALID;
    *written = 0;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    cdc_foreground_service();
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    status = cdc_tx_session_status(session);
    if (status == CDC_IO_OK && (lock || fence_pending)) status = CDC_IO_BUSY;
    if (status == CDC_IO_OK) {
        if (cdc_In_len == CDC_BUFFER_SIZE && !(CDC_Inbdp->BDSTAT & UOWN)) {
            cdc_publish(CDC_BUFFER_SIZE); ZLPpending = 1;
        }
        space = CDC_BUFFER_SIZE - cdc_In_len;
        count = size < space ? size : space;
        if (count) {
            memcpy(InPtr, data, count); InPtr += count; cdc_In_len += count;
            cdc_timeout_count = 0; *written = count;
        }
        if (cdc_In_len == CDC_BUFFER_SIZE && !(CDC_Inbdp->BDSTAT & UOWN)) {
            cdc_publish(CDC_BUFFER_SIZE); ZLPpending = 1;
        }
        if (size && !count) status = CDC_IO_PENDING;
    }
    if (irq) EnableUsbGlobalInterrupt();
    return status;
}

static cdc_io_status_t cdc_tx_begin_for(uint32_t session, cdc_tx_fence_t *fence) {
    BYTE irq;
    cdc_io_status_t status;
    if (!fence) return CDC_IO_INVALID;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    cdc_foreground_service();
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    status = cdc_tx_session_status(session);
    if (status == CDC_IO_OK && (lock || fence_pending)) status = CDC_IO_BUSY;
    if (status == CDC_IO_OK) {
        if (++fence_serial == 0) ++fence_serial;
        fence->session = session; fence->serial = fence_serial;
        fence_pending = true;
    }
    if (irq) EnableUsbGlobalInterrupt();
    if (status == CDC_IO_OK) cdc_tx_progress();
    return status;
}

cdc_io_status_t cdc_tx_fence_begin(cdc_tx_fence_t *fence) {
    return cdc_tx_begin_for(usb_session_generation(), fence);
}

cdc_io_status_t cdc_tx_submit(uint32_t session, const BYTE *data, size_t size, cdc_tx_fence_t *fence) {
    size_t offset = 0;
    cdc_io_status_t status;
    uint16_t written, count;
    if (!fence || (!data && size)) return CDC_IO_INVALID;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    if (lock) return CDC_IO_BUSY;
    while (offset < size) {
        count = size - offset > CDC_BUFFER_SIZE ? CDC_BUFFER_SIZE : (uint16_t)(size - offset);
        status = cdc_tx_try_write(session, data + offset, count, &written);
        if (status != CDC_IO_OK && status != CDC_IO_PENDING && status != CDC_IO_BUSY) return status;
        offset += written;
        if (lock) return CDC_IO_BUSY;
        cdc_tx_progress();
        cdc_foreground_service();
    }
    do {
        if (cdc_session_status(session) != CDC_IO_OK) return CDC_IO_CANCELLED;
        status = cdc_tx_begin_for(session, fence);
        if (status == CDC_IO_BUSY && !lock) { cdc_tx_progress(); cdc_foreground_service(); }
        else return status;
    } while (true);
}

cdc_io_status_t cdc_tx_fence_poll(const cdc_tx_fence_t *fence) {
    BYTE irq;
    cdc_io_status_t status;
    if (!fence || !fence->serial) return CDC_IO_INVALID;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    cdc_foreground_service();
    cdc_tx_progress();
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    status = cdc_session_status(fence->session);
    if (status == CDC_IO_OK) {
        if ((int32_t)(fence_serial - fence->serial) < 0) status = CDC_IO_INVALID;
        else if ((int32_t)(fence_done - fence->serial) >= 0) status = CDC_IO_OK;
        else {
            status = cdc_tx_session_status(fence->session);
            if (status == CDC_IO_OK) status = CDC_IO_PENDING;
        }
    }
    if (irq) EnableUsbGlobalInterrupt();
    return status;
}

cdc_io_status_t cdc_tx_fence_wait(const cdc_tx_fence_t *fence, uint32_t timeout_us) {
    cdc_io_status_t status;
    uint32_t started;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    if (timeout_us > 0x3fffffffUL || !bp_program_clock_ready()) return CDC_IO_INVALID;
    started = bp_timer_microseconds();
    do {
        status = cdc_tx_fence_poll(fence);
        if (status != CDC_IO_PENDING) return status;
        cdc_foreground_service();
        if (!bp_program_clock_ready()) return CDC_IO_INVALID;
        if (((bp_timer_microseconds() - started) & 0x7fffffffUL) >= timeout_us) return CDC_IO_TIMEOUT;
    } while (true);
}

cdc_io_status_t cdc_tx_drain(void) {
    cdc_tx_fence_t fence;
    cdc_io_status_t status;
    BYTE irq;
    uint32_t session;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    session = usb_session_generation();
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    if (fence_pending) {
        fence.session = session; fence.serial = fence_serial;
        status = CDC_IO_OK;
        if (irq) EnableUsbGlobalInterrupt();
    } else {
        if (irq) EnableUsbGlobalInterrupt();
        status = cdc_tx_begin_for(session, &fence);
    }
    if (status != CDC_IO_OK) return status;
    do {
        status = cdc_tx_fence_poll(&fence);
        if (status == CDC_IO_PENDING) cdc_foreground_service();
    } while (status == CDC_IO_PENDING);
    return status;
}

bool cdc_tx_idle(void) {
    BYTE irq = TestGlobalUsbInterruptEnable();
    bool idle;
    DisableGlobalUsbInterrupt();
    idle = cdc_configured && usb_device_state == CONFIGURED_STATE && !owner_failed &&
           !cdc_In_len && !ZLPpending && !fence_pending && !(CDC_Inbdp->BDSTAT & UOWN);
    if (irq) EnableUsbGlobalInterrupt();
    return idle;
}

bool cdc_owner_active(void) { return owner_attached || owner_failed; }

static const cdc_uart_capability_t *cdc_find_capability(const cdc_control_state_t *state, BYTE count) {
    uint32_t baud = (uint32_t)state->line_coding[0] | ((uint32_t)state->line_coding[1] << 8) |
                    ((uint32_t)state->line_coding[2] << 16) | ((uint32_t)state->line_coding[3] << 24);
    BYTE i;
    for (i = 0; i < count; ++i) {
        const cdc_uart_profile_t *p = &uart_capabilities[i].profile;
        if (p->requested_baud == baud && p->data_bits == state->line_coding[6] &&
            p->parity == state->line_coding[5] && p->stop_bits == state->line_coding[4])
            return &uart_capabilities[i];
    }
    return 0;
}

static bool cdc_control_supported(const cdc_control_state_t *state) {
    return !owner_attached || cdc_find_capability(state, owner.profile_count) != 0;
}

static uint32_t cdc_rx_boundary(void) {
    uint32_t boundary = rx_consumed + cdc_Out_len;
    if (cdc_configured && !(CDC_Outbdp->BDSTAT & UOWN) && CDC_Outbdp->BDCNT <= CDC_BUFFER_SIZE)
        boundary += CDC_Outbdp->BDCNT;
    return boundary;
}

static bool cdc_stage_control(cdc_control_kind_t kind, const cdc_control_state_t *state) {
    cdc_control_reject_t reason = CDC_REJECT_NONE;
    if (owner_failed) reason = CDC_REJECT_OWNER;
    else if (owner_attached && owner_session != usb_session_generation()) reason = CDC_REJECT_SESSION;
    else if (!cdc_control_supported(state)) {
        reason = state->line_coding[6] != 8 || state->line_coding[5] > 2 ||
                 state->line_coding[4] == 1 ? CDC_REJECT_FORMAT : CDC_REJECT_PROFILE;
    } else if (owner_attached && control_count == CDC_CONTROL_QUEUE) reason = CDC_REJECT_QUEUE;
    if (reason != CDC_REJECT_NONE) { cdc_reject(reason, state->line_coding); return false; }
    staged_control = *state; staged_kind = kind;
    staged_boundary = cdc_rx_boundary(); control_staged = true;
    return true;
}

void cdc_control_abort(void) { control_staged = control_receiving = false; }

static void cdc_commit_control(void) {
    BYTE tail;
    if (!control_staged) return;
    accepted_control = staged_control;
    memcpy(line_coding, staged_control.line_coding, 7);
    if (owner_attached) {
        tail = (control_head + control_count) % CDC_CONTROL_QUEUE;
        controls[tail].state = staged_control; controls[tail].kind = staged_kind;
        controls[tail].boundary = staged_boundary;
        cdc_publish_barrier();
        ++control_count;
    }
    control_staged = false;
}

void cdc_set_break_status(void) { cdc_commit_control(); usb_unset_in_handler(0); }

void cdc_control_snapshot(cdc_control_state_t *accepted, cdc_control_state_t *applied) {
    BYTE irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    if (accepted) *accepted = accepted_control;
    if (applied) *applied = applied_control;
    if (irq) EnableUsbGlobalInterrupt();
}

cdc_io_status_t cdc_owner_attach(const cdc_owner_t *candidate) {
    BYTE irq, i, j;
    uint32_t session;
    cdc_owner_t prepared;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    if (!candidate || !candidate->apply || !candidate->profiles || !candidate->profile_count ||
        candidate->profile_count > CDC_UART_MAX_PROFILES ||
        !bp_program_has(candidate->lease, BP_RES_UART2) || !bp_program_clock_ready()) return CDC_IO_INVALID;
    if (servicing || owner_attached || owner_failed) return CDC_IO_BUSY;
    session = usb_session_generation();
    prepared = *candidate;
    /* No owner is published while its table is constructed. USB stays enabled
     * during division/64-bit arithmetic; EP0 never invokes the solver. */
    for (i = 0; i < prepared.profile_count; ++i) {
        cdc_uart_capability_t *cap = &uart_capabilities[i];
        bp_uart_baud_status_t status;
        cap->profile = prepared.profiles[i];
        if (cap->profile.data_bits != 8 || cap->profile.parity > 2 ||
            (cap->profile.stop_bits != 0 && cap->profile.stop_bits != 2)) return CDC_IO_UNSUPPORTED;
        for (j = 0; j < i; ++j) {
            const cdc_uart_profile_t *p = &uart_capabilities[j].profile;
            if (p->requested_baud == cap->profile.requested_baud && p->data_bits == cap->profile.data_bits &&
                p->parity == cap->profile.parity && p->stop_bits == cap->profile.stop_bits) return CDC_IO_INVALID;
        }
        status = bp_uart_baud_solve(BP_UART_CLOCK_HZ, cap->profile.requested_baud, &cap->baud);
        if (status == BP_UART_BAUD_INVALID) return CDC_IO_INVALID;
        if (status != BP_UART_BAUD_OK) return CDC_IO_UNSUPPORTED;
        status = bp_uart_baud_check(&cap->baud, &cap->profile.accuracy, &cap->worst_error_ppm);
        if (status == BP_UART_BAUD_ACCURACY) return CDC_IO_ACCURACY;
        if (status != BP_UART_BAUD_OK) return CDC_IO_INVALID;
    }
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    if (session != usb_session_generation()) {
        if (irq) EnableUsbGlobalInterrupt();
        return CDC_IO_CANCELLED;
    }
    if (servicing || control_staged || control_receiving || owner_attached || owner_failed || !cdc_configured || cdc_Out_len ||
        !(CDC_Outbdp->BDSTAT & UOWN) || !cdc_tx_idle()) {
        if (irq) EnableUsbGlobalInterrupt();
        return CDC_IO_BUSY;
    }
    if (!cdc_find_capability(&accepted_control, prepared.profile_count)) {
        if (irq) EnableUsbGlobalInterrupt();
        return CDC_IO_UNSUPPORTED;
    }
    owner = prepared; owner.profiles = 0;
    owner_session = usb_session_generation(); owner_attached = true;
    cdc_capabilities_changed();
    applied_valid = false; cdc_reject(CDC_REJECT_NONE, 0);
    rx_consumed = 0; control_head = 0; control_count = 1;
    controls[0].state = accepted_control; controls[0].kind = CDC_CONTROL_SYNC; controls[0].boundary = 0;
    if (irq) EnableUsbGlobalInterrupt();
    return CDC_IO_OK;
}

static void cdc_uart_status_locked(cdc_uart_status_t *status) {
    status->session = usb_session_generation();
    status->capability_revision = capability_revision;
    status->attached = owner_attached && owner_session == status->session &&
                       !owner_failed && bp_program_valid(owner.lease);
    status->failed = owner_failed;
    status->abort_pending = owner_attached && !status->attached;
    status->profile_count = status->attached ? owner.profile_count : 0;
    status->applied_valid = status->attached && applied_valid;
    status->last_reject = last_reject;
    memcpy(status->rejected_line, rejected_line, 7);
}

cdc_io_status_t cdc_uart_status(cdc_uart_status_t *status) {
    BYTE irq;
    if (!status) return CDC_IO_INVALID;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    cdc_uart_status_locked(status);
    if (irq) EnableUsbGlobalInterrupt();
    return CDC_IO_OK;
}

cdc_io_status_t cdc_uart_capability(BYTE index, cdc_uart_capability_t *capability) {
    BYTE irq;
    cdc_io_status_t result = CDC_IO_OK;
    if (!capability) return CDC_IO_INVALID;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    if (!owner_attached || owner_failed || owner_session != usb_session_generation() ||
        !bp_program_valid(owner.lease)) result = CDC_IO_CANCELLED;
    else if (index >= owner.profile_count) result = CDC_IO_INVALID;
    else *capability = uart_capabilities[index];
    if (irq) EnableUsbGlobalInterrupt();
    return result;
}

static void cdc_uart_put32(BYTE *out, uint32_t value) {
    BYTE i;
    for (i = 0; i < 4; ++i) { out[i] = (BYTE)value; value >>= 8; }
}

static void cdc_uart_query_tail(void) {
    usb_ack_dat1(0);
    usb_unset_in_handler(0);
}

void cdc_uart_query_setup(void) {
    BYTE *packet = EP0_Outbdp->BDADDR, *out = EP0_Inbdp->BDADDR;
    BYTE page = packet[USB_wValue], index = packet[USB_wValueHigh];
    const cdc_uart_capability_t *cap = 0;
    cdc_uart_status_t status;
    uint16_t length = packet[USB_wLength] | ((uint16_t)packet[USB_wLengthHigh] << 8);
    if (packet[USB_bmRequestType] != 0xc1 || packet[USB_bRequest] != CDC_UART_QUERY_REQUEST ||
        packet[USB_wIndex] || packet[USB_wIndexHigh] || page > CDC_UART_QUERY_EPOCH) {
        usb_RequestError(); return;
    }
    cdc_uart_status_locked(&status); /* USB setup handler already excludes USB IRQ. */
    if (page >= CDC_UART_QUERY_FORMAT && page <= CDC_UART_QUERY_DIVISOR) {
        if (index >= status.profile_count) { usb_RequestError(); return; }
        cap = &uart_capabilities[index];
    } else if (index) { usb_RequestError(); return; }
    memset(out, 0, 8);
    switch (page) {
        case CDC_UART_QUERY_INFO:
            out[0] = CDC_UART_QUERY_VERSION;
            out[1] = status.attached | (status.failed << 1) | (status.applied_valid << 2) |
                     (status.abort_pending << 3);
            out[2] = status.profile_count; out[3] = (BYTE)status.last_reject;
            cdc_uart_put32(out + 4, status.session); break;
        case CDC_UART_QUERY_FORMAT:
            cdc_uart_put32(out, cap->profile.requested_baud);
            out[4] = cap->profile.data_bits; out[5] = cap->profile.parity;
            out[6] = cap->profile.stop_bits; out[7] = cap->baud.brgh; break;
        case CDC_UART_QUERY_RATE:
            cdc_uart_put32(out, cap->baud.actual_baud);
            out[4] = (BYTE)cap->baud.brg; out[5] = (BYTE)(cap->baud.brg >> 8); break;
        case CDC_UART_QUERY_ERROR:
            cdc_uart_put32(out, (uint32_t)cap->baud.error_ppm);
            cdc_uart_put32(out + 4, cap->worst_error_ppm); break;
        case CDC_UART_QUERY_POLICY:
            cdc_uart_put32(out, cap->profile.accuracy.max_error_ppm);
            cdc_uart_put32(out + 4, cap->profile.accuracy.clock_tolerance_ppm); break;
        case CDC_UART_QUERY_DIVISOR:
            cdc_uart_put32(out, cap->baud.clock_hz);
            cdc_uart_put32(out + 4, cap->baud.divisor); break;
        case CDC_UART_QUERY_ACCEPTED:
            memcpy(out, accepted_control.line_coding, 7); break;
        case CDC_UART_QUERY_APPLIED:
            if (status.applied_valid) memcpy(out, applied_control.line_coding, 7);
            out[7] = status.applied_valid; break;
        case CDC_UART_QUERY_REJECTED:
            memcpy(out, rejected_line, 7); out[7] = (BYTE)last_reject; break;
        case CDC_UART_QUERY_CONTROLS:
            out[0] = accepted_control.lines;
            out[2] = (BYTE)accepted_control.break_ms; out[3] = (BYTE)(accepted_control.break_ms >> 8);
            if (status.applied_valid) {
                out[1] = applied_control.lines;
                out[4] = (BYTE)applied_control.break_ms; out[5] = (BYTE)(applied_control.break_ms >> 8);
            }
            out[6] = control_count; out[7] = control_staged || control_receiving; break;
        case CDC_UART_QUERY_EPOCH:
            cdc_uart_put32(out, status.capability_revision);
            cdc_uart_put32(out + 4, status.session); break;
    }
    if (USB_EP0_BUFFER_SIZE == 8 && length > 8) usb_set_in_handler(0, cdc_uart_query_tail);
    usb_ack_dat1(length < 8 ? length : 8);
}

cdc_io_status_t cdc_owner_detach(void) {
    BYTE irq;
    bp_program_lease_t lease;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    if (!owner_attached || owner_failed) {
        if (irq) EnableUsbGlobalInterrupt();
        return CDC_IO_INVALID;
    }
    if (servicing || !cdc_tx_idle() || control_count || control_staged || control_receiving || applied_control.break_ms ||
        cdc_Out_len || !(CDC_Outbdp->BDSTAT & UOWN)) {
        if (irq) EnableUsbGlobalInterrupt();
        return CDC_IO_BUSY;
    }
    lease = owner.lease; owner_attached = false; applied_valid = false;
    cdc_capabilities_changed();
    if (irq) EnableUsbGlobalInterrupt();
    return bp_program_release(lease) ? CDC_IO_OK : CDC_IO_INVALID;
}

static uint16_t cdc_rx_limit(uint16_t capacity) {
    uint32_t boundary, remaining;
    if (!owner_attached) return capacity;
    if (break_expiring) return 0;
    if (!control_count && !control_staged) return capacity;
    boundary = control_count ? controls[control_head].boundary : staged_boundary;
    remaining = boundary - rx_consumed;
    return remaining < capacity ? (uint16_t)remaining : capacity;
}

cdc_io_status_t cdc_rx_try_read(uint32_t session, BYTE *data, uint16_t capacity, uint16_t *received) {
    BYTE irq;
    uint16_t count;
    cdc_io_status_t status;
    if (!received || (!data && capacity)) return CDC_IO_INVALID;
    *received = 0;
    if (!cdc_can_wait()) return CDC_IO_CONTEXT;
    cdc_foreground_service();
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    status = cdc_session_status(session);
    if (status == CDC_IO_OK && (CDC_Outbdp->BDSTAT & (UOWN | BSTALL)) == (UOWN | BSTALL)) status = CDC_IO_HALTED;
    if (status == CDC_IO_OK && !capacity) {
        if (irq) EnableUsbGlobalInterrupt();
        return CDC_IO_OK;
    }
    if (status == CDC_IO_OK) {
        capacity = cdc_rx_limit(capacity);
        if (capacity && !cdc_Out_len && !(CDC_Outbdp->BDSTAT & UOWN)) getda_cdc();
        count = capacity < cdc_Out_len ? capacity : cdc_Out_len;
        if (count) {
            memcpy(data, OutPtr, count); OutPtr += count; cdc_Out_len -= count;
            rx_consumed += count; *received = count;
        } else status = CDC_IO_PENDING;
    }
    if (irq) EnableUsbGlobalInterrupt();
    return status;
}

void cdc_foreground_service(void) {
    BYTE irq;
    uint32_t session;
    cdc_control_event_t event;
    cdc_io_status_t result;
    bool expiration = false;
    if (!cdc_can_wait() || servicing) return;
    servicing = true;
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    session = usb_session_generation();
    if (owner_attached && !bp_program_clock_ready()) owner_failed = true;
    if (owner_attached && (session != owner_session || owner_failed || !bp_program_valid(owner.lease))) {
        bp_program_lease_t lease = owner.lease;
        bp_abort_reason_t reason = session != owner_session ? lost_reason : BP_ABORT_CONTROL_FAILED;
        owner_attached = false; applied_valid = false; control_count = 0; control_staged = false;
        cdc_capabilities_changed();
        break_timed = break_expiring = false;
        /* Physical loss has a new session; fatal control failure remains gated
         * until host reconfiguration. Never mix new host data with a dead owner. */
        owner_failed = session == owner_session;
        if (irq) EnableUsbGlobalInterrupt();
        if (bp_program_valid(lease)) bp_program_abort(reason);
        servicing = false; return;
    }
    if (!owner_attached) {
        if (irq) EnableUsbGlobalInterrupt();
        servicing = false; return;
    }
    if (break_timed && ((bp_timer_microseconds() - break_started) & 0x7fffffffUL) >= (uint32_t)break_duration * 1000UL) {
        event.state = applied_control; event.state.break_ms = 0;
        event.kind = CDC_CONTROL_BREAK; expiration = true;
        break_expiring = true;
    } else if (control_count && controls[control_head].boundary == rx_consumed) {
        event = controls[control_head];
        if (event.kind != CDC_CONTROL_BREAK && event.kind != CDC_CONTROL_SYNC)
            event.state.break_ms = applied_control.break_ms;
    } else {
        if (irq) EnableUsbGlobalInterrupt();
        servicing = false; return;
    }
    if (irq) EnableUsbGlobalInterrupt();
    result = owner.apply(event.kind, &event.state,
                         cdc_find_capability(&event.state, owner.profile_count), owner.context);
    irq = TestGlobalUsbInterruptEnable(); DisableGlobalUsbInterrupt();
    if (!bp_program_valid(owner.lease)) owner_failed = true;
    if (session == usb_session_generation() && owner_attached && !owner_failed) {
        if (result == CDC_IO_OK) {
            applied_control = event.state;
            applied_valid = true;
            if (event.kind == CDC_CONTROL_BREAK || event.kind == CDC_CONTROL_SYNC) {
                break_duration = event.state.break_ms;
                break_timed = break_duration && break_duration != 0xffff;
                break_started = bp_timer_microseconds();
            }
            if (expiration) break_timed = break_expiring = false;
            else { control_head = (control_head + 1) % CDC_CONTROL_QUEUE; --control_count; }
        } else if (result != CDC_IO_PENDING && result != CDC_IO_BUSY) owner_failed = true;
    }
    if (irq) EnableUsbGlobalInterrupt();
    servicing = false;
    if (session != usb_session_generation() || owner_failed) cdc_foreground_service();
}

bool cdc_rx_available(void) {
    cdc_foreground_service();
    return !owner_attached && !owner_failed && cdc_configured && (cdc_Out_len || getOutReady());
}
