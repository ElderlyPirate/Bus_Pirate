/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Native-test stand-in for the firmware base.h.
 *
 * The production dap_core.c/dap_queue.c include base.h before their feature
 * guard; the host harness has no firmware tree, so it supplies the one macro
 * the guard needs.
 */

#ifndef BP_CMSIS_DAP_TEST_BASE_H
#define BP_CMSIS_DAP_TEST_BASE_H

#define BP_ENABLE_CMSIS_DAP_SUPPORT

#endif /* !BP_CMSIS_DAP_TEST_BASE_H */
