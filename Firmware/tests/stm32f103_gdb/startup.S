/* SPDX-License-Identifier: Apache-2.0 */

.syntax unified
.cpu cortex-m3
.thumb

.section .vectors, "a", %progbits
.global g_vectors
.type g_vectors, %object
g_vectors:
    .word _estack
    .word Reset_Handler
    .rept 14
    .word Default_Handler
    .endr
    .rept 68
    .word Default_Handler
    .endr

.section .text.Reset_Handler, "ax", %progbits
.global Reset_Handler
.thumb_func
.type Reset_Handler, %function
Reset_Handler:
    ldr r0, =_estack
    mov sp, r0
    bl main
1:
    b 1b

.global Default_Handler
.thumb_func
.type Default_Handler, %function
Default_Handler:
1:
    b 1b

.ltorg
