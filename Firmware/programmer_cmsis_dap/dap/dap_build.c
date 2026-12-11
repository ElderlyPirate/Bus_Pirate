/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * The included dap.c/dap.h remain under their BSD-3-Clause license;
 * see dap/LICENSE.
 */

/*
 * Build shim for the imported Free-DAP core.
 *
 * The upstream dap.c/dap.h stay unmodified.  This file lets the project list
 * the core like the other personality sources: on v4 with the CMSIS-DAP
 * feature enabled it compiles dap.c; on v3 or a build without the feature it
 * compiles to nothing.
 */

#include "base.h"

#ifdef BP_ENABLE_CMSIS_DAP_SUPPORT
#include "dap.c"
#endif
