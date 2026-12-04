/*
 * This file is part of the Bus Pirate project
 * (https://github.com/BusPirate/Bus_Pirate/).
 *
 * Written and maintained by the Bus Pirate project.
 *
 * To the extent possible under law, the project has waived all copyright and
 * related or neighboring rights to Bus Pirate. This work is published from
 * United States.
 *
 * For details see: http://creativecommons.org/publicdomain/zero/1.0/
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.
 */

/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#209 additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Modified for the #209 core foundation. The inherited notice above applies
 * to the pre-existing material. Original new contributions are licensed under
 * Apache-2.0; see ../../LICENSES/Apache-2.0.txt and ../../NOTICE. Existing CC0
 * grants remain.
 */

#ifndef BP_PROC_MENU_H
#define BP_PROC_MENU_H

#define BELL 0x07

#define CMDLENMSK (BP_COMMAND_BUFFER_SIZE - 1)

extern char cmdbuf[BP_COMMAND_BUFFER_SIZE];
extern unsigned int cmdend;
extern unsigned int cmdstart;
extern bool command_error;

void print_version_info(void);

void serviceuser(void);

int getint(void);
int getint_with_spaces(void);
int getrepeat(void);
int getnumbits(void);

void consumewhitechars(void);
void changemode(void);
int bp_change_mode(int mode);
#ifdef BP_ENABLE_COMMAND_HISTORY
int cmdhistory(void);
#endif /* BP_ENABLE_COMMAND_HISTORY */

int getnumber(int def, int min, int max, int x);
#ifdef BUSPIRATEV4
long getlong(long def, int min, long max, int x);
#endif /* BUSPIRATEV4 */

#endif /* !BP_PROC_MENU_H */