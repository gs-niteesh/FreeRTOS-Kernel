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
 * a yield is SSIP (set directly or by the shim) or, from U-mode, an ecall.
 */

#include "portContext.h"
#include "mpu_syscall_numbers.h"

.global xPortStartFirstTask
.global freertos_risc_v_trap_handler
.global vPortSystemCallExit

.extern vTaskSwitchContext
.extern xTaskIncrementTick
.extern pullNextTime
.extern uxTimerIncrementsForOneTick
.extern vPortHandleUserException
.extern vPortSystemCallEnter
.extern uxSystemCallImplementations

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

.section privileged_functions, "ax"

/* The initial frame is a normal trap frame, so starting the first task is a
 * plain context restore - sret lands in U-mode or S-mode as the frame says. */
xPortStartFirstTask:
    portcontextRESTORE_CONTEXT
/*-----------------------------------------------------------*/

/*
 * A system call's Impl returns here, in S-mode, on the task's kernel stack,
 * with the result in a0.  Go back to U-mode after the ecall, restoring the
 * caller's sp and ra, and clear the other caller-saved registers so no kernel
 * values leak.  Interrupts stay off from here to the sret.
 */
vPortSystemCallExit:
    csrci sstatus, portSSTATUS_SIE
    load_x t1, pxCurrentTCB

    load_x t0, portTCB_SYSTEM_CALL_PC_OFFSET( t1 )
    csrw sepc, t0
    li t0, portSSTATUS_SPP
    csrc sstatus, t0
    li t0, portSSTATUS_SPIE
    csrs sstatus, t0

    load_x t0, portTCB_KERNEL_STACK_TOP_OFFSET( t1 )
    csrw sscratch, t0
    load_x t0, portTCB_SATP_OFFSET( t1 )
    csrw satp, t0
    sfence.vma

    load_x ra, portTCB_SYSTEM_CALL_RA_OFFSET( t1 )
    load_x sp, portTCB_SYSTEM_CALL_SP_OFFSET( t1 )

    li t0, 0
    li t1, 0
    li t2, 0
    li t3, 0
    li t4, 0
    li t5, 0
    li t6, 0
    li a1, 0
    li a2, 0
    li a3, 0
    li a4, 0
    li a5, 0
    li a6, 0
    li a7, 0
    sret
/*-----------------------------------------------------------*/

/* Called with a0 = scause, a1 = sepc, a2 = stval. */
freertos_risc_v_application_exception_handler:
    j .
/*-----------------------------------------------------------*/

freertos_risc_v_application_interrupt_handler:
    j .
/*-----------------------------------------------------------*/

.align 8
freertos_risc_v_trap_handler:
    portcontextSAVE_CONTEXT_INTERNAL

    csrr a0, scause
    csrr a1, sepc
    store_x a1, portFRAME_EPC * portWORD_SIZE( sp )
    csrr a2, stval
    mv s0, sp                           /* Frame, for exception handling. */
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
    beqz a0, processed_source
    call vTaskSwitchContext
    j processed_source

handle_yield:
    li t0, portSIP_SSIP
    csrc sip, t0
    call vTaskSwitchContext
    j processed_source

handle_exception:
    load_x t0, portFRAME_STATUS * portWORD_SIZE( s0 )
    andi t0, t0, portSSTATUS_SPP
    bnez t0, application_exception      /* From S-mode: a kernel bug. */

    /* ecall from S goes to the shim; only U-mode ecalls arrive here. */
    li t0, portSCAUSE_ECALL_U
    bne a0, t0, user_exception
    load_x t0, portFRAME_X( 17 ) * portWORD_SIZE( s0 )   /* Saved a7. */
    li t1, portECALL_YIELD
    beq t0, t1, user_yield

    li t1, NUM_SYSTEM_CALLS
    bgeu t0, t1, user_exception
    la t1, uxSystemCallImplementations
    slli t2, t0, 3
    add t1, t1, t2
    load_x t1, 0( t1 )
    beqz t1, user_exception             /* API disabled in FreeRTOSConfig.h. */

    mv a0, s0
    mv a1, t0
    call vPortSystemCallEnter
    j processed_source

user_yield:
    addi a1, a1, 4
    store_x a1, portFRAME_EPC * portWORD_SIZE( s0 )
    call vTaskSwitchContext
    j processed_source

user_exception:
    mv a3, a2
    mv a2, a1
    mv a1, a0
    mv a0, s0
    call vPortHandleUserException
    j processed_source

application_exception:
    call freertos_risc_v_application_exception_handler
    j processed_source

processed_source:
    portcontextRESTORE_CONTEXT
/*-----------------------------------------------------------*/
