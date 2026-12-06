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
 * Minimal M-mode shim for the RISC-V_SV39 port.  Assumes no Sstc and a PLIC
 * without an S-mode context, so the M timer interrupt is forwarded to S-mode
 * as STIP and re-armed via the SET_TIMER ecall (see portArch.h).  PMP allows
 * all S/U accesses: the MMU alone provides protection.
 *
 * Preserves every S-mode register; uses a small save area in mscratch and no
 * stack.
 */

#include "portArch.h"

#if __riscv_xlen != 64
    #error "The RISC-V_SV39 port requires RV64."
#endif

#define MSTATUS_MPP_MASK    0x1800
#define MSTATUS_MPP_S       0x0800
#define MSTATUS_MPIE        0x0080

/* Causes 0-8, 12, 13, 15.  ecall from S (9) stays here: it is the shim API. */
#define MEDELEG_VALUE       ( 0xB1FF )

#define MIDELEG_VALUE       ( portSIP_SSIP | portSIP_STIP | portSIP_SEIP )

.global vPortMShimBoot

/*-----------------------------------------------------------*/

.section .bss.mshim
.balign 8
xMShimSaveArea:
    .zero 4 * 8
xMShimMtimecmpBase:
    .zero 8

/*-----------------------------------------------------------*/

/*
 * void vPortMShimBoot( void ( *pxSModeEntry )( void ), uintptr_t uxMtimecmpBase )
 * Called once .bss is cleared.  Continues in S-mode with the current sp/gp/tp.
 */
.section privileged_functions, "ax"
.balign 4
vPortMShimBoot:
    la      t0, xMShimMtimecmpBase
    sd      a1, 0( t0 )

    la      t0, xMShimSaveArea
    csrw    mscratch, t0

    la      t0, xMShimTrapHandler
    csrw    mtvec, t0

    /* NAPOT over everything, RWX, unlocked. */
    li      t0, -1
    csrw    pmpaddr0, t0
    li      t0, 0x1F
    csrw    pmpcfg0, t0

    li      t0, MEDELEG_VALUE
    csrw    medeleg, t0
    li      t0, MIDELEG_VALUE
    csrw    mideleg, t0

    li      t0, 7
    csrw    mcounteren, t0

    csrw    mie, zero                   /* MTIE is set by the first SET_TIMER. */
    csrw    satp, zero

    li      t0, MSTATUS_MPP_MASK | MSTATUS_MPIE | portSSTATUS_SIE
    csrc    mstatus, t0
    li      t0, MSTATUS_MPP_S
    csrs    mstatus, t0
    csrw    mepc, a0
    mret

/*-----------------------------------------------------------*/

.section privileged_functions, "ax"
.balign 4
xMShimTrapHandler:
    csrrw   t6, mscratch, t6
    sd      t0, 0( t6 )
    sd      t1, 8( t6 )
    sd      t2, 16( t6 )

    csrr    t0, mcause
    bltz    t0, mshim_interrupt

    li      t1, 9
    bne     t0, t1, mshim_unexpected

    csrr    t0, mepc
    addi    t0, t0, 4
    csrw    mepc, t0

    li      t1, portECALL_SHIM_SET_TIMER
    beq     a7, t1, mshim_set_timer
    li      t1, portECALL_YIELD
    beq     a7, t1, mshim_yield
    j       mshim_return

mshim_set_timer:
    ld      t0, xMShimMtimecmpBase
    csrr    t1, mhartid
    slli    t1, t1, 3
    add     t0, t0, t1
    sd      a0, 0( t0 )                 /* Shakti CLINT needs 64-bit accesses. */
    li      t1, portSIP_STIP
    csrc    mip, t1
    li      t1, portMIE_MTIE
    csrs    mie, t1
    j       mshim_return

mshim_yield:
    li      t1, portSIP_SSIP
    csrs    mip, t1
    j       mshim_return

mshim_interrupt:
    slli    t0, t0, 1
    srli    t0, t0, 1
    li      t1, 7
    bne     t0, t1, mshim_unexpected
    li      t1, portMIE_MTIE            /* Mask until S re-arms via SET_TIMER. */
    csrc    mie, t1
    li      t1, portSIP_STIP
    csrs    mip, t1

mshim_return:
    ld      t0, 0( t6 )
    ld      t1, 8( t6 )
    ld      t2, 16( t6 )
    csrrw   t6, mscratch, t6
    mret

mshim_unexpected:
    j       mshim_unexpected
