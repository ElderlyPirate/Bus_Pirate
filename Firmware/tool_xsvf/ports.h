/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#209 modifications)
 * SPDX-License-Identifier: Apache-2.0
 *
 * Only the original #209 changes are new contributions under Apache-2.0.
 * The inherited XAPP058 material retains its existing terms and is not
 * relicensed by this notice.
 * See ../../NOTICE for the core contribution split.
 */

//these are the functions we need to provide for XAPP58
#ifndef xsvf_ports_h
#define xsvf_ports_h

#include "base.h"

#ifdef BP_ENABLE_JTAG_SUPPORT

#define TCK (short) 0
#define TMS (short) 1
#define TDI (short) 2

//setup the read buffer before starting
void xsvf_setup(void);

//setup the specified output pin p with val
extern void setPort(short p, short val);

//read TDO pin
extern unsigned char readTDOBit();

//read byte of xsvf
extern void readByte(unsigned char *data);

//set when the host stops feeding a chunk (the player aborts at the next
//command boundary instead of blocking forever)
extern bool xsvf_stream_stalled;

//pause one microsecond
extern void waitTime(long microsec);

#endif /* BP_USE_JTAG */

#endif
