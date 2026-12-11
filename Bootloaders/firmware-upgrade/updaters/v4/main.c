/* SPDX-License-Identifier: Apache-2.0
 *
 * Bus Pirate v4 ds30 -> new v5 USB DFU 1.1 bootloader updater.
 *
 * The legacy bootloader loads this image into the application partition and
 * enters it at 0x2000.  entry.s jumps to the updater at 0x2400.  The updater
 * replaces the legacy loader at 0x0400..0x1FFF with the embedded DFU loader,
 * then erases the 0x2000 entry page so the new v5 loader stays resident in DFU.
 *
 * The V4 loader and the legacy loader use the same partition; the reset GOTO
 * at 0x0000 already points at 0x0400 and is preserved.  Configuration is
 * deliberately not touched.  The updater checks CONFIG1/CONFIG2 and the
 * write-protect-disable bit before the first erase.
 */
#include <xc.h>
#include <stdint.h>
#include <stdbool.h>
#include "flash.h"
#include "image.h"

#define LOADER_START       0x0400u
#define LOADER_PAGES       LOADER_IMAGE_PAGES
#define APP_ENTRY_PAGE     0x2000u
#define APP_ENTRY          0x2000u
#define RESET_GOTO_LOW     0x0400u
#define RESET_GOTO_UPPER   0x04u

#define CONFIG3_ADDRESS    0xABFAu
#define CONFIG2_ADDRESS    0xABFCu
#define CONFIG1_ADDRESS    0xABFEu
#define CONFIG_TBLPAG      0x0002u
/* EXPECT_CONFIG1/2 and LOADER_CONFIG1/2 come from the generated
 * image_meta.h, which extracts them from the current DFU loader build.
 * Do not duplicate those values here. */
#define WPDIS_BIT          0x2000u    /* CONFIG3: 1 = write protection disabled */

#define OLD_LOADER_ENTRY   0x0400u
#define FIRMWARE_SIGNATURE 0x31415926u

#define LED_MODE           LATBbits.LATB8
#define LED_USB            LATBbits.LATB10

static void delay_ms(uint16_t milliseconds)
{
    while (milliseconds--) {
        uint16_t start = TMR1;
        while ((uint16_t)(TMR1 - start) < 250u) {
        }
    }
}

static void leds_init(void)
{
    /* RB9 is the target supply enable on this board, never an LED. */
    LATBbits.LATB9 = 0;
    TRISBbits.TRISB9 = 0;
    LATBbits.LATB8 = 0;
    LATBbits.LATB10 = 0;
    TRISBbits.TRISB8 = 0;
    TRISBbits.TRISB10 = 0;
    TMR1 = 0;
    PR1 = 0xFFFF;
    T1CON = 0x8020;
}

static void leds_off(void)
{
    LED_MODE = 0;
    LED_USB = 0;
}

static void error_loop(void)
{
    for (;;) {
        LED_MODE = 1;
        LED_USB = 0;
        delay_ms(100);
        LED_MODE = 0;
        LED_USB = 1;
        delay_ms(100);
    }
}

static void recover_to_old_loader(void)
{
    volatile uint16_t *skip = (volatile uint16_t *)0x47FA;
    volatile uint32_t *signature = (volatile uint32_t *)0x47FC;
    *skip = 1;
    *signature = FIRMWARE_SIGNATURE;
    /* A CPU reset reruns the legacy loader's C startup and preserves the
     * persistent RAM flag/signature.  Do not jump directly to its main:
     * the updater's startup has already replaced the legacy .data/.bss. */
    asm volatile ("reset");
    for (;;) {
    }
}

static uint16_t config_word(uint16_t address)
{
    uint16_t saved = TBLPAG;
    uint16_t value;
    TBLPAG = CONFIG_TBLPAG;
    value = __builtin_tblrdl(address);
    TBLPAG = saved;
    return value;
}

static void check_configuration(void)
{
    uint16_t config1 = config_word(CONFIG1_ADDRESS);
    uint16_t config2 = config_word(CONFIG2_ADDRESS);
    uint16_t config3 = config_word(CONFIG3_ADDRESS);

    if (config1 != LOADER_CONFIG1 || config2 != LOADER_CONFIG2 ||
        (config3 & WPDIS_BIT) == 0) {
        recover_to_old_loader();
    }
}

