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
        
// JTR V0.2a   // 26th Jan 2012        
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

#ifndef __CDC_H__
#define __CDC_H__

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "programming.h"
#include "uart_baud.h"

typedef enum {
    CDC_IO_OK, CDC_IO_PENDING, CDC_IO_CANCELLED, CDC_IO_HALTED,
    CDC_IO_BUSY, CDC_IO_CONTEXT, CDC_IO_INVALID, CDC_IO_TIMEOUT,
    CDC_IO_UNSUPPORTED, CDC_IO_ACCURACY
} cdc_io_status_t;
typedef struct { uint32_t session, serial; } cdc_tx_fence_t;
typedef struct {
    BYTE line_coding[7];
    BYTE lines; /* bit 0 DTR, bit 1 RTS; logical states, no fixed pin mapping */
    uint16_t break_ms; /* 0 stop, FFFF indefinite, otherwise finite duration */
} cdc_control_state_t;
typedef enum { CDC_CONTROL_SYNC, CDC_CONTROL_LINE, CDC_CONTROL_LINES, CDC_CONTROL_BREAK } cdc_control_kind_t;
/* Exact nominal request/format tuples, not ranges or a Cartesian product of
 * masks. A profile is a declaration of transport/target qualification by its
 * owner, NOT automatic qualification by core. No built-in high-speed whitelist. */
#define CDC_UART_MAX_PROFILES 16u
typedef struct {
    uint32_t requested_baud;
    BYTE data_bits, parity, stop_bits; /* CDC wire encodings: 8, 0/1/2, 0/2. */
    bp_uart_baud_policy_t accuracy;
} cdc_uart_profile_t;
typedef struct {
    cdc_uart_profile_t profile;
    bp_uart_baud_result_t baud;
    uint32_t worst_error_ppm;
} cdc_uart_capability_t;
typedef enum {
    CDC_REJECT_NONE = 0, CDC_REJECT_FORMAT = 1, CDC_REJECT_PROFILE = 2,
    CDC_REJECT_QUEUE = 3, CDC_REJECT_SESSION = 4, CDC_REJECT_OWNER = 5,
    CDC_REJECT_MALFORMED = 6, CDC_REJECT_BREAK = 7
} cdc_control_reject_t;
typedef struct {
    uint32_t session, capability_revision;
    bool attached, failed, applied_valid, abort_pending;
    BYTE profile_count;
    cdc_control_reject_t last_reject;
    BYTE rejected_line[7];
} cdc_uart_status_t;
typedef cdc_io_status_t (*cdc_control_apply_fn)(cdc_control_kind_t kind,
                          const cdc_control_state_t *state,
                          const cdc_uart_capability_t *capability, void *context);
typedef struct {
    bp_program_lease_t lease;
    const cdc_uart_profile_t *profiles;
    BYTE profile_count;
    bool break_supported;
    cdc_control_apply_fn apply;
    void *context;
} cdc_owner_t;

/* Checked programming data plane. Generation comes from usb_session_generation.
 * try_write/begin/poll/read never wait; pointers are copied, not borrowed across reset. One foreground
 * producer owns TX. begin seals all preceding bytes (including a final ZLP) and
 * excludes later writers until completion. Completed tokens remain valid within
 * their session for <2^31 subsequent fences. Cancellation means delivery is
 * indeterminate, NOT that the host received no bytes. USB ACK != host-app read. */
cdc_io_status_t cdc_tx_try_write(uint32_t session, const BYTE *data, uint16_t size, uint16_t *written);
/* Foreground blocking submission, cancellation-aware under backpressure. OK
 * means all bytes accepted and a sealed fence created, NOT host completion.
 * Poll/wait the returned fence for that distinction. No wait under a legacy
 * borrowed-span lock; BUSY reports misuse instead of deadlocking. */
cdc_io_status_t cdc_tx_submit(uint32_t session, const BYTE *data, size_t size, cdc_tx_fence_t *fence);
cdc_io_status_t cdc_tx_fence_begin(cdc_tx_fence_t *fence);
cdc_io_status_t cdc_tx_fence_poll(const cdc_tx_fence_t *fence);
cdc_io_status_t cdc_tx_fence_wait(const cdc_tx_fence_t *fence, uint32_t timeout_us);
cdc_io_status_t cdc_tx_drain(void); /* legacy infinite-backpressure wait, cancellation-aware */
bool cdc_tx_idle(void);
cdc_io_status_t cdc_rx_try_read(uint32_t session, BYTE *data, uint16_t capacity, uint16_t *received);

