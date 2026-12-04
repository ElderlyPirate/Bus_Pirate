/* Author: James Stephenson
 * This program runs under windows and uses the bus pirate to read/write a file in
 * ascii hex to/from an I2C eeprom.
 * Page write isn't used since chips don't have a standard write buffer size.
 * Released under the WTF license.
 *
 * Defaults to devices such as the 24FC64, note the address used is 2 bytes.
 * Smaller devices such as the 24LC08 with 1 byte addresses require the 'Rs' or 'Ws' option
 *
 * Hex file should contain space separated hex values and no line breaks, ie:
 * 0xFF 0xAA 0xBB or
 * FF AA BB
 */

/*
 * Copyright (c) 2026 Bus Pirate contributors (#202 additions only).
 * Original #202 changes only: Apache-2.0; see ../LICENSES/Apache-2.0.txt and
 * ../Firmware/protocol_i2c/NOTICE.
 * Scope: the #202 EEPROM write retry bounding, read-length/byte validation and serial timeout changes only; the inherited WTF-licensed tool remains under its original terms.
 * Boundary: core 5c1c42642be7b06d651f4cb26c485033dac284f7; all inherited
 * portions retain their existing terms.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define WRITE_MAX_ATTEMPTS 100

int main(int argc, char **argv){
	FILE *inoutpfile;
    DCB my_dcb;
	HANDLE hComm;
    DWORD bytes_written, bytes_received;
    int memaddr = 0, failcount, datalen = 0;
    unsigned char receive_buf[12], write_buf[9], curcode[5], curbincode, chipaddr, cmdlen, addrtype = 'D';

    if(argc < 4 || argc > 7){
	    printf("i2ceepromwin [com?] [chip addr 0-7] [R/W/Rs/Ws] [file] (read len) (mem addr)\n");
		return 1;
    }

	if(argv[2][0] > '7' || argv[2][0] < '0'){
		printf("Chip address out of range\n");
		return 2;
	}
	chipaddr = 0xA0 | ((argv[2][0] - '0') << 1);

	if(argc >= 6){
		if(!sscanf(argv[5], "%d", &datalen)){
			printf("Data length invalid\n");
			return 3;
		}
	}

	if(argc == 7){
		if(!sscanf(argv[6], "%d", &memaddr)){
			printf("Memory address invalid\n");
			return 3;
		}
	}

	if(argv[3][0] != 'R' && argv[3][0] != 'W'){
		printf("Must specify read or write mode\n");
		return 4;
	}

	if(argv[3][1] == 'S' || argv[3][1] == 's'){
			addrtype = 'S';
		}

	if(argv[3][0] == 'R' && datalen <= 0){
		printf("Must specify read length\n");
		return 4;
	}

	if(argv[3][0] == 'R')
		inoutpfile = fopen(argv[4], "wb");
	else
		inoutpfile = fopen(argv[4], "rb");
	if(!inoutpfile){
		printf("Error opening file: %s\n", argv[4]);
		return 2;
	}

    hComm = CreateFile(argv[1], GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if(hComm == INVALID_HANDLE_VALUE){
        printf("Error Opening Serial Port\n");
        return 3;
    }

	my_dcb.DCBlength = sizeof(my_dcb);
	GetCommState(hComm, &my_dcb);
	my_dcb.BaudRate = CBR_115200;
	my_dcb.ByteSize = 8;
	my_dcb.StopBits = ONESTOPBIT;
	my_dcb.Parity = NOPARITY;

	if(!SetCommState(hComm, &my_dcb)){
		printf("Error setting up serial port\n");
		return 4;
	}
	if(argv[3][0] == 'W'){
		COMMTIMEOUTS timeouts = {0};
		/* Bound missing replies as well as NACKs; leave read mode unchanged. */
		timeouts.ReadTotalTimeoutConstant = 1000;
		timeouts.WriteTotalTimeoutConstant = 1000;
		if(!SetCommTimeouts(hComm, &timeouts)){
			printf("Error setting serial write-mode timeouts\n");
			CloseHandle(hComm);
			fclose(inoutpfile);
			return 7;
		}
	}

	// Enter bitbang mode, then I2C mode.
	// BPv4: apply the on-board 3.3 V pull-up feed (0x51, reply accounted
	// for below) BEFORE the pull-ups engage - with the VPU jumper removed
	// the pull-ups have no reference; harmless on v3 / with the jumper
	// (reply 0x00).
	// Enable power supplies and pullup resistors
	// Check for correct version string
	WriteFile(hComm, "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\x02\x51\x4C", 23, &bytes_written, 0);
	ReadFile(hComm, receive_buf, 11, &bytes_received, 0);
	receive_buf[9] = 0;
	if(memcmp(receive_buf, "BBIO1I2C1", 9)){
		printf("Error setting up RAW I2C mode: %s\n", receive_buf);
		return 5;
	}
	Sleep(500); /* Was sleep(500): 500 SECONDS under MinGW sleep() - an 8m20s
	 * stall (issue #189).  The Windows sleep here is milliseconds. */

	// Read data
	if(argv[3][0] == 'R'){
		if(addrtype == 'S')
			cmdlen = 5;
		else
			cmdlen = 6;

		// Set the write pointer.  First the start bit...
		write_buf[0] = '\x02';
		if(cmdlen == 6){
			// For double address byte devices, three data bytes (chip write address, data address)
			write_buf[1] = '\x12';
			write_buf[2] = chipaddr;
			write_buf[3] = memaddr >> 8;
			write_buf[4] = memaddr & 0xFF;
		}
		else{
			// For single address byte devices, two data bytes (chip write address/page address, data address)
			write_buf[1] = '\x11';
			write_buf[2] = chipaddr | ((memaddr >> 7) & 0xFE);
			write_buf[3] = memaddr & 0xFF;
		}
		// ...and end with the stop bit
		write_buf[cmdlen-1] = '\x03';

		WriteFile(hComm, write_buf, cmdlen, &bytes_written, 0);
		ReadFile(hComm, receive_buf, cmdlen, &bytes_received, 0);

		// Start the read
		// Send start bit, one data byte (chip read address)
		memcpy(write_buf, "\x02\x10\xAA", 3);
		if(cmdlen == 6)
			write_buf[2] = chipaddr | 1;
		else
			write_buf[2] = chipaddr | 1 | (memaddr >> 8);

		WriteFile(hComm, write_buf, 3, &bytes_written, 0);
		ReadFile(hComm, receive_buf, 3, &bytes_received, 0);

		// Read all but the last byte, sending ACK after each.
		for(; datalen > 1; datalen--){
			// Send read command, ACK bit
			WriteFile(hComm, "\x04\x06", 2, &bytes_written, 0);
			ReadFile(hComm, receive_buf, 2, &bytes_received, 0);
			printf("%02X ", receive_buf[0]);
			fprintf(inoutpfile, "%02X ", receive_buf[0]);
		}

		// Read the last byte and NACK it (UM10204 3.2.6: the master must
		// not acknowledge the last byte before STOP), then stop and exit.
		WriteFile(hComm, "\x04\x07", 2, &bytes_written, 0);
		ReadFile(hComm, receive_buf, 2, &bytes_received, 0);
		printf("%02X ", receive_buf[0]);
		fprintf(inoutpfile, "%02X ", receive_buf[0]);

		// Stop, exit to bitbang mode and return to the terminal.
		WriteFile(hComm, "\x03\x00\x0F", 3, &bytes_written, 0);
	}

	// Write data
	else{
		failcount = 0;

		if(addrtype == 'S')
			cmdlen = 6;
		else
			cmdlen = 7;

		// Write a byte
		// Send start bit...
		write_buf[0] = '\x02';

		if(cmdlen == 7){
			// For double address byte devices, four data bytes
			// (chip write address, data address, data)
			write_buf[1] = '\x13';
			write_buf[2] = chipaddr;
		}
		else{
			// For single address byte devices, three data bytes
			// (chip write address/page address, data address, data)
			write_buf[1] = '\x12';
		}

		// ...Stop bit
		write_buf[cmdlen-1] = '\x03';

		while(fscanf(inoutpfile, "%4s", curcode) == 1){
			unsigned int code_value;
			int attempts = 0;
			if(!sscanf((char *)curcode, "%X", &code_value)){
				printf("Error processing code in file: %s", curcode);
				return 6;
			}
			if(code_value > 0xFFu){
				printf("Byte value out of range (0-FF): %s", curcode);
				return 6;
			}
			curbincode = (unsigned char)code_value;

			// Update the address and data
			if(cmdlen == 7){
				write_buf[3] = memaddr >> 8;
			}
			else{
				write_buf[2] = chipaddr | ((memaddr >> 7) & 0xFE);
			}
			write_buf[cmdlen-3] = memaddr & 0xFF;
			write_buf[cmdlen-2] = curbincode;

			// Send the write command, and check that it was successful
			// Allow a busy EEPROM to ACK, but never retry a byte forever.
			do{
				attempts++;
				failcount++;
				if(!WriteFile(hComm, write_buf, cmdlen, &bytes_written, 0) ||
				   bytes_written != cmdlen ||
				   !ReadFile(hComm, receive_buf, cmdlen, &bytes_received, 0) ||
				   bytes_received != cmdlen){
					printf("\nSerial I/O failed writing memory address 0x%X\n", memaddr);
					WriteFile(hComm, "\x03\x00\x0F", 3, &bytes_written, 0);
					CloseHandle(hComm);
					fclose(inoutpfile);
					return 7;
				}
				if(!(receive_buf[2] || receive_buf[3] || receive_buf[4] ||
				     (addrtype == 'S'?0:receive_buf[5])))
					break;
				if(attempts == WRITE_MAX_ATTEMPTS){
					printf("\nWrite failed at memory address 0x%X after %d attempts (no ACK)\n",
					       memaddr, attempts);
					WriteFile(hComm, "\x03\x00\x0F", 3, &bytes_written, 0);
					CloseHandle(hComm);
					fclose(inoutpfile);
					return 7;
				}
				Sleep(1);
			}while(1);
			printf("%02X ", curbincode);
			failcount--;
			memaddr++;
			datalen++;
		}
		printf("\n%d bytes written with %d retries\n", datalen, failcount);

		// Exit to bitbang mode and reset the buspirate
		WriteFile(hComm, "\x00\x0F", 2, &bytes_written, 0);
	}

	fclose(inoutpfile);
    return 0;
}
