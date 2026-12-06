/*
 * FreeRTOS Kernel V11.3.3
 * Copyright (C) 2021 Amazon.com, Inc. or its affiliates. All Rights Reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * https://www.FreeRTOS.org
 * https://github.com/FreeRTOS
 *
 */

/*
 * S-mode variant of the GCC/RISC-V port.  Only the direct-mode handler
 * (stvec MODE=0) is provided.  The tick is STIP forwarded by the M-mode shim;
 * a yield is always SSIP (set directly or by the shim), never an exception.
 */

#include "portContext.h"
#include "portShim.h"

#if __riscv_xlen != 64
    #error "The RISC-V_SV39 port requires RV64."
#endif

.global xPortStartFirstTask
.global pxPortInitialiseStack
.global freertos_risc_v_trap_handler

.extern vTaskSwitchContext
.extern xTaskIncrementTick
.extern pullNextTime
.extern uxTimerIncrementsForOneTick
.extern xTaskReturnAddress

.weak freertos_risc_v_application_exception_handler
.weak freertos_risc_v_application_interrupt_handler
/*-----------------------------------------------------------*/

.macro portUPDATE_TIMER_COMPARE
    load_x  t0, pullNextTime
    ld      a0, 0( t0 )
    li      a7, portECALL_SHIM_SET_TIMER
    ecall
    ld      t1, uxTimerIncrementsForOneTick
    add     t1, t1, a0
    sd      t1, 0( t0 )
    .endm
/*-----------------------------------------------------------*/

/* Same frame layout as GCC/RISC-V; tasks start in S-mode (SPP=S, SPIE=1). */
.section .text.pxPortInitialiseStack
pxPortInitialiseStack:
    addi a0, a0, -portWORD_SIZE         /* Space for critical nesting count. */
    store_x x0, 0(a0)                   /* Critical nesting count starts at 0 for every task. */

    addi a0, a0, -(22 * portWORD_SIZE)  /* Space for registers x10-x31. */
    store_x a2, 0(a0)                   /* Task parameters (pvParameters parameter) goes into register x10/a0 on the stack. */

    addi a0, a0, -(6 * portWORD_SIZE)   /* Space for registers x5-x9 + taskReturnAddress (register x1). */
    load_x t0, xTaskReturnAddress
    store_x t0, 0(a0)                   /* Return address onto the stack. */

    csrr t0, sstatus
    andi t0, t0, ~portSSTATUS_SIE
    ori  t0, t0, ( portSSTATUS_SPIE | portSSTATUS_SPP )

#if( configENABLE_FPU == 1 )
    /* Mark the FPU as clean in the sstatus value. */
    li t1, ~MSTATUS_FS_MASK
    and t0, t0, t1
    li t1, MSTATUS_FS_CLEAN
    or t0, t0, t1
#endif

#if( configENABLE_VPU == 1 )
    /* Mark the VPU as clean in the sstatus value. */
    li t1, ~MSTATUS_VS_MASK
    and t0, t0, t1
    li t1, MSTATUS_VS_CLEAN
    or t0, t0, t1
#endif

    addi a0, a0, -portWORD_SIZE
    store_x t0, 0(a0)                   /* sstatus onto the stack. */

    addi t0, x0, portasmADDITIONAL_CONTEXT_SIZE /* The number of chip specific additional registers. */
chip_specific_stack_frame:              /* First add any chip specific registers to the stack frame being created. */
    beq t0, x0, 1f                      /* No more chip specific registers to save. */
    addi a0, a0, -portWORD_SIZE         /* Make space for chip specific register. */
    store_x x0, 0(a0)                   /* Give the chip specific register an initial value of zero. */
    addi t0, t0, -1                     /* Decrement the count of chip specific registers remaining. */
    j chip_specific_stack_frame         /* Until no more chip specific registers. */
1:

    addi a0, a0, -portWORD_SIZE
    store_x a1, 0(a0)                   /* sret value (pxCode parameter) onto the stack. */
    ret
/*-----------------------------------------------------------*/

