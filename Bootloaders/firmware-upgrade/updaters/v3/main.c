/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Bus Pirate v3 ds30 -> new v5 P24QP/AN1157 bootloader updater.
 *
 * The host uploads this application through the old ds30 bootloader into
 * application flash.  It starts at 0x8000; the host also writes the old
 * loader's relocated entry at 0xA7FC so the ds30 timeout hands control here.
 * Nothing in the loader page is touched until the embedded P24QP image has
 * passed its CRC and the host has explicitly sent the GO frame.  The final
 * reset GOTO is committed only after the loader page has been written and
 * read back.
 */
#include <xc.h>
#include <stdint.h>
#include <stdbool.h>
#include "flash.h"
#include "image.h"

#define LOADER_PAGE_START   LOADER_REGION_START
#define APP_ENTRY           0xA7FCu
#define APP_ENTRY_PAGE      0xA400u
#define RESET_ROW           0x0000u
#define RESET_GOTO_LOW      0xA800u
#define RESET_GOTO_UPPER    0x04u

#define GO_A5  0xA5u
#define GO_5A  0x5Au
#define GO_B   0x42u
#define GO_P   0x50u
#define GO_VER 0x01u

static void uart_init(void)
{
    RPINR18 = 5;            /* U1RX on RP5 */
    RPOR2 = 3;              /* RP4 is U1TX */
    U1MODE = 0x8008;        /* UARTEN, BRGH */
    U1STA = 0x400;          /* UTXEN */
    U1BRG = 0x22;           /* 115200 at FCY 16 MHz */
}

static void uart_putc(char c)
{
    while (U1STAbits.UTXBF) {
    }
    U1TXREG = (uint8_t)c;
}

static void uart_puts(const char *text)
{
    while (*text) {
        uart_putc(*text++);
    }
}

static void uart_hex32(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    int shift;
    for (shift = 28; shift >= 0; shift -= 4) {
        uart_putc(digits[(value >> shift) & 0xFu]);
    }
}

static void delay_ms(uint16_t milliseconds)
{
    while (milliseconds--) {
        uint16_t start = TMR1;
        while ((uint16_t)(TMR1 - start) < 250u) {
        }
    }
}

static int uart_get_1ms(void)
{
    uint16_t start = TMR1;
    while ((uint16_t)(TMR1 - start) < 250u) {
        if (U1STAbits.URXDA) {
            return (int)(U1RXREG & 0xFF);
        }
    }
    return -1;
}

static void timer_init(void)
{
    TMR1 = 0;
    PR1 = 0xFFFF;
    T1CON = 0x8020;         /* TON=1, TCKPS=1:64 */
}

static void fatal(uint32_t code, bool loader_touched)
{
    uart_puts("BP3-MIGRATE FAIL ");
    uart_hex32(code);
    uart_puts("\r\n");
    if (!loader_touched) {
        /* The old ds30 page is still intact; re-enter its BLJUMP entry. */
        asm volatile ("mov #0xABF8, w1\n\tgoto w1");
    }
    for (;;) {
        LATAbits.LATA1 ^= 1;
        delay_ms(100);
    }
}

static void wait_for_go(void)
{
    static const uint8_t frame[6] = {
        GO_A5, GO_5A, GO_B, GO_P, GO_VER,
        GO_A5 ^ GO_5A ^ GO_B ^ GO_P ^ GO_VER
    };
    unsigned matched = 0;
    uint32_t elapsed = 0;

    while (elapsed < 60000u) {
        int value = uart_get_1ms();
        uint8_t byte;
        if (value < 0) {
            ++elapsed;
            continue;
        }
        elapsed = 0;
        byte = (uint8_t)value;
        if (byte == frame[matched]) {
            if (++matched == sizeof(frame)) {
                return;
            }
        } else {
            matched = (byte == frame[0]) ? 1u : 0u;
        }
    }
    fatal(2, false);        /* no GO: old ds30 loader still intact */
}