/* Attach only with an exclusive valid core lease and empty data queues. The
 * profiles are copied/solved/accuracy-checked in foreground at attach; EP0
 * only looks up the immutable table, with no division, owner code or SFR writes.
 * Unsupported requests STALL BEFORE status acceptance. No baud substitution.
 * Duplicate tuples and unsupported PIC24 formats fail attach. Profiles require
 * UART2 in the lease. INVALID/UNSUPPORTED/ACCURACY distinguish attach failures.
 * Committed
 * controls are queued, never coalesced; a full queue STALLs, never drops an edge.
 * service applies callbacks ONLY in foreground, after earlier OUT bytes have
 * been consumed and before later bytes can be read. Callback returns PENDING
 * for a nonblocking hardware-drain barrier, OK after application, any other
 * status for fatal failure (safe lease abort; data stays closed until reconnect).
 * The owner must call service regularly; finite BREAK expiration is foreground
 * scheduled, not a hard-real-time pulse generator. USB reset/deconfiguration
 * invalidates tokens immediately; service applies the lease's predeclared safe
 * pin policy then notifies its abort callback. No ISR performs target cleanup.
 * Call service at bounded intervals chosen for the target's abort latency and
 * BREAK tolerance, also during host backpressure and idle periods. No universal
 * service period is implied. Callbacks are bounded, nonblocking and must not
 * reenter CDC I/O/attach/detach (rejected with CONTEXT/BUSY). The state pointer
 * is callback-scoped; the capability supplies the exact validated BRGH/BRG plan
 * for that event (not the newest accepted setting). Do not solve it differently.
 * Profile input storage is needed only during attach; context must outlive
 * detach/abort. IRQs stay enabled: session loss can interrupt a callback; core
 * discards its result and applies the safe policy before further data access.
 * RX boundaries are captured when staging the control (SETUP for lines/BREAK,
 * data stage for line coding), and become durable only at status completion.
 * No physical DTR/RTS/baud mapping is installed by core. BREAK-capable USB
 * personalities must also advertise it in their own ACM descriptor. */
cdc_io_status_t cdc_owner_attach(const cdc_owner_t *owner);
cdc_io_status_t cdc_owner_detach(void);
bool cdc_owner_active(void);
void cdc_foreground_service(void);
void cdc_control_snapshot(cdc_control_state_t *accepted, cdc_control_state_t *applied);
/* Foreground snapshots, no waits/service/callbacks. Session loss invalidates
 * capabilities/applied state; reconfiguration does not resurrect the owner.
 * last_reject persists through successful controls, cleared at attach/loss.
 * GET_LINE_CODING remains the accepted nominal request, never rounded actual. */
cdc_io_status_t cdc_uart_capability(BYTE index, cdc_uart_capability_t *capability);
cdc_io_status_t cdc_uart_status(cdc_uart_status_t *status);
/* Optional read-only vendor/interface request for an owner's setup mux. Nothing
 * installs it in the default terminal. See UART_INTEGRATION.md for wire pages.
 * Handler STALLs unknown/malformed requests; it never changes target state. */
#define CDC_UART_QUERY_REQUEST 0x5au
#define CDC_UART_QUERY_VERSION 1u
enum {
    CDC_UART_QUERY_INFO = 0, CDC_UART_QUERY_FORMAT = 1, CDC_UART_QUERY_RATE = 2,
    CDC_UART_QUERY_ERROR = 3, CDC_UART_QUERY_POLICY = 4, CDC_UART_QUERY_DIVISOR = 5,
    CDC_UART_QUERY_ACCEPTED = 6, CDC_UART_QUERY_APPLIED = 7, CDC_UART_QUERY_REJECTED = 8,
    CDC_UART_QUERY_CONTROLS = 9, CDC_UART_QUERY_EPOCH = 10
};
void cdc_uart_query_setup(void);
bool cdc_rx_available(void); /* legacy terminal path: no data while an owner is attached */
void cdc_session_lost(bp_abort_reason_t reason); /* USB stack, after endpoint retirement */
void cdc_control_abort(void); /* new SETUP aborts only the uncommitted stage */
void cdc_set_break_status(void);

void cdc_setup(void);
void cdc_set_line_coding_data(void);
void cdc_set_line_coding_status(void);
void cdc_get_line_coding(void);
void cdc_set_control_line_state_status(void);
void user_configured_init(void); // JTR added. Sets up CDC endpoints after device configured.
void WaitInReady(void);
void WaitOutReady(void);
BYTE getInReady(void);
BYTE getOutReady(void);
BYTE getda_cdc(void);
void SendZLP(void);
BYTE getc_cdc(void);
void putc_cdc(BYTE c);
void CDC_Flush_In_Now(void);
void CDCFlushOnTimeout(void);
BYTE poll_getc_cdc(BYTE * c);
BYTE peek_getc_cdc(BYTE * c);
void initCDC(void);
extern volatile BYTE cdc_In_len, cdc_Out_len;