.section .text.xPortStartFirstTask
xPortStartFirstTask:
    load_x  sp, pxCurrentTCB            /* Load pxCurrentTCB. */
    load_x  sp, 0( sp )                 /* Read sp from first TCB member. */

    load_x  x1, 0( sp ) /* Note for starting the scheduler the exception return address is used as the function return address. */

    portasmRESTORE_ADDITIONAL_REGISTERS /* Defined in freertos_risc_v_chip_specific_extensions.h to restore any registers unique to the RISC-V implementation. */

    load_x  x5, 1 * portWORD_SIZE( sp ) /* Initial sstatus into x5 (t0). */
    ori     x5, x5, portSSTATUS_SIE     /* Set SIE so the first task starts with interrupts enabled - required as returns with ret not sret. */
    csrw    sstatus, x5                 /* Interrupts enabled from here! */

    load_x  x7,  5  * portWORD_SIZE( sp )   /* t2 */
    load_x  x8,  6  * portWORD_SIZE( sp )   /* s0/fp */
    load_x  x9,  7  * portWORD_SIZE( sp )   /* s1 */
    load_x  x10, 8  * portWORD_SIZE( sp )   /* a0 */
    load_x  x11, 9  * portWORD_SIZE( sp )   /* a1 */
    load_x  x12, 10 * portWORD_SIZE( sp )   /* a2 */
    load_x  x13, 11 * portWORD_SIZE( sp )   /* a3 */
    load_x  x14, 12 * portWORD_SIZE( sp )   /* a4 */
    load_x  x15, 13 * portWORD_SIZE( sp )   /* a5 */
    load_x  x16, 14 * portWORD_SIZE( sp )   /* a6 */
    load_x  x17, 15 * portWORD_SIZE( sp )   /* a7 */
    load_x  x18, 16 * portWORD_SIZE( sp )   /* s2 */
    load_x  x19, 17 * portWORD_SIZE( sp )   /* s3 */
    load_x  x20, 18 * portWORD_SIZE( sp )   /* s4 */
    load_x  x21, 19 * portWORD_SIZE( sp )   /* s5 */
    load_x  x22, 20 * portWORD_SIZE( sp )   /* s6 */
    load_x  x23, 21 * portWORD_SIZE( sp )   /* s7 */
    load_x  x24, 22 * portWORD_SIZE( sp )   /* s8 */
    load_x  x25, 23 * portWORD_SIZE( sp )   /* s9 */
    load_x  x26, 24 * portWORD_SIZE( sp )   /* s10 */
    load_x  x27, 25 * portWORD_SIZE( sp )   /* s11 */
    load_x  x28, 26 * portWORD_SIZE( sp )   /* t3 */
    load_x  x29, 27 * portWORD_SIZE( sp )   /* t4 */
    load_x  x30, 28 * portWORD_SIZE( sp )   /* t5 */
    load_x  x31, 29 * portWORD_SIZE( sp )   /* t6 */

    load_x  x5, portCRITICAL_NESTING_OFFSET * portWORD_SIZE( sp )    /* Obtain xCriticalNesting value for this task from task's stack. */
    load_x  x6, pxCriticalNesting           /* Load the address of xCriticalNesting into x6. */
    store_x x5, 0( x6 )                     /* Restore the critical nesting value for this task. */

    load_x  x5, 3 * portWORD_SIZE( sp )     /* Initial x5 (t0) value. */
    load_x  x6, 4 * portWORD_SIZE( sp )     /* Initial x6 (t1) value. */

    addi    sp, sp, portCONTEXT_SIZE
    ret
/*-----------------------------------------------------------*/

/* Called with a0 = scause, a1 = sepc, a2 = stval. */
freertos_risc_v_application_exception_handler:
    j .
/*-----------------------------------------------------------*/

freertos_risc_v_application_interrupt_handler:
    j .
/*-----------------------------------------------------------*/

.section .text.freertos_risc_v_trap_handler
.align 8
freertos_risc_v_trap_handler:
    portcontextSAVE_CONTEXT_INTERNAL

    csrr a0, scause
    csrr a1, sepc
    store_x a1, 0( sp )
    csrr a2, stval
    load_x sp, xISRStackTop

    bge a0, x0, handle_exception

handle_interrupt:
    slli t0, a0, 1
    srli t0, t0, 1

    li t1, portSCAUSE_STI
    beq t0, t1, handle_tick
    li t1, portSCAUSE_SSI
    beq t0, t1, handle_yield

    call freertos_risc_v_application_interrupt_handler
    j processed_source

handle_tick:
    portUPDATE_TIMER_COMPARE
    call xTaskIncrementTick
    beqz a0, processed_source           /* Don't switch context if incrementing tick didn't unblock a task. */
    call vTaskSwitchContext
    j processed_source

handle_yield:
    li t0, portSIP_SSIP
    csrc sip, t0
    call vTaskSwitchContext
    j processed_source

handle_exception:
    /* ecall from S goes to the shim, so nothing is expected here yet. */
    call freertos_risc_v_application_exception_handler
    j processed_source

processed_source:
    portcontextRESTORE_CONTEXT
/*-----------------------------------------------------------*/
