/*
 * This file is part of the Bus Pirate project
 * (http://code.google.com/p/the-bus-pirate/).
 *
 * Initially written by Chris van Dongen, 2010.
 *
 * Written and maintained by the Bus Pirate project.
 *
 * To the extent possible under law, the project has waived all copyright and
 * related or neighboring rights to Bus Pirate.  This work is published from
 * United States.
 *
 * For details see: http://creativecommons.org/publicdomain/zero/1.0/
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.
 */

/*
 * SPDX-FileCopyrightText: 2026 Bus Pirate contributors (#212 additions)
 * SPDX-License-Identifier: CC0-1.0 AND Apache-2.0
 *
 * Original #212 changes are licensed under Apache-2.0; the inherited
 * CC0 notice above applies to the pre-existing material. See ../../LICENSES/Apache-2.0.txt and
 * NOTICE. Earlier CC0 grants remain; inherited core/third-party portions
 * are not relicensed.
 * Scope: the #212 BASIC interface declarations only.
 */

/**
 * @file basic.h
 *
 * @brief BASIC interpreter functions definition file.
 */

#ifndef BP_BASIC_H
#define BP_BASIC_H

#include "configuration.h"

#ifdef BP_ENABLE_BASIC_SUPPORT

/**
 * @brief Clears any previously loaded BASIC program and resets the internal
 * variables state to a clean slate.
 */
void bp_basic_initialize(void);

/**
 * @brief Activates the interactive BASIC interpreter, resuming to normal
 * operations only after the user actively exits the interpreter itself.
 */
void bp_basic_enter_interactive_interpreter(void);

#endif /* BP_ENABLE_BASIC_SUPPORT */

#endif /* !BP_BASIC_H */