static void load_image_row(unsigned first, uint16_t low[64], uint16_t upper[64])
{
    unsigned index;
    for (index = 0; index < 64; ++index) {
        low[index] = image_low_word(first + index);
        upper[index] = image_upper_word(first + index);
    }
}

static void write_reset_vector(void)
{
    uint16_t low[64];
    uint16_t upper[64];
    unsigned index;

    for (index = 0; index < 64; ++index) {
        low[index] = 0xFFFF;
        upper[index] = 0xFF;
    }
    low[0] = RESET_GOTO_LOW;
    upper[0] = RESET_GOTO_UPPER;
    low[1] = 0;
    upper[1] = 0;
    if (!nvm_erase_page(0x0000) ||
        !nvm_program_row(0x0000, low, upper) ||
        !nvm_verify_row(0x0000, low, upper)) {
        error_loop();
    }
}

static void check_reset_vector(void)
{
    uint16_t low;
    uint8_t upper;
    uint16_t continuation_low;
    uint8_t continuation_upper;
    nvm_read_word(0x0000, &low, &upper);
    nvm_read_word(0x0002, &continuation_low, &continuation_upper);
    if (low != RESET_GOTO_LOW || upper != RESET_GOTO_UPPER ||
        continuation_low != 0 || continuation_upper != 0) {
        write_reset_vector();
    }
}

static void write_loader(void)
{
    uint16_t low[64];
    uint16_t upper[64];
    unsigned page;

    for (page = 0; page < LOADER_PAGES; ++page) {
        uint32_t page_address = LOADER_START + page * 0x400u;
        bool page_ok = false;
        unsigned attempt;

        for (attempt = 0; attempt < 2 && !page_ok; ++attempt) {
            unsigned row;
            if (!nvm_erase_page(page_address)) {
                continue;
            }
            page_ok = true;
            for (row = 0; row < 8; ++row) {
                uint32_t row_address = page_address + row * 0x80u;
                unsigned first = page * 512u + row * 64u;
                load_image_row(first, low, upper);
                if (!nvm_program_row(row_address, low, upper) ||
                    !nvm_verify_row(row_address, low, upper)) {
                    page_ok = false;
                    break;
                }
            }
        }
        if (!page_ok) {
            error_loop();
        }
    }
}

static void verify_loader_version(void)
{
    uint16_t low;
    uint8_t upper;
    nvm_read_word(0x1FF6u, &low, &upper);
    if (low != (LOADER_VERSION & 0xFFFFu) ||
        upper != (uint8_t)((uint32_t)LOADER_VERSION >> 16)) {
        error_loop();
    }
}

static void blank_application_entry(void)
{
    if (!nvm_erase_page(APP_ENTRY_PAGE) || !nvm_blank_word(APP_ENTRY)) {
        error_loop();
    }
}

static bool target_supported(void)
{
    uint16_t saved = TBLPAG;
    uint16_t identity;
    TBLPAG = 0xFF;
    identity = __builtin_tblrdl(0);
    TBLPAG = saved;
    return identity == 0x1019u;
}

int main(void)
{
    SRbits.IPL = 7;
    CLKDIV = 0;
    OSCCONbits.SOSCEN = 0;
    while (!OSCCONbits.LOCK) {
    }
    AD1PCFGL = 0xFFFF;
    AD1PCFGH = 0x0002;
    TBLPAG = 0;
    leds_init();

    if (!target_supported()) {
        recover_to_old_loader();
    }
    if (image_crc32() != LOADER_IMAGE_CRC32) {
        recover_to_old_loader();
    }
    check_configuration();
    check_reset_vector();

    LED_MODE = 1;           /* actively writing */
    write_loader();
    verify_loader_version();
    blank_application_entry();

    leds_off();
    LED_MODE = 1;
    LED_USB = 1;
    delay_ms(500);
    asm volatile ("reset");
    for (;;) {
    }
}
