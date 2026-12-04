/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * Original #214 Bus Pirate v3 configuration, kept in C for current XC16
 * support. See ../NOTICE and ../../LICENSES/Apache-2.0.txt.
 */
#include <xc.h>
#pragma config FNOSC = FRCPLL
#pragma config OSCIOFNC = ON
#pragma config POSCMOD = NONE
#pragma config I2C1SEL = PRI
#pragma config IESO = OFF
#pragma config FCKSM = CSDCMD
#pragma config JTAGEN = OFF
#pragma config GCP = OFF
#pragma config GWRP = OFF
#pragma config FWDTEN = OFF
#pragma config ICS = PGx1