static void make_blank_row(uint16_t low[64], uint16_t upper[64])
{
    unsigned i;
    for (i = 0; i < 64; ++i) {
        low[i] = 0xFFFF;
        upper[i] = 0xFF;
    }
}

static void load_image_row(unsigned first, uint16_t low[64], uint16_t upper[64])
{
    unsigned i;
    for (i = 0; i < 64; ++i) {
        low[i] = image_low_word(first + i);
        upper[i] = image_upper_word(first + i);
    }
}

static void write_loader(void)
{
    uint16_t low[64];
    uint16_t upper[64];
    unsigned attempt;

    /* Erase the loader page exactly once per attempt, then write all eight
     * rows.  A row retry must re-erase and rewrite the whole page, never
     * erase an earlier row after it has been programmed. */
    for (attempt = 0; attempt < 2; ++attempt) {
        unsigned row;
        bool page_ok;
        if (!nvm_erase_page(LOADER_PAGE_START)) {
            continue;
        }
        page_ok = true;
        for (row = 0; row < 8; ++row) {
            uint32_t address = LOADER_PAGE_START + row * 0x80u;
            load_image_row(row * 64u, low, upper);
            if (!nvm_program_row(address, low, upper) ||
                !nvm_verify_row(address, low, upper)) {
                page_ok = false;
                break;
            }
        }
        if (page_ok) {
            uart_puts("BP3-MIGRATE loader OK\r\n");
            return;
        }
    }
    fatal(0x20, true);
}

static void blank_app_entry(void)
{
    if (!nvm_erase_page(APP_ENTRY_PAGE) ||
        !nvm_blank_word(APP_ENTRY) || !nvm_blank_word(APP_ENTRY + 2u)) {
        fatal(0x30, true);
    }
    uart_puts("BP3-MIGRATE entry blanked\r\n");
}

static void write_reset_vector(void)
{
    uint16_t low[64];
    uint16_t upper[64];

    make_blank_row(low, upper);
    low[0] = RESET_GOTO_LOW;
    upper[0] = RESET_GOTO_UPPER;
    low[1] = 0;
    upper[1] = 0;
    if (!nvm_erase_page(RESET_ROW) ||
        !nvm_program_row(RESET_ROW, low, upper) ||
        !nvm_verify_row(RESET_ROW, low, upper)) {
        fatal(0x40, true);
    }
    uart_puts("BP3-MIGRATE reset OK\r\n");
}

static bool target_supported(void)
{
    uint16_t saved = TBLPAG;
    uint16_t identity;
    TBLPAG = 0xFF;
    identity = __builtin_tblrdl(0);
    TBLPAG = saved;
    return identity == 0x0447u;
}

int main(void)
{
    uint32_t crc;

    SRbits.IPL = 7;         /* mask every interrupt priority */
    CLKDIV = 0;
    OSCCONbits.SOSCEN = 0;
    while (!OSCCONbits.LOCK) {
    }
    AD1PCFG = 0xFFFF;
    TBLPAG = 0;
    TRISAbits.TRISA1 = 0;   /* MODE LED only; leave other PORTA pins alone */
    LATAbits.LATA1 = 1;

    timer_init();
    uart_init();

    if (!target_supported()) {
        fatal(3, false);
    }
    uart_puts("BP3-MIGRATE 1 ");
    crc = image_crc32();
    uart_puts("image=");
    uart_hex32(crc);
    uart_puts("\r\n");
    if (crc != LOADER_IMAGE_CRC32) {
        fatal(1, false);
    }

    wait_for_go();
    uart_puts("BP3-MIGRATE GO\r\n");

    write_loader();
    blank_app_entry();
    write_reset_vector();

    uart_puts("BP3-MIGRATE PASS\r\n");
    while (!U1STAbits.TRMT) {
    }
    asm volatile ("reset");
    for (;;) {
    }
}
