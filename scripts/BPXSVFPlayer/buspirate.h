#ifndef BUSPIRATE_h_
#define BUSPIRATE_h_

/*
 * Copyright (c) 2026 Bus Pirate contributors (#227 additions only).
 * Original #227 changes only: Apache-2.0; see ../LICENSES/Apache-2.0.txt and ../Firmware/protocol_jtag/NOTICE.
 * Scope: the #227 host protocol declarations only; the inherited host tool retains its existing terms.
 * Boundary: core 5c1c42642be7b06d651f4cb26c485033dac284f7; all inherited
 * portions retain their existing terms.
 */

#include <stdint.h>



#endif


#define ERR  -1
#define BBIO 0x00
#define SPI 0x01
#define I2C 0x02
#define ART  0x03
#define OWD  0x04
#define RAW  0X05
#define JTAG 0x18


uint32_t BP_WriteToPirate(int , char *);
int BP_EnableBinary(int);
int BP_EnableMode(int , char );
uint32_t BP_WriteToPirateNoCheck(int fd, char * val);