void setLock(void);
/* Legacy console/span APIs are not the programming data plane. Borrowed spans
 * have no completion or generation token; use the checked APIs for owners.
 * Close commits the partial packet before releasing SOF exclusion. */
void freeLock(void);
/* Copy at most the advertised span, then commit that count under setLock().
 * Bus reset invalidates outstanding spans; never retain one across reconnect. */
void write_cdc(uint16_t);
BYTE* getinbuf_cdc(uint16_t* bufsize);
BYTE* getoutbuf_cdc(uint16_t* bufsize);
uint16_t read_cdc(BYTE* data, uint16_t count);

// CDC Request Codes
#define CDC_SEND_ENCAPSULATED_COMMAND                                           0x00
#define CDC_GET_ENCAPSULATED_RESPONSE                                           0x01
#define CDC_SET_COMM_FEATURE                                                    0x02
#define CDC_GET_COMM_FEATURE                                                    0x03
#define CDC_CLEAR_COMM_FEATURE                                                  0x04
//              RESERVED (future use)                                           0x05-0x0F
#define CDC_SET_AUX_LINE_STATE                                                  0x10
#define CDC_SET_HOOK_STATE                                                      0x11
#define CDC_PULSE_SETUP                                                         0x12
#define CDC_SEND_PULSE                                                          0x13
#define CDC_SET_PULSE_TIME                                                      0x14
#define CDC_RING_AUX_JACK                                                       0x15
//              RESERVED (future use)                                           0x16-0x1F
#define CDC_SET_LINE_CODING                                                     0x20
#define CDC_GET_LINE_CODING                                                     0x21
#define CDC_SET_CONTROL_LINE_STATE                                              0x22
#define CDC_SEND_BREAK                                                          0x23
//              RESERVED (future use)                                           0x24-0x2F
#define CDC_SET_RINGER_PARMS                                                    0x30
#define CDC_GET_RINGER_PARMS                                                    0x31
#define CDC_SET_OPERATION_PARMS                                                 0x32
#define CDC_GET_OPERATION_PARMS                                                 0x33
#define CDC_SET_LINE_PARMS                                                      0x34
#define CDC_GET_LINE_PARMS                                                      0x35
#define CDC_DIAL_DIGITS                                                         0x36
#define CDC_SET_UNIT_PARAMETER                                                  0x37
#define CDC_GET_UNIT_PARAMETER                                                  0x38
#define CDC_CLEAR_UNIT_PARAMETER                                                0x39
#define CDC_GET_PROFILE                                                         0x3A
//              RESERVED (future use)                                           0x3B-0x3F
#define CDC_SET_ETHERNET_MULTICAST_FILTERS                                      0x40
#define CDC_SET_ETHERNET_POWER_MANAGEMENT_PATTERN_FILTER                        0x41
#define CDC_GET_ETHERNET_POWER_MANAGEMENT_PATTERN_FILTER                        0x42
#define CDC_SET_ETHERNET_PACKET_FILTER                                          0x43
#define CDC_GET_ETHERNET_STATISTIC                                              0x44
//              RESERVED (future use)                                           0x45-0x4F
#define CDC_SET_ATM_DATA_FORMAT                                                 0x50
#define CDC_GET_ATM_DEVICE_STATISTICS                                           0x51
#define CDC_SET_ATM_DEFAULT_VC                                                  0x52
#define CDC_GET_ATM_VC_STATISTICS                                               0x53
//              RESERVED (future use)                                           0x54-0x5F
//              MDLM Semantic-Model specific Requests                           0x60–0x7F
//              RESERVED (future use)                                           0x80-0xFF

// CDC Notification Codes
#define CDC_NETWORK_CONNECTION                                                  0x00
#define CDC_RESPONSE_AVAILABLE                                                  0x01
//              RESERVED (future use)                                           0x02-0x07
#define CDC_AUX_JACK_HOOK_STATE                                                 0x08
#define CDC_RING_DETECT                                                         0x09
//              RESERVED (future use)                                           0x0A-0x1F
#define CDC_SERIAL_STATE                                                        0x20
//              RESERVED (future use)                                           0x21-0x27
#define CDC_CALL_STATE_CHANGE                                                   0x28
#define CDC_LINE_STATE_CHANGE                                                   0x29
#define CDC_CONNECTION_SPEED_CHANGE                                             0x2A
//              RESERVED                                                        0x2B-0x3F
//              MDML SEMANTIC-MODEL-SPECIFIC NOTIFICATION                       0x40-0x5F
//              RESERVED (future use)                                           0x60-0xFF
#endif
