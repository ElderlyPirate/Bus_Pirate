/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MCC_SIZE_PROBE
#error This optimistic size fixture must not be used as a production loader
#endif
#include <xc.h>
#include "boot/boot_process.h"
extern bool BOOT_Verify(void);

int main(void) {
    CLKDIV=0;
    AD1PCFG=0xFFFF;
    LATBbits.LATB0=0;TRISBbits.TRISB0=0;
    TRISBbits.TRISB1=1;CNPU1bits.CN5PUE=1;
    RPINR18=5;RPOR2=3;
    U1BRG=0x22;U1MODE=0x8008;U1STA=0x0400;
    BOOT_Initialize();
    if(PORTBbits.RB1 && BOOT_Verify())BOOT_StartApplication();
    for(;;)BOOT_ProcessCommand();
}
