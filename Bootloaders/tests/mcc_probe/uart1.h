/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MCC_SIZE_PROBE
#error This polling-only size fixture is not production board support
#endif
#ifndef PROBE_UART1_H
#define PROBE_UART1_H
#include <xc.h>
#include <stdint.h>
#include <stdbool.h>
static inline bool UART1_IsRxReady(void) { return U1STAbits.URXDA; }
static inline bool UART1_IsTxReady(void) { return !U1STAbits.UTXBF; }
static inline bool UART1_IsTxDone(void) { return U1STAbits.TRMT; }
static inline uint8_t UART1_Read(void) { return U1RXREG; }
static inline void UART1_Write(uint8_t value) { U1TXREG=value; }
#endif
